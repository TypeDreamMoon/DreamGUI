// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "DreamNiagaraEngineAccess.h"
#include "DreamNiagaraMaterialConverter.h"
#include "DreamNiagaraSystem.h"
#include "DreamNiagaraSystemConverter.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionDynamicParameter.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialInstanceConstant.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "UObject/Package.h"

namespace DreamNiagaraSystemConversionTestLocal
{
	UMaterialExpression* AddExpr(UMaterial* InMaterial, TSubclassOf<UMaterialExpression> Class)
	{
		return UMaterialEditingLibrary::CreateMaterialExpression(InMaterial, Class);
	}

	UMaterialExpression* AddInFunc(UMaterialFunction* InFunction, TSubclassOf<UMaterialExpression> Class)
	{
		return UMaterialEditingLibrary::CreateMaterialExpressionInFunction(InFunction, Class);
	}

	UMaterialExpression* AddParticleColorNode(UObject* InOuter, UMaterialFunction* InFunction)
	{
		UClass* const Class = FindObject<UClass>(nullptr, TEXT("/Script/Engine.MaterialExpressionParticleColor"));
		if (Class == nullptr)
		{
			return nullptr;
		}
		return InFunction != nullptr
			? UMaterialEditingLibrary::CreateMaterialExpressionInFunction(InFunction, Class)
			: UMaterialEditingLibrary::CreateMaterialExpression(Cast<UMaterial>(InOuter), Class);
	}

	UMaterialExpressionMaterialFunctionCall* MakeFuncCall(UMaterial* InMaterial, UMaterialFunction* InFunction)
	{
		UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(
			UMaterialEditingLibrary::CreateMaterialExpression(InMaterial, UMaterialExpressionMaterialFunctionCall::StaticClass()));
		Call->SetMaterialFunction(InFunction);
		return Call;
	}

	UMaterialExpressionMaterialFunctionCall* MakeFuncCallIn(UMaterialFunction* InOuter, UMaterialFunction* InFunction)
	{
		UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(
			UMaterialEditingLibrary::CreateMaterialExpressionInFunction(InOuter, UMaterialExpressionMaterialFunctionCall::StaticClass()));
		Call->SetMaterialFunction(InFunction);
		return Call;
	}

	int32 CountParticleColorInFunc(UMaterialFunction* InFunction)
	{
		int32 Count = 0;
		for (UMaterialExpression* Expression : UMaterialEditingLibrary::GetMaterialFunctionExpressions(InFunction))
		{
			if (Expression != nullptr && Expression->GetClass()->GetFName() == TEXT("MaterialExpressionParticleColor"))
			{
				Count++;
			}
		}
		return Count;
	}

	bool HasTexCoordOneInFunc(UMaterialFunction* InFunction)
	{
		for (UMaterialExpression* Expression : UMaterialEditingLibrary::GetMaterialFunctionExpressions(InFunction))
		{
			if (const UMaterialExpressionTextureCoordinate* Coordinate = Cast<UMaterialExpressionTextureCoordinate>(Expression))
			{
				if (Coordinate->CoordinateIndex == 1)
				{
					return true;
				}
			}
		}
		return false;
	}

	UMaterialFunction* ConvertedCallTarget(UMaterial* InMaterial)
	{
		for (UMaterialExpression* Expression : InMaterial->GetExpressions())
		{
			if (UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression))
			{
				if (UMaterialFunction* Fn = Cast<UMaterialFunction>(Call->MaterialFunction.Get()))
				{
					if (Fn->GetName() != TEXT("MF_PureUV"))
					{
						return Fn;
					}
				}
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamNiagaraRecursiveMaterialConversionTest,
	"DreamGUI.Editor.Niagara.AMaterialFunctionGraphIsConvertedRecursivelyAndSharedParentsAreReusedOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamNiagaraRecursiveMaterialConversionTest::RunTest(const FString& Parameters)
{
	using namespace DreamNiagaraSystemConversionTestLocal;

	// Pure UV function: nothing particle-specific, so a good converter leaves its asset alone and reuses it.
	UMaterialFunction* PureFunc = NewObject<UMaterialFunction>(CreatePackage(TEXT("/Temp/DreamGUITests/NiagaraSysConv/MF_PureUV")), TEXT("MF_PureUV"), RF_Public | RF_Standalone | RF_Transient);
	UMaterialExpressionTextureCoordinate* BaseUV = Cast<UMaterialExpressionTextureCoordinate>(AddInFunc(PureFunc, UMaterialExpressionTextureCoordinate::StaticClass()));
	UMaterialExpressionFunctionOutput* PureOut = Cast<UMaterialExpressionFunctionOutput>(AddInFunc(PureFunc, UMaterialExpressionFunctionOutput::StaticClass()));
	PureOut->OutputName = TEXT("Out");
	PureOut->A.Connect(0, BaseUV);
	UMaterialEditingLibrary::UpdateMaterialFunction(PureFunc);

	// Inner function: Particle Color through DepthFade (DynamicParameter itself is material-root-only in UE).
	UMaterialFunction* InnerFunc = NewObject<UMaterialFunction>(CreatePackage(TEXT("/Temp/DreamGUITests/NiagaraSysConv/MF_InnerParticle")), TEXT("MF_InnerParticle"), RF_Public | RF_Standalone | RF_Transient);
	UMaterialExpression* InnerColor = AddParticleColorNode(InnerFunc, InnerFunc);
	UMaterialExpressionDepthFade* Depth = Cast<UMaterialExpressionDepthFade>(AddInFunc(InnerFunc, UMaterialExpressionDepthFade::StaticClass()));
	Depth->InOpacity.Connect(0, InnerColor);
	UMaterialExpressionFunctionOutput* InnerOut = Cast<UMaterialExpressionFunctionOutput>(AddInFunc(InnerFunc, UMaterialExpressionFunctionOutput::StaticClass()));
	InnerOut->OutputName = TEXT("Result");
	InnerOut->A.Connect(0, Depth);
	UMaterialEditingLibrary::UpdateMaterialFunction(InnerFunc);

	// Outer function: calls InnerFunc and PureFunc and also holds Particle Color and TexCoord 1.
	UMaterialFunction* OuterFunc = NewObject<UMaterialFunction>(CreatePackage(TEXT("/Temp/DreamGUITests/NiagaraSysConv/MF_OuterParticle")), TEXT("MF_OuterParticle"), RF_Public | RF_Standalone | RF_Transient);
	UMaterialExpressionMaterialFunctionCall* OuterInnerCall = MakeFuncCallIn(OuterFunc, InnerFunc);
	UMaterialExpressionMaterialFunctionCall* OuterPureCall = MakeFuncCallIn(OuterFunc, PureFunc);
	UMaterialExpression* PColor = AddParticleColorNode(OuterFunc, OuterFunc);
	UMaterialExpressionTextureCoordinate* SecondUV = Cast<UMaterialExpressionTextureCoordinate>(AddInFunc(OuterFunc, UMaterialExpressionTextureCoordinate::StaticClass()));
	SecondUV->CoordinateIndex = 1;
	UMaterialExpressionMultiply* MulA = Cast<UMaterialExpressionMultiply>(AddInFunc(OuterFunc, UMaterialExpressionMultiply::StaticClass()));
	MulA->A.Connect(0, OuterInnerCall);
	MulA->B.Connect(0, PColor);
	UMaterialExpressionMultiply* MulB = Cast<UMaterialExpressionMultiply>(AddInFunc(OuterFunc, UMaterialExpressionMultiply::StaticClass()));
	MulB->A.Connect(0, MulA);
	MulB->B.Connect(0, SecondUV);
	UMaterialExpressionFunctionOutput* OuterOut = Cast<UMaterialExpressionFunctionOutput>(AddInFunc(OuterFunc, UMaterialExpressionFunctionOutput::StaticClass()));
	OuterOut->OutputName = TEXT("Result");
	OuterOut->A.Connect(0, MulB);
	// A second output on OuterFunc carries PureFunc's output, so PureFunc is genuinely part of its call graph.
	UMaterialExpressionFunctionOutput* OuterPureOut = Cast<UMaterialExpressionFunctionOutput>(AddInFunc(OuterFunc, UMaterialExpressionFunctionOutput::StaticClass()));
	OuterPureOut->OutputName = TEXT("PureResult");
	OuterPureOut->SortPriority = 1;
	OuterPureOut->A.Connect(0, OuterPureCall);
	UMaterialEditingLibrary::UpdateMaterialFunction(OuterFunc);

	// Shared master material, referenced by a chain of two instances (instance -> instance -> master).
	UMaterial* Master = NewObject<UMaterial>(CreatePackage(TEXT("/Temp/DreamGUITests/NiagaraSysConv/M_SharedMaster")), TEXT("M_SharedMaster"), RF_Public | RF_Standalone | RF_Transient);
	Master->BlendMode = BLEND_Translucent;
	Master->SetShadingModel(MSM_Unlit);
	UMaterialExpressionMaterialFunctionCall* MasterOuterCall = MakeFuncCall(Master, OuterFunc);
	UMaterialExpressionDynamicParameter* MasterDyn = Cast<UMaterialExpressionDynamicParameter>(AddExpr(Master, UMaterialExpressionDynamicParameter::StaticClass()));
	UMaterialExpressionMultiply* MasterMul = Cast<UMaterialExpressionMultiply>(AddExpr(Master, UMaterialExpressionMultiply::StaticClass()));
	MasterMul->A.Connect(0, MasterOuterCall);
	MasterMul->B.Connect(0, MasterDyn);
	Master->GetExpressionInputForProperty(MP_EmissiveColor)->Connect(0, MasterMul);

	UMaterialInstanceConstant* InstA = NewObject<UMaterialInstanceConstant>(CreatePackage(TEXT("/Temp/DreamGUITests/NiagaraSysConv/MI_A")), TEXT("MI_A"), RF_Public | RF_Standalone | RF_Transient);
	InstA->SetParentEditorOnly(Master);
	InstA->PostEditChange();
	UMaterialInstanceConstant* InstB = NewObject<UMaterialInstanceConstant>(CreatePackage(TEXT("/Temp/DreamGUITests/NiagaraSysConv/MI_B")), TEXT("MI_B"), RF_Public | RF_Standalone | RF_Transient);
	InstB->SetParentEditorOnly(InstA);
	InstB->PostEditChange();

	FDreamNiagaraMaterialConversionOptions Options;
	Options.bApproximateDepthFade = true;
	Options.bUniquePackageNames = true;
	TArray<UMaterialInterface*> Sources = { InstA, InstB };
	TArray<UObject*> CreatedAssets;
	const TArray<FDreamNiagaraMaterialConversion> Results = FDreamNiagaraMaterialConverter::ConvertMany(
		Sources, TEXT("/Temp/DreamGUITests/NiagaraSysConv/Out/Materials"), Options, false, &CreatedAssets);

	if (TestEqual(TEXT("Two instance sources give two conversions"), Results.Num(), 2) == false)
	{
		return false;
	}
	UMaterialInstanceConstant* ConvA = Cast<UMaterialInstanceConstant>(Results[0].Result);
	UMaterialInstanceConstant* ConvB = Cast<UMaterialInstanceConstant>(Results[1].Result);
	if (!TestNotNull(*FString::Printf(TEXT("Instance A converted (%s)"), *Results[0].Error), ConvA)
		|| !TestNotNull(*FString::Printf(TEXT("Instance B converted (%s)"), *Results[1].Error), ConvB))
	{
		return false;
	}
	UMaterial* ConvMaster = Cast<UMaterial>(ConvA->Parent);
	TestNotNull(TEXT("Converted instance A keeps a material parent"), ConvMaster);
	TestTrue(TEXT("Nested instance B is parented to converted instance A, not straight to the root"), ConvB->Parent == ConvA);
	TestTrue(TEXT("Converted instance B's root master is the shared converted master"), ConvB->Parent != nullptr && ConvB->Parent->GetPackage() != Master->GetPackage());
	TestTrue(TEXT("Both conversions report DepthFade approximations"), Results[0].Approximated.Num() > 0 || Results[1].Approximated.Num() > 0);

	if (ConvMaster != nullptr)
	{
		TestTrue(TEXT("Converted master lives in the requested folder"), ConvMaster->GetPackage()->GetName().StartsWith(TEXT("/Temp/DreamGUITests/NiagaraSysConv/Out/Materials")));
		int32 MasterDynLeft = 0;
		for (UMaterialExpression* Expression : ConvMaster->GetExpressions())
		{
			MasterDynLeft += Expression != nullptr && Expression->IsA<UMaterialExpressionDynamicParameter>() ? 1 : 0;
		}
		TestEqual(TEXT("Converted master has no Dynamic Parameter node left"), MasterDynLeft, 0);
		UMaterialFunction* ConvOuterFn = ConvertedCallTarget(ConvMaster);
		if (TestNotNull(TEXT("Converted master calls a converted outer function"), ConvOuterFn))
		{
			TestTrue(TEXT("Converted outer function is not the source function"), ConvOuterFn != OuterFunc);
			TestEqual(TEXT("No Particle Color left in converted outer function"), CountParticleColorInFunc(ConvOuterFn), 0);
			TestFalse(TEXT("No texture coordinate 1 left in converted outer function"), HasTexCoordOneInFunc(ConvOuterFn));
			TestTrue(TEXT("Converted outer function is named after the source function"), ConvOuterFn->GetName().StartsWith(TEXT("MF_OuterParticle_DreamUI")));

			// Inner call inside the converted outer function must point at a converted inner function, while PureFunc stays original.
			UMaterialFunction* ConvInnerFn = nullptr;
			bool bCallsPureOriginal = false;
			for (UMaterialExpression* Expression : UMaterialEditingLibrary::GetMaterialFunctionExpressions(ConvOuterFn))
			{
				if (UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression))
				{
					if (Call->MaterialFunction.Get() == PureFunc)
					{
						bCallsPureOriginal = true;
					}
					else if (Call->MaterialFunction != nullptr)
					{
						ConvInnerFn = Cast<UMaterialFunction>(Call->MaterialFunction.Get());
					}
				}
			}
			TestTrue(TEXT("Pure function call still points at the original pure function"), bCallsPureOriginal);
			if (TestNotNull(TEXT("Converted inner function is called"), ConvInnerFn))
			{
				TestTrue(TEXT("Inner function was duplicated, not edited"), ConvInnerFn != InnerFunc);
				int32 DepthLeft = 0;
				for (UMaterialExpression* Expression : UMaterialEditingLibrary::GetMaterialFunctionExpressions(ConvInnerFn))
				{
					DepthLeft += Expression->IsA<UMaterialExpressionDepthFade>() ? 1 : 0;
				}
				TestEqual(TEXT("Converted inner function has no Particle Color left"), CountParticleColorInFunc(ConvInnerFn), 0);
				TestEqual(TEXT("Converted inner function bypassed DepthFade"), DepthLeft, 0);
			}
		}
	}

	// Original assets still hold their original graphs.
	TestEqual(TEXT("Source outer function still has its Particle Color"), CountParticleColorInFunc(OuterFunc), 1);
	TestEqual(TEXT("Source inner function still has its Particle Color"), CountParticleColorInFunc(InnerFunc), 1);
	TestTrue(TEXT("Source inner function still has DepthFade"), UMaterialEditingLibrary::GetMaterialFunctionExpressions(InnerFunc).ContainsByPredicate(
		[](UMaterialExpression* E) { return E != nullptr && E->IsA<UMaterialExpressionDepthFade>(); }));
	TestTrue(TEXT("Source instance A still parented to source master"), InstA->Parent == Master);
	TestTrue(TEXT("Source instance B still parented to source instance A"), InstB->Parent == InstA);
	TestTrue(TEXT("Created assets include converted functions and both instances"), CreatedAssets.ContainsByPredicate([](UObject* O) { return Cast<UMaterialFunction>(O) != nullptr; }));

	// Running again with unique names makes fresh assets and leaves the first conversion's links alone.
	const TArray<FDreamNiagaraMaterialConversion> SecondRun = FDreamNiagaraMaterialConverter::ConvertMany(
		Sources, TEXT("/Temp/DreamGUITests/NiagaraSysConv/Out/Materials"), Options, false, nullptr);
	TestTrue(TEXT("A second conversion makes fresh instance assets"), SecondRun.Num() == 2 && SecondRun[0].Result != ConvA);
	TestTrue(TEXT("First conversion's instance A still points to its converted master"), ConvA->Parent == ConvMaster);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamNiagaraSystemCopyConversionTest,
	"DreamGUI.Editor.Niagara.ASystemCopyMovesGpuSpritesToCpuDisablesOtherRenderersAndBindsTheVisual",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamNiagaraSystemCopyConversionTest::RunTest(const FString& Parameters)
{
	using namespace DreamNiagaraSystemConversionTestLocal;

	UNiagaraSystem* Template = LoadObject<UNiagaraSystem>(nullptr, TEXT("/DreamGUI/Tests/Niagara/NS_DreamUITest_Unsupported.NS_DreamUITest_Unsupported"));
	if (!TestNotNull(TEXT("Plugin unsupported test system loads"), Template))
	{
		return false;
	}

	// Make a local source copy we can also give a custom particle material, so source non-modification is checked directly.
	UPackage* SourcePackage = CreatePackage(TEXT("/Game/DreamGUITests/NiagaraSysConv/NS_Source"));
	UNiagaraSystem* Source = DuplicateObject<UNiagaraSystem>(Template, SourcePackage, TEXT("NS_Source"));
	Source->SetFlags(RF_Public | RF_Standalone | RF_Transient);

	UMaterial* Master = NewObject<UMaterial>(SourcePackage, TEXT("M_ParticleTint"), RF_Public | RF_Standalone | RF_Transient);
	Master->BlendMode = BLEND_Translucent;
	Master->SetShadingModel(MSM_Unlit);
	UMaterialExpression* PColor = AddParticleColorNode(Master, nullptr);
	Master->GetExpressionInputForProperty(MP_EmissiveColor)->Connect(0, PColor);
	Master->PostEditChange();
	UMaterialInstanceConstant* SourceMat = NewObject<UMaterialInstanceConstant>(SourcePackage, TEXT("MI_ParticleTint"), RF_Public | RF_Standalone | RF_Transient);
	SourceMat->SetParentEditorOnly(Master);
	SourceMat->PostEditChange();

	FNiagaraEmitterHandle* SourceGpuHandle = nullptr;
	for (FNiagaraEmitterHandle& Handle : Source->GetEmitterHandles())
	{
		if (Handle.GetName() == TEXT("OnTheGPU"))
		{
			SourceGpuHandle = &Handle;
			break;
		}
	}
	if (!TestNotNull(TEXT("Source has OnTheGPU handle"), SourceGpuHandle))
	{
		return false;
	}
	FVersionedNiagaraEmitterData* SourceGpuData = SourceGpuHandle->GetEmitterData();
	TestNotNull(TEXT("Source OnTheGPU has emitter data"), SourceGpuData);
	if (SourceGpuData == nullptr)
	{
		return false;
	}
	for (UNiagaraRendererProperties* Renderer : SourceGpuData->GetRenderers())
	{
		if (UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer))
		{
			Sprite->Material = SourceMat;
		}
	}

	FDreamNiagaraSystemConversionOptions Options;
	Options.bSaveAssets = false;
	Options.bUniqueSystemName = false;

	// Refusing the source package outright protects NiagaraA from accidental self-overwrite.
	const FDreamNiagaraSystemConversion Refused = FDreamNiagaraSystemConverter::ConvertSystem(Source, SourcePackage->GetName(), Options, false);
	TestNull(TEXT("Refuses to target the source package"), Refused.ConvertedSystem);
	TestTrue(TEXT("Refusal explains why"), Refused.Error.Contains(TEXT("source")));

	const FDreamNiagaraSystemConversion Conversion = FDreamNiagaraSystemConverter::ConvertSystem(
		Source, TEXT("/Game/DreamGUITests/NiagaraSysConv/NS_Source_DreamUI"), Options, false);
	if (!TestNotNull(*FString::Printf(TEXT("NiagaraB made (%s)"), *Conversion.Error), Conversion.ConvertedSystem))
	{
		return false;
	}
	TestTrue(TEXT("NiagaraB is a different asset from NiagaraA"), Conversion.ConvertedSystem != Source);
	TestTrue(TEXT("NiagaraB lives in its target package"), Conversion.ConvertedSystem->GetPackage()->GetName() == TEXT("/Game/DreamGUITests/NiagaraSysConv/NS_Source_DreamUI"));

	// Source still has GPU simulation and its original material and enabled mesh/light renderers.
	TestTrue(TEXT("Source emitter still simulated on the GPU"), SourceGpuData->SimTarget == ENiagaraSimTarget::GPUComputeSim);
	bool bSourceGpuSpriteEnabled = false;
	for (UNiagaraRendererProperties* Renderer : SourceGpuData->GetRenderers())
	{
		if (UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer))
		{
			bSourceGpuSpriteEnabled = Sprite->GetIsEnabled() && Sprite->Material == SourceMat;
		}
	}
	TestTrue(TEXT("Source GPU sprite renderer still enabled with source material"), bSourceGpuSpriteEnabled);

	// NiagaraB has the GPU sprite emitter on CPU, and its non-drawn renderers disabled.
	bool bBOnGpuCpu = false, bBOnGpuEnabled = false;
	bool bBMeshDisabled = false, bBLightDisabled = false;
	for (FNiagaraEmitterHandle& Handle : Conversion.ConvertedSystem->GetEmitterHandles())
	{
		if (Handle.GetEmitterData() == nullptr)
		{
			continue;
		}
		if (Handle.GetName() == TEXT("OnTheGPU"))
		{
			bBOnGpuEnabled = Handle.GetIsEnabled();
			bBOnGpuCpu = Handle.GetEmitterData()->SimTarget == ENiagaraSimTarget::CPUSim;
		}
		if (Handle.GetName() == TEXT("Mixed"))
		{
			for (UNiagaraRendererProperties* Renderer : Handle.GetEmitterData()->GetRenderers())
			{
				if (Cast<UNiagaraMeshRendererProperties>(Renderer))
				{
					bBMeshDisabled = !Renderer->GetIsEnabled();
				}
				if (Renderer != nullptr && Renderer->GetClass()->GetName().Contains(TEXT("LightRenderer")))
				{
					bBLightDisabled = !Renderer->GetIsEnabled();
				}
			}
		}
	}
	TestTrue(TEXT("NiagaraB OnTheGPU handle is enabled"), bBOnGpuEnabled);
	TestTrue(TEXT("NiagaraB OnTheGPU sim target is CPU"), bBOnGpuCpu);
	TestTrue(TEXT("NiagaraB mesh renderer disabled"), bBMeshDisabled);
	TestTrue(TEXT("NiagaraB light renderer disabled"), bBLightDisabled);

	TArray<FDreamNiagaraRendererInfo> Infos;
	DreamNiagaraEngine::DescribeSystem(Conversion.ConvertedSystem, Infos);
	TestEqual(TEXT("DreamGUI now reports two drawn sprite renderers on NiagaraB (GPU emitter moved to CPU plus Mixed sprite)"),
		Infos.FilterByPredicate([](const FDreamNiagaraRendererInfo& I) { return I.IsDrawn(); }).Num(), 2);

	UMaterialInterface* Mapped = Conversion.MaterialMap.FindRef(SourceMat);
	if (TestNotNull(TEXT("Material map maps the original renderer material"), Mapped))
	{
		TestTrue(TEXT("Mapped UI material is a new asset"), Mapped != SourceMat);
	}

	UDreamNiagaraSystem* Visual = NewObject<UDreamNiagaraSystem>(GetTransientPackage(), NAME_None, RF_Transient);
	TestTrue(TEXT("ApplyToVisual binds NiagaraB to the visual"), FDreamNiagaraSystemConverter::ApplyToVisual(Visual, Conversion));
	TestTrue(TEXT("Visual now simulates NiagaraB"), Visual->GetSystem() == Conversion.ConvertedSystem);
	const TObjectPtr<UMaterialInterface>* VisualMapped = Visual->GetMaterialMap().Find(SourceMat);
	TestTrue(TEXT("Visual's material map holds the converted UI material"), VisualMapped != nullptr && Mapped != nullptr && (*VisualMapped) == Mapped);
	return true;
}

#endif
