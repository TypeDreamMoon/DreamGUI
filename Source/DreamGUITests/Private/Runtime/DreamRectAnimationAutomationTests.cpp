// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/Components/DreamRectAnimation.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamWidget.h"
#include "DreamUIRender/IDreamUIRendererPrimitive.h"
#include "Driver/DreamDriverRig.h"
#include "Lifecycle/DreamLifecycleFixtures.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRectAnimationClockTest,
	"DreamGUI.RectAnimation.HeldAndFrozenClocksKeepPalettePulseAndPointerOverridesIndependent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectAnimationClockTest::RunTest(const FString& Parameters)
{
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(512, 256));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("The rig came up"), Rig.IsUsable()))
	{
		return false;
	}
	UDreamWidget* Widget = Rig.MakeWidget(TEXT("Clock"), nullptr, FVector2D(100, 30));
	UDreamRectBlock* Face = Widget ? Widget->CreateNewVisual<UDreamRectBlock>() : nullptr;
	if (!TestNotNull(TEXT("Registered face"), Face))
	{
		return false;
	}
	Widget->SetRenderScale(FVector(1., .7, .7));
	Widget->SetRenderTransformAngle(-36.f);
	Face->SetColor(FColor::Blue);
	FDreamRectAnimation Animation;
	FDreamRectAnimationParameters Wave;
	Wave.PhaseRate = -1.55f;
	Wave.DriftAmplitude = .82f;
	Wave.DriftRate = .73f;
	Wave.AngleCosine = 43.f;
	Wave.ScaleBase = .63f;
	Wave.ScaleCrest = .365f;
	Wave.ValueBase = .04f;
	Wave.ValueCrestSquared = .79f;
	Wave.ValueBias = .20f;
	TestTrue(TEXT("A wave that fits the original sphere"), Animation.SetParameters(Wave));
	TArray<FColor> Palette;
	for (int32 I = 0; I < 256; ++I)
	{
		Palette.Emplace(uint8(I), uint8(255 - I), 53, 212);
	}
	TestTrue(TEXT("A 256-entry sRGB ramp"), Animation.SetPalette(Palette));
	Palette.Add(FColor::White);
	TestFalse(TEXT("Overlong ramp does not replace it"), Animation.SetPalette(Palette));

	const FDreamRectAnimationItem Item{ .7f, .8f, 14.f, FVector2f(3.f, 4.f) };
	if (!TestTrue(TEXT("Bind"), Animation.Bind(Face, Item)))
	{
		return false;
	}
	TestEqual(TEXT("No instance opt-in: ordinary setters"), Animation.GetCpuCount(), 1);
	TestEqual(TEXT("No vertex stream"), Animation.GetGpuCount(), 0);
	TestFalse(TEXT("Another clock cannot steal it"), FDreamRectAnimation().Bind(Face, Item));
	FDreamRectPose Pose;
	const float T = 1.3f;
	Animation.SetFrame(T);
	const float Phase = Item.Phase - T * 1.55f + .82f * FMath::Sin(T * .73f) * (2.f * Item.Bias - 1.f);
	const float Crest = .5f + .5f * FMath::Sin(Phase);
	const int32 Index = int32((.04f + .79f * Crest * Crest + .2f * Item.Bias) * 255.f);
	TestTrue(TEXT("Retrieve live pose"), Animation.Sample(Face, Pose));
	TestEqual(TEXT("Packed RGBA, with floor indexing"), Pose.Color, Palette[Index]);
	TestEqual(TEXT("Fallback writes the same colour"), Face->GetColor(), Pose.Color);
	TestTrue(TEXT("Crest scales the block"), FMath::IsNearlyEqual(Pose.Scale, .63f + .365f * Crest));
	TestTrue(TEXT("Phase turns it"), FMath::IsNearlyEqual(Pose.Angle, Item.Angle + 43.f * FMath::Cos(Phase), 1.e-4f));
	TestEqual(TEXT("Fallback roll"), Widget->GetRenderTransformAngle(), Pose.Angle);
	TestTrue(TEXT("Fallback scale"), Widget->GetRenderScale().Equals(FVector(1., Pose.Scale, Pose.Scale)));

	Animation.SetFrame(T, { FVector2f::ZeroVector, 5.f, 1.f, FColor::Yellow });
	TestEqual(TEXT("Radial highlight advances over the held pose"), Face->GetColor(), FColor::Yellow);
	TestTrue(TEXT("Override without a new frame"), Animation.SetOverride(Face, FColor::Red));
	TestEqual(TEXT("Override wins over the highlight"), Face->GetColor(), FColor::Red);
	Animation.SetFrame(T);
	TestTrue(TEXT("Release with the clock held"), Animation.SetOverride(Face, {}));
	TestEqual(TEXT("No stale pulse or override"), Face->GetColor(), Pose.Color);
	Wave.FrozenPoseTime = T;
	TestTrue(TEXT("Freeze pose, keep colour moving"), Animation.SetParameters(Wave));
	Animation.SetFrame(T + 2.f);
	TestEqual(TEXT("Pose remained fixed"), Widget->GetRenderTransformAngle(), Pose.Angle);
	TestTrue(TEXT("Palette continued"), Face->GetColor() != Pose.Color);

	FDreamRectAnimationParameters Spin;
	Spin.AngleWeight = 0.f;
	Spin.AnglePhase = 12.f;
	Spin.AngleRate = 145.f;
	TestTrue(TEXT("Linear roll"), Animation.SetParameters(Spin));
	Animation.SetFrame(2.f);
	TestEqual(TEXT("Initial phase and angular velocity"), Widget->GetRenderTransformAngle(), 290.f + Item.Phase * 12.f);
	Spin.ScaleBase = 1.01f;
	TestFalse(TEXT("Reject scale outside conservative bounds"), Animation.SetParameters(Spin));

	Animation.Reset();
	TestEqual(TEXT("Original colour restored"), Face->GetColor(), FColor::Blue);
	TestEqual(TEXT("Original roll restored"), Widget->GetRenderTransformAngle(), -36.f);
	TestTrue(TEXT("Original scale restored"), Widget->GetRenderScale().Equals(FVector(1., .7, .7)));
	TestFalse(TEXT("Detached faces have no sample"), Animation.Sample(Face, Pose));
	{
		const DreamTests::Lifecycle::FScopedConsoleVariable Immediate(TEXT("r.DreamUI.DeferTransformNotifications"), 0);
		TestTrue(TEXT("Bind before installing a transform listener"), Animation.Bind(Face, Item));
		const FDelegateHandle Listener = Widget->GetTransformChangedEvent().AddLambda([&Animation, Face]()
		{
			Animation.Unbind(Face);
		});
		Animation.SetFrame(2.5f);
		Widget->GetTransformChangedEvent().Remove(Listener);
		TestEqual(TEXT("A synchronous listener can detach the face"), Animation.GetCpuCount(), 0);
		TestEqual(TEXT("No stale colour write after detach"), Face->GetColor(), FColor::Blue);
		TestTrue(TEXT("No stale scale write after detach"), Widget->GetRenderScale().Equals(FVector(1., .7, .7)));
	}
	TestTrue(TEXT("Rebind after reset"), Animation.Bind(Face, Item));
	Widget->DestroyWidget();
	TestEqual(TEXT("Unregister removes the binding"), Animation.GetCpuCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRectAnimationWorldRunTest,
	"DreamGUI.RectAnimation.WorldRunsShareOnlyOneAnimationClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectAnimationWorldRunTest::RunTest(const FString& Parameters)
{
	auto A = MakeShared<FDreamUIRectInstanceSection, ESPMode::ThreadSafe>();
	auto B = MakeShared<FDreamUIRectInstanceSection, ESPMode::ThreadSafe>();
	auto Prepare = [](FDreamUIMeshBatchContainer& Batch, const FDreamUIRectInstanceSectionPtr& Section)
	{
		TRefCountPtr<FDreamUISectionDrawState> State = new FDreamUISectionDrawState();
		State->RectInstances = Section;
		Batch.State = State.GetReference();
		Batch.Mesh.ReverseCulling = false;
	};
	FDreamUIMeshBatchContainer First, Next;
	Prepare(First, A);
	Prepare(Next, B);
	A->Animation = MakeShared<FDreamUIRectAnimationState, ESPMode::ThreadSafe>();
	TestFalse(TEXT("Static and animated cannot merge"), FDreamUIWorldRectRun::Compatible(First, Next));
	B->Animation = MakeShared<FDreamUIRectAnimationState, ESPMode::ThreadSafe>();
	TestFalse(TEXT("Two independent clocks cannot merge"), FDreamUIWorldRectRun::Compatible(First, Next));
	B->Animation = A->Animation;
	TestTrue(TEXT("One clock can span independent roots"), FDreamUIWorldRectRun::Compatible(First, Next));
	return true;
}

#endif
