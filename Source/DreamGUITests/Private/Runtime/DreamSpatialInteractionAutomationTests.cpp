// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamText.h"
#include "Core/DreamUserWidget.h"
#include "DreamScopedWorld.h"
#include "DreamUserWidgetTestTypes.h"
#include "Engine/World.h"
#include "Event/DreamEventSystem.h"
#include "Extensions/DreamSpatialInteractionComponent.h"
#include "GameFramework/Actor.h"

namespace DreamSpatialInteractionTestLocal
{
	UDreamSpatialInteractionComponent* MakeInteraction(UWorld* World)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		if (!Actor) return nullptr;
		auto* Surface = NewObject<UBoxComponent>(Actor);
		Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Actor->SetRootComponent(Surface);
		Surface->RegisterComponent();
		auto* Interaction = NewObject<UDreamSpatialInteractionComponent>(Actor);
		Interaction->SetupAttachment(Surface);
		Interaction->RegisterComponent();
		// The scoped world registers actors without beginning play.
		Interaction->Activate(true);
		return Interaction;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialInteractionPanelsTest,
	"DreamGUI.Spatial.InteractionUpdatesLivePanelsAndPicksNearest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialInteractionPanelsTest::RunTest(const FString& Parameters)
{
	DreamTests::FScopedGameWorld World;
	auto* Interaction = DreamSpatialInteractionTestLocal::MakeInteraction(World.World);
	if (!TestNotNull(TEXT("component"), Interaction)) return false;
	TestEqual(TEXT("falls back to attach parent"), Interaction->ResolveTarget(), Interaction->GetAttachParent());

	FDreamSpatialZone Zone;
	TestFalse(TEXT("empty ID rejected"), Interaction->UpsertZone(Zone));
	Zone.Id = TEXT("Near");
	Zone.Anchor.LocalPosition = FVector(50, 0, 0);
	Zone.Anchor.Scale3D = FVector(0.25);
	TestTrue(TEXT("add button"), Interaction->UpsertZone(Zone));
	UDreamUserWidget* NearRoot = Interaction->GetZoneWidget(Zone.Id);
	if (!TestNotNull(TEXT("native button"), NearRoot)) return false;
	TestNotNull(TEXT("visible rectangle"), NearRoot->GetVisual<UDreamRectBlock>());
	auto* Canvas = NearRoot->GetComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("host owns a canvas"), Canvas)) return false;
	TestTrue(TEXT("world rendering"), Canvas->GetRenderMode() == EDreamRenderMode::WorldSpace_DreamUI);
	Interaction->SetZoneAppearance(Zone.Id, FText::FromString(TEXT("Next")), FLinearColor::Green);
	FDreamSpatialZone FarZone = Zone;
	FarZone.Id = TEXT("Far");
	FarZone.WidgetClass = UDreamUserWidgetBindFixture::StaticClass();
	FarZone.Anchor.LocalPosition = FVector(100, 0, 0);
	Interaction->UpsertZone(FarZone);
	TestNotNull(TEXT("custom class instantiated"), Cast<UDreamUserWidgetBindFixture>(Interaction->GetZoneWidget(FarZone.Id)));
	TestEqual(TEXT("existing instance survives edits"), Interaction->GetZoneWidget(Zone.Id), NearRoot);

	FName Picked;
	FVector Point;
	auto Pick = [&](double Y)
	{
		return Interaction->HitTestZones(FVector(0, Y, 0), FVector(2, 0, 0), 110, Picked, Point);
	};
	TestFalse(TEXT("outside scaled rectangle"), Pick(26));
	TestTrue(TEXT("inside scaled rectangle"), Pick(24));
	TestEqual(TEXT("nearest panel"), Picked, Zone.Id);
	TestTrue(TEXT("reports point in world units"), Point.Equals(FVector(50, 24, 0)));
	Interaction->SetZoneEnabled(Zone.Id, false);
	TestTrue(TEXT("disabled panel falls through"), Pick(0));
	TestEqual(TEXT("far panel"), Picked, FarZone.Id);
	Interaction->SetZonesVisible(false);
	TestFalse(TEXT("hidden panels do not pick"), Pick(0));
	Interaction->SetZonesVisible(true);
	Interaction->ResolveTarget()->SetWorldLocation(FVector(10, 30, 0));
	Interaction->TickComponent(0, LEVELTICK_All, nullptr);
	TestTrue(TEXT("pose follows target"), NearRoot->GetWorldLocation().Equals(FVector(60, 30, 0), 0.01));
	const FTransform Moved(FRotator(0, 25, 0), FVector(200, 10, 40), FVector(0.2));
	TestTrue(TEXT("gizmo edits a disabled zone"), Interaction->SetZoneWorldTransform(0, Moved));
	FTransform Resolved;
	TestTrue(TEXT("pose round trip"), Interaction->GetZoneWorldTransform(0, Resolved) && Resolved.Equals(Moved, 0.001));
	TestFalse(TEXT("invalid slot"), Interaction->SetZoneWorldTransform(-1, Moved));
	Zone.Anchor.SocketName = TEXT("MissingSocket");
	Interaction->UpsertZone(Zone);
	TestFalse(TEXT("unresolved anchor parks input"), NearRoot->GetWidgetActiveInHierarchy());
	Zone.Anchor.SocketName = NAME_None;
	Interaction->UpsertZone(Zone);
	TestTrue(TEXT("resolved anchor restores same tree"), NearRoot->GetWidgetActiveInHierarchy());
	Interaction->RemoveZone(Zone.Id);
	TestNull(TEXT("removed instance released"), Interaction->GetZoneWidget(Zone.Id));
	Interaction->Deactivate();
	TestNull(TEXT("deactivation releases the other panel"), Interaction->GetZoneWidget(FarZone.Id));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialInteractionContextTest,
	"DreamGUI.Spatial.InteractionRoutesHoldClickAndSurfaceChoices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialInteractionContextTest::RunTest(const FString& Parameters)
{
	DreamTests::FScopedGameWorld World;
	auto* Interaction = DreamSpatialInteractionTestLocal::MakeInteraction(World.World);
	if (!TestNotNull(TEXT("component"), Interaction)) return false;
	FDreamSpatialZone Zone;
	Zone.Id = TEXT("Paint");
	Zone.bContextOnLeft = true;
	Interaction->ContextCloseLabel = FText::FromString(TEXT("Dismiss"));
	auto& Swatch = Zone.ContextActions.AddDefaulted_GetRef();
	Swatch.Id = TEXT("Blue");
	Swatch.Color = FLinearColor::Blue;
	Interaction->UpsertZone(Zone);
	Interaction->RefreshZones();
	auto* Root = Interaction->GetZoneWidget(Zone.Id);
	if (!TestNotNull(TEXT("button"), Root)) return false;
	auto* Pointer = NewObject<UDreamPointerEventData>(World.World);
	auto* Face = Root->GetVisual<UDreamRectBlock>();
	if (!TestNotNull(TEXT("fallback face"), Face)) return false;
	UDreamEventSystem::ExecuteEvent_OnPointerEnter(Root, Pointer);
	TestTrue(TEXT("hover highlight"), Face->GetEnableBorder());
	UDreamEventSystem::ExecuteEvent_OnPointerExit(Root, Pointer);
	TestFalse(TEXT("hover highlight cleared"), Face->GetEnableBorder());
	int32 Activations = 0;
	FName SelectedZone;
	FName SelectedAction;
	Interaction->OnZoneActivatedNative.AddLambda([&](FName Id)
	{
		if (Id == Zone.Id)
		{
			++Activations;
			Interaction->SetZoneAppearance(Id, FText::FromString(TEXT("Selected")), FLinearColor::Red);
			Interaction->RefreshZones();
		}
	});
	Interaction->OnContextActionNative.AddLambda([&](FName Id, const FDreamSpatialAction& Action)
	{
		SelectedZone = Id;
		SelectedAction = Action.Id;
		TestTrue(TEXT("colour payload"), Action.Color.Equals(FLinearColor::Blue));
		TestNull(TEXT("dismiss before callback"), Interaction->GetContextWidget());
	});
	UDreamEventSystem::ExecuteEvent_OnPointerClick(Root, Pointer);
	TestEqual(TEXT("refresh did not duplicate input"), Activations, 1);
	TestEqual(TEXT("callback retains root"), Interaction->GetZoneWidget(Zone.Id), Root);
	TestEqual(TEXT("recolour in handler"), Face->GetBodyColor(), FColor::Red);
	Pointer->bIsLongPressFiredForThisPress = true;
	UDreamEventSystem::ExecuteEvent_OnPointerLongPress(Root, Pointer);
	UDreamEventSystem::ExecuteEvent_OnPointerClick(Root, Pointer);
	TestEqual(TEXT("release after hold suppressed"), Activations, 1);
	Pointer->bIsLongPressFiredForThisPress = false;
	auto Choose = [&]()
	{
		auto* Menu = Interaction->GetContextWidget();
		if (!TestNotNull(TEXT("menu"), Menu) || !TestEqual(TEXT("choice and close"), Menu->GetChildrenCount(), 2)) return false;
		UDreamEventSystem::ExecuteEvent_OnPointerClick(Menu->GetChildren()[0], Pointer);
		return true;
	};
	if (auto* Menu = Interaction->GetContextWidget(); Menu && Menu->GetChildrenCount() == 2)
	{
		TestTrue(TEXT("opens to the left"), Menu->GetWorldLocation().Y < Root->GetWorldLocation().Y);
		auto* Close = Menu->GetChildren()[1];
		const auto* Caption = Close->GetChildrenCount() ? Close->GetChildren()[0]->GetVisual<UDreamText>() : nullptr;
		TestTrue(TEXT("custom close caption"), Caption && Caption->GetText().EqualTo(Interaction->ContextCloseLabel));
	}
	if (!Choose()) return false;
	TestEqual(TEXT("context reports zone"), SelectedZone, Zone.Id);
	TestEqual(TEXT("context reports action"), SelectedAction, Swatch.Id);
	Pointer->MouseButtonType = EDreamUIMouseButtonType::Right;
	UDreamEventSystem::ExecuteEvent_OnPointerClick(Root, Pointer);
	TestNotNull(TEXT("right click also opens menu"), Interaction->GetContextWidget());
	Interaction->SetZoneEnabled(Zone.Id, false);
	TestNull(TEXT("disabling closes menu"), Interaction->GetContextWidget());
	Pointer->MouseButtonType = EDreamUIMouseButtonType::Left;
	UDreamEventSystem::ExecuteEvent_OnPointerClick(Root, Pointer);
	TestEqual(TEXT("disabled route rejected"), Activations, 1);

	FHitResult Hit;
	Hit.Component = CastChecked<UBoxComponent>(Interaction->ResolveTarget());
	Hit.ImpactPoint = FVector(20, 2, 3);
	Hit.ImpactNormal = -FVector::ForwardVector;
	TestFalse(TEXT("nonblocking hit refused"), Interaction->ShowContextAtHit(Hit, Zone.ContextActions));
	Hit.bBlockingHit = true;
	if (!TestTrue(TEXT("surface choice menu"), Interaction->ShowContextAtHit(Hit, Zone.ContextActions))) return false;
	auto* SurfaceMenu = Interaction->GetContextWidget();
	if (!TestNotNull(TEXT("live surface menu"), SurfaceMenu)) return false;
	const FVector Before = SurfaceMenu->GetWorldLocation();
	Interaction->ResolveTarget()->SetWorldLocation(FVector(0, 0, 22));
	TestTrue(TEXT("follows surface"), SurfaceMenu->GetWorldLocation().Equals(Before + FVector(0, 0, 22), 0.01));
	if (!Choose()) return false;
	TestTrue(TEXT("surface choice has no zone"), SelectedZone.IsNone());
	TestTrue(TEXT("open again"), Interaction->ShowContextAtHit(Hit, Zone.ContextActions));
	Interaction->UnregisterComponent();
	TestNull(TEXT("unregister dismisses menu"), Interaction->GetContextWidget());
	TestNull(TEXT("unregister releases panels"), Interaction->GetZoneWidget(Zone.Id));
	return true;
}

#endif
