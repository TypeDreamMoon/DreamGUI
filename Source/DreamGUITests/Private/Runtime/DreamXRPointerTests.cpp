// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Controls/DreamSlider.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIManager.h"
#include "DreamWorldRaycastTestTypes.h"
#include "DreamXRPointerComponent.h"
#include "Driver/DreamDriverRig.h"
#include "Driver/DreamDriverWorldSpace.h"
#include "Engine/World.h"
#include "Event/DreamUIInputSubsystem.h"
#include "Event/DreamUIInputUser.h"
#include "GameFramework/Actor.h"
#include "Interaction/UIEventTrigger.h"

namespace DreamXRPointerTests
{
	// The tracking provider is the only substitute. The panel, raycast, occlusion trace, player,
	// queued input and the behaviour that records dispatch are the ones a game uses.
	struct FPanel
	{
		UDreamWidget* Widget = nullptr;
		UUIEventTrigger* Events = nullptr;
		int32 Down = 0;
		int32 Up = 0;
		int32 Click = 0;
		int32 BeginDrag = 0;
		int32 Drag = 0;
		int32 EndDrag = 0;
		int32 Drop = 0;
		int32 Exit = 0;
		int32 LastPress = INDEX_NONE;
		FVector2D Scroll = FVector2D::ZeroVector;

		bool Create(FDreamDriverRig& Rig, const FString& Name, FVector Location = FVector(120, 0, 0))
		{
			Widget = DreamDriverWorld::MakeWorldPanel(Rig, Name, FTransform(Location), FVector2D(60, 60), true);
			Events = Widget ? Widget->AddComponent<UUIEventTrigger>() : nullptr;
			if (!Events)
			{
				return false;
			}
			Events->GetOnPointerDownEvent().AddLambda([this](UDreamPointerEventData* Data) { ++Down; LastPress = Data->PointerID; });
			Events->GetOnPointerUpEvent().AddLambda([this](UDreamPointerEventData*) { ++Up; });
			Events->GetOnPointerClickEvent().AddLambda([this](UDreamPointerEventData*) { ++Click; });
			Events->GetOnPointerBeginDragEvent().AddLambda([this](UDreamPointerEventData*) { ++BeginDrag; });
			Events->GetOnPointerDragEvent().AddLambda([this](UDreamPointerEventData*) { ++Drag; });
			Events->GetOnPointerEndDragEvent().AddLambda([this](UDreamPointerEventData*) { ++EndDrag; });
			Events->GetOnPointerDragDropEvent().AddLambda([this](UDreamPointerEventData*) { ++Drop; });
			Events->GetOnPointerExitEvent().AddLambda([this](UDreamPointerEventData*) { ++Exit; });
			Events->GetOnPointerScrollEvent().AddLambda([this](UDreamPointerEventData* Data) { Scroll = Data->ScrollAxisValue; });
			return true;
		}
	};

	struct FDevice
	{
		USceneComponent* Pose = nullptr;
		UDreamXRPointerComponent* Pointer = nullptr;

		bool Create(FDreamDriverRig& Rig, EDreamXRPointerMode Mode = EDreamXRPointerMode::Controller,
			EDreamXRPointerHand Hand = EDreamXRPointerHand::Right, FVector Position = FVector::ZeroVector)
		{
			AActor* Host = Rig.GetWorld()->SpawnActor<AActor>();
			if (!Host)
			{
				return false;
			}
			Pose = NewObject<USceneComponent>(Host);
			Host->SetRootComponent(Pose);
			Pose->RegisterComponent();
			Pose->SetWorldLocation(Position);
			Pointer = NewObject<UDreamXRPointerComponent>(Host);
			Pointer->Mode = Mode;
			Pointer->Hand = Hand;
			Pointer->SetPoseComponent(Pose);
			Pointer->RegisterComponent();
			Pointer->ActivateRaycaster();
			return Pointer->RefreshPointer();
		}

		void Move(FDreamDriverRig& Rig, FVector Position)
		{
			Pose->SetWorldLocation(Position);
			Pointer->RefreshPointer();
			Rig.PumpFrames(1);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRDefaultInputTest,
	"DreamGUI.XRPointer.RegisteringATrackedHandFirstLeavesMouseAndTouchAvailable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRDefaultInputTest::RunTest(const FString& Parameters)
{
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	DreamXRPointerTests::FDevice Hand;
	if (!TestTrue(TEXT("register tracked source first"), Rig.IsUsable() && Hand.Create(Rig))) return false;
	auto* Input = Rig.GetWorld()->GetSubsystem<UDreamUIInputSubsystem>();
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Rig.GetWorld());
	if (!TestNotNull(TEXT("input"), Input) || !TestNotNull(TEXT("manager"), Manager)) return false;
	Input->EnsureInteractionForPlayer(0, EDreamInteractionKind::World);
	Input->EnsureInteractionForPlayer(0, EDreamInteractionKind::World);
	// The headless rig does not run actor BeginPlay. Check creation before supplying the
	// activation step that the real world performs, then verify the actual input registry.
	AActor* Host = Input->GetInteractionHost(0);
	if (!TestNotNull(TEXT("default world interaction host"), Host)) return false;
	TArray<UDreamWorldSpaceRaycaster*> General;
	Host->GetComponents(General);
	if (!TestEqual(TEXT("no duplicate after two requests"), General.Num(), 1)) return false;
	General[0]->ActivateRaycaster();
	int32 Defaults = 0;
	for (const auto& Weak : Manager->GetAllRaycasterArray())
	{
		const auto* WorldRay = Cast<UDreamWorldSpaceRaycaster>(Weak.Get());
		if (WorldRay && WorldRay->GetUserIndex() == 0 && WorldRay->ProvidesDefaultWorldPointer()) ++Defaults;
	}
	TestFalse(TEXT("a hand only answers for its own pointer"), Hand.Pointer->ProvidesDefaultWorldPointer());
	TestEqual(TEXT("one general world pointer"), Defaults, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRHandsTest,
	"DreamGUI.XRPointer.HandsAndMouseReachIndependentTargets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRHandsTest::RunTest(const FString& Parameters)
{
	using namespace DreamXRPointerTests;
	FPanel LeftPanel, RightPanel, MousePanel;
	FDevice Left, Right;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("World with three panels"), Rig.IsUsable()
		&& LeftPanel.Create(Rig, TEXT("LeftPanel"), FVector(120, -70, 0))
		&& RightPanel.Create(Rig, TEXT("RightPanel"), FVector(120, 70, 0))
		&& MousePanel.Create(Rig, TEXT("MousePanel"), FVector(60, 0, 0))
		&& Left.Create(Rig, EDreamXRPointerMode::Controller, EDreamXRPointerHand::Left, FVector(0, -70, 0))
		&& Right.Create(Rig, EDreamXRPointerMode::Controller, EDreamXRPointerHand::Right, FVector(0, 70, 0))))
	{
		return false;
	}
	// A wildcard raycaster through a nearer panel must not compete with either controller.
	auto* Mouse = NewObject<UDreamWorldSpaceRaycasterFixedRay>(Rig.GetWorld()->SpawnActor<AActor>());
	Mouse->RegisterComponent();
	Mouse->ActivateRaycaster();
	UDreamUIInputUser* User = UDreamUIInputSubsystem::Get(Rig.GetWorld())->GetUser(0);
	if (!TestNotNull(TEXT("Input owner"), User))
	{
		return false;
	}
	User->MovePointer(DreamUIPointerIds::Mouse, FVector(50, 50, 0));
	Rig.PumpFrames(2);
	TestTrue(TEXT("Left press"), Left.Pointer->SetTriggerPressed(true));
	Left.Pointer->SetTriggerPressed(true);
	Right.Pointer->SetTriggerPressed(true);
	Right.Pointer->Scroll(FVector2D(0.25, -1));
	Rig.PumpFrames(1);
	TestEqual(TEXT("Repeated trigger samples give one down"), LeftPanel.Down, 1);
	TestEqual(TEXT("Left id"), LeftPanel.LastPress, 2000);
	TestEqual(TEXT("Right id"), RightPanel.LastPress, 2001);
	TestTrue(TEXT("Only right receives the wheel"), LeftPanel.Scroll.IsZero() && RightPanel.Scroll.Equals(FVector2D(0.25, -1)));
	TestEqual(TEXT("Mouse panel did not take either hand"), MousePanel.Down, 0);
	Left.Pointer->SetTriggerPressed(false);
	Rig.PumpFrames(1);
	TestEqual(TEXT("Left clicked"), LeftPanel.Click, 1);
	TestEqual(TEXT("Right still pressed"), RightPanel.Up, 0);
	Right.Pointer->SetTriggerPressed(false);
	Rig.PumpFrames(1);
	TestEqual(TEXT("Right clicked"), RightPanel.Click, 1);
	User->QueuePointerButton(0, FVector(50, 50, 0), true, EDreamUIMouseButtonType::Left, false);
	User->QueuePointerButton(0, FVector(50, 50, 0), false, EDreamUIMouseButtonType::Left, false);
	Rig.PumpFrames(1);
	TestEqual(TEXT("The ordinary mouse still works"), MousePanel.Click, 1);
	TestEqual(TEXT("No duplicate click on the controllers"), LeftPanel.Click + RightPanel.Click, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRTrackingLossTest,
	"DreamGUI.XRPointer.LosingTrackingCancelsDragAndQueuedInput",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRTrackingLossTest::RunTest(const FString& Parameters)
{
	using namespace DreamXRPointerTests;
	FPanel Panel, DropTarget;
	FDevice Device;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("Controller and two panels"), Rig.IsUsable() && Panel.Create(Rig, TEXT("Source"))
		&& DropTarget.Create(Rig, TEXT("Target"), FVector(120, 70, 0)) && Device.Create(Rig)))
	{
		return false;
	}
	Rig.PumpFrames(2);
	Device.Pointer->SetTriggerPressed(true);
	Rig.PumpFrames(1);
	Device.Move(Rig, FVector(0, 8, 0));
	Device.Move(Rig, FVector(0, 70, 0));
	TestEqual(TEXT("World motion starts one drag"), Panel.BeginDrag, 1);
	TestTrue(TEXT("The held drag moves"), Panel.Drag > 0);
	// Cancel on the very trace that left the source and entered the target, before another
	// ProcessPointerEvent could reset the previous exit flag.
	UDreamUIInputUser* User = UDreamUIInputSubsystem::Get(Rig.GetWorld())->GetUser(0);
	UDreamPointerEventData* Data = User ? User->FindPointerEventData(Device.Pointer->GetXRPointerID()) : nullptr;
	if (!TestNotNull(TEXT("Pointer before cancellation"), Data))
	{
		return false;
	}
	TestEqual(TEXT("Source already exited once"), Panel.Exit, 1);
	TestEqual(TEXT("Target entered before cancellation"), Data->EnterWidget.Get(), DropTarget.Widget);
	TestEqual(TEXT("Target still hovered"), DropTarget.Exit, 0);
	Device.Pointer->SetTriggerPressed(false);
	Device.Pointer->Scroll(FVector2D(0, 1));
	Device.Pointer->SetTrackingValid(false);
	TestFalse(TEXT("Device retired at tracking loss"), Device.Pointer->IsPointerTracked());
	TestNull(TEXT("Retired pointer has no entered widget"), Data->EnterWidget.Get());
	TestTrue(TEXT("Retired pointer has no hover path or hit stack"), Data->EnterWidgetStack.IsEmpty() && Data->HoverComponentArray.IsEmpty());
	TestNull(TEXT("Retired pointer has no tooltip target"), Data->HitWidgetIgnoringEnabled.Get());
	TestEqual(TEXT("Tracking loss exits the new target immediately"), DropTarget.Exit, 1);
	Device.Pointer->CancelPointer();
	Rig.PumpFrames(2);
	TestEqual(TEXT("One balancing up"), Panel.Up, 1);
	TestEqual(TEXT("One end drag"), Panel.EndDrag, 1);
	TestEqual(TEXT("No drop on tracking loss"), DropTarget.Drop, 0);
	TestEqual(TEXT("No click"), Panel.Click, 0);
	TestTrue(TEXT("Pending wheel removed"), DropTarget.Scroll.IsZero());
	TestTrue(TEXT("Last target exited"), DropTarget.Exit > 0);
	TestEqual(TEXT("Cancellation does not exit the source twice"), Panel.Exit, 1);
	TestEqual(TEXT("Repeated cancellation does not exit the target twice"), DropTarget.Exit, 1);
	Device.Pointer->SetTrackingValid(true);
	TestTrue(TEXT("Reacquire pointer"), Device.Pointer->RefreshPointer());
	Rig.PumpFrames(1);
	TestEqual(TEXT("No replayed press"), DropTarget.Down, 0);
	Device.Pointer->SetTriggerPressed(true);
	Rig.PumpFrames(1);
	Device.Pose->DestroyComponent();
	TestFalse(TEXT("A destroyed pose is a tracking loss"), Device.Pointer->RefreshPointer());
	TestEqual(TEXT("Second press balanced"), DropTarget.Up, 1);
	TestEqual(TEXT("Destroyed pose cannot click"), DropTarget.Click, 0);
	TestEqual(TEXT("Reacquired hover gets its own exit"), DropTarget.Exit, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRContactTest,
	"DreamGUI.XRPointer.FingertipDepthHasHysteresisAndAllowsLateralDrag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRContactTest::RunTest(const FString& Parameters)
{
	using namespace DreamXRPointerTests;
	FPanel Panel;
	FDevice Finger;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("Finger and panel"), Rig.IsUsable() && Panel.Create(Rig, TEXT("TouchPanel"))
		&& Finger.Create(Rig, EDreamXRPointerMode::Fingertip)))
	{
		return false;
	}
	Finger.Pointer->PressDepth = 0.2f;
	Finger.Pointer->ReleaseDistance = 0.6f;
	Finger.Move(Rig, FVector(118, 0, 0));
	Finger.Move(Rig, FVector(120.1, 0, 0));
	TestEqual(TEXT("Hover and light contact"), Panel.Down, 0);
	Finger.Move(Rig, FVector(120.3, 0, 0));
	TestEqual(TEXT("Crossing threshold presses"), Panel.Down, 1);
	Finger.Move(Rig, FVector(122.5, 0, 0));
	Finger.Move(Rig, FVector(119.7, 0, 0));
	Finger.Move(Rig, FVector(120.25, 0, 0));
	TestEqual(TEXT("Jitter cannot release"), Panel.Up, 0);
	TestEqual(TEXT("Depth alone never drags"), Panel.BeginDrag, 0);
	Finger.Move(Rig, FVector(119.2, 0, 0));
	TestEqual(TEXT("Withdrawal clicks once"), Panel.Click, 1);
	Finger.Move(Rig, FVector(120.5, 8, 0));
	Finger.Move(Rig, FVector(120.5, 11, 0));
	Finger.Move(Rig, FVector(120.5, 12, 0));
	TestEqual(TEXT("Dragging through the filtered source holds contact"), Panel.BeginDrag, 1);
	TestTrue(TEXT("Drag moved"), Panel.Drag > 0);
	Finger.Move(Rig, FVector(119, 12, 0));
	TestEqual(TEXT("Withdrawal ends drag"), Panel.EndDrag, 1);
	TestEqual(TEXT("No extra click after drag"), Panel.Click, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRGazeTest,
	"DreamGUI.XRPointer.DwellRequiresContinuousGazeAndRearmsOnExit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRGazeTest::RunTest(const FString& Parameters)
{
	using namespace DreamXRPointerTests;
	FPanel Panel;
	FDevice Gaze;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("Gaze rig"), Rig.IsUsable() && Panel.Create(Rig, TEXT("GazePanel"))
		&& Gaze.Create(Rig, EDreamXRPointerMode::Gaze)))
	{
		return false;
	}
	Gaze.Pointer->DwellSeconds = 0.2f;
	Rig.PumpFrames(8);
	TestTrue(TEXT("Dwell underway"), Gaze.Pointer->GetDwellProgress() > 0 && Gaze.Pointer->GetDwellProgress() < 1);
	Gaze.Move(Rig, FVector(0, 90, 0));
	TestEqual(TEXT("Miss resets dwell"), Gaze.Pointer->GetDwellProgress(), 0.0f);
	Gaze.Move(Rig, FVector::ZeroVector);
	Rig.PumpFrames(7);
	TestEqual(TEXT("Two short glances never add up"), Panel.Down, 0);
	Rig.PumpFrames(40);
	TestEqual(TEXT("Looking continuously clicks once"), Panel.Click, 1);
	Gaze.Move(Rig, FVector(0, 90, 0));
	Gaze.Move(Rig, FVector::ZeroVector);
	Rig.PumpFrames(20);
	TestEqual(TEXT("Look away and back to repeat"), Panel.Click, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXROcclusionTest,
	"DreamGUI.XRPointer.BlockingWallWinsHitFeedbackAndPreventsClicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXROcclusionTest::RunTest(const FString& Parameters)
{
	using namespace DreamXRPointerTests;
	FPanel Panel;
	FDevice Device;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("World pointer"), Rig.IsUsable() && Panel.Create(Rig, TEXT("BehindWall")) && Device.Create(Rig)))
	{
		return false;
	}
	AActor* Actor = Rig.GetWorld()->SpawnActor<AActor>();
	UBoxComponent* Wall = NewObject<UBoxComponent>(Actor);
	Wall->SetBoxExtent(FVector(10));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Wall->SetCollisionObjectType(ECC_WorldStatic);
	Wall->SetCollisionResponseToAllChannels(ECR_Block);
	Actor->SetRootComponent(Wall);
	Wall->RegisterComponent();
	Wall->SetWorldLocation(FVector(60, 0, 0));
	Rig.PumpFrames(2);
	UDreamWidget* Hit = nullptr;
	FVector Point, Normal;
	TestTrue(TEXT("The ray still hits the wall"), Device.Pointer->GetPointerHit(Hit, Point, Normal));
	TestNull(TEXT("The wall is not a widget"), Hit);
	TestTrue(TEXT("Near face and outward normal"), FMath::IsNearlyEqual(Point.X, 50.0, 0.1) && Normal.X < -0.9);
	Device.Pointer->SetTriggerPressed(true);
	Device.Pointer->SetTriggerPressed(false);
	Rig.PumpFrames(1);
	TestEqual(TEXT("Cannot click through the wall"), Panel.Click, 0);
	Device.Pointer->SetOccludeByWorld(false);
	Device.Pointer->SetTriggerPressed(true);
	Device.Pointer->SetTriggerPressed(false);
	Rig.PumpFrames(1);
	TestTrue(TEXT("Opting out reaches the panel"), Device.Pointer->GetPointerHit(Hit, Point, Normal) && Hit == Panel.Widget);
	TestEqual(TEXT("Both edges in one frame yield one click"), Panel.Click, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRRetirementTest,
	"DreamGUI.XRPointer.RetirementInsideAHandlerDiscardsLaterEdges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRRetirementTest::RunTest(const FString& Parameters)
{
	using namespace DreamXRPointerTests;
	FPanel Panel;
	FDevice Device, Duplicate;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("Controller"), Rig.IsUsable() && Panel.Create(Rig, TEXT("CancelPanel")) && Device.Create(Rig)))
	{
		return false;
	}
	TestFalse(TEXT("A duplicate id cannot hijack a device"), Duplicate.Create(Rig));
	if (!TestNotNull(TEXT("The duplicate exists"), Duplicate.Pointer))
	{
		return false;
	}
	Duplicate.Pointer->SetPointerID(0);
	TestFalse(TEXT("Cannot take the mouse id"), Duplicate.Pointer->RefreshPointer());
	Panel.Events->GetOnPointerDownEvent().AddLambda([Source = Device.Pointer](UDreamPointerEventData*) { Source->CancelPointer(); });
	Rig.PumpFrames(2);
	Device.Pointer->SetTriggerPressed(true);
	Device.Pointer->SetTriggerPressed(false);
	Device.Pointer->SetTriggerPressed(true);
	Rig.PumpFrames(1);
	TestEqual(TEXT("The first down cancelled the rest"), Panel.Down, 1);
	TestEqual(TEXT("One matching up"), Panel.Up, 1);
	TestEqual(TEXT("No synthesized click"), Panel.Click, 0);
	Duplicate.Pointer->SetPointerID(INDEX_NONE);
	TestTrue(TEXT("The id is reusable by a new device"), Duplicate.Pointer->RefreshPointer());
	Duplicate.Pointer->DeactivateRaycaster();
	TestFalse(TEXT("Deactivation releases ownership"), Duplicate.Pointer->IsPointerTracked());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRSurfaceDragTest,
	"DreamGUI.XRPointer.TrackedRayDragsASliderOnARenderTarget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRSurfaceDragTest::RunTest(const FString& Parameters)
{
	using namespace DreamXRPointerTests;
	FDevice Device;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
	Rig.BindTest(this);
	if (!TestTrue(TEXT("Controller"), Rig.IsUsable() && Device.Create(Rig)))
	{
		return false;
	}
	const DreamDriverWorld::FDreamRenderTargetMesh Surface = DreamDriverWorld::MakeRenderTargetMesh(
		Rig, TEXT("XRScreen"), FTransform(FVector(300, 0, 0)), FIntPoint(400, 300));
	if (!TestTrue(TEXT("Physical surface and inner canvas"), Surface.IsComplete()))
	{
		return false;
	}
	UDreamSlider* Slider = Rig.MakeControl<UDreamSlider>(TEXT("Volume"), Surface.CanvasRoot, FVector2D(300, 40));
	if (!TestNotNull(TEXT("Slider on the texture"), Slider))
	{
		return false;
	}
	Slider->SetValue(0.5f);
	Rig.PumpFrames(2);
	UDreamWidget* Hit = nullptr;
	FVector Point, Normal;
	TestTrue(TEXT("Resolved a widget behind the physical hit"), Device.Pointer->GetPointerHit(Hit, Point, Normal) && Hit != nullptr);
	TestTrue(TEXT("Reticle lies on the mesh"), FMath::IsNearlyEqual(Point.X, 300.0, 3.0));
	Device.Pointer->SetTriggerPressed(true);
	Rig.PumpFrames(1);
	TestNearlyEqual(TEXT("Centred press"), Slider->GetValue(), 0.5f, 0.02f);
	Device.Move(Rig, FVector(0, 30, 0));
	Device.Move(Rig, FVector(0, 65, 0));
	TestTrue(TEXT("The slider follows the controller without viewport pixels"), Slider->GetValue() > 0.65f);
	Device.Move(Rig, FVector::ZeroVector);
	Device.Pointer->SetTriggerPressed(false);
	Rig.PumpFrames(1);
	TestNearlyEqual(TEXT("Release at centre"), Slider->GetValue(), 0.5f, 0.02f);
	return true;
}

#endif
