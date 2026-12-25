// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "DreamUIRender/DreamUIRenderer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamXRStereoLayoutTest,
	"DreamGUI.XR.Stereo.ViewRectsAndSlices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRStereoLayoutTest::RunTest(const FString& Parameters)
{
	// The two axes have different rounding. The right eye starts after a guard band, well away from 0.5.
	const FIntRect Unscaled(1027, 23, 2104, 1075);
	const FIntRect Raw(723, 11, 1470, 756);
	const FIntPoint Extent(2304, 1152);
	using EMethod = EPrimaryScreenPercentageMethod;
	TestEqual(TEXT("Raw output follows the compositor's dynamic view rectangle"),
		FDreamUIRenderer::ViewOutputRect(Unscaled, Raw, EMethod::RawOutput, Extent), Raw);
	TestEqual(TEXT("Spatial upscale writes into the unscaled output"),
		FDreamUIRenderer::ViewOutputRect(Unscaled, Raw, EMethod::SpatialUpscale, Extent), Unscaled);
	TestEqual(TEXT("Temporal upscale writes into the unscaled output"),
		FDreamUIRenderer::ViewOutputRect(Unscaled, Raw, EMethod::TemporalUpscale, Extent), Unscaled);
	TestEqual(TEXT("A resize clips only the part outside the current image"),
		FDreamUIRenderer::ViewOutputRect(Unscaled, Raw, EMethod::RawOutput, FIntPoint(1300, 750)), FIntRect(723, 11, 1300, 750));
	TestTrue(TEXT("An eye entirely outside a resized target is skipped"),
		FDreamUIRenderer::ViewOutputRect(Unscaled, Raw, EMethod::RawOutput, FIntPoint(720, 768)).IsEmpty());

	const FVector4f Color = FDreamUIRenderer::ViewTextureScaleOffset(Unscaled, Extent);
	const FVector4f Depth = FDreamUIRenderer::ViewTextureScaleOffset(Raw, FIntPoint(1600, 800));
	TestTrue(TEXT("Colour uses the output texture's own padding and origin"),
		Color.Equals(FVector4f(1077.f / 2304, 1052.f / 1152, 1027.f / 2304, 23.f / 1152)));
	TestTrue(TEXT("Depth uses the raw rectangle and independent depth allocation"),
		Depth.Equals(FVector4f(747.f / 1600, 745.f / 800, 723.f / 1600, 11.f / 800)));
	TestTrue(TEXT("A single full image needs no UV transform"),
		FDreamUIRenderer::ViewTextureScaleOffset(FIntRect(FIntPoint::ZeroValue, Extent), Extent).Equals(FVector4f(1, 1, 0, 0)));

	using EPass = EStereoscopicPass;
	TestEqual(TEXT("Left eye selects layer zero"), FDreamUIRenderer::EyeArraySlice(EPass::eSSP_PRIMARY, 0, 2), 0);
	TestEqual(TEXT("An instanced secondary eye selects layer one"), FDreamUIRenderer::EyeArraySlice(EPass::eSSP_SECONDARY, 1, 2), 1);
	TestEqual(TEXT("A separate right-eye pass is also primary"), FDreamUIRenderer::EyeArraySlice(EPass::eSSP_PRIMARY, 1, 2), 1);
	TestEqual(TEXT("Unavailable layers do not alias another eye"), FDreamUIRenderer::EyeArraySlice(EPass::eSSP_SECONDARY, 2, 2), INDEX_NONE);
	TestEqual(TEXT("A missing index cannot select another eye"), FDreamUIRenderer::EyeArraySlice(EPass::eSSP_PRIMARY, INDEX_NONE, 2), INDEX_NONE);
	TestEqual(TEXT("A mono view cannot assume ownership of a stereo array"), FDreamUIRenderer::EyeArraySlice(EPass::eSSP_FULL, 0, 2), INDEX_NONE);
	return true;
}

#endif
