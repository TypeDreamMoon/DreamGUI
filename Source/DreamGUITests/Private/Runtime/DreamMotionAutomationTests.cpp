// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Animation/DreamMotion.h"
#include "Controls/DreamListView.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamWidget.h"
#include "DreamTweenManager.h"
#include "DreamListControlsTestTypes.h"
#include "Driver/DreamDriverPieRig.h"
#include "Driver/DreamDriverRig.h"
#include "Driver/DreamDriverTypes.h"
#include "Driver/DreamDriverVirtualCamera.h"
#include "Extensions/Effects/DreamHoloFoil.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DreamMotionTestLocal
{
	FVector2D Center(UDreamWidget* Widget)
	{
		const FVector2D Local = Widget->GetLocalSpaceCenter();
		const FVector Point = Widget->GetRenderLocalTransform().TransformPosition(FVector(0, Local.X, Local.Y));
		return {Point.Y, Point.Z};
	}

	bool SameBounds(UDreamWidget* A, UDreamWidget* B, APlayerController* Player = nullptr)
	{
		FVector2D MinA, MaxA, MinB, MaxB;
		return UDreamMotion::ProjectBounds(A, MinA, MaxA, Player) && UDreamMotion::ProjectBounds(B, MinB, MaxB, Player)
			&& MinA.Equals(MinB, 0.5) && MaxA.Equals(MaxB, 0.5);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionSpringTest,
	"DreamGUI.Motion.RetargetingKeepsVelocityAndRespectsTheMass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionSpringTest::RunTest(const FString& Parameters)
{
	UDreamWidget* Widget = NewObject<UDreamWidget>();
	UDreamMotion* Motion = UDreamMotion::Create(Widget, false);
	const FDreamSpringParams Spring(2, 200, 32);
	Widget->SetRenderTranslation(FVector(9, 0, 0));
	TestTrue(TEXT("A spring starts"), Motion->SpringOffset(Widget, {80, -40}, Spring));
	Motion->Advance(0.08f);
	const FVector2D Velocity = Motion->GetSpringVelocity(Widget);
	FDreamSpringState Expected;
	Expected.Target = 80;
	FDreamSpring::Step(Spring, Expected, 0.08f);
	TestTrue(TEXT("The same mass, damping and stiffness drive the widget"),
		FMath::IsNearlyEqual(Velocity.X, static_cast<double>(Expected.Velocity)) && Velocity.Y < 0);
	const FVector2D Before = Widget->GetRenderOffset();
	TestTrue(TEXT("The goal changes"), Motion->SpringOffset(Widget, {-20, 30}, Spring));
	TestTrue(TEXT("Neither axis jumps"), Before == Widget->GetRenderOffset() && Velocity == Motion->GetSpringVelocity(Widget));
	Motion->Advance(0.001f);
	TestTrue(TEXT("It still moves right before turning"), Widget->GetRenderOffset().X > Before.X);
	Motion->Advance(4);
	TestTrue(TEXT("At rest with depth intact"), Widget->GetRenderTranslation().Equals(FVector(9, -20, 30)) && !Motion->IsRunning());
	TestFalse(TEXT("A negative mass cannot start a clock"), Motion->SpringOffset(Widget, {0, 0}, FDreamSpringParams(-1, 100, 1)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionLayoutTest,
	"DreamGUI.Motion.LayoutFollowsTheWidgetGuidAcrossReplacementAndResize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionLayoutTest::RunTest(const FString& Parameters)
{
	using namespace DreamMotionTestLocal;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("A screen"), Rig.IsUsable())) return false;
	UDreamWidget* Panel = Rig.MakeWidget(TEXT("Panel"), nullptr, {600, 400});
	UDreamWidget* First = Rig.MakeWidget(TEXT("Old"), Panel, {80, 48}, {-170, 80});
	First->AssignNewWidgetGuid();
	const FGuid Id = First->GetWidgetGuid();
	const FVector2D Original = Center(First);
	UDreamMotion* Motion = UDreamMotion::Create(Panel, false);
	TestEqual(TEXT("A single identity"), Motion->CaptureChildren(Panel), 1);
	First->DestroyWidget();
	UDreamWidget* Last = Rig.MakeWidget(TEXT("New"), Panel, {160, 96}, {150, -70});
	Last->SetWidgetGuid(Id);
	Last->SetRenderOffset({7, -4});
	Last->SetRenderScale(FVector(1, 1.25, 1.5));
	Last->SetRenderTransformPivot({0, 1});
	const FVector2D Arranged = Last->GetAnchoredPosition();
	TestEqual(TEXT("A different object can take over"), Motion->PlayChildren(Panel, 1), 1);
	TestTrue(TEXT("It starts where the old one was"), Original.Equals(Center(Last), 0.001));
	TestTrue(TEXT("Both dimensions start at the old size"), Last->GetRenderScale().Equals(FVector(1, 0.5, 0.5)));
	TestTrue(TEXT("The layout is already final"), Last->GetAnchoredPosition() == Arranged && Last->GetWidth() == 160);
	Motion->Advance(0.25f);
	const FVector2D Interruption = Center(Last);
	Last->SetWidth(100);
	Last->SetAnchoredPosition({-85, -120});
	Motion->Advance(0);
	TestTrue(TEXT("New layout keeps the last frame at the instant of the change"), Center(Last).Equals(Interruption, 0.001));
	Motion->Advance(0.1f);
	const FVector2D Recapture = Center(Last);
	Motion->CaptureChildren(Panel);
	Last->SetAnchoredPosition({180, 60});
	TestEqual(TEXT("Interrupted by a new sort"), Motion->PlayChildren(Panel, 0.2f), 1);
	TestTrue(TEXT("No jump to the old goal"), Center(Last).Equals(Recapture, 0.001));
	Motion->Advance(0.2f);
	TestTrue(TEXT("The authored render pose survives"), Last->GetRenderScale() == FVector(1, 1.25, 1.5)
		&& Last->GetRenderOffset() == FVector2D(7, -4) && Last->GetWidth() == 100);
	UDreamWidget* Duplicate = Rig.MakeWidget(TEXT("Alias"), Panel, {40, 40});
	Duplicate->SetWidgetGuid(Id);
	TestEqual(TEXT("An ambiguous identity is skipped"), Motion->CaptureChildren(Panel), 0);
	Motion->CancelAll();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionVirtualRowsTest,
	"DreamGUI.Motion.RecyclingDropsRowMotionButTheItemCanMoveToAnotherSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionVirtualRowsTest::RunTest(const FString& Parameters)
{
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("A screen"), Rig.IsUsable())) return false;
	auto* List = Rig.MakeControl<UDreamListView>(TEXT("Items"), nullptr, {320, 160});
	if (!TestNotNull(TEXT("A list"), List)) return false;
	List->SetVirtualizationThreshold(1);
	TArray<UObject*> Items;
	for (int32 I = 0; I < 100; ++I) Items.Add(NewObject<UDreamListControlsProbe>());
	List->SetItemObjects(Items);
	Rig.PumpFrames(2);
	UDreamWidget* First = List->GetRowWidget(0);
	UDreamWidget* Other = List->GetRowWidget(1);
	if (!TestNotNull(TEXT("First pooled row"), First) || !TestNotNull(TEXT("Next pooled row"), Other)) return false;
	UDreamMotion* Motion = UDreamMotion::Create(List, false);
	const FVector2D Original = DreamMotionTestLocal::Center(First);
	TestTrue(TEXT("Capture the model before sorting"), Motion->CaptureModel(Items[0], First));
	Items.Swap(0, 1);
	List->SetItemObjects(Items);
	Rig.PumpFrames(2);
	Other = List->GetRowWidget(1);
	if (!TestNotNull(TEXT("The moved item is still realized"), Other)) return false;
	TestTrue(TEXT("The model found its new row"), Motion->PlayModel(Items[1], Other, 1));
	TestTrue(TEXT("The new row starts at the old place"), Original.Equals(DreamMotionTestLocal::Center(Other), 0.01));
	TestTrue(TEXT("A mask is also running"), Motion->Reveal(Other, EDreamClipMaskPattern::Angular, 1));
	List->SetScrollOffset(2000);
	Rig.PumpFrames(2);
	TestNull(TEXT("The item left the window"), List->GetRowWidget(1));
	TestFalse(TEXT("No track writes to recycled content"), Motion->IsRunning());
	if (IsValid(Other))
		TestTrue(TEXT("The recycled slot is clean"), Other->GetRenderOffset().IsNearlyZero() && !Other->IsClipMaskDriven());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionEntryTest,
	"DreamGUI.Motion.StaggerAndMaskShareTheClockAndReleaseTheirOverrides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionEntryTest::RunTest(const FString& Parameters)
{
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("A screen"), Rig.IsUsable())) return false;
	auto* Panel = Rig.MakeWidget(TEXT("Menu"), nullptr, {500, 400});
	auto* A = Rig.MakeWidget(TEXT("One"), Panel, {100, 32});
	auto* B = Rig.MakeWidget(TEXT("Two"), Panel, {100, 32});
	B->SetRenderOpacity(0.6f);
	FDreamClipMask Authored;
	Authored.Shape = EDreamClipMaskShape::Ellipse;
	A->SetClipMask(Authored);
	UDreamMotion* Motion = UDreamMotion::Create(Panel, false);
	TestEqual(TEXT("Two children start"), Motion->StaggerIn(Panel, {0, -30}, 0.5f, 0.25f), 2);
	TestTrue(TEXT("The mask can run beside the entry"), Motion->Reveal(A, EDreamClipMaskPattern::Linear, 0.5f, 0));
	Motion->Advance(0.125f);
	TestTrue(TEXT("Only the first has begun to appear"), A->GetRenderOpacity() > 0 && B->GetRenderOpacity() == 0);
	TestTrue(TEXT("A quarter wipe"), FMath::IsNearlyEqual(A->GetEffectiveClipMask().Threshold, 0.75f, 0.001f));
	Motion->Advance(0.4f);
	TestTrue(TEXT("Mask completed while second child is still moving"), !A->IsClipMaskDriven() && A->GetClipMask() == Authored
		&& B->GetRenderOffset().Y < 0 && B->GetRenderOpacity() > 0);
	Motion->CancelAll();
	TestTrue(TEXT("Cancellation restores opacity and offset"), B->GetRenderOpacity() == 0.6f && B->GetRenderOffset().IsNearlyZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionScreenFlightTest,
	"DreamGUI.Motion.AScreenFlightTracksItsTargetAndRestoresOnInterruption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionScreenFlightTest::RunTest(const FString& Parameters)
{
	using namespace DreamMotionTestLocal;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("A screen"), Rig.IsUsable())) return false;
	auto* A = Rig.MakeWidget(TEXT("Source"), nullptr, {72, 64}, {-180, -90});
	auto* B = Rig.MakeWidget(TEXT("Detail"), nullptr, {120, 140}, {140, 40});
	auto* Proxy = Rig.MakeWidget(TEXT("Flight"), nullptr, {120, 100});
	A->SetRenderOpacity(0.7f);
	A->SetRenderTransformAngle(45);
	Proxy->SetRenderOffset({11, 12});
	Proxy->SetVisibility(EDreamWidgetVisibility::Hidden);
	auto* Motion = UDreamMotion::Create(Rig.Root(), false);
	TestFalse(TEXT("An endpoint cannot proxy itself"), Motion->SharedElement(A, B, A, 1));
	if (!TestTrue(TEXT("Start a flight"), Motion->SharedElement(A, B, Proxy, 1))) return false;
	TestTrue(TEXT("All four corners of a rotated source bound the proxy"), SameBounds(A, Proxy));
	TestTrue(TEXT("Only the proxy is visible and cannot receive input"), A->GetRenderOpacity() == 0 && B->GetRenderOpacity() == 0
		&& Proxy->GetVisibility() == EDreamWidgetVisibility::HitTestInvisible);
	Motion->Advance(0.5f);
	const FVector2D Mid = Center(Proxy);
	TestTrue(TEXT("Reverse the flight"), Motion->SharedElement(B, A, Proxy, 1));
	TestTrue(TEXT("No jump on reversal"), Mid.Equals(Center(Proxy), 0.01));
	A->SetAnchoredPosition({-310, 50});
	Motion->Advance(0.99f);
	TestTrue(TEXT("The new destination is followed"), SameBounds(A, Proxy));
	Motion->Advance(0.1f);
	TestTrue(TEXT("Restored after landing"), A->GetRenderOpacity() == 0.7f && B->GetRenderOpacity() == 1
		&& Proxy->GetVisibility() == EDreamWidgetVisibility::Hidden && Proxy->GetRenderOffset() == FVector2D(11, 12));
	TestTrue(TEXT("Launch again"), Motion->SharedElement(A, B, Proxy, 1));
	B->DestroyWidget();
	TestTrue(TEXT("Removing the target restores the survivors immediately"), !Motion->IsRunning()
		&& A->GetRenderOpacity() == 0.7f && Proxy->GetVisibility() == EDreamWidgetVisibility::Hidden);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionParameterTest,
	"DreamGUI.Motion.DynamicMaterialParametersCompleteAndCancelIndependently",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionParameterTest::RunTest(const FString& Parameters)
{
	auto* Widget = NewObject<UDreamWidget>();
	auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/DreamGUI/Materials/DreamUI_HoloFoilRect.DreamUI_HoloFoilRect"));
	if (!TestNotNull(TEXT("A material with scalar and vector parameters"), Parent)) return false;
	auto* Material = UMaterialInstanceDynamic::Create(Parent, Widget);
	auto* Motion = UDreamMotion::Create(Widget, false);
	const FName Scalar(TEXT("DreamUI_IsRenderByDreamUIRenderer"));
	const FName Vector(TEXT("DreamUI_FoilView"));
	Material->SetScalarParameterValue(Scalar, 0);
	Material->SetVectorParameterValue(Vector, FLinearColor::Black);
	TestFalse(TEXT("Missing parameters are refused"), Motion->MaterialScalar(Widget, Material, TEXT("Missing"), 1, 1));
	TestTrue(TEXT("Drive a scalar"), Motion->MaterialScalar(Widget, Material, Scalar, 1, 1));
	TestTrue(TEXT("Drive a vector"), Motion->MaterialVector(Widget, Material, Vector, FLinearColor::Red, 0.5f));
	Motion->Advance(0.5f);
	const float Half = Material->K2_GetScalarParameterValue(Scalar);
	TestTrue(TEXT("Scalar is still moving"), Half > 0 && Half < 1);
	Motion->CancelAll();
	TestTrue(TEXT("Scalar rolled back, completed vector kept"), Material->K2_GetScalarParameterValue(Scalar) == 0
		&& Material->K2_GetVectorParameterValue(Vector).Equals(FLinearColor::Red));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionDriverTest,
	"DreamGUI.Motion.TheTweenManagerDrivesAndCancelsTheWidgetClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionDriverTest::RunTest(const FString& Parameters)
{
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("A screen"), Rig.IsUsable())) return false;
	auto* Widget = Rig.MakeWidget(TEXT("Animated"), nullptr, {50, 50});
	auto* Motion = UDreamMotion::Create(Widget);
	if (!TestTrue(TEXT("A managed spring"), Motion->SpringOffset(Widget, {100, 0}, FDreamSpringParams(1, 100, 18)))) return false;
	Rig.PumpFrames(3);
	TestTrue(TEXT("The tween manager advanced the spring"), Widget->GetRenderOffset().X > 0);
	UDreamTweenManager::KillAllTweensOnTarget(Widget, Widget, false);
	TestTrue(TEXT("Killing the widget clock cancels the track"), !Motion->IsRunning() && Widget->GetRenderOffset().IsNearlyZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamMotionWorldFlightTest,
	"DreamGUI.Pie.MotionProjectsAWorldElementThroughTheLocalPlayerIntoAScreenOverlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamMotionWorldFlightTest::RunTest(const FString& Parameters)
{
	auto Rig = FDreamDriverPieRig::Create(*this);
	Rig->Start();
	Rig->WhenReady([this](FDreamDriverPieRig& InRig)
	{
		APlayerController* Player = InRig.GetPlayerController();
		if (!TestNotNull(TEXT("A local player"), Player)) return;
		FVector Eye;
		FRotator View;
		Player->GetPlayerViewPoint(Eye, View);
		const FTransform Facing(View, Eye + View.Vector() * 400);
		auto* Panel = InRig.MakeWorldPanel(TEXT("Equipment"), Facing, {400, 240});
		if (!TestNotNull(TEXT("A panel in front of the player"), Panel)) return;
		auto* WorldIcon = InRig.MakeWidget(TEXT("WorldIcon"), Panel, {65, 44}, {58, -33});
		auto* Detail = InRig.MakeWidget(TEXT("Detail"), nullptr, {192, 148}, {-120, 80});
		auto* Proxy = InRig.MakeWidget(TEXT("Travel"), nullptr, {36, 36});
		Proxy->SetRenderOpacity(0);
		auto* Motion = UDreamMotion::Create(InRig.Root(), false);
		if (!TestTrue(TEXT("A world-to-screen flight"), Motion->SharedElement(WorldIcon, Detail, Proxy, 1, Player))) return;
		TestTrue(TEXT("The overlay starts at the projected world icon"), DreamMotionTestLocal::SameBounds(WorldIcon, Proxy, Player));
		Motion->Advance(1);
		TestTrue(TEXT("Screen-to-world is symmetric"), Motion->SharedElement(Detail, WorldIcon, Proxy, 1, Player));
		Panel->SetWorldLocation(Eye - View.Vector() * 400);
		Motion->Advance(0.5f);
		TestTrue(TEXT("Losing projection restores both ends"), !Motion->IsRunning() && WorldIcon->GetRenderOpacity() == 1
			&& Detail->GetRenderOpacity() == 1 && Proxy->GetRenderOpacity() == 0);
	});
	Rig->Finish();
	return true;
}

#endif
