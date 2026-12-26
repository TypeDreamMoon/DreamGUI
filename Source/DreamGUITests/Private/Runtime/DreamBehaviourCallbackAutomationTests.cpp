// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamVisual.h"
#include "Core/Components/DreamWidget.h"
#include "Interaction/UIButton.h"
#include "Core/DreamUIManager.h"
#include "Driver/DreamDriverRig.h"
#include "DreamBehaviourCallbackTestTypes.h"
#include "Interaction/DreamContentWidget.h"

/*
 * A BEHAVIOUR IS CALLED FOR WHAT ITS CLASS DOES.
 *
 * Every behaviour used to be ticked each frame and told of each move of its widget, whether or not its
 * class had anything to do then. A thousand moving panels paid for both. A class of the plugin whose C++
 * does nothing on either says so in its constructor, and is then neither ticked nor told. What it says
 * covers its own class and no other: a C++ subclass may override either callback, which nothing can ask
 * of it, so it is called as it always was.
 */

namespace DreamBehaviourCallbackTestLocal
{
	const FIntPoint ViewportSize(1280, 720);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamBehaviourCallbacksDeclaredUnusedTest,
	"DreamGUI.Behaviour.Callbacks.ABehaviourWhoseClassDoesNothingOnTickOrOnAMoveIsNeitherTickedNorToldOfMoves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamBehaviourCallbacksDeclaredUnusedTest::RunTest(const FString& Parameters)
{
	using namespace DreamBehaviourCallbackTestLocal;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(ViewportSize);
	Rig.BindTest(this);
	if (!TestTrue(TEXT("The headless rig came up"), Rig.IsUsable()))
	{
		return false;
	}
	UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Rig.GetWorld());
	UDreamWidget* Widget = Rig.MakeWidget(TEXT("Holder"), nullptr, FVector2D(100.0, 100.0));
	if (!TestNotNull(TEXT("The rig's world has a UI manager"), Manager) || !TestNotNull(TEXT("A widget can be made on the rig"), Widget))
	{
		return false;
	}
	const bool bListenedBefore = Widget->GetTransformChangedEvent().IsBound();

	UDreamNamedSlot* Slot = Widget->AddComponent<UDreamNamedSlot>();
	if (!TestNotNull(TEXT("A named slot can be added to the widget"), Slot))
	{
		return false;
	}
	Rig.PumpFrames(1);
	TestFalse(TEXT("The slot started, and is not on the tick visit"), Manager->IsBehaviourOnTickVisit(Slot));
	TestEqual(TEXT("Nor does it listen to its widget's moves"), Widget->GetTransformChangedEvent().IsBound(), bListenedBefore);

	// Allowed to tick all the same: the declaration keeps it off the visit, not the switch.
	Slot->SetCanExecuteTick(false);
	Slot->SetCanExecuteTick(true);
	TestFalse(TEXT("Switched off and on again, it is still off the visit"), Manager->IsBehaviourOnTickVisit(Slot));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamBehaviourCallbacksSubclassTest,
	"DreamGUI.Behaviour.Callbacks.ACppSubclassOfSuchABehaviourThatOverridesThemIsTickedAndToldOfMoves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamBehaviourCallbacksSubclassTest::RunTest(const FString& Parameters)
{
	using namespace DreamBehaviourCallbackTestLocal;
	FDreamDriverRig Rig = FDreamDriverRig::Headless(ViewportSize);
	Rig.BindTest(this);
	if (!TestTrue(TEXT("The headless rig came up"), Rig.IsUsable()))
	{
		return false;
	}
	UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Rig.GetWorld());
	UDreamWidget* Widget = Rig.MakeWidget(TEXT("Holder"), nullptr, FVector2D(100.0, 100.0));
	if (!TestNotNull(TEXT("The rig's world has a UI manager"), Manager) || !TestNotNull(TEXT("A widget can be made on the rig"), Widget))
	{
		return false;
	}
	UDreamCountingNamedSlot* Slot = Widget->AddComponent<UDreamCountingNamedSlot>();
	if (!TestNotNull(TEXT("The counting slot can be added to the widget"), Slot))
	{
		return false;
	}
	TestTrue(TEXT("It listens to its widget's moves"), Widget->GetTransformChangedEvent().IsBound());

	Rig.PumpFrames(1);
	TestTrue(TEXT("It is on the tick visit"), Manager->IsBehaviourOnTickVisit(Slot));
	TestEqual(TEXT("And ticked in the frame it started"), Slot->TickCount, 1);

	const int32 MovesBefore = Slot->TransformChangedCount;
	Widget->SetRenderRotation(FRotator(0.0, 0.0, 30.0));
	Rig.PumpFrames(1);
	TestEqual(TEXT("A move of its widget reached it once"), Slot->TransformChangedCount, MovesBefore + 1);
	TestEqual(TEXT("And it ticked again"), Slot->TickCount, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamBehaviourOrderedRegistrationTest,
	"DreamGUI.Behaviour.Registration.LargeCanvasKeepsVisualRowsAndSelectionOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamBehaviourOrderedRegistrationTest::RunTest(const FString& Parameters)
{
	FDreamDriverRig Rig = FDreamDriverRig::Headless(DreamBehaviourCallbackTestLocal::ViewportSize);
	Rig.BindTest(this);
	if (!TestTrue(TEXT("The headless rig came up"), Rig.IsUsable())) return false;
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Rig.GetWorld());
	if (!TestNotNull(TEXT("The manager exists"), Manager)) return false;
	const int32 InitialButtons = Manager->GetAllSelectableArray().Num();
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		TArray<UDreamWidget*> Children;
		TArray<UUIButton*> Buttons;
		for (int32 I = 0; I < 96; ++I)
		{
			auto* Child = Rig.MakeWidget(TEXT("Entry"), nullptr, FVector2D(12, 12));
			if (!Child || !Child->GetVisual() || !Child->GetRenderCanvas()) return false;
			Children.Add(Child);
			auto* Button = Child->AddComponent<UUIButton>();
			if (!TestNotNull(TEXT("The button registered"), Button)) return false;
			Buttons.Add(Button);
		}
		auto* Canvas = Children[0]->GetRenderCanvas();
		const int32 Count = Canvas->GetVisualArray().Num();
		auto* First = Children[0]->GetVisual();
		auto* Picked = Children[41]->GetVisual();
		auto* Last = Children.Last()->GetVisual();
		const int32 FirstRow = First->GetWidgetPropertyDataStartPosition();
		TestTrue(TEXT("The first visual has a row"), FirstRow >= 0);
		Canvas->RegisterVisual(First);
		Canvas->RegisterVisual(Last);
		UDreamUIManagerWorldSubsystem::AddSelectable(Buttons[0]);
		TestEqual(TEXT("The first row is still in use"), First->GetWidgetPropertyDataStartPosition(), FirstRow);
		TestEqual(TEXT("Repeated registration does not append visuals"), Canvas->GetVisualArray().Num(), Count);
		TestEqual(TEXT("Each button occurs once"), Manager->GetAllSelectableArray().Num(), InitialButtons + Buttons.Num());

		Canvas->UnregisterVisual(Picked);
		UDreamUIManagerWorldSubsystem::RemoveSelectable(Buttons[41]);
		TestFalse(TEXT("A removed visual returns its row"), Picked->IsRegisteredToCanvas());
		TestTrue(TEXT("Visuals keep their order"), Canvas->GetVisualArray().Last() == Last);
		TestTrue(TEXT("Navigation keeps its order"), Manager->GetAllSelectableArray()[InitialButtons + 41].Get() == Buttons[42]);
		Canvas->RegisterVisual(Picked);
		UDreamUIManagerWorldSubsystem::AddSelectable(Buttons[41]);
		TestTrue(TEXT("The visual can rejoin at the back"), Canvas->GetVisualArray().Last() == Picked && Picked->IsRegisteredToCanvas());
		TestTrue(TEXT("The button can rejoin at the back"), Manager->GetAllSelectableArray().Last().Get() == Buttons[41]);
		for (auto* Child : Children) Child->DestroyWidget();
		TestEqual(TEXT("No orphaned visual"), Canvas->GetVisualArray().Num(), Count - Children.Num());
		TestEqual(TEXT("No orphaned button"), Manager->GetAllSelectableArray().Num(), InitialButtons);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamBehaviourRequeueBeforeStartTest,
	"DreamGUI.Behaviour.Registration.ReenablingBeforeFirstFrameQueuesOneStart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamBehaviourRequeueBeforeStartTest::RunTest(const FString& Parameters)
{
	FDreamDriverRig Rig = FDreamDriverRig::Headless(DreamBehaviourCallbackTestLocal::ViewportSize);
	Rig.BindTest(this);
	if (!TestTrue(TEXT("The headless rig came up"), Rig.IsUsable())) return false;
	auto* Child = Rig.MakeWidget(TEXT("Fresh"), nullptr, FVector2D(40, 40));
	if (!TestNotNull(TEXT("A live widget"), Child)) return false;
	auto* Slot = Child->AddComponent<UDreamCountingNamedSlot>();
	if (!TestNotNull(TEXT("A slot waiting for Start"), Slot)) return false;
	Child->SetWidgetActive(false);
	Child->SetWidgetActive(true);
	Rig.PumpFrames(1);
	TestEqual(TEXT("Requeued once"), Slot->TickCount, 1);
	Rig.PumpFrames(1);
	TestEqual(TEXT("Still only one tick per frame"), Slot->TickCount, 2);
	return true;
}

#endif
