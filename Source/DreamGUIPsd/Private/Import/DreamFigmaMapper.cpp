// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Import/DreamFigmaMapper.h"
#include "Core/DreamLayerStyleTypes.h"
#include "Dom/JsonObject.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/Base64.h"
#include "Misc/Crc.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace DreamFigma
{
	using namespace DreamPsdDui;
	using Object = TSharedPtr<FJsonObject>;
	using Node = FDreamPsdDuiNode;

	FString Str(const Object& O, const TCHAR* Key)
	{
		FString S;
		if (O) { O->TryGetStringField(Key, S); }
		return S;
	}

	double Num(const Object& O, const TCHAR* Key, double Default = 0)
	{
		double V;
		return O && O->TryGetNumberField(Key, V) && FMath::IsFinite(V) ? V : Default;
	}

	bool Flag(const Object& O, const TCHAR* Key, bool Default = false)
	{
		bool V;
		return O && O->TryGetBoolField(Key, V) ? V : Default;
	}

	Object Obj(const Object& O, const TCHAR* Key)
	{
		const Object* Value;
		return O && O->TryGetObjectField(Key, Value) ? *Value : nullptr;
	}

	const TArray<TSharedPtr<FJsonValue>>& Array(const Object& O, const TCHAR* Key)
	{
		static const TArray<TSharedPtr<FJsonValue>> Empty;
		const TArray<TSharedPtr<FJsonValue>>* Values;
		return O && O->TryGetArrayField(Key, Values) ? *Values : Empty;
	}

	FColor RGBA(const Object& O, double Opacity = 1)
	{
		auto Byte = [](double V) { return uint8(FMath::RoundToInt(255.0 * FMath::Clamp(V, 0.0, 1.0))); };
		return FColor(Byte(Num(O, TEXT("r"))), Byte(Num(O, TEXT("g"))), Byte(Num(O, TEXT("b"))), Byte(Num(O, TEXT("a"), 1) * Opacity));
	}

	FString Gradient(const Object& Paint, double Width, double Height)
	{
		const auto& Rows = Array(Paint, TEXT("gradientTransform"));
		double Degrees = 90;
		if (Rows.Num() == 2 && Rows[0]->Type == EJson::Array && Rows[0]->AsArray().Num() == 3)
		{
			// GradientTransform maps the unit rect into paint space. Its first row is the linear ramp.
			const auto& Row = Rows[0]->AsArray();
			double X, Y;
			if (Row[0]->TryGetNumber(X) && Row[1]->TryGetNumber(Y))
			{
				Degrees += FMath::RadiansToDegrees(FMath::Atan2(Y * Width, X * Height));
			}
		}
		const FString Kind = Str(Paint, TEXT("type"));
		FString Css = TEXT("linear-gradient(") + Number(Degrees) + TEXT("deg");
		if (Kind == TEXT("GRADIENT_RADIAL")) { Css = TEXT("radial-gradient(ellipse at 50% 50%"); }
		if (Kind == TEXT("GRADIENT_ANGULAR")) { Css = TEXT("conic-gradient(from 0deg at 50% 50%"); }
		if (Kind == TEXT("GRADIENT_DIAMOND")) { Css = TEXT("diamond-gradient(0deg at 50% 50%"); }
		int32 Count = 0;
		for (const auto& Stop : Array(Paint, TEXT("gradientStops")))
		{
			if (Stop->Type != EJson::Object || ++Count > 16) { return FString(); }
			const Object Item = Stop->AsObject();
			Css += TEXT(", ") + Color(RGBA(Obj(Item, TEXT("color")), Num(Paint, TEXT("opacity"), 1)))
				+ TEXT(" ") + Number(Num(Item, TEXT("position")) * 100) + TEXT("%");
		}
		return Count >= 2 ? Css + TEXT(")") : FString();
	}

	void Shadows(Node& N, const Object& O, FDreamPsdMessages& Messages)
	{
		FDreamLayerEffects Style;
		for (const auto& E : Array(O, TEXT("effects")))
		{
			if (E->Type != EJson::Object) { continue; }
			const Object Effect = E->AsObject();
			auto SetShadow = [&](auto& Shadow)
			{
				const Object Offset = Obj(Effect, TEXT("offset"));
				const FVector2f Delta(float(Num(Offset, TEXT("x"))), -float(Num(Offset, TEXT("y"))));
				Shadow.bUseGlobalLight = false;
				DreamLayerStyleLight::GetAngleAndDistance(Delta, Shadow.Angle, Shadow.Distance);
				Shadow.Size = Num(Effect, TEXT("radius"));
				Shadow.Color = RGBA(Obj(Effect, TEXT("color")));
				Shadow.Opacity = Shadow.Color.A / 255.f;
				Shadow.Color.A = 255;
				Shadow.BlendMode = Str(Effect, TEXT("blendMode")) == TEXT("MULTIPLY") ? EDreamUIBlendMode::Multiply : EDreamUIBlendMode::Alpha;
				return FMath::Clamp(float(Num(Effect, TEXT("spread"))) / FMath::Max(1.f, Shadow.Size), 0.f, 1.f);
			};
			const FString Kind = Str(Effect, TEXT("type"));
			if (Kind == TEXT("DROP_SHADOW"))
			{
				auto& Shadow = Style.DropShadows.AddDefaulted_GetRef();
				Shadow.Spread = SetShadow(Shadow);
			}
			else if (Kind == TEXT("INNER_SHADOW"))
			{
				auto& Shadow = Style.InnerShadows.AddDefaulted_GetRef();
				Shadow.Choke = SetShadow(Shadow);
			}
			else { Messages.Warn(TEXT("unsupported effect ") + Kind, N.LayerName); }
		}
		if (!Style.DropShadows.IsEmpty() || !Style.InnerShadows.IsEmpty()) { SetLayerStyle(N, Style); }
	}

	void Stretch(Node& N)
	{
		N.Set(TEXT("AnchorData.AnchorMin"), Vec2(0, 0));
		N.Set(TEXT("AnchorData.AnchorMax"), Vec2(1, 1));
		N.Set(TEXT("AnchorData.Pivot"), Vec2(0.5, 0.5));
		N.Set(TEXT("AnchorData.AnchoredPosition"), Vec2(0, 0));
		N.Set(TEXT("AnchorData.SizeDelta"), Vec2(0, 0));
	}

	void Anchor(Node& N, const Object& O, const Object& Parent)
	{
		const Object Constraints = Obj(O, TEXT("constraints"));
		auto Axis = [&](const TCHAR* Key, double P, double Size, double ParentSize) -> FVector2D
		{
			const FString Mode = Str(Constraints, Key);
			if (Mode == TEXT("MAX")) { return FVector2D(1, 1); }
			if (Mode == TEXT("CENTER")) { return FVector2D(0.5, 0.5); }
			if (Mode == TEXT("STRETCH")) { return FVector2D(0, 1); }
			if (Mode == TEXT("SCALE") && ParentSize > 0) { return FVector2D(P / ParentSize, (P + Size) / ParentSize); }
			return FVector2D::ZeroVector;
		};
		const double W = Num(O, TEXT("width")), H = Num(O, TEXT("height"));
		const double X = Num(O, TEXT("x")), Y = Num(O, TEXT("y"));
		const double PW = Num(Parent, TEXT("width")), PH = Num(Parent, TEXT("height"));
		const FVector2D A = Axis(TEXT("horizontal"), X, W, PW);
		const FVector2D B = Axis(TEXT("vertical"), Y, H, PH);
		N.Set(TEXT("AnchorData.AnchorMin"), Vec2(A.X, 1 - B.Y));
		N.Set(TEXT("AnchorData.AnchorMax"), Vec2(A.Y, 1 - B.X));
		N.Set(TEXT("AnchorData.Pivot"), Vec2(0, 1));
		N.Set(TEXT("AnchorData.AnchoredPosition"), Vec2(X - PW * A.X, PH * B.X - Y));
		N.Set(TEXT("AnchorData.SizeDelta"), Vec2(W - PW * (A.Y - A.X), H - PH * (B.Y - B.X)));
	}

	void Slot(Node& N, const Object& Child, const Object& Parent, bool bRow)
	{
		const bool bFill = Num(Child, TEXT("layoutGrow")) > 0
			|| Str(Child, bRow ? TEXT("layoutSizingHorizontal") : TEXT("layoutSizingVertical")) == TEXT("FILL");
		const bool bStretch = Str(Child, TEXT("layoutAlign")) == TEXT("STRETCH")
			|| Str(Child, bRow ? TEXT("layoutSizingVertical") : TEXT("layoutSizingHorizontal")) == TEXT("FILL");
		const FString Align = Str(Parent, TEXT("counterAxisAlignItems"));
		const double W = (bRow ? bFill : bStretch) || Str(Child, TEXT("layoutSizingHorizontal")) == TEXT("HUG") ? 0 : Num(Child, TEXT("width"));
		const double H = (bRow ? bStretch : bFill) || Str(Child, TEXT("layoutSizingVertical")) == TEXT("HUG") ? 0 : Num(Child, TEXT("height"));
		N.Set(TEXT("@slot MinDesiredSize"), Vec2(W, H));
		N.Set(TEXT("@slot MaxDesiredSize"), Vec2(W, H));
		if (bFill) { N.Set(TEXT("@slot SizeRule"), TEXT("Fill")); }
		N.Set(bRow ? TEXT("@slot VerticalAlignment") : TEXT("@slot HorizontalAlignment"),
			bStretch ? TEXT("Fill") : Align == TEXT("CENTER") ? TEXT("Center") :
			Align == TEXT("MAX") ? (bRow ? TEXT("Bottom") : TEXT("Right")) : (bRow ? TEXT("Top") : TEXT("Left")));
	}

	struct FMapper
	{
		const FDreamPsdMapOptions& Options;
		FDreamPsdMapResult& Out;
		Object Images;
		int64 PixelCount = 0;
		TMap<FString, FString> Destinations;
		TMap<FString, TArray<FString>> Events;
		TMap<FString, FString> Textures;
		TArray<TPair<FString, FString>> Links;

		FMapper(const FDreamPsdMapOptions& InOptions, FDreamPsdMapResult& InOut) : Options(InOptions), Out(InOut) {}

		void Init(Node& N, const FString& Key, const FString& Name, const TCHAR* Type)
		{
			N.Type = Type;
			N.LayerName = Name;
			N.LayerId = int32(FCrc::StrCrc32(*Key) & 0x7fffffff);
			N.Id = MakeGeneratedId(AssetSafe(Name, TEXT("Layer")), N.LayerId);
			if (Key.IsEmpty() || Out.NodeIds.Contains(N.LayerId) || Out.NodeIds.Num() >= 30000)
			{
				Out.Messages.Error(TEXT("missing or colliding layer id, or node budget exceeded"), Name);
				return;
			}
			Out.NodeIds.Add(N.LayerId, N.Id);
		}

		FString Token(const Object& O, const TCHAR* Variable, const TCHAR* Type, const FString& Value, FString Name = FString())
		{
			const Object V = Obj(O, Variable);
			if (V) { Name = Str(V, TEXT("name")); }
			if (Name.IsEmpty()) { return Value; }
			// The same variable may resolve differently in separate modes on the same page.
			const FString Base = TEXT("Fig_") + AssetSafe(Name, TEXT("Token")) + TEXT("_") + FString::FromInt(FCrc::StrCrc32(*(Str(V, TEXT("id")) + Type + Name)) & 0x7fffffff);
			FString Key = Base;
			auto Body = [&]() { return FString(TEXT("resources { ")) + Type + TEXT(" ") + Key + TEXT(" = ") + Value + TEXT(" }"); };
			if (const auto* Known = Out.Root.Declarations.Find(Key); Known && *Known != Body())
			{
				Key += TEXT("_") + FString::FromInt(FCrc::StrCrc32(*Value) & 0x7fffffff);
			}
			Out.Root.Declarations.Add(Key, Body());
			return TEXT("@") + Key;
		}

		bool Image(Node& N, const FString& Key)
		{
			if (const auto* Path = Textures.Find(Key))
			{
				N.Set(TEXT("Brush.ResourceObject"), Asset(*Path));
				return true;
			}
			TArray<uint8> Png;
			TArray64<uint8> Raw;
			auto& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
			auto Wrapper = Module.CreateImageWrapper(EImageFormat::PNG);
			if (!Wrapper || !FBase64::Decode(Str(Images, *Key), Png) || Png.IsEmpty() || !Wrapper->SetCompressed(Png.GetData(), Png.Num())) { return false; }
			const int32 W = Wrapper->GetWidth(), H = Wrapper->GetHeight();
			if (W <= 0 || H <= 0 || W > 8192 || H > 8192 || (PixelCount += int64(W) * H) > 67108864
				|| !Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw) || Raw.Num() != int64(W) * H * 4) { return false; }
			auto& T = Out.Textures.AddDefaulted_GetRef();
			T.Name = TEXT("T_Figma_") + FString::FromInt(N.LayerId);
			T.ObjectPath = Options.TextureFolder + TEXT("/") + T.Name + TEXT(".") + T.Name;
			T.Purpose = TEXT("Figma PNG");
			T.LayerId = N.LayerId;
			T.Image.Init(W, H, FColor::Transparent);
			FMemory::Memcpy(T.Image.Pixels.GetData(), Raw.GetData(), Raw.Num());
			Textures.Add(Key, T.ObjectPath);
			N.Set(TEXT("Brush.ResourceObject"), Asset(T.ObjectPath));
			return true;
		}

		void Appearance(Node& N, const Object& O)
		{
			const Object Fill = Obj(O, TEXT("fill"));
			const Object Stroke = Obj(O, TEXT("stroke"));
			const FString Kind = Str(Fill, TEXT("type"));
			const FString Paint = Color(RGBA(Obj(Fill, TEXT("color")), Num(Fill, TEXT("opacity"), 1)));
			const FString Tint = Kind == TEXT("SOLID") ? Token(O, TEXT("colorVariable"), TEXT("Color"), Paint, Str(O, TEXT("fillStyle"))) : TEXT("#FFFFFF");
			const double W = Num(O, TEXT("width")), H = Num(O, TEXT("height"));
			const FString Css = Kind.StartsWith(TEXT("GRADIENT_")) ? Gradient(Fill, W, H) : FString();
			if (Kind.StartsWith(TEXT("GRADIENT_")) && Css.IsEmpty()) { Out.Messages.Warn(TEXT("invalid gradient or more than 16 stops"), N.LayerName); }
			if (N.Type == TEXT("Text"))
			{
				const Object Face = Obj(O, TEXT("fontName"));
				const FString Family = Str(Face, TEXT("family")), Style = Str(Face, TEXT("style"));
				const double Size = FMath::Max(1.0, Num(O, TEXT("fontSize"), 16));
				const FString* Font = Options.FontMap.Find(Family + TEXT("-") + Style);
				if (!Font) { Font = Options.FontMap.Find(Family); }
				if (!Font && !Family.IsEmpty()) { Out.UnmappedFonts.AddUnique(Family); }
				const FString Path = Font ? *Font : Options.DefaultFontPath;
				N.Set(TEXT("Text"), Token(O, TEXT("charactersVariable"), TEXT("String"), String(Str(O, TEXT("characters")))));
				const FString FontSize = Token(O, TEXT("fontSizeVariable"), TEXT("Number"), Number(Size));
				const FString TextStyle = Str(O, TEXT("textStyle"));
				if (!TextStyle.IsEmpty())
				{
					N.StyleName = TEXT("Fig_") + AssetSafe(TextStyle, TEXT("Type")) + TEXT("_") + FString::FromInt(N.LayerId);
					Out.Root.Declarations.Add(N.StyleName, TEXT("style ") + N.StyleName + TEXT(" { FontSize = ") + FontSize + TEXT(" }"));
				}
				else { N.Set(TEXT("FontSize"), FontSize); }
				if (!Path.IsEmpty()) { N.Set(TEXT("Font"), Asset(Path)); }
				const bool bBold = !Font && Style.Contains(TEXT("Bold"));
				const bool bItalic = !Font && Style.Contains(TEXT("Italic"));
				if (bBold || bItalic) { N.Set(TEXT("FontStyle"), bBold && bItalic ? TEXT("BoldAndItalic") : bBold ? TEXT("Bold") : TEXT("Italic")); }
				N.Set(TEXT("Color"), Tint);
				const FString HAlign = Str(O, TEXT("textAlignHorizontal")), VAlign = Str(O, TEXT("textAlignVertical"));
				N.Set(TEXT("HAlign"), HAlign == TEXT("CENTER") ? TEXT("Center") : HAlign == TEXT("RIGHT") ? TEXT("Right") : HAlign == TEXT("JUSTIFIED") ? TEXT("Justify") : TEXT("Left"));
				N.Set(TEXT("VAlign"), VAlign == TEXT("CENTER") ? TEXT("Middle") : VAlign == TEXT("BOTTOM") ? TEXT("Bottom") : TEXT("Top"));
				N.Set(TEXT("OverflowType"), TEXT("VerticalOverflow"));
				const Object Line = Obj(O, TEXT("lineHeight")), Spacing = Obj(O, TEXT("letterSpacing"));
				if (Num(Line, TEXT("value")) > 0)
				{
					N.Set(TEXT("LineHeightPercentage"), Number(Num(Line, TEXT("value")) / (Str(Line, TEXT("unit")) == TEXT("PERCENT") ? 120 : Size * 1.2)));
				}
				if (Spacing) { N.Set(TEXT("FontSpace"), Vec2(Num(Spacing, TEXT("value")) * (Str(Spacing, TEXT("unit")) == TEXT("PERCENT") ? Size / 100 : 1), 0)); }
				if (Str(O, TEXT("textDecoration")) == TEXT("UNDERLINE")) { N.Set(TEXT("bUnderline"), TEXT("true")); }
				if (Str(O, TEXT("textDecoration")) == TEXT("STRIKETHROUGH")) { N.Set(TEXT("bStrikethrough"), TEXT("true")); }
				if (!Css.IsEmpty())
				{
					N.Set(TEXT("TextStyle.FacePaint.bEnabled"), TEXT("true"));
					N.Set(TEXT("TextStyle.FacePaint.Gradient"), String(Css));
				}
			}
			else if (N.Type == TEXT("RectBlock"))
			{
				N.Set(TEXT("BodyColor"), Fill ? Tint : TEXT("#00000000"));
				if (!Css.IsEmpty())
				{
					N.Set(TEXT("bEnableBodyGradient"), TEXT("true"));
					N.Set(TEXT("BodyGradient"), String(Css));
				}
				const double Radius = Num(O, TEXT("cornerRadius"));
				N.Set(TEXT("CornerRadiusUnitMode"), TEXT("Value"));
				N.Set(TEXT("CornerRadius.X"), Number(Num(O, TEXT("bottomRightRadius"), Radius)));
				N.Set(TEXT("CornerRadius.Y"), Number(Num(O, TEXT("topRightRadius"), Radius)));
				N.Set(TEXT("CornerRadius.Z"), Number(Num(O, TEXT("topLeftRadius"), Radius)));
				N.Set(TEXT("CornerRadius.W"), Number(Num(O, TEXT("bottomLeftRadius"), Radius)));
				if (Stroke && Str(Stroke, TEXT("type")) == TEXT("SOLID"))
				{
					N.Set(TEXT("bEnableBorder"), TEXT("true"));
					N.Set(TEXT("BorderWidth"), Number(Num(O, TEXT("strokeWeight"), 1)));
					N.Set(TEXT("BorderColor"), Color(RGBA(Obj(Stroke, TEXT("color")), Num(Stroke, TEXT("opacity"), 1))));
				}
				if (Str(O, TEXT("type")) == TEXT("ELLIPSE"))
				{
					N.Set(TEXT("Clipping"), TEXT("ClipToBounds"));
					N.Set(TEXT("ClipMask.Shape"), TEXT("Ellipse"));
				}
			}
			else if (N.Type == TEXT("Image") && !Image(N, Str(O, TEXT("image"))))
			{
				Out.Messages.Error(TEXT("missing, invalid or oversized embedded PNG"), N.LayerName);
			}
			if (Flag(O, TEXT("clipsContent"))) { N.Set(TEXT("Clipping"), TEXT("ClipToBounds")); }
			if (Num(O, TEXT("opacity"), 1) != 1 || Obj(O, TEXT("opacityVariable")))
			{
				N.Set(TEXT("RenderOpacity"), Token(O, TEXT("opacityVariable"), TEXT("Number"), Number(Num(O, TEXT("opacity"), 1))));
			}
			if (!Flag(O, TEXT("visible"), true)) { N.Set(TEXT("Visibility"), TEXT("Hidden")); }
			Shadows(N, O, Out.Messages);
		}

		void Flow(Node& N, const Object& O, int32 Depth)
		{
			const FString Mode = Str(O, TEXT("layoutMode"));
			const bool bRow = Mode == TEXT("HORIZONTAL");
			const bool bLayout = bRow || Mode == TEXT("VERTICAL");
			const FString Key = Str(O, TEXT("id"));
			Node Box;
			if (bLayout)
			{
				Init(Box, Key + TEXT("/layout"), TEXT("Flow"), bRow ? TEXT("HorizontalBox") : TEXT("VerticalBox"));
				Stretch(Box);
				Box.Set(TEXT("Padding"), Margin(Num(O, TEXT("paddingLeft")), Num(O, TEXT("paddingTop")), Num(O, TEXT("paddingRight")), Num(O, TEXT("paddingBottom"))));
				Box.Set(TEXT("Spacing"), Token(O, TEXT("itemSpacingVariable"), TEXT("Number"), Number(FMath::Max(0.0, Num(O, TEXT("itemSpacing"))))));
				if (Str(O, TEXT("layoutWrap")) == TEXT("WRAP") || Num(O, TEXT("itemSpacing")) < 0)
				{
					Out.Messages.Warn(TEXT("wrapping and negative spacing approximated as a single non-overlapping stack"), N.LayerName);
				}
			}
			const FString Justify = Str(O, TEXT("primaryAxisAlignItems"));
			auto Spacer = [&](const FString& Name)
			{
				Node& S = Box.Children.AddDefaulted_GetRef();
				Init(S, Key + TEXT("/gap/") + Name, TEXT("Gap"), TEXT("Widget"));
				S.Set(TEXT("@slot SizeRule"), TEXT("Fill"));
			};
			int32 InFlow = 0;
			for (const auto& ChildValue : Array(O, TEXT("children")))
			{
				if (ChildValue->Type != EJson::Object) { Out.Messages.Error(TEXT("child must be an object")); return; }
				const Object Child = ChildValue->AsObject();
				if (!Flag(Child, TEXT("visible"), true) && !Options.bImportHiddenLayers) { ++Out.LayersSkipped; continue; }
				const bool bInFlow = bLayout && Str(Child, TEXT("layoutPositioning")) != TEXT("ABSOLUTE");
				if (bInFlow)
				{
					if (InFlow == 0 && (Justify == TEXT("CENTER") || Justify == TEXT("MAX"))) { Spacer(TEXT("before")); }
					if (InFlow > 0 && Justify == TEXT("SPACE_BETWEEN")) { Spacer(Str(Child, TEXT("id"))); }
					++InFlow;
				}
				Node& C = (bInFlow ? Box : N).Children.AddDefaulted_GetRef();
				Read(C, Child, Depth + 1);
				if (Out.Messages.HasErrors()) { return; }
				if (bInFlow) { Slot(C, Child, O, bRow); }
				else { Anchor(C, Child, O); }
			}
			if (InFlow)
			{
				if (Justify == TEXT("CENTER")) { Spacer(TEXT("after")); }
				N.Children.Insert(MoveTemp(Box), 0);
			}
		}

		void Group(Node& N, const TArray<TSharedPtr<FJsonValue>>& OptionsList, const FString& Name, int32 Depth)
		{
			if (OptionsList.IsEmpty() || OptionsList.Num() > 128)
			{
				Out.Messages.Error(TEXT("expected 1 to 128 frames or variants"), Name);
				return;
			}
			TArray<FString> Names;
			for (const auto& Value : OptionsList)
			{
				if (Value->Type != EJson::Object) { Out.Messages.Error(TEXT("invalid frame or variant")); return; }
				const Object O = Value->AsObject();
				Node& C = N.Children.AddDefaulted_GetRef();
				Read(C, O, Depth + 1);
				if (Out.Messages.HasErrors()) { return; }
				Stretch(C);
				const FString State = TEXT("Show_") + AssetSafe(Str(O, TEXT("name")), TEXT("Item")) + TEXT("_") + FString::FromInt(C.LayerId);
				Names.Add(State);
				Destinations.Add(Str(O, TEXT("id")), Name + TEXT(".") + State);
			}
			if (Names.Num() == 1) { return; }
			FString Body = TEXT("states ") + Name + TEXT(" {\n");
			for (int32 I = 0; I < Names.Num(); ++I)
			{
				Body += TEXT("    state ") + Names[I] + TEXT(" {\n");
				for (int32 J = 0; J < Names.Num(); ++J)
				{
					Body += TEXT("        ") + N.Children[J].Id + TEXT(".Shown = ") + Bool(I == J) + TEXT("\n");
				}
				Body += TEXT("    }\n");
			}
			Out.Root.Declarations.Add(Name, Body);
		}

		void Read(Node& N, const Object& O, int32 Depth)
		{
			const FString Key = Str(O, TEXT("id")), Kind = Str(O, TEXT("type"));
			if (Depth > 96 || Kind.IsEmpty() || Num(O, TEXT("width"), -1) < 0 || Num(O, TEXT("height"), -1) < 0)
			{
				Out.Messages.Error(TEXT("missing type, invalid bounds or nesting deeper than 96"), Key);
				return;
			}
			const bool bSet = Kind == TEXT("COMPONENT_SET");
			const bool bPaint = Obj(O, TEXT("fill")) || Obj(O, TEXT("stroke"));
			Init(N, Key, Str(O, TEXT("name")), bSet ? TEXT("Widget") : !Str(O, TEXT("image")).IsEmpty() ? TEXT("Image")
				: Kind == TEXT("TEXT") ? TEXT("Text") : bPaint ? TEXT("RectBlock") : TEXT("Widget"));
			if (Out.Messages.HasErrors()) { return; }
			++Out.LayersMapped;
			if (bSet)
			{
				Group(N, Array(O, TEXT("children")), TEXT("Variant_") + FString::FromInt(N.LayerId), Depth);
				return;
			}
			Appearance(N, O);
			Flow(N, O, Depth);
			const FString Destination = Str(O, TEXT("destination"));
			if (!Destination.IsEmpty())
			{
				Node& Button = N.Children.AddDefaulted_GetRef();
				Init(Button, Key + TEXT("/click"), TEXT("Click"), TEXT("Native.Button"));
				Stretch(Button);
				Button.Set(TEXT("StyleSource"), TEXT("Inline"));
				Button.Set(TEXT("BackgroundColor"), TEXT("#FFFFFF00"));
				Button.Set(TEXT("Style.Height"), Number(Num(O, TEXT("height"))));
				Links.Emplace(Button.Id, Destination);
			}
		}

		bool Map(const Object& Doc)
		{
			if (Str(Doc, TEXT("format")) != TEXT("DreamGUI.Figma/1"))
			{
				Out.Messages.Error(TEXT("expected a DreamGUI.Figma/1 selection export"));
				return false;
			}
			Images = Obj(Doc, TEXT("images"));
			for (const auto& Warning : Array(Doc, TEXT("warnings")))
			{
				if (Warning->Type == EJson::String) { Out.Messages.Warn(Warning->AsString()); }
			}
			const auto& Frames = Array(Doc, TEXT("frames"));
			if (Frames.IsEmpty() || Frames[0]->Type != EJson::Object)
			{
				Out.Messages.Error(TEXT("no frame in the export"));
				return false;
			}
			Object First = Frames[0]->AsObject();
			if (Str(First, TEXT("type")) == TEXT("COMPONENT_SET") && !Array(First, TEXT("children")).IsEmpty()
				&& Array(First, TEXT("children"))[0]->Type == EJson::Object)
			{
				First = Array(First, TEXT("children"))[0]->AsObject();
			}
			Out.Root.Type = TEXT("Widget");
			Out.Root.Id = TEXT("Root");
			Out.Root.Set(TEXT("AnchorData.AnchorMin"), Vec2(0.5, 0.5), true);
			Out.Root.Set(TEXT("AnchorData.AnchorMax"), Vec2(0.5, 0.5), true);
			Out.Root.Set(TEXT("AnchorData.SizeDelta"), Vec2(Num(First, TEXT("width")), Num(First, TEXT("height"))), true);
			Group(Out.Root, Frames, TEXT("Screens"), 0);
			if (Out.Messages.HasErrors()) { return false; }
			for (const auto& Link : Links)
			{
				FString Name, State;
				if (!Destinations.FindRef(Link.Value).Split(TEXT("."), &Name, &State) || !Out.Root.Declarations.Contains(Name))
				{
					Out.Messages.Warn(TEXT("prototype destination outside the exported screens or variants: ") + Link.Value, Link.Key);
					continue;
				}
				Events.FindOrAdd(Name).Add(TEXT("    on ") + Link.Key + TEXT(".OnClicked -> ") + State + TEXT("\n"));
			}
			for (auto& Item : Out.Root.Declarations)
			{
				if (!Item.Value.StartsWith(TEXT("states "))) { continue; }
				for (const FString& Line : Events.FindOrAdd(Item.Key)) { Item.Value += Line; }
				Item.Value += TEXT("}");
			}
			return true;
		}
	};
}

bool DreamFigmaMapper::Map(const FString& InJson, const FDreamPsdMapOptions& InOptions, FDreamPsdMapResult& Out)
{
	Out = FDreamPsdMapResult();
	TSharedPtr<FJsonObject> Doc;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(InJson), Doc) || !Doc)
	{
		Out.Messages.Error(TEXT("invalid Figma JSON"));
		return false;
	}
	return DreamFigma::FMapper(InOptions, Out).Map(Doc);
}
