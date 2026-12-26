// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Import/DreamFigmaStyleSheet.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Controls/DreamUIStyleSheet.h"
#include "Core/DreamGUISettings.h"
#include "Dom/JsonObject.h"
#include "Misc/PackageName.h"
#include "Psd/DreamPsdDocument.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace DreamFigmaStyleSheet
{
	using FObject = TSharedPtr<FJsonObject>;

	static FString Field(const FObject& O, const TCHAR* Key)
	{
		FString Value;
		if (O) { O->TryGetStringField(Key, Value); }
		return Value;
	}

	static FObject Child(const FObject& O, const TCHAR* Key)
	{
		const FObject* Value = nullptr;
		return O && O->TryGetObjectField(Key, Value) ? *Value : nullptr;
	}

	static bool Size(const FObject& O, const TCHAR* Key, float& Out)
	{
		return O && O->TryGetNumberField(Key, Out) && FMath::IsFinite(Out) && Out >= 0;
	}

	static bool Solid(const FObject& Paint, FColor& Out)
	{
		const auto RGB = Child(Paint, TEXT("color"));
		float R = 0, G = 0, B = 0, A = 1, Opacity = 1;
		if (Field(Paint, TEXT("type")) != TEXT("SOLID") || !Size(RGB, TEXT("r"), R) || !Size(RGB, TEXT("g"), G) || !Size(RGB, TEXT("b"), B)
			|| R > 1 || G > 1 || B > 1 || (RGB->HasField(TEXT("a")) && (!Size(RGB, TEXT("a"), A) || A > 1))
			|| (Paint->HasField(TEXT("opacity")) && (!Size(Paint, TEXT("opacity"), Opacity) || Opacity > 1))) { return false; }
		Out = FLinearColor(R, G, B, A * Opacity).ToFColor(false);
		return true;
	}

	// Every override bit starts on, including fields a future version of the control might add.
	template<class T>
	static T Inheriting()
	{
		T Result;
		for (TFieldIterator<FBoolProperty> It(T::StaticStruct()); It; ++It)
		{
			if (It->GetName().StartsWith(TEXT("bOverride_"))) { It->SetPropertyValue_InContainer(&Result, false); }
		}
		return Result;
	}

	template<class T>
	static void Add(TMap<FName, T>& Variants, FString Label, const T& Value)
	{
		Label = Label.TrimStartAndEnd().Left(100);
		if (Label.IsEmpty()) { return; }
		for (TCHAR& C : Label)
		{
			if (C < 128 && !FChar::IsAlnum(C)) { C = TEXT('_'); }
		}
		if (Label.Equals(TEXT("None"), ESearchCase::IgnoreCase)) { Label = TEXT("Fig_None"); }
		FName Name(*Label);
		for (int32 I = 2; const auto* Prior = Variants.Find(Name); ++I)
		{
			if (T::StaticStruct()->CompareScriptStruct(Prior, &Value, 0)) { return; }
			Name = FName(*(Label + TEXT("_") + FString::FromInt(I)));
		}
		Variants.Add(Name, Value);
	}

	struct FVariants
	{
		TMap<FName, FDreamButtonStyle> Buttons;
		TMap<FName, FDreamRichTextStyle> Texts;
		TMap<FName, FDreamBorderStyle> Borders;

		void Visit(const FObject& O, const FString& SetName, bool bIncludeHidden, int32 Depth = 0)
		{
			bool bVisible = true;
			if (!O || Depth > 96 || (!bIncludeHidden && O->TryGetBoolField(TEXT("visible"), bVisible) && !bVisible)) { return; }
			const FString Name = Field(O, TEXT("name"));
			const FString Type = Field(O, TEXT("type"));
			const auto Fill = Child(O, TEXT("fill"));
			const FString Ink = Field(Child(O, TEXT("colorVariable")), TEXT("name"));
			const FString PaintStyle = Field(O, TEXT("fillStyle"));
			FColor Color;
			const bool bSolid = Solid(Fill, Color);
			if (bSolid && (!Ink.IsEmpty() || !PaintStyle.IsEmpty()))
			{
				auto V = Inheriting<FDreamBorderStyle>();
				V.bOverride_Background = true;
				V.Background = Color;
				Add(Borders, Ink.IsEmpty() ? PaintStyle : Ink, V);
			}
			if (Type == TEXT("TEXT"))
			{
				auto V = Inheriting<FDreamRichTextStyle>();
				if (bSolid) { V.bOverride_TextColor = true; V.TextColor = Color; }
				float FontSize = 0;
				if (Size(O, TEXT("fontSize"), FontSize) && FontSize > 0) { V.bOverride_FontSize = true; V.FontSize = FontSize; }
				FString Label = Field(O, TEXT("textStyle"));
				if (Label.IsEmpty()) { Label = Field(Child(O, TEXT("fontSizeVariable")), TEXT("name")); }
				if (V.bOverride_TextColor || V.bOverride_FontSize) { Add(Texts, Label.IsEmpty() ? Name : Label, V); }
			}
			else if (Type == TEXT("COMPONENT") || Type == TEXT("INSTANCE") || !Field(O, TEXT("destination")).IsEmpty())
			{
				auto V = Inheriting<FDreamButtonStyle>();
				if (bSolid) { V.bOverride_Normal = true; V.Normal = Color; }
				float Height = 0, Radius = 0, L = 0, T = 0, R = 0, B = 0;
				if (Size(O, TEXT("height"), Height) && Height > 0) { V.bOverride_Height = true; V.Height = Height; }
				if (Size(O, TEXT("cornerRadius"), Radius)) { V.bOverride_CornerRadius = true; V.CornerRadius = Radius; }
				if (Size(O, TEXT("paddingLeft"), L) && Size(O, TEXT("paddingTop"), T)
					&& Size(O, TEXT("paddingRight"), R) && Size(O, TEXT("paddingBottom"), B))
				{
					V.bOverride_ContentPadding = true;
					V.ContentPadding = FMargin(L, T, R, B);
				}
				if (V.bOverride_Normal || V.bOverride_Height || V.bOverride_CornerRadius || V.bOverride_ContentPadding)
				{
					Add(Buttons, SetName.IsEmpty() ? Name : SetName + TEXT("_") + Name, V);
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Children = nullptr;
			if (O->TryGetArrayField(TEXT("children"), Children))
			{
				const FString Scope = Type == TEXT("COMPONENT_SET") ? Name : FString();
				for (const auto& C : *Children)
				{
					if (C->Type == EJson::Object) { Visit(C->AsObject(), Scope, bIncludeHidden, Depth + 1); }
				}
			}
		}
	};

	template<class T>
	static FString List(const TMap<FName, T>& Values)
	{
		TArray<FString> Names;
		for (const auto& Pair : Values) { Names.Add(Pair.Key.ToString()); }
		Names.Sort();
		return FString::Join(Names, TEXT(", "));
	}

	bool Export(const FString& Json, const FString& PackageName, bool bDryRun, bool bSave, bool bIncludeHidden, FDreamPsdMessages& Messages)
	{
		if (!FPackageName::IsValidLongPackageName(PackageName, !bSave))
		{
			Messages.Error(TEXT("invalid style sheet package ") + PackageName);
			return false;
		}
		const UDreamGUISettings* Settings = UDreamGUISettings::Get();
		if ((Settings && Settings->DefaultStyleSheet.ToSoftObjectPath().GetLongPackageName().Equals(PackageName, ESearchCase::IgnoreCase))
			|| FindPackage(nullptr, *PackageName) || FPackageName::DoesPackageExist(PackageName))
		{
			Messages.Warn(TEXT("Style sheet skipped. Preserved existing or configured asset ") + PackageName);
			return true;
		}
		// Called only after the selection mapper validated the document and bounded the tree.
		FObject Doc;
		const TArray<TSharedPtr<FJsonValue>>* Frames = nullptr;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Doc) || !Doc || !Doc->TryGetArrayField(TEXT("frames"), Frames))
		{
			Messages.Error(TEXT("could not read Figma style definitions"));
			return false;
		}
		FVariants Entries;
		for (const auto& Frame : *Frames) { Entries.Visit(Frame->AsObject(), FString(), bIncludeHidden); }
		if (Entries.Buttons.IsEmpty() && Entries.Texts.IsEmpty() && Entries.Borders.IsEmpty())
		{
			Messages.Warn(TEXT("Style sheet skipped. The selection has no named control or solid paint variants."));
			return true;
		}
		Messages.Info(FString::Printf(TEXT("%s style sheet %s | Button [%s] | RichText [%s] | Border [%s]"),
			bDryRun ? TEXT("Preview") : TEXT("Export"), *PackageName, *List(Entries.Buttons), *List(Entries.Texts), *List(Entries.Borders)));
		if (bDryRun) { return true; }

		UPackage* Package = CreatePackage(*PackageName);
		auto* Sheet = NewObject<UDreamUIStyleSheet>(Package, *FPackageName::GetShortName(PackageName), RF_Public | RF_Standalone | RF_Transactional);
		Sheet->ButtonVariants = MoveTemp(Entries.Buttons);
		Sheet->RichTextVariants = MoveTemp(Entries.Texts);
		Sheet->BorderVariants = MoveTemp(Entries.Borders);
		FAssetRegistryModule::AssetCreated(Sheet);
		Package->MarkPackageDirty();
		if (bSave)
		{
			const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Public | RF_Standalone;
			Args.SaveFlags = SAVE_NoError;
			if (!UPackage::SavePackage(Package, Sheet, *File, Args))
			{
				Messages.Error(TEXT("could not save style sheet ") + File);
				return false;
			}
		}
		return true;
	}
}
