// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RHI/DreamGalleryStage.h"
#include "DreamUIRender/DreamUIRenderer.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "UnrealClient.h"

namespace DreamXRStereoTest
{
	class FTarget final : public FRenderTarget
	{
	public:
		FTextureRHIRef Texture;
		virtual const FTextureRHIRef& GetRenderTargetTexture() const override { return Texture; }
		virtual FIntPoint GetSizeXY() const override { return Texture->GetSizeXY(); }
	};

	struct FPicture
	{
		explicit FPicture(bool bArray)
			: bLayered(bArray), Size(bArray ? 88 : 168, 92)
		{
			Origin[0] = FIntPoint(5, 7);
			Origin[1] = FIntPoint(bArray ? 13 : 93, 19);
		}
		bool bLayered;
		FIntPoint Size;
		FIntPoint Origin[2];
		TArray<FColor> Pixels[2];
	};

	// Partial clears may discard other pixels. Seed the synthetic image with bounded copies instead.
	void Fill(FRDGBuilder& Graph, FRDGTextureRef Image, FIntPoint Position, FIntPoint Size, uint32 Slice, FLinearColor Color)
	{
		const auto Desc = FRDGTextureDesc::Create2D(Size, Image->Desc.Format, FClearValueBinding(Color),
			TexCreate_ShaderResource | TexCreate_RenderTargetable);
		FRDGTextureRef Patch = Graph.CreateTexture(Desc, TEXT("DreamUI_XRFixturePatch"));
		AddClearRenderTargetPass(Graph, Patch, Color);
		FRHICopyTextureInfo Copy;
		Copy.DestSliceIndex = Slice;
		Copy.DestPosition = FIntVector(Position.X, Position.Y, 0);
		Copy.Size = FIntVector(Size.X, Size.Y, 1);
		AddCopyTexturePass(Graph, Patch, Image, Copy);
	}
}

// Reuse a real canvas's registered mesh and view. The display and raw depth inputs are synthetic so the
// same test can exercise the two output layouts on a desktop RHI without a headset or a running XR session.
struct FDreamXRStereoPixelTestAccess
{
	static void Draw(FDreamUIRenderer& Renderer, FRHICommandListImmediate& RHICmdList,
		DreamXRStereoTest::FPicture& Picture, bool bWorld, uint8 Samples)
	{
		const bool bArray = Picture.bLayered;
		const int32 Layers = bArray ? 2 : 1;
		const auto Flags = TexCreate_ShaderResource | TexCreate_RenderTargetable
			| (bArray ? TexCreate_TargetArraySlicesIndependently : TexCreate_None);
		DreamXRStereoTest::FTarget Target;
		auto Desc = bArray ? FRHITextureCreateDesc::Create2DArray(TEXT("DreamUI_XRArray"), Picture.Size, 2, PF_B8G8R8A8)
			: FRHITextureCreateDesc::Create2D(TEXT("DreamUI_XRPacked"), Picture.Size, PF_B8G8R8A8);
		Target.Texture = RHICmdList.CreateTexture(Desc.SetFlags(Flags).SetClearValue(FClearValueBinding::Black).SetInitialState(ERHIAccess::RTV));

		const auto SavedView = Renderer.RenderThreadViewParameter;
		const auto SavedType = Renderer.RendererType;
		const int32 SavedWorldCount = Renderer.WorldSpaceRenderCanvasParameterArray.Num();
		Renderer.RendererType = EDreamUIRendererType::ScreenSpace_and_WorldSpace;
		Renderer.RenderThreadViewParameter.bCanRenderScreenSpace = true;
		Renderer.RenderThreadViewParameter.bIsPlaying = true;
		Renderer.RenderThreadViewParameter.NumSamples_MSAA = Samples;
		Renderer.RenderThreadViewParameter.bEnableDepthTest = false;
		Renderer.RenderThreadViewParameter.ScreenSpaceRenderScale = 0.5f;
		if (bWorld)
		{
			for (IDreamUIRendererPrimitive* Primitive : Renderer.ScreenSpaceRenderParameter.PrimitiveArray)
			{
				auto& Entry = Renderer.WorldSpaceRenderCanvasParameterArray.AddDefaulted_GetRef();
				Entry.Primitive = Primitive;
				Entry.DepthFade = 1;
			}
		}

		FRDGBuilder Graph(RHICmdList, RDG_EVENT_NAME("DreamUI XR stereo test"));
		auto* Family = Graph.AllocObject<FSceneViewFamily>(FSceneViewFamily::ConstructionValues(&Target, nullptr,
			FEngineShowFlags(ESFIM_Game)).SetTime(FGameTime::GetTimeSinceAppStart()));
		FRDGTextureRef Color = RegisterExternalTexture(Graph, Target.Texture, TEXT("DreamUI_XRColor"));
		const FIntPoint DepthSize(bArray ? 56 : 112, 48);
		const auto DepthDesc = bArray
			? FRDGTextureDesc::Create2DArray(DepthSize, PF_R32_FLOAT, FClearValueBinding::Black, Flags, 2)
			: FRDGTextureDesc::Create2D(DepthSize, PF_R32_FLOAT, FClearValueBinding::Black, Flags);
		FRDGTextureRef Depth = Graph.CreateTexture(DepthDesc, TEXT("DreamUI_XRRawDepth"));
		FRDGTextureClearInfo Clear;
		Clear.NumSlices = Layers;
		AddClearRenderTargetPass(Graph, Color, Clear);
		AddClearRenderTargetPass(Graph, Depth, Clear);

		const FIntPoint RawOrigin[2] = { FIntPoint(3, 6), FIntPoint(bArray ? 11 : 67, 15) };
		const FIntPoint RawSize(32, 24);
		FSceneView* Views[2];
		for (int32 Eye = 0; Eye < 2; ++Eye)
		{
			const uint32 Layer = bArray ? Eye : 0;
			DreamXRStereoTest::Fill(Graph, Color, Picture.Origin[Eye], FIntPoint(64, 64), Layer,
				Eye == 0 ? FLinearColor::Red : FLinearColor::Blue);
			// Near device Z on the left half of the first view and the right half of the second.
			DreamXRStereoTest::Fill(Graph, Depth, RawOrigin[Eye] + FIntPoint(Eye * 16, 0), FIntPoint(16, 24), Layer, FLinearColor::White);
			FSceneViewInitOptions Options;
			Options.ViewFamily = Family;
			Options.SetViewRectangle(FIntRect(Picture.Origin[Eye], Picture.Origin[Eye] + FIntPoint(64, 64)));
			Options.ViewOrigin = SavedView.ViewOrigin;
			Options.ViewRotationMatrix = SavedView.ViewRotationMatrix;
			Options.ProjectionMatrix = SavedView.ProjectionMatrix;
			Options.StereoViewIndex = Eye;
			Options.StereoPass = Eye == 0 ? EStereoscopicPass::eSSP_PRIMARY : EStereoscopicPass::eSSP_SECONDARY;
			Views[Eye] = Graph.AllocObject<FSceneView>(Options);
			Views[Eye]->bIsGameView = true;
			Family->Views.Add(Views[Eye]);
		}
		for (int32 Eye = 0; Eye < 2; ++Eye)
		{
			FSceneView& View = *Views[Eye];
			if (!bWorld)
			{
				Renderer.PostRenderView_RenderThread(Graph, View);
				continue;
			}
			FDreamUIRenderer::FRecordTargets Targets;
			if (Renderer.PrepareTargets_RenderThread(Graph, View, Targets, nullptr))
			{
				Targets.SceneDepth = FDreamUIRenderer::PrepareSceneDepth_RenderThread(Graph, View, Depth,
					FIntRect(RawOrigin[Eye], RawOrigin[Eye] + RawSize), Targets.DepthTextureScaleOffset);
				Renderer.RecordWorldSpace_RenderThread(Graph, View, Targets);
				Renderer.Resolve_RenderThread(Graph, View, Targets);
			}
		}
		Graph.Execute();
		Renderer.WorldSpaceRenderCanvasParameterArray.SetNum(SavedWorldCount);
		Renderer.RenderThreadViewParameter = SavedView;
		Renderer.RendererType = SavedType;

		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			FReadSurfaceDataFlags ReadFlags(RCM_MinMax);
			ReadFlags.SetArrayIndex(Layer);
			ReadFlags.SetLinearToGamma(false);
			RHICmdList.ReadSurfaceData(Target.Texture, FIntRect(FIntPoint::ZeroValue, Picture.Size), Picture.Pixels[Layer], ReadFlags);
		}
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamXRStereoPixelsTest,
	"DreamGUI.XR.Stereo.NonNullRHI.PackedAndArrayEyeIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamXRStereoPixelsTest::RunTest(const FString& Parameters)
{
	using namespace DreamGalleryStage;
	const auto Stage = BeginStage(*this, FIntPoint(64, 64), FColor::Black);
	if (!Stage->IsUsable())
	{
		AddError(Stage->GetFailure());
		return false;
	}
	Stage->UseBuiltInShader(true);
	Stage->AddBlock(TEXT("StereoPanel"), FVector2D(48, 32), FVector2D::ZeroVector, FColor::Green);
	EnqueueFrames(Stage, 4);
	EnqueueFramesUntilDrawn(Stage, 500);
	EnqueueDo([this, Stage]
	{
		const auto Renderer = Stage->GetCanvas()->GetRenderTargetViewExtension();
		if (!TestTrue(TEXT("Registered canvas renderer exists"), Renderer.IsValid()))
		{
			return;
		}
		for (const bool bArray : { false, true })
		for (const bool bWorld : { false, true })
		for (const uint8 Samples : { uint8(1), uint8(2) })
		{
			DreamXRStereoTest::FPicture Picture(bArray);
			ENQUEUE_RENDER_COMMAND(DreamXRStereoReadback)([Renderer, &Picture, bWorld, Samples](FRHICommandListImmediate& RHICmdList)
			{
				FDreamXRStereoPixelTestAccess::Draw(*Renderer, RHICmdList, Picture, bWorld, Samples);
			});
			FlushRenderingCommands();
			for (int32 Eye = 0; Eye < 2; ++Eye)
			{
				const FString Label = FString::Printf(TEXT("%s %s %dx eye %d "), bArray ? TEXT("Array") : TEXT("Packed"),
					bWorld ? TEXT("World") : TEXT("Screen"), Samples, Eye);
				const auto& Pixels = Picture.Pixels[bArray ? Eye : 0];
				if (!TestEqual(Label + TEXT("readback complete"), Pixels.Num(), Picture.Size.X * Picture.Size.Y))
				{
					continue;
				}
				const FColor Scene = Eye == 0 ? FColor::Red : FColor::Blue;
				auto Check = [&](int32 X, int32 Y, FColor Expected, const TCHAR* What)
				{
					const FIntPoint Point = Picture.Origin[Eye] + FIntPoint(X, Y);
					const FColor Actual = Pixels[Point.Y * Picture.Size.X + Point.X];
					TestTrue(Label + What + TEXT(" actual ") + Actual.ToString(),
						FMath::Abs(int32(Actual.R) - Expected.R) <= 3 && FMath::Abs(int32(Actual.G) - Expected.G) <= 3
						&& FMath::Abs(int32(Actual.B) - Expected.B) <= 3);
				};
				Check(-1, 32, FColor::Black, TEXT("guard band untouched"));
				Check(4, 4, Scene, TEXT("eye background preserved"));
				Check(16, 32, bWorld && Eye == 0 ? Scene : FColor::Green, TEXT("left half visibility"));
				Check(48, 32, bWorld && Eye == 1 ? Scene : FColor::Green, TEXT("right half visibility"));
			}
		}
	});
	EnqueueTearDown(Stage);
	return true;
}

#endif
