// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamNiagaraMaterialConverter.h"

class UDreamNiagaraSystem;
class UNiagaraSystem;

/** Options for turning a source Niagara system (NiagaraA) into a DreamGUI-ready copy (NiagaraB). */
struct FDreamNiagaraSystemConversionOptions
{
	/** Try GPU sprite/ribbon emitters on the copy as CPU emitters, since DreamGUI only reads CPU particles. */
	bool bSwitchGpuSpritesAndRibbonsToCpu = true;
	/** Turn off renderers (and emitters with nothing left) DreamGUI cannot draw on the copy, so it does not simulate them. */
	bool bDisableUnsupportedRenderers = true;
	/** Approximate DepthFade inside converted material graphs by its InOpacity input. */
	bool bApproximateDepthFade = true;
	/** Save NiagaraB, the converted materials and the converted functions. The source assets are never saved. */
	bool bSaveAssets = true;
	/** Give NiagaraB a fresh unique asset name when one already exists, rather than replacing the existing asset. */
	bool bUniqueSystemName = true;
};

/** What converting a Niagara system made and changed, and which renderers or nodes still cannot match Niagara. */
struct FDreamNiagaraSystemConversion
{
	/** The source system (read only). */
	UNiagaraSystem* SourceSystem = nullptr;
	/** The new Niagara system copy, NiagaraB, or null when nothing was made (Error says why). */
	UNiagaraSystem* ConvertedSystem = nullptr;
	/** Original renderer material -> converted UI material, ready for UDreamNiagaraSystem::SetMaterialMap. */
	TMap<UMaterialInterface*, UMaterialInterface*> MaterialMap;
	TArray<FDreamNiagaraMaterialConversion> MaterialConversions;
	/** Per-emitter edits made on NiagaraB (GPU to CPU, emitter switched off), or notes on what to watch. */
	TArray<FString> EmitterChanges;
	/** Renderers switched off on NiagaraB because DreamGUI does not draw them. */
	TArray<FString> DisabledRenderers;
	/** Limits of the conversion: differences a project will still notice. */
	TArray<FString> Notes;
	FString Error;
};

/**
 * Makes NiagaraA into NiagaraB for DreamGUI's Niagara System visual:
 *  - NiagaraB is a new NiagaraSystem asset; NiagaraA and its materials are only ever read.
 *  - On NiagaraB, emitters with sprite or ribbon renderers that DreamGUI can draw are moved from GPUComputeSim to CPUSim,
 *    and renderers DreamGUI cannot draw (mesh, component, light, post-process, emitter-sprite) are disabled so the hidden
 *    simulation does not run what never draws. A Niagara compile is requested on NiagaraB.
 *  - Each drawn renderer's material is converted into a UI material by FDreamNiagaraMaterialConverter (recursing into
 *    material functions and caching shared parents and functions), without editing the original materials.
 *  - ApplyToVisual points a UDreamNiagaraSystem at NiagaraB, gives it the material map, and sets Material shading. The
 *    visual keeps its blend, vertex colours, Dynamic Parameters and sub-image blending through DreamGUI's vertex layout.
 *
 * What this cannot make identical: GPU-only simulation behaviour when switched to CPU (data interfaces, fixed bounds,
 * spawn counts), scene depth / scene texture / refraction / world-position terms inside M_Effect materials, mesh or
 * component renderers, and non-plane ribbon shapes. Those are listed in Notes / Unconverted / Approximated.
 */
class DREAMGUINIAGARAEDITOR_API FDreamNiagaraSystemConverter
{
public:
	/** Default target package for NiagaraB: beside NiagaraA named <Name>_DreamUI, or under /Game/DreamUI for plugin systems. */
	static FString DefaultSystemPackageName(const UNiagaraSystem* InSourceSystem);

	/**
	 * Builds NiagaraB from InSourceSystem, converts its drawable renderers' materials, and optionally saves the new assets.
	 * Never edits or saves InSourceSystem or any source material. bInSave overrides Options.bSaveAssets.
	 */
	static FDreamNiagaraSystemConversion ConvertSystem(UNiagaraSystem* InSourceSystem, const FString& InTargetPackageName,
		const FDreamNiagaraSystemConversionOptions& InOptions, bool bInSave);

	static FDreamNiagaraSystemConversion ConvertSystem(UNiagaraSystem* InSourceSystem, const FString& InTargetPackageName,
		const FDreamNiagaraSystemConversionOptions& InOptions);

	/** Points InVisual at the converted system and material map with Material shading. Does not save the visual's asset. */
	static bool ApplyToVisual(UDreamNiagaraSystem* InVisual, const FDreamNiagaraSystemConversion& InConversion);

	/** Converts InVisual's current system and applies the result to InVisual, returning the full report. */
	static FDreamNiagaraSystemConversion ConvertAndApplyToVisual(UDreamNiagaraSystem* InVisual,
		const FDreamNiagaraSystemConversionOptions& InOptions);
};
