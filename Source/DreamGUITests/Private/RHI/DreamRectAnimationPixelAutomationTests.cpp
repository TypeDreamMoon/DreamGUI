// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/Components/DreamRectAnimation.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/DreamUIManager.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "Event/DreamPointerEventData.h"
#include "DreamGalleryStage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRectAnimationPixelTest,
	"DreamGUI.RHI.RectAnimation.PixelsMatchHitsWhenOnlyTheSharedClockChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRectAnimationPixelTest::RunTest(const FString& Parameters)
{
	using namespace DreamGalleryStage;
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	Stage->UseBuiltInShader(true);
	UDreamRectBlock* Face = Stage->AddRectBlock(TEXT("Clock"), FVector2D(120, 24), FVector2D::ZeroVector, FColor::White, 4.f);
	if (!TestNotNull(TEXT("Clock rectangle"), Face))
	{
		Stage->TearDown();
		return false;
	}
	Face->SetUseRectInstancing(true);
	Face->SetRaycastSupportCornerRadius(true);
	auto Animation = MakeShared<FDreamRectAnimation>();
	const FColor Palette[] = { FColor::Red, FColor::Green };
	FDreamRectAnimationParameters Motion;
	Motion.PhaseRate = UE_PI;
	Motion.AngleRate = -90.f;
	Motion.ScaleBase = .75f;
	Motion.ValueCrestSquared = 1.5f;
	Animation->SetPalette(MakeConstArrayView(Palette));
	Animation->SetParameters(Motion);
	if (!TestTrue(TEXT("Bind the registered rectangle"), Animation->Bind(Face, { -UE_HALF_PI, .5f, 45.f }))
		|| !TestEqual(TEXT("This test requires the instanced vertex path"), Animation->GetGpuCount(), 1))
	{
		Animation->Reset();
		Stage->TearDown();
		return false;
	}

	// At +45 degrees the long axis slopes down to the right. At -45 it slopes up. The second
	// frame changes only the clock: no transform setter, colour mutation or new geometry.
	constexpr int32 Counter = int32(DreamUIRenderStats::ECounter::RectAnimatedInstances);
	const int64 Before = DreamUIRenderStats::TakeSnapshot(false).Counters[Counter];
	for (int32 Frame = 0; Frame < 2; ++Frame)
	{
		EnqueueDo([Stage, Animation, Frame]()
		{
			auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Stage->GetWorld());
			if (!Stage->GetTest().TestNotNull(TEXT("Hit cache owner"), Manager))
			{
				return;
			}
			const uint64 Previous = Manager->GetHitTestGeneration();
			Animation->SetFrame(float(Frame));
			Stage->GetTest().TestEqual(TEXT("Only moving the pose invalidates stationary pointers"),
				Manager->GetHitTestGeneration(), Previous + uint64(Frame));
		});
		EnqueueFrames(Stage, 2);
		EnqueueFramesUntilDrawn(Stage, 800);
		EnqueueFramesUntilStable(Stage);
		EnqueueDo([Stage, Animation, Face, Frame, Before]()
		{
			auto& Test = Stage->GetTest();
			TArray<FColor> Pixels;
			FIntPoint Size;
			if (!Test.TestTrue(TEXT("Read back the render target"), Stage->ReadBack(Pixels, Size)))
			{
				return;
			}
			Test.TestTrue(TEXT("The animated shader submitted instances"), DreamUIRenderStats::TakeSnapshot(false).Counters[Counter] > Before);
			Test.TestEqual(TEXT("No CPU downgrade"), Animation->GetGpuCount(), 1);
			Test.TestFalse(TEXT("The widget transform stayed unchanged"), Face->GetWidget()->HasRenderTransform());
			const FTransform& World = Face->GetWidget()->GetWorldTransform();
			const int32 Sign = Frame == 0 ? -1 : 1;
			auto Check = [&](int32 X, int32 Y, bool bInside)
			{
				const FString Label = FString::Printf(TEXT("frame %d at (%d,%d)"), Frame, X, Y);
				const FColor& Pixel = Pixels[(Size.Y / 2 - Y) * Size.X + Size.X / 2 + X];
				const bool bRed = Pixel.R > 200 && Pixel.G < 40 && Pixel.B < 40;
				const bool bGreen = Pixel.G > 200 && Pixel.R < 40 && Pixel.B < 40;
				Test.TestEqual(*(Label + TEXT(" colour")), Frame == 0 ? bRed : bGreen, bInside);
				const FVector Start = World.TransformPosition(FVector(100., X, Y));
				const FVector End = World.TransformPosition(FVector(-100., X, Y));
				FDreamUIHitResult Hit;
				const bool bHit = Face->LineTraceUI(Hit, Start, End);
				Test.TestEqual(*(Label + TEXT(" hit")), bHit, bInside);
				if (bHit)
				{
					Test.TestTrue(*(Label + TEXT(" world impact")), Hit.Location.Equals(World.TransformPosition(FVector(0., X, Y)), .001));
				}
			};
			Check(24, Sign * 24, true);
			Check(24, -Sign * 24, false);
			Check(36, Sign * 36, false); // inside the unscaled long axis, outside the displayed one
		});
	}
	EnqueueDo([Stage, Animation, Face]()
	{
		Face->SetRaycastType(EDreamVisualRaycastType::Mesh);
		auto& Test = Stage->GetTest();
		Test.TestEqual(TEXT("A mesh hit shape switches to ordinary setters"), Animation->GetCpuCount(), 1);
		Test.TestEqual(TEXT("Fallback continues at the current roll"), Face->GetWidget()->GetRenderTransformAngle(), -45.f);
		Test.TestEqual(TEXT("Fallback continues at the current colour"), Face->GetColor(), FColor::Green);
		Animation->Reset();
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRectAnimationFallbackPixelTest,
	"DreamGUI.RHI.RectAnimation.OneUnsafeMemberDoesNotStopTheRemainingInstances",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRectAnimationFallbackPixelTest::RunTest(const FString& Parameters)
{
	using namespace DreamGalleryStage;
	FStageRef Stage = BeginStage(*this, FIntPoint(512, 256));
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	Stage->UseBuiltInShader(true);
	const FVector2D Size(60., 18.);
	auto Add = [&](const TCHAR* Name, double X)
	{
		return Stage->AddRectBlock(Name, Size, FVector2D(X, 0.), FColor::White, 2.f);
	};
	UDreamRectBlock* Empty = Add(TEXT("Collapse"), -192.);
	UDreamRectBlock* Clip = Add(TEXT("Clip"), -96.);
	UDreamRectBlock* Underlay = Add(TEXT("Underlay"), 0.);
	UDreamRectBlock* Top = Add(TEXT("Top"), 0.);
	UDreamRectBlock* Left = Add(TEXT("Left"), 96.);
	UDreamRectBlock* Right = Add(TEXT("Right"), 192.);
	auto Animation = MakeShared<FDreamRectAnimation>();
	const FColor Palette[] = { FColor::Red, FColor::Green };
	FDreamRectAnimationParameters Motion;
	Motion.PhaseRate = UE_PI;
	Motion.AngleRate = 90.f;
	Motion.ValueCrestSquared = 1.5f;
	Animation->SetPalette(MakeConstArrayView(Palette));
	Animation->SetParameters(Motion);
	const FDreamRectAnimationItem Item{ -UE_HALF_PI, .5f, 0.f };
	for (UDreamRectBlock* Face : { Empty, Clip, Underlay, Left, Right })
	{
		if (!TestNotNull(TEXT("An animated rectangle"), Face))
		{
			Animation->Reset();
			Stage->TearDown();
			return false;
		}
		Face->SetUseRectInstancing(true);
		Animation->Bind(Face, Item);
	}
	if (!TestNotNull(TEXT("The sibling using the underlay"), Top) || !TestEqual(TEXT("Initial vertex bindings"), Animation->GetGpuCount(), 5))
	{
		Animation->Reset();
		Stage->TearDown();
		return false;
	}
	EnqueueFrames(Stage, 2);
	EnqueueFramesUntilDrawn(Stage, 1000);
	EnqueueDo([Animation, Empty, Clip, Top]()
	{
		Empty->GetWidget()->SetWidth(0.f);
		Clip->GetWidget()->SetClipping(EDreamWidgetClipping::ClipToBounds);
		Top->GetWidget()->SetClipToBelow(true);
		Animation->SetFrame(1.f);
	});
	EnqueueFrames(Stage, 3);
	EnqueueFramesUntilStable(Stage);
	EnqueueDo([Stage, Animation, Clip, Underlay, Right]()
	{
		auto& Test = Stage->GetTest();
		Test.TestEqual(TEXT("Empty, own clip and clip underlay use ordinary transforms"), Animation->GetCpuCount(), 3);
		Test.TestEqual(TEXT("Own clip follows the roll"), Clip->GetWidget()->GetRenderTransformAngle(), 90.f);
		Test.TestEqual(TEXT("Underlay follows the roll"), Underlay->GetWidget()->GetRenderTransformAngle(), 90.f);
		Test.TestEqual(TEXT("Both unaffected rectangles remain animated on the GPU"), Animation->GetGpuCount(), 2);
		TArray<FColor> Pixels;
		FIntPoint ExtentInPixels;
		if (Test.TestTrue(TEXT("Read the mixed frame"), Stage->ReadBack(Pixels, ExtentInPixels)))
		{
			for (int32 X : { -96, 96, 192 })
			{
				// Beyond the original short edge. A white fallback mesh or a stale horizontal clip cannot pass.
				const FColor& Pixel = Pixels[(ExtentInPixels.Y / 2 - 19) * ExtentInPixels.X + ExtentInPixels.X / 2 + X];
				Test.TestTrue(*FString::Printf(TEXT("The rotated face at %d is green"), X), Pixel.G > 200 && Pixel.R < 40 && Pixel.B < 40);
			}
		}
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(true);
		Animation->Unbind(Right);
		Animation->SetFrame(2.f);
	});
	EnqueueFrames(Stage, 3);
	EnqueueFramesUntilStable(Stage);
	EnqueueDo([Stage, Animation, Left, Item]()
	{
		auto& Test = Stage->GetTest();
		Test.TestEqual(TEXT("A frozen list cannot mix clocks"), Animation->GetGpuCount(), 0);
		Test.TestEqual(TEXT("Remaining member advanced on the CPU"), Left->GetWidget()->GetRenderTransformAngle(), 180.f);
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(false);
		Animation->Unbind(Left);
		Animation->Bind(Left, Item);
		Test.TestEqual(TEXT("Rebind after the list is released"), Animation->GetGpuCount(), 1);
		Stage->GetCanvas()->SetRenderTargetUpdateMode(EDreamCanvasRenderTargetUpdateMode::Automatic);
	});
	EnqueueFrames(Stage, 3);
	EnqueueDo([Stage, Animation, Left]()
	{
		Stage->GetTest().TestEqual(TEXT("Automatic targets need setter-driven invalidation"), Animation->GetGpuCount(), 0);
		Animation->SetFrame(3.f);
		Stage->GetTest().TestEqual(TEXT("Target's fallback pose is live"), Left->GetWidget()->GetRenderTransformAngle(), 270.f);
		Animation->Reset();
	});
	EnqueueTearDown(Stage);
	return true;
}

#endif
