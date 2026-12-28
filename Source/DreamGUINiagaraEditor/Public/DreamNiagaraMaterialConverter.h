// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamNiagaraSystem;
class UMaterial;
class UMaterialFunction;
class UMaterialInterface;

/** What a conversion made, and what of the particle material it could not make the UI's. */
struct FDreamNiagaraMaterialConversion
{
	/** The UI material, or null when nothing was made (Error says why). */
	UMaterialInterface* Result = nullptr;
	UMaterialInterface* Source = nullptr;
	/** Each node replaced, as "ParticleColor -> vertex colour". */
	TArray<FString> Replaced;
	/** Each node left as it was, with why: it reads what a UI vertex does not carry, so it draws with a default. */
	TArray<FString> Unconverted;
	/** Approximations made instead of a literal replacement (for example DepthFade kept at InOpacity). */
	TArray<FString> Approximated;
	FString Error;
};

/** Options for converting a graph and the functions it calls. */
struct FDreamNiagaraMaterialConversionOptions
{
	/** Walk into MaterialFunctionCall graphs too, copying and converting only functions that hold nodes to replace. */
	bool bRecursiveFunctions = true;
	/** Approximate DepthFade by its InOpacity input in converted graphs instead of leaving it to read scene depth. */
	bool bApproximateDepthFade = false;
	/** Give each new asset a fresh unique package name rather than replacing an earlier conversion's asset. */
	bool bUniquePackageNames = false;
	/** Folder for the new materials and instances; empty puts each at DefaultPackageName(source). */
	FString MaterialFolder;
	/** Folder for the new material functions; empty puts them in a Functions folder beside the converted material. */
	FString FunctionFolder;
};

/**
 * A particle material made a DreamGUI UI material: the graph copied, the particle's inputs read from where DreamGUINiagara
 * writes them (DreamNiagaraVertexLayout.h) -- Particle Color from the vertex colour and its scale, Particle SubUV from the two
 * frames and their blend, Dynamic Parameter from the spare texture coordinates, texture coordinate 1 from UV2 -- and the
 * opacity clipped and masked by DreamGUI's clip (MF_DreamWidgetProperty into MF_DreamUI_Clip). Surface, unlit, two-sided,
 * the source's blend kept (an opaque one becomes translucent). A material instance is converted by converting its parent
 * and parenting a copy of the instance to it; parents and material functions are cached, so instances sharing a parent
 * share one converted parent, and only functions holding convertible nodes are copied.
 */
class DREAMGUINIAGARAEDITOR_API FDreamNiagaraMaterialConverter
{
public:
	/** Beside the source, named after it with _DreamUI (engine and plugin materials under /Game/DreamUI). */
	static FString DefaultPackageName(const UMaterialInterface* InParticleMaterial);

	/** InParticleMaterial converted into a new asset in package InPackageName, which an existing one there is replaced by. Not saved. */
	static FDreamNiagaraMaterialConversion Convert(UMaterialInterface* InParticleMaterial, const FString& InPackageName);

	/** As Convert, with options, plus every asset created (parents and functions included) listed in OutCreatedAssets. */
	static FDreamNiagaraMaterialConversion Convert(UMaterialInterface* InParticleMaterial, const FString& InPackageName,
		const FDreamNiagaraMaterialConversionOptions& InOptions, TArray<UObject*>* OutCreatedAssets = nullptr);

	/**
	 * Converts each distinct material in InMaterials once under one shared parent and function cache, with its parent
	 * instances placed in InMaterialFolder when non-empty, and saved when bInSave (along with every created function and
	 * parent asset). One entry per distinct source material is returned.
	 */
	static TArray<FDreamNiagaraMaterialConversion> ConvertMany(const TArray<UMaterialInterface*>& InMaterials,
		const FString& InMaterialFolder, const FDreamNiagaraMaterialConversionOptions& InOptions, bool bInSave,
		TArray<UObject*>* OutCreatedAssets = nullptr);

	/**
	 * Every particle material of InVisual's drawn renderers converted beside its source (once each, sharing converted
	 * parents and functions), saved when bInSave, and put into InVisual's material map; the visual's default shading is
	 * then Material.
	 */
	static TArray<FDreamNiagaraMaterialConversion> ConvertForVisual(UDreamNiagaraSystem* InVisual, bool bInSave);

	/** Saves InAsset's package to its file. */
	static bool Save(UObject* InAsset);
};
