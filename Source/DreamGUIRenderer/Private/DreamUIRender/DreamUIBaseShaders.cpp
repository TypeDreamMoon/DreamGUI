// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamUIRender/DreamUIBaseShaders.h"
#include "RenderUtils.h"

#include "Engine/Texture.h"
#include "RenderingThread.h"
#include "TextureResource.h"

FDreamUIBuiltInTextures FDreamUIBuiltInDrawParams::GetTexturesForRenderCommand() const
{
	// Called where the game thread's objects hold still -- the game thread itself, or the end-of-frame update that
	// builds a proxy -- which is what resolving a weak pointer asks for.
	FDreamUIBuiltInTextures Textures;
	Textures.Main = MainTexture.Get();
	Textures.Font = FontTexture.Get();
	Textures.WidgetData = WidgetDataTexture.Get();
	Textures.ClipData = ClipDataTexture.Get();
	Textures.RenderLayerTable = RenderLayerTable.Get();
	Textures.RectBlockData = RectBlockData.Get();
	Textures.PaintData = PaintData.Get();
	Textures.MaskTexture0 = MaskTexture0.Get();
	Textures.MaskTexture1 = MaskTexture1.Get();
	return Textures;
}

void FDreamUIBuiltInDrawParams::ResolveTextures_RenderThread(const FDreamUIBuiltInTextures& InTextures)
{
	check(IsInRenderingThread());
	// A texture's reference is made and released on the render thread, and its resource is the render thread's view
	// of it: both are read here, where they are coherent, and never on the game thread.
	auto Reference = [](const UTexture* InTexture) -> FTextureReferenceRHIRef
	{
		return InTexture != nullptr ? InTexture->TextureReference.TextureReferenceRHI : FTextureReferenceRHIRef();
	};
	auto Sampler = [](const UTexture* InTexture) -> FSamplerStateRHIRef
	{
		const FTextureResource* Resource = InTexture != nullptr ? InTexture->GetResource() : nullptr;
		return Resource != nullptr ? Resource->SamplerStateRHI : FSamplerStateRHIRef();
	};
	MainTextureRHI = Reference(InTextures.Main);
	MainSamplerRHI = Sampler(InTextures.Main);
	FontTextureRHI = Reference(InTextures.Font);
	FontSamplerRHI = Sampler(InTextures.Font);
	WidgetDataTextureRHI = Reference(InTextures.WidgetData);
	ClipDataTextureRHI = Reference(InTextures.ClipData);
	RenderLayerTableRHI = Reference(InTextures.RenderLayerTable);
	RectBlockDataRHI = Reference(InTextures.RectBlockData);
	PaintDataRHI = Reference(InTextures.PaintData);
	MaskTexture0RHI = Reference(InTextures.MaskTexture0);
	MaskSampler0RHI = Sampler(InTextures.MaskTexture0);
	MaskTexture1RHI = Reference(InTextures.MaskTexture1);
	MaskSampler1RHI = Sampler(InTextures.MaskTexture1);
}

bool FDreamUIRectVS::SupportsShaderPlatform(EShaderPlatform Platform)
{
	// IsVulkanMobilePlatform also includes desktop previews. Only the Android Vulkan target gains ES3.1.
	return Platform == SP_VULKAN_ES3_1_ANDROID || IsFeatureLevelSupported(Platform, ERHIFeatureLevel::SM5);
}

bool FDreamUIRectVS::SupportsRuntime(EShaderPlatform Platform, ERHIFeatureLevel::Type FeatureLevel)
{
	// A desktop cooker must compile the mobile shaders, but a desktop preview must keep the mesh path.
	if (Platform == SP_VULKAN_ES3_1_ANDROID)
	{
		return PLATFORM_ANDROID && FeatureLevel == ERHIFeatureLevel::ES3_1;
	}
	return FeatureLevel >= ERHIFeatureLevel::SM5 && SupportsShaderPlatform(Platform);
}

bool FDreamUIRectVS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	return SupportsShaderPlatform(Parameters.Platform);
}

IMPLEMENT_GLOBAL_SHADER(FDreamUIRectVS, "/Plugin/DreamGUI/Private/DreamUIBase.usf", "MainRectVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FDreamUIBaseVS, "/Plugin/DreamGUI/Private/DreamUIBase.usf", "MainVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FDreamUIBasePS, "/Plugin/DreamGUI/Private/DreamUIBase.usf", "MainPS", SF_Pixel);
