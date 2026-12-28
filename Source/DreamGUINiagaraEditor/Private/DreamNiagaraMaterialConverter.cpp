// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamNiagaraMaterialConverter.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamNiagaraSystem.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "MaterialDomain.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionDynamicParameter.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionParticleSubUV.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

/*
 * Reference: the material mapping tables of SourySK/NiagaraUIRenderer and liufei2008/LGUI_ParticleSystem (both MIT) are what
 * this conversion replaces; neither converts a material. Written from the engine's material expressions.
 */
namespace DreamNiagaraMaterialConverterLocal
{
	const TCHAR* const WidgetPropertyFunction = TEXT("/DreamGUI/Materials/MF_DreamWidgetProperty.MF_DreamWidgetProperty");
	const TCHAR* const ClipFunction = TEXT("/DreamGUI/Materials/MF_DreamUI_Clip.MF_DreamUI_Clip");
	const TCHAR* const ConvertVertexColorFunction = TEXT("/DreamGUI/Materials/MF_DreamUI_ConvertVertexColor.MF_DreamUI_ConvertVertexColor");

	/** The material inputs a particle material may feed. */
	const EMaterialProperty Properties[] = { MP_EmissiveColor, MP_Opacity, MP_OpacityMask, MP_BaseColor, MP_Normal, MP_WorldPositionOffset };

	/** A material graph or a material function's graph, so one set of replacements edits either. */
	struct FGraphContainer
	{
		UMaterial* Material = nullptr;
		UMaterialFunction* Function = nullptr;

		bool IsFunction() const { return Function != nullptr; }
		FString GetName() const { return IsFunction() ? Function->GetName() : (Material != nullptr ? Material->GetName() : TEXT("?")); }

		UMaterialExpression* Add(TSubclassOf<UMaterialExpression> Class, int32 X, int32 Y) const
		{
			return IsFunction()
				? UMaterialEditingLibrary::CreateMaterialExpressionInFunction(Function, Class, X, Y)
				: UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y);
		}

		void Remove(UMaterialExpression* Expression) const
		{
			if (Expression == nullptr)
			{
				return;
			}
			if (IsFunction())
			{
				UMaterialEditingLibrary::DeleteMaterialExpressionInFunction(Function, Expression);
			}
			else
			{
				UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expression);
			}
		}

		TArray<UMaterialExpression*> Expressions() const
		{
			TArray<UMaterialExpression*> Result;
			if (IsFunction())
			{
				Result = UMaterialEditingLibrary::GetMaterialFunctionExpressions(Function);
			}
			else if (Material != nullptr)
			{
				for (UMaterialExpression* Expression : Material->GetExpressions())
				{
					if (Expression != nullptr)
					{
						Result.Add(Expression);
					}
				}
			}
			return Result;
		}
	};

	struct FConversionState
	{
		FDreamNiagaraMaterialConversionOptions Options;
		TMap<TWeakObjectPtr<UMaterialInterface>, TStrongObjectPtr<UMaterialInterface>> Materials;
		TMap<TWeakObjectPtr<UMaterialFunction>, TStrongObjectPtr<UMaterialFunction>> Functions;
		TSet<TWeakObjectPtr<UMaterialFunction>> VisitingFunctions;
		TSet<FString> ReservedPackages;
		TArray<TStrongObjectPtr<UObject>> CreatedAssets;
	};

	template<typename T>
	T* Make(const FGraphContainer& InContainer, UMaterialExpression* InNear, int32 InOffsetX, int32 InOffsetY = 0)
	{
		const int32 X = InNear != nullptr ? InNear->MaterialExpressionEditorX + InOffsetX : InOffsetX;
		const int32 Y = InNear != nullptr ? InNear->MaterialExpressionEditorY + InOffsetY : InOffsetY;
		return Cast<T>(InContainer.Add(T::StaticClass(), X, Y));
	}

	UMaterialExpressionMaterialFunctionCall* MakeCall(const FGraphContainer& InContainer, const TCHAR* InFunction, UMaterialExpression* InNear, int32 InOffsetX, int32 InOffsetY = 0)
	{
		UMaterialFunctionInterface* Function = LoadObject<UMaterialFunctionInterface>(nullptr, InFunction);
		UMaterialExpressionMaterialFunctionCall* Call = Make<UMaterialExpressionMaterialFunctionCall>(InContainer, InNear, InOffsetX, InOffsetY);
		if (Call != nullptr && Function != nullptr)
		{
			Call->SetMaterialFunction(Function);
		}
		return Call;
	}

	UMaterialExpressionComponentMask* Mask(const FGraphContainer& InContainer, UMaterialExpression* InFrom, int32 InOutput, bool bR, bool bG, bool bB, bool bA)
	{
		UMaterialExpressionComponentMask* Masked = Make<UMaterialExpressionComponentMask>(InContainer, InFrom, 200);
		Masked->R = bR;
		Masked->G = bG;
		Masked->B = bB;
		Masked->A = bA;
		Masked->Input.Connect(InOutput, InFrom);
		return Masked;
	}

	UMaterialExpressionTextureCoordinate* TexCoord(const FGraphContainer& InContainer, UMaterialExpression* InNear, int32 InIndex, int32 InOffsetY)
	{
		UMaterialExpressionTextureCoordinate* Coordinate = Make<UMaterialExpressionTextureCoordinate>(InContainer, InNear, -400, InOffsetY);
		Coordinate->CoordinateIndex = InIndex;
		return Coordinate;
	}

	void AddUnique(TArray<FString>& InList, const FString& InItem)
	{
		if (!InItem.IsEmpty())
		{
			InList.AddUnique(InItem);
		}
	}

	void MergeList(TArray<FString>& InTarget, const TArray<FString>& InFrom, const FString& InPrefix = FString())
	{
		for (const FString& Item : InFrom)
		{
			InTarget.AddUnique(InPrefix.IsEmpty() ? Item : InPrefix + Item);
		}
	}

	/** Every input of the graph that reads InOld, pointed at what InMap gives for the output it read. */
	void Rewire(const FGraphContainer& InContainer, UMaterialExpression* InOld, TFunctionRef<TPair<UMaterialExpression*, int32>(int32)> InMap)
	{
		auto Repoint = [&](FExpressionInput* InInput)
		{
			if (InInput != nullptr && InInput->Expression == InOld)
			{
				const TPair<UMaterialExpression*, int32> To = InMap(InInput->OutputIndex);
				InInput->Connect(To.Value, To.Key);
			}
		};
		for (UMaterialExpression* Expression : InContainer.Expressions())
		{
			if (Expression == nullptr || Expression == InOld)
			{
				continue;
			}
			for (FExpressionInputIterator It(Expression); It; ++It)
			{
				Repoint(It.Input);
			}
		}
		if (!InContainer.IsFunction() && InContainer.Material != nullptr)
		{
			for (EMaterialProperty Property : Properties)
			{
				Repoint(InContainer.Material->GetExpressionInputForProperty(Property));
			}
		}
	}

	/** Particle Color: the vertex colour, taken to linear light, times its scale (UV3.x). */
	void ReplaceParticleColor(const FGraphContainer& InContainer, UMaterialExpression* InOld)
	{
		UMaterialExpressionVertexColor* Vertex = Make<UMaterialExpressionVertexColor>(InContainer, InOld, -600);
		UMaterialExpressionMaterialFunctionCall* Linear = MakeCall(InContainer, ConvertVertexColorFunction, InOld, -300);
		Linear->FunctionInputs[0].Input.Connect(0, Vertex);
		UMaterialExpressionTextureCoordinate* Packed = TexCoord(InContainer, InOld, 3, 160);
		UMaterialExpressionCustom* Scale = Make<UMaterialExpressionCustom>(InContainer, InOld, -300, 160);
		Scale->Description = TEXT("DreamUI particle colour scale");
		// The step read half the gap the blend leaves below the next (DreamUIParticle_Unpack): UV3.x arrives interpolated.
		Scale->Code = TEXT("return max(floor(Packed + 0.001953125), 16.0) / 16.0;");
		Scale->OutputType = CMOT_Float1;
		Scale->Inputs.Reset();
		FCustomInput& Input = Scale->Inputs.AddDefaulted_GetRef();
		Input.InputName = TEXT("Packed");
		Input.Input.Connect(0, Mask(InContainer, Packed, 0, true, false, false, false));
		UMaterialExpressionMultiply* RGB = Make<UMaterialExpressionMultiply>(InContainer, InOld, -100);
		RGB->A.Connect(0, Linear);
		RGB->B.Connect(0, Scale);
		UMaterialExpressionAppendVector* RGBA = Make<UMaterialExpressionAppendVector>(InContainer, InOld, 100);
		RGBA->A.Connect(0, RGB);
		RGBA->B.Connect(4, Vertex);
		// RGB, R, G, B, A, RGBA.
		Rewire(InContainer, InOld, [&](int32 InOutput) -> TPair<UMaterialExpression*, int32>
		{
			switch (InOutput)
			{
			case 1: return { Mask(InContainer, RGB, 0, true, false, false, false), 0 };
			case 2: return { Mask(InContainer, RGB, 0, false, true, false, false), 0 };
			case 3: return { Mask(InContainer, RGB, 0, false, false, true, false), 0 };
			case 4: return { Vertex, 4 };
			case 5: return { RGBA, 0 };
			default: return { RGB, 0 };
			}
		});
	}

	/** Dynamic Parameter: x from UV1.y, y from UV3.y, z and w from UV4. */
	void ReplaceDynamicParameter(const FGraphContainer& InContainer, UMaterialExpression* InOld)
	{
		UMaterialExpression* X = Mask(InContainer, TexCoord(InContainer, InOld, 1, 0), 0, false, true, false, false);
		UMaterialExpression* Y = Mask(InContainer, TexCoord(InContainer, InOld, 3, 120), 0, false, true, false, false);
		UMaterialExpressionTextureCoordinate* ZW = TexCoord(InContainer, InOld, 4, 240);
		UMaterialExpression* Z = Mask(InContainer, ZW, 0, true, false, false, false);
		UMaterialExpression* W = Mask(InContainer, ZW, 0, false, true, false, false);
		UMaterialExpressionAppendVector* XY = Make<UMaterialExpressionAppendVector>(InContainer, InOld, 100);
		XY->A.Connect(0, X);
		XY->B.Connect(0, Y);
		UMaterialExpressionAppendVector* XYZ = Make<UMaterialExpressionAppendVector>(InContainer, InOld, 200);
		XYZ->A.Connect(0, XY);
		XYZ->B.Connect(0, Z);
		UMaterialExpressionAppendVector* XYZW = Make<UMaterialExpressionAppendVector>(InContainer, InOld, 300);
		XYZW->A.Connect(0, XYZ);
		XYZW->B.Connect(0, W);
		// Param 1 to 4, RGB, RGBA.
		Rewire(InContainer, InOld, [&](int32 InOutput) -> TPair<UMaterialExpression*, int32>
		{
			switch (InOutput)
			{
			case 0: return { X, 0 };
			case 1: return { Y, 0 };
			case 2: return { Z, 0 };
			case 3: return { W, 0 };
			case 4: return { XYZ, 0 };
			default: return { XYZW, 0 };
			}
		});
	}

	/** Particle SubUV: the two frames (UV0, UV2) sampled and blended by the fraction of UV3.x. */
	void ReplaceSubUV(const FGraphContainer& InContainer, UMaterialExpressionParticleSubUV* InOld)
	{
		UMaterialExpression* TextureSource = InOld->TextureObject.Expression;
		int32 TextureOutput = InOld->TextureObject.OutputIndex;
		if (TextureSource == nullptr)
		{
			UMaterialExpressionTextureObject* Object = Make<UMaterialExpressionTextureObject>(InContainer, InOld, -600, -120);
			Object->Texture = InOld->Texture;
			Object->SamplerType = InOld->SamplerType;
			TextureSource = Object;
			TextureOutput = 0;
		}
		UMaterialExpressionCustom* Blended = Make<UMaterialExpressionCustom>(InContainer, InOld, -200);
		Blended->Description = TEXT("DreamUI particle frames");
		Blended->Code = TEXT("float Blend = saturate((Packed - floor(Packed + 0.001953125)) / 0.99609375);\nreturn lerp(Tex.Sample(TexSampler, Frame), Tex.Sample(TexSampler, Next), Blend);");
		Blended->OutputType = CMOT_Float4;
		Blended->Inputs.Reset();
		auto AddInput = [Blended](const TCHAR* InName, UMaterialExpression* InFrom, int32 InOutput)
		{
			FCustomInput& Input = Blended->Inputs.AddDefaulted_GetRef();
			Input.InputName = InName;
			Input.Input.Connect(InOutput, InFrom);
		};
		AddInput(TEXT("Tex"), TextureSource, TextureOutput);
		AddInput(TEXT("Frame"), TexCoord(InContainer, InOld, 0, 120), 0);
		AddInput(TEXT("Next"), TexCoord(InContainer, InOld, 2, 240), 0);
		AddInput(TEXT("Packed"), Mask(InContainer, TexCoord(InContainer, InOld, 3, 360), 0, true, false, false, false), 0);
		// RGB, R, G, B, A, RGBA.
		Rewire(InContainer, InOld, [&](int32 InOutput) -> TPair<UMaterialExpression*, int32>
		{
			switch (InOutput)
			{
			case 0: return { Mask(InContainer, Blended, 0, true, true, true, false), 0 };
			case 1: return { Mask(InContainer, Blended, 0, true, false, false, false), 0 };
			case 2: return { Mask(InContainer, Blended, 0, false, true, false, false), 0 };
			case 3: return { Mask(InContainer, Blended, 0, false, false, true, false), 0 };
			case 4: return { Mask(InContainer, Blended, 0, false, false, false, true), 0 };
			default: return { Blended, 0 };
			}
		});
	}

	/** DepthFade in a UI draw has no matching scene depth; keep the opacity it was given. */
	void BypassDepthFade(const FGraphContainer& InContainer, UMaterialExpressionDepthFade* InOld)
	{
		UMaterialExpression* Source = InOld->InOpacity.Expression;
		const int32 SourceOutput = InOld->InOpacity.OutputIndex;
		UMaterialExpressionConstant* Fallback = nullptr;
		if (Source == nullptr)
		{
			Fallback = Make<UMaterialExpressionConstant>(InContainer, InOld, 0);
			Fallback->R = InOld->OpacityDefault;
		}
		Rewire(InContainer, InOld, [Source, SourceOutput, Fallback](int32) -> TPair<UMaterialExpression*, int32>
		{
			return Source != nullptr ? TPair<UMaterialExpression*, int32>(Source, SourceOutput) : TPair<UMaterialExpression*, int32>(Fallback, 0);
		});
	}

	/** Why a node cannot be made the UI's, or empty when it can be left as it is. */
	FString WhyUnconvertible(const UMaterialExpression* InExpression)
	{
		const FString Class = InExpression->GetClass()->GetName();
		if (Class.StartsWith(TEXT("MaterialExpressionParticle")) || Class.StartsWith(TEXT("MaterialExpressionSphericalParticle")))
		{
			return TEXT("reads a particle attribute a UI vertex does not carry; it draws with its default");
		}
		static const TCHAR* const SceneReads[] = { TEXT("MaterialExpressionDepthFade"), TEXT("MaterialExpressionSceneDepth"), TEXT("MaterialExpressionSceneTexture"),
			TEXT("MaterialExpressionPixelDepth"), TEXT("MaterialExpressionSceneColor"), TEXT("MaterialExpressionDistanceToNearestSurface") };
		for (const TCHAR* Read : SceneReads)
		{
			if (Class == Read)
			{
				return TEXT("reads the scene, which a UI draw has none of");
			}
		}
		if (const UMaterialExpressionTextureCoordinate* Coordinate = Cast<UMaterialExpressionTextureCoordinate>(InExpression))
		{
			if (Coordinate->CoordinateIndex > 1)
			{
				return FString::Printf(TEXT("reads texture coordinate %d, which DreamGUI's particle vertex keeps for itself"), Coordinate->CoordinateIndex);
			}
		}
		return FString();
	}

	FString Describe(const UMaterialExpression* InExpression)
	{
		return InExpression->GetClass()->GetName().RightChop(18);
	}

	/** Whether this function or a function it calls holds a node ProcessGraph replaces. */
	bool FunctionNeedsConversion(UMaterialFunction* InFunction, const FDreamNiagaraMaterialConversionOptions& InOptions, TSet<TWeakObjectPtr<UMaterialFunction>>& InVisiting)
	{
		if (InFunction == nullptr || InFunction->GetPackage()->GetName().StartsWith(TEXT("/DreamGUI/")))
		{
			return false;
		}
		if (InVisiting.Contains(InFunction))
		{
			return false;
		}
		InVisiting.Add(InFunction);
		bool bNeeds = false;
		for (UMaterialExpression* Expression : UMaterialEditingLibrary::GetMaterialFunctionExpressions(InFunction))
		{
			if (Expression == nullptr)
			{
				continue;
			}
			if (Expression->IsA<UMaterialExpressionParticleSubUV>() || Expression->IsA<UMaterialExpressionDynamicParameter>()
				|| Expression->GetClass()->GetFName() == TEXT("MaterialExpressionParticleColor")
				|| (InOptions.bApproximateDepthFade && Expression->IsA<UMaterialExpressionDepthFade>()))
			{
				bNeeds = true;
				break;
			}
			if (const UMaterialExpressionTextureCoordinate* Coordinate = Cast<UMaterialExpressionTextureCoordinate>(Expression))
			{
				if (Coordinate->CoordinateIndex == 1)
				{
					bNeeds = true;
					break;
				}
			}
			if (const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression))
			{
				UMaterialFunction* Sub = Cast<UMaterialFunction>(Call->MaterialFunction.Get());
				if (Sub != nullptr && FunctionNeedsConversion(Sub, InOptions, InVisiting))
				{
					bNeeds = true;
					break;
				}
			}
		}
		InVisiting.Remove(InFunction);
		return bNeeds;
	}

	void ProcessGraph(const FGraphContainer& InContainer, const FString& InTargetMaterialPackage, FConversionState& InState, FDreamNiagaraMaterialConversion& OutConversion);

	UMaterialFunction* ConvertFunctionRecursive(UMaterialFunction* InFunction, const FString& InTargetMaterialPackage, FConversionState& InState, FDreamNiagaraMaterialConversion& OutConversion)
	{
		if (InFunction == nullptr)
		{
			return nullptr;
		}
		if (const TStrongObjectPtr<UMaterialFunction>* Found = InState.Functions.Find(InFunction))
		{
			return Found->Get();
		}
		if (!InState.Options.bRecursiveFunctions
			|| !FunctionNeedsConversion(InFunction, InState.Options, InState.VisitingFunctions))
		{
			// Still list what inside this reused function will draw with a default, so nothing fails silently.
			const FString Prefix = FString::Printf(TEXT("[%s] "), *InFunction->GetName());
			for (UMaterialExpression* Expression : UMaterialEditingLibrary::GetMaterialFunctionExpressions(InFunction))
			{
				if (Expression == nullptr)
				{
					continue;
				}
				const FString Why = WhyUnconvertible(Expression);
				if (!Why.IsEmpty() && !Expression->IsA<UMaterialExpressionParticleSubUV>() && !Expression->IsA<UMaterialExpressionDynamicParameter>()
					&& Expression->GetClass()->GetFName() != TEXT("MaterialExpressionParticleColor"))
				{
					OutConversion.Unconverted.AddUnique(Prefix + Describe(Expression) + TEXT(": ") + Why);
				}
			}
			UMaterialFunction* Self = InFunction;
			InState.Functions.Add(InFunction, TStrongObjectPtr<UMaterialFunction>(Self));
			return Self;
		}

		const FString Folder = InState.Options.FunctionFolder.IsEmpty()
			? FPackageName::GetLongPackagePath(InTargetMaterialPackage) / TEXT("Functions")
			: InState.Options.FunctionFolder;
		FString PackageName = Folder / (InFunction->GetName() + TEXT("_DreamUI"));
		if (InState.Options.bUniquePackageNames)
		{
			const FString BasePackage = PackageName;
			int32 Suffix = 1;
			while (InState.ReservedPackages.Contains(PackageName) || FindPackage(nullptr, *PackageName) != nullptr || FPackageName::DoesPackageExist(PackageName))
			{
				PackageName = BasePackage + TEXT("_") + LexToString(Suffix++);
			}
		}
		InState.ReservedPackages.Add(PackageName);

		const FString ShortName = FPackageName::GetShortName(PackageName);
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UMaterialFunction* Copy = DuplicateObject<UMaterialFunction>(InFunction, Package, FName(*ShortName));
		if (Copy == nullptr)
		{
			return InFunction;
		}
		Copy->SetFlags(RF_Public | RF_Standalone);
		Copy->ClearFlags(RF_Transient);
		InState.Functions.Add(InFunction, TStrongObjectPtr<UMaterialFunction>(Copy));
		InState.CreatedAssets.Add(TStrongObjectPtr<UObject>(Copy));

		const FString Prefix = FString::Printf(TEXT("[%s] "), *InFunction->GetName());
		FDreamNiagaraMaterialConversion Inner;
		ProcessGraph(FGraphContainer{ nullptr, Copy }, InTargetMaterialPackage, InState, Inner);
		MergeList(OutConversion.Replaced, Inner.Replaced, Prefix);
		MergeList(OutConversion.Unconverted, Inner.Unconverted, Prefix);
		MergeList(OutConversion.Approximated, Inner.Approximated, Prefix);

		UMaterialEditingLibrary::UpdateMaterialFunction(Copy);
		Copy->PostEditChange();
		Copy->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Copy);
		OutConversion.Replaced.AddUnique(Prefix + TEXT("Material function converted to ") + Copy->GetPathName());
		return Copy;
	}

	void RemapFunctionCall(UMaterialExpressionMaterialFunctionCall* InCall, const FString& InTargetMaterialPackage, FConversionState& InState, FDreamNiagaraMaterialConversion& OutConversion)
	{
		UMaterialFunction* Source = Cast<UMaterialFunction>(InCall->MaterialFunction.Get());
		if (Source == nullptr)
		{
			return;
		}
		UMaterialFunction* Converted = ConvertFunctionRecursive(Source, InTargetMaterialPackage, InState, OutConversion);
		if (Converted == nullptr || Converted == Source)
		{
			return;
		}
		// SetMaterialFunction rebuilds the pin arrays; restore each connected input by its name on the matching function.
		TMap<FName, TPair<UMaterialExpression*, int32>> Wires;
		for (const FFunctionExpressionInput& Input : InCall->FunctionInputs)
		{
			if (Input.ExpressionInput != nullptr && Input.Input.Expression != nullptr)
			{
				Wires.Add(Input.ExpressionInput->InputName, TPair<UMaterialExpression*, int32>(Input.Input.Expression, Input.Input.OutputIndex));
			}
		}
		InCall->SetMaterialFunction(Converted);
		for (FFunctionExpressionInput& Input : InCall->FunctionInputs)
		{
			if (Input.ExpressionInput == nullptr)
			{
				continue;
			}
			if (const TPair<UMaterialExpression*, int32>* Wire = Wires.Find(Input.ExpressionInput->InputName))
			{
				Input.Input.Connect(Wire->Value, Wire->Key);
			}
		}
	}

	void ProcessGraph(const FGraphContainer& InContainer, const FString& InTargetMaterialPackage, FConversionState& InState, FDreamNiagaraMaterialConversion& OutConversion)
	{
		const TArray<UMaterialExpression*> Expressions = InContainer.Expressions();
		// First remap nested function calls, so callers reference the converted functions before local nodes are replaced.
		for (UMaterialExpression* Expression : Expressions)
		{
			if (UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression))
			{
				RemapFunctionCall(Call, InTargetMaterialPackage, InState, OutConversion);
			}
		}

		for (UMaterialExpression* Expression : Expressions)
		{
			if (Expression == nullptr)
			{
				continue;
			}
			if (UMaterialExpressionParticleSubUV* SubUV = Cast<UMaterialExpressionParticleSubUV>(Expression))
			{
				ReplaceSubUV(InContainer, SubUV);
				OutConversion.Replaced.AddUnique(TEXT("ParticleSubUV -> the two frames DreamGUI writes (UV0, UV2), blended by UV3.x"));
			}
			else if (Expression->GetClass()->GetFName() == TEXT("MaterialExpressionParticleColor"))	// by name: the engine does not export the class on older branches
			{
				ReplaceParticleColor(InContainer, Expression);
				OutConversion.Replaced.AddUnique(TEXT("ParticleColor -> vertex colour in linear light, times its scale (UV3.x)"));
			}
			else if (Expression->IsA<UMaterialExpressionDynamicParameter>())
			{
				ReplaceDynamicParameter(InContainer, Expression);
				OutConversion.Replaced.AddUnique(TEXT("DynamicParameter -> UV1.y, UV3.y, UV4"));
			}
			else if (UMaterialExpressionDepthFade* Depth = InState.Options.bApproximateDepthFade ? Cast<UMaterialExpressionDepthFade>(Expression) : nullptr)
			{
				BypassDepthFade(InContainer, Depth);
				InContainer.Remove(Depth);
				OutConversion.Approximated.AddUnique(TEXT("DepthFade -> its InOpacity input (a UI draw has no matching scene depth fade)"));
				continue;
			}
			else if (UMaterialExpressionTextureCoordinate* Coordinate = Cast<UMaterialExpressionTextureCoordinate>(Expression))
			{
				if (Coordinate->CoordinateIndex == 1)
				{
					// A particle's second coordinate (a sprite's next frame, a ribbon's second UV set) is DreamGUI's UV2: UV1 is the widget's.
					Coordinate->CoordinateIndex = 2;
					OutConversion.Replaced.AddUnique(TEXT("TextureCoordinate 1 -> 2"));
					continue;
				}
			}
			else
			{
				const FString Why = WhyUnconvertible(Expression);
				if (!Why.IsEmpty())
				{
					OutConversion.Unconverted.AddUnique(FString::Printf(TEXT("%s: %s"), *Describe(Expression), *Why));
				}
				continue;
			}
			if (!Expression->IsA<UMaterialExpressionTextureCoordinate>())
			{
				InContainer.Remove(Expression);
			}
		}
	}

	FString PackageForMaterial(UMaterialInterface* InSource, FConversionState& InState)
	{
		FString Base = !InState.Options.MaterialFolder.IsEmpty()
			? InState.Options.MaterialFolder / (InSource->GetName() + TEXT("_DreamUI"))
			: FDreamNiagaraMaterialConverter::DefaultPackageName(InSource);
		if (!InState.Options.bUniquePackageNames)
		{
			return Base;
		}
		FString Candidate = Base;
		int32 Suffix = 1;
		while (InState.ReservedPackages.Contains(Candidate) || FindPackage(nullptr, *Candidate) != nullptr || FPackageName::DoesPackageExist(Candidate))
		{
			Candidate = Base + TEXT("_") + LexToString(Suffix++);
		}
		return Candidate;
	}

	UMaterial* ConvertMaterialGraph(UMaterial* InSource, const FString& InPackageName, FConversionState& InState, FDreamNiagaraMaterialConversion& OutConversion)
	{
		const FString Name = FPackageName::GetShortName(InPackageName);
		UPackage* Package = CreatePackage(*InPackageName);
		Package->FullyLoad();
		if (!InState.Options.bUniquePackageNames)
		{
			if (UObject* Existing = StaticFindObject(UObject::StaticClass(), Package, *Name))
			{
				// Renamed out of the way and left for the collector: whatever still points at it is pointed at the new one by reload.
				Existing->Rename(*MakeUniqueObjectName(GetTransientPackage(), Existing->GetClass(), *(Name + TEXT("_Old"))).ToString(), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
				Existing->ClearFlags(RF_Public | RF_Standalone);
			}
		}
		UMaterial* Material = DuplicateObject<UMaterial>(InSource, Package, FName(*Name));
		if (Material == nullptr)
		{
			return nullptr;
		}
		Material->SetFlags(RF_Public | RF_Standalone);
		Material->ClearFlags(RF_Transient);
		Material->PreEditChange(nullptr);
		Material->MaterialDomain = MD_Surface;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		if (Material->BlendMode == BLEND_Opaque || Material->BlendMode == BLEND_Masked)
		{
			Material->BlendMode = BLEND_Translucent;
		}
		InState.CreatedAssets.Add(TStrongObjectPtr<UObject>(Material));

		ProcessGraph(FGraphContainer{ Material, nullptr }, InPackageName, InState, OutConversion);

		// DreamGUI's clip on what is drawn: the widget record's clip row into the clip function, times the old opacity.
		FExpressionInput* OpacityInput = Material->GetExpressionInputForProperty(MP_Opacity);
		UMaterialExpressionMaterialFunctionCall* Record = MakeCall(FGraphContainer{ Material, nullptr }, WidgetPropertyFunction, nullptr, -800, 600);
		UMaterialExpressionMaterialFunctionCall* Clip = MakeCall(FGraphContainer{ Material, nullptr }, ClipFunction, nullptr, -400, 600);
		UMaterialEditingLibrary::ConnectMaterialExpressions(Record, TEXT("ClipDataCoordinate"), Clip, TEXT("CoordinateInDataTex"));
		if (OpacityInput != nullptr && OpacityInput->Expression != nullptr)
		{
			UMaterialExpression* Old = OpacityInput->Expression;
			const int32 OldOutput = OpacityInput->OutputIndex;
			for (FFunctionExpressionInput& Input : Clip->FunctionInputs)
			{
				if (Input.ExpressionInput != nullptr && Input.ExpressionInput->InputName == TEXT("Opacity"))
				{
					Input.Input.Connect(OldOutput, Old);
				}
			}
		}
		if (OpacityInput != nullptr)
		{
			OpacityInput->Connect(0, Clip);
		}
		// An additive material often leaves its opacity alone and draws its emissive: the clip goes into that too.
		if (Material->BlendMode == BLEND_Additive)
		{
			FExpressionInput* Emissive = Material->GetExpressionInputForProperty(MP_EmissiveColor);
			if (Emissive != nullptr && Emissive->Expression != nullptr)
			{
				UMaterialExpressionMultiply* Clipped = Make<UMaterialExpressionMultiply>(FGraphContainer{ Material, nullptr }, nullptr, -150, 400);
				Clipped->A.Connect(Emissive->OutputIndex, Emissive->Expression);
				Clipped->B.Connect(0, Clip);
				Emissive->Connect(0, Clipped);
			}
		}
		Material->PostEditChange();
		Material->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Material);
		return Material;
	}

	UMaterialInterface* ConvertRecursive(UMaterialInterface* InSource, const FString& InExplicitPackageName, FConversionState& InState, FDreamNiagaraMaterialConversion& OutConversion)
	{
		if (InSource == nullptr)
		{
			return nullptr;
		}
		if (const TStrongObjectPtr<UMaterialInterface>* Found = InState.Materials.Find(InSource))
		{
			return Found->Get();
		}
		const FString PackageName = !InExplicitPackageName.IsEmpty() ? InExplicitPackageName : PackageForMaterial(InSource, InState);
		InState.ReservedPackages.Add(PackageName);

		if (UMaterial* Material = Cast<UMaterial>(InSource))
		{
			UMaterial* Result = ConvertMaterialGraph(Material, PackageName, InState, OutConversion);
			InState.Materials.Add(InSource, TStrongObjectPtr<UMaterialInterface>(Result));
			return Result;
		}
		if (UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(InSource))
		{
			// Convert the direct parent (which may itself be an instance) once, so every override layer and the root graph survive.
			UMaterialInterface* SourceParent = Instance->Parent;
			FDreamNiagaraMaterialConversion ParentConversion;
			UMaterialInterface* ConvertedParent = ConvertRecursive(SourceParent, FString(), InState, ParentConversion);
			MergeList(OutConversion.Replaced, ParentConversion.Replaced);
			MergeList(OutConversion.Unconverted, ParentConversion.Unconverted);
			MergeList(OutConversion.Approximated, ParentConversion.Approximated);
			if (ConvertedParent == nullptr)
			{
				OutConversion.Error = ParentConversion.Error.IsEmpty() ? TEXT("The instance's parent could not be converted.") : ParentConversion.Error;
				return nullptr;
			}

			UPackage* Package = CreatePackage(*PackageName);
			Package->FullyLoad();
			const FString Name = FPackageName::GetShortName(PackageName);
			if (!InState.Options.bUniquePackageNames)
			{
				if (UObject* Existing = StaticFindObject(UObject::StaticClass(), Package, *Name))
				{
					Existing->Rename(*MakeUniqueObjectName(GetTransientPackage(), Existing->GetClass(), *(Name + TEXT("_Old"))).ToString(), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
					Existing->ClearFlags(RF_Public | RF_Standalone);
				}
			}
			UMaterialInstanceConstant* Copy = DuplicateObject<UMaterialInstanceConstant>(Instance, Package, FName(*Name));
			if (Copy == nullptr)
			{
				OutConversion.Error = TEXT("The material instance copy could not be made.");
				return nullptr;
			}
			Copy->SetFlags(RF_Public | RF_Standalone);
			Copy->ClearFlags(RF_Transient);
			Copy->SetParentEditorOnly(ConvertedParent);
			Copy->PostEditChange();
			Copy->MarkPackageDirty();
			FAssetRegistryModule::AssetCreated(Copy);
			InState.CreatedAssets.Add(TStrongObjectPtr<UObject>(Copy));
			InState.Materials.Add(InSource, TStrongObjectPtr<UMaterialInterface>(Copy));
			return Copy;
		}
		OutConversion.Error = FString::Printf(TEXT("%s is neither a material nor a material instance constant."), *InSource->GetPathName());
		return nullptr;
	}
}

FString FDreamNiagaraMaterialConverter::DefaultPackageName(const UMaterialInterface* InParticleMaterial)
{
	if (InParticleMaterial == nullptr)
	{
		return FString();
	}
	const FString Source = InParticleMaterial->GetPackage()->GetName();
	FString Folder = FPackageName::GetLongPackagePath(Source);
	// An engine or plugin material converted for a project goes into the project's content, never beside the original.
	if (!Folder.StartsWith(TEXT("/Game")))
	{
		Folder = TEXT("/Game/DreamUI/ConvertedParticleMaterials");
	}
	return Folder / (FPackageName::GetShortName(Source) + TEXT("_DreamUI"));
}

FDreamNiagaraMaterialConversion FDreamNiagaraMaterialConverter::Convert(UMaterialInterface* InParticleMaterial, const FString& InPackageName)
{
	return Convert(InParticleMaterial, InPackageName, FDreamNiagaraMaterialConversionOptions());
}

FDreamNiagaraMaterialConversion FDreamNiagaraMaterialConverter::Convert(UMaterialInterface* InParticleMaterial, const FString& InPackageName,
	const FDreamNiagaraMaterialConversionOptions& InOptions, TArray<UObject*>* OutCreatedAssets)
{
	using namespace DreamNiagaraMaterialConverterLocal;
	FDreamNiagaraMaterialConversion Conversion;
	Conversion.Source = InParticleMaterial;
	if (InParticleMaterial == nullptr || InPackageName.IsEmpty())
	{
		Conversion.Error = TEXT("No material, or nowhere to put the conversion.");
		return Conversion;
	}
	FConversionState State;
	State.Options = InOptions;
	Conversion.Result = ConvertRecursive(InParticleMaterial, InPackageName, State, Conversion);
	if (OutCreatedAssets != nullptr)
	{
		OutCreatedAssets->Reset();
		for (const TStrongObjectPtr<UObject>& Asset : State.CreatedAssets)
		{
			if (UObject* Object = Asset.Get())
			{
				OutCreatedAssets->Add(Object);
			}
		}
	}
	return Conversion;
}

TArray<FDreamNiagaraMaterialConversion> FDreamNiagaraMaterialConverter::ConvertMany(const TArray<UMaterialInterface*>& InMaterials,
	const FString& InMaterialFolder, const FDreamNiagaraMaterialConversionOptions& InOptions, bool bInSave,
	TArray<UObject*>* OutCreatedAssets)
{
	using namespace DreamNiagaraMaterialConverterLocal;
	TArray<FDreamNiagaraMaterialConversion> Conversions;
	FConversionState State;
	State.Options = InOptions;
	if (!InMaterialFolder.IsEmpty())
	{
		State.Options.MaterialFolder = InMaterialFolder;
	}
	TSet<UMaterialInterface*> Seen;
	for (UMaterialInterface* Source : InMaterials)
	{
		if (Source == nullptr || Seen.Contains(Source))
		{
			continue;
		}
		Seen.Add(Source);
		FDreamNiagaraMaterialConversion Conversion;
		Conversion.Source = Source;
		Conversion.Result = ConvertRecursive(Source, FString(), State, Conversion);
		Conversions.Add(MoveTemp(Conversion));
	}
	if (bInSave)
	{
		// Functions and master materials first, then instances that reference them.
		auto SaveWhere = [](const TArray<TStrongObjectPtr<UObject>>& Assets, bool bWantFunctions)
		{
			for (const TStrongObjectPtr<UObject>& Entry : Assets)
			{
				UObject* Object = Entry.Get();
				if (Object != nullptr && (Object->IsA<UMaterialFunction>() == bWantFunctions))
				{
					FDreamNiagaraMaterialConverter::Save(Object);
				}
			}
		};
		SaveWhere(State.CreatedAssets, true);
		SaveWhere(State.CreatedAssets, false);
	}
	if (OutCreatedAssets != nullptr)
	{
		OutCreatedAssets->Reset();
		for (const TStrongObjectPtr<UObject>& Asset : State.CreatedAssets)
		{
			if (UObject* Object = Asset.Get())
			{
				OutCreatedAssets->Add(Object);
			}
		}
	}
	return Conversions;
}

bool FDreamNiagaraMaterialConverter::Save(UObject* InAsset)
{
	if (InAsset == nullptr)
	{
		return false;
	}
	UPackage* Package = InAsset->GetPackage();
	const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.Error = GWarn;
	return UPackage::Save(Package, InAsset, *Filename, Args).IsSuccessful();
}

TArray<FDreamNiagaraMaterialConversion> FDreamNiagaraMaterialConverter::ConvertForVisual(UDreamNiagaraSystem* InVisual, bool bInSave)
{
	TArray<FDreamNiagaraMaterialConversion> Conversions;
	if (InVisual == nullptr)
	{
		return Conversions;
	}
	TArray<UMaterialInterface*> Sources;
	for (const FDreamNiagaraRendererInfo& Renderer : InVisual->GetRendererInfo())
	{
		UMaterialInterface* Source = Renderer.IsDrawn() ? Renderer.Material.Get() : nullptr;
		if (Source != nullptr)
		{
			Sources.Add(Source);
		}
	}
	FDreamNiagaraMaterialConversionOptions Options;
	Options.bApproximateDepthFade = false;
	Options.bUniquePackageNames = false;
	Conversions = ConvertMany(Sources, FString(), Options, bInSave);
	for (const FDreamNiagaraMaterialConversion& Conversion : Conversions)
	{
		if (Conversion.Result != nullptr)
		{
			InVisual->Modify();
			InVisual->SetMappedMaterial(Conversion.Source, Conversion.Result);
		}
	}
	if (Conversions.ContainsByPredicate([](const FDreamNiagaraMaterialConversion& InConversion) { return InConversion.Result != nullptr; }))
	{
		InVisual->SetDefaultShading(EDreamNiagaraShading::Material);
	}
	return Conversions;
}
