// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamNiagaraSystemConverter.h"

#include "AssetToolsModule.h"
#include "DreamNiagaraEngineAccess.h"
#include "DreamNiagaraSystem.h"
#include "IAssetTools.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraRibbonRendererProperties.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"

namespace DreamNiagaraSystemConverterLocal
{
	/** Whether DreamGUI draws this renderer once its emitter is simulated on the CPU. */
	bool IsDrawableByDreamGUI(const UNiagaraRendererProperties* InRenderer)
	{
		if (InRenderer == nullptr || !InRenderer->GetIsEnabled())
		{
			return false;
		}
		if (const UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(InRenderer))
		{
			return Sprite->SourceMode == ENiagaraRendererSourceDataMode::Particles;
		}
		return InRenderer->IsA<UNiagaraRibbonRendererProperties>();
	}
}

FString FDreamNiagaraSystemConverter::DefaultSystemPackageName(const UNiagaraSystem* InSourceSystem)
{
	if (InSourceSystem == nullptr || InSourceSystem->GetPackage() == nullptr)
	{
		return FString();
	}
	const FString Source = InSourceSystem->GetPackage()->GetName();
	FString Folder = FPackageName::GetLongPackagePath(Source);
	if (!Folder.StartsWith(TEXT("/Game")))
	{
		Folder = TEXT("/Game/DreamUI/ConvertedNiagaraSystems");
	}
	return Folder / (FPackageName::GetShortName(Source) + TEXT("_DreamUI"));
}

FDreamNiagaraSystemConversion FDreamNiagaraSystemConverter::ConvertSystem(UNiagaraSystem* InSourceSystem, const FString& InTargetPackageName,
	const FDreamNiagaraSystemConversionOptions& InOptions)
{
	return ConvertSystem(InSourceSystem, InTargetPackageName, InOptions, InOptions.bSaveAssets);
}

FDreamNiagaraSystemConversion FDreamNiagaraSystemConverter::ConvertSystem(UNiagaraSystem* InSourceSystem, const FString& InTargetPackageName,
	const FDreamNiagaraSystemConversionOptions& InOptions, bool bInSave)
{
	using namespace DreamNiagaraSystemConverterLocal;
	FDreamNiagaraSystemConversion Result;
	Result.SourceSystem = InSourceSystem;
	if (InSourceSystem == nullptr || InSourceSystem->GetPackage() == nullptr)
	{
		Result.Error = TEXT("No Niagara system to convert.");
		return Result;
	}
	const FString SourcePackageName = InSourceSystem->GetPackage()->GetName();
	const FString BaseTarget = InTargetPackageName.IsEmpty() ? DefaultSystemPackageName(InSourceSystem) : InTargetPackageName;
	if (!FPackageName::IsValidLongPackageName(BaseTarget))
	{
		Result.Error = FString::Printf(TEXT("%s is not a valid target package name."), *BaseTarget);
		return Result;
	}
	if (BaseTarget.Equals(SourcePackageName, ESearchCase::IgnoreCase))
	{
		Result.Error = TEXT("Target package is the source Niagara system package; refusing to touch the original. Choose a new package name.");
		return Result;
	}

	// Duplicate NiagaraA into NiagaraB. Original subobjects stay owned by NiagaraA's package.
	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	FString AssetName = FPackageName::GetShortName(BaseTarget);
	FString PackagePath = FPackageName::GetLongPackagePath(BaseTarget);
	if (InOptions.bUniqueSystemName)
	{
		FString UniquePackage, UniqueAsset;
		AssetTools.CreateUniqueAssetName(BaseTarget, TEXT(""), UniquePackage, UniqueAsset);
		AssetName = UniqueAsset;
		PackagePath = FPackageName::GetLongPackagePath(UniquePackage);
	}
	UObject* Duplicated = AssetTools.DuplicateAsset(AssetName, PackagePath, InSourceSystem);
	UNiagaraSystem* Copy = Cast<UNiagaraSystem>(Duplicated);
	if (Copy == nullptr || Copy == InSourceSystem || (Copy->GetPackage() != nullptr && Copy->GetPackage()->GetName().Equals(SourcePackageName, ESearchCase::IgnoreCase)))
	{
		Result.Error = TEXT("Niagara could not create a separate NiagaraB copy package.");
		return Result;
	}

	Result.ConvertedSystem = Copy;
	Copy->Modify();
	bool bAnySimChanged = false;
	for (FNiagaraEmitterHandle& Handle : Copy->GetEmitterHandles())
	{
		if (!Handle.GetIsEnabled())
		{
			continue;
		}
		const FString EmitterLabel = Handle.GetName().ToString();
		if (Handle.GetEmitterMode() != ENiagaraEmitterMode::Standard)
		{
			Handle.SetIsEnabled(false, *Copy, false);
			Result.EmitterChanges.AddUnique(FString::Printf(TEXT("%s: lightweight (stateless) emitter disabled on the copy; DreamGUI cannot read its particles"), *EmitterLabel));
			continue;
		}
		FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
		if (Data == nullptr)
		{
			Handle.SetIsEnabled(false, *Copy, false);
			Result.EmitterChanges.AddUnique(FString::Printf(TEXT("%s: emitter with no readable data disabled on the copy"), *EmitterLabel));
			continue;
		}

		const TArray<UNiagaraRendererProperties*> Renderers = Data->GetRenderers();
		for (UNiagaraRendererProperties* Renderer : Renderers)
		{
			if (Renderer == nullptr || !Renderer->GetIsEnabled())
			{
				continue;
			}
			if (!IsDrawableByDreamGUI(Renderer) && InOptions.bDisableUnsupportedRenderers)
			{
				Renderer->SetIsEnabled(false);
				Result.DisabledRenderers.AddUnique(FString::Printf(TEXT("%s / %s: disabled on the copy (DreamGUI draws CPU sprite and ribbon renderers only)"),
					*EmitterLabel, *Renderer->GetClass()->GetName()));
			}
		}

		int32 RemainingDrawable = 0;
		for (UNiagaraRendererProperties* Renderer : Renderers)
		{
			if (IsDrawableByDreamGUI(Renderer))
			{
				RemainingDrawable++;
			}
		}
		if (RemainingDrawable == 0 && InOptions.bDisableUnsupportedRenderers)
		{
			Handle.SetIsEnabled(false, *Copy, false);
			Result.EmitterChanges.AddUnique(FString::Printf(TEXT("%s: emitter disabled on the copy (no enabled sprite or ribbon renderer left)"), *EmitterLabel));
		}
		else if (Data->SimTarget == ENiagaraSimTarget::GPUComputeSim && InOptions.bSwitchGpuSpritesAndRibbonsToCpu)
		{
			Data->SimTarget = ENiagaraSimTarget::CPUSim;
			bAnySimChanged = true;
			Result.EmitterChanges.AddUnique(FString::Printf(TEXT("%s: SimTarget GPUComputeSim -> CPUSim on the copy"), *EmitterLabel));
		}
	}

	// Recompile only NiagaraB; its emitter scripts now target CPU and active copies of NiagaraA are not in the update context.
	if (bAnySimChanged || Result.DisabledRenderers.Num() > 0)
	{
		Copy->PostEditChange();
	}
	Copy->RequestCompile(true);
	Copy->MarkPackageDirty();

	// Convert the materials of every renderer DreamGUI will draw from NiagaraB, under one shared cache.
	TArray<FDreamNiagaraRendererInfo> Infos;
	DreamNiagaraEngine::DescribeSystem(Copy, Infos);
	TArray<UMaterialInterface*> Sources;
	for (const FDreamNiagaraRendererInfo& Info : Infos)
	{
		if (Info.IsDrawn() && Info.Material.IsValid())
		{
			Sources.Add(Info.Material.Get());
		}
	}
	FDreamNiagaraMaterialConversionOptions MatOptions;
	MatOptions.bRecursiveFunctions = true;
	MatOptions.bApproximateDepthFade = InOptions.bApproximateDepthFade;
	MatOptions.bUniquePackageNames = true;
	const FString TargetFolder = FPackageName::GetLongPackagePath(Copy->GetPackage()->GetName());
	MatOptions.MaterialFolder = TargetFolder / TEXT("Materials");
	MatOptions.FunctionFolder = TargetFolder / TEXT("Functions");
	TArray<UMaterialInterface*> UniqueSources;
	TSet<UMaterialInterface*> SeenSources;
	for (UMaterialInterface* Source : Sources)
	{
		if (Source != nullptr && !SeenSources.Contains(Source))
		{
			SeenSources.Add(Source);
			UniqueSources.Add(Source);
		}
	}
	Result.MaterialConversions = FDreamNiagaraMaterialConverter::ConvertMany(UniqueSources, MatOptions.MaterialFolder, MatOptions, bInSave);
	for (const FDreamNiagaraMaterialConversion& Conversion : Result.MaterialConversions)
	{
		if (Conversion.Result != nullptr && Conversion.Source != nullptr)
		{
			Result.MaterialMap.Add(Conversion.Source, Conversion.Result);
		}
	}
	if (bInSave)
	{
		FDreamNiagaraMaterialConverter::Save(Copy);
	}

	Result.Notes.Add(TEXT("The source Niagara system and all source materials were only read; nothing under their packages was edited or saved."));
	Result.Notes.Add(TEXT("NiagaraB keeps original material references on its renderers; assign it through a DreamGUI Niagara System visual (Material shading + MaterialMap) so DreamGUI's material map is applied."));
	Result.Notes.Add(TEXT("A GPU emitter moved to CPU keeps its scripts, but GPU-only data interfaces, fixed bounds and spawn limits may still differ or report Niagara compile messages on the copy."));
	Result.Notes.Add(TEXT("Scene depth, CustomDepth, SceneTexture, Refraction, WorldPosition and ScreenPosition terms in a material still have no Niagara-equivalent data on a flat UI draw; check Unconverted and Approximated entries."));
	return Result;
}

bool FDreamNiagaraSystemConverter::ApplyToVisual(UDreamNiagaraSystem* InVisual, const FDreamNiagaraSystemConversion& InConversion)
{
	if (InVisual == nullptr || InConversion.ConvertedSystem == nullptr)
	{
		return false;
	}
	InVisual->Modify();
	InVisual->SetSystem(InConversion.ConvertedSystem);
	TMap<UMaterialInterface*, UMaterialInterface*> Merged;
	for (const TPair<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>>& Entry : InVisual->GetMaterialMap())
	{
		if (Entry.Key != nullptr && Entry.Value != nullptr)
		{
			Merged.Add(Entry.Key.Get(), Entry.Value.Get());
		}
	}
	for (const TPair<UMaterialInterface*, UMaterialInterface*>& Entry : InConversion.MaterialMap)
	{
		if (Entry.Key != nullptr && Entry.Value != nullptr)
		{
			Merged.Add(Entry.Key, Entry.Value);
		}
	}
	InVisual->SetMaterialMap(Merged);
	InVisual->SetDefaultShading(EDreamNiagaraShading::Material);
	return true;
}

FDreamNiagaraSystemConversion FDreamNiagaraSystemConverter::ConvertAndApplyToVisual(UDreamNiagaraSystem* InVisual,
	const FDreamNiagaraSystemConversionOptions& InOptions)
{
	if (InVisual == nullptr)
	{
		FDreamNiagaraSystemConversion Empty;
		Empty.Error = TEXT("No Niagara System visual selected.");
		return Empty;
	}
	FDreamNiagaraSystemConversion Result = ConvertSystem(InVisual->GetSystem(), DefaultSystemPackageName(InVisual->GetSystem()), InOptions, InOptions.bSaveAssets);
	if (Result.ConvertedSystem != nullptr)
	{
		ApplyToVisual(InVisual, Result);
	}
	return Result;
}
