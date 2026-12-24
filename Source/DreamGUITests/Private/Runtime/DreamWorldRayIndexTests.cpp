// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamRingSectorRaycast.h"
#include "Core/Components/DreamVisualEmpty.h"
#include "Core/Components/DreamWidget.h"
#include "DreamScopedWorld.h"
#include "DreamUIBPLibrary.h"
#include "DreamWorldRaycastTestTypes.h"
#include "Engine/World.h"
#include "Event/DreamPointerEventData.h"
#include "GameFramework/Actor.h"
#include "Lifecycle/DreamLifecycleFixtures.h"

namespace DreamWorldRayIndexTestLocal
{
	using DreamTests::Lifecycle::FScopedConsoleVariable;

	struct FStage
	{
		FScopedConsoleVariable Index{ TEXT("r.DreamUI.WorldRayIndex"), 1 };
		DreamTests::FScopedGameWorld Scope;
		UDreamPointerEventData* Pointer = NewObject<UDreamPointerEventData>();
		UDreamWorldSpaceRaycasterFixedRay* Ray = MakeRay();
		TArray<FDreamUIHitResult> Hits;

		UDreamWorldSpaceRaycasterFixedRay* MakeRay()
		{
			AActor* Owner = Scope.World ? Scope.World->SpawnActor<AActor>() : nullptr;
			if (!Owner)return nullptr;
			auto* Result = NewObject<UDreamWorldSpaceRaycasterFixedRay>(Owner);
			Result->SetOccludeByWorld(false);
			Result->RegisterComponent();
			return Result;
		}

		UDreamWidget* Panel(const FVector& At, EDreamRenderMode Mode = EDreamRenderMode::WorldSpace)
		{
			AActor* Owner = Scope.World->SpawnActor<AActor>();
			if (!Owner)return nullptr;
			USceneComponent* Host = NewObject<USceneComponent>(Owner);
			Owner->SetRootComponent(Host);
			Host->RegisterComponent();
			Host->SetWorldLocation(At);
			UDreamWidget* Root = UDreamUIBPLibrary::ConstructWidget(Scope.World, TEXT("Panel"), nullptr);
			if (!Root)return nullptr;
			Root->SetWidth(100.0f);
			Root->SetHeight(100.0f);
			UDreamCanvas* Canvas = Root->AddComponent<UDreamCanvas>();
			if (!Canvas)return nullptr;
			Canvas->SetRenderMode(Mode);
			if (!UDreamUIBPLibrary::AttachWidgetToSceneComponent(Root, Host))return nullptr;
			Root->CreateNewVisual<UDreamVisualEmpty>();
			return Root->GetVisual() ? Root : nullptr;
		}

		int32 Trace()
		{
			FVector Origin, Direction, End;
			Hits.Reset();
			Ray->Raycast(Pointer, Origin, Direction, End, Hits);
			return Hits.Num();
		}

		bool Only(UDreamWidget* Widget)
		{
			return Trace() == 1 && Hits[0].Widget.Get() == Widget;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldRayIndexSharingTest,
	"DreamGUI.WorldRaycast.SpatialIndexSkipsInactiveAndDistantTreesAndServesBothPointers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldRayIndexSharingTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldRayIndexTestLocal;
	const FScopedConsoleVariable Parallel(TEXT("r.DreamUI.ParallelRaycastMinCanvases"), 1);
	FStage Stage;
	auto* Other = Stage.MakeRay();
	if (!TestTrue(TEXT("Two pointers in one world"), Stage.Ray && Other))return false;
	TArray<UDreamWidget*> Panels;
	constexpr int32 NumPanels = 96;
	Panels.SetNumZeroed(NumPanels);
	for (int32 I = 0; I < NumPanels; ++I)
	{
		// Random-looking registration order, deliberately unrelated to position.
		const int32 Slot = I * 17 % NumPanels;
		UDreamWidget* Panel = Stage.Panel(FVector(300.0, Slot * 500.0, 0.0),
			Slot % 2 ? EDreamRenderMode::WorldSpace : EDreamRenderMode::WorldSpace_DreamUI);
		if (!TestNotNull(TEXT("A world panel"), Panel))return false;
		Panels[Slot] = Panel;
		if (Slot % 4 == 3)
		{
			Panel->GetVisual()->SetRaycastTarget(false);
		}
	}

	TestTrue(TEXT("First pointer reaches the first panel"), Stage.Only(Panels[0]));
	const FDreamWorldRaycastStats First = Stage.Ray->GetLastRaycastStats();
	TestEqual(TEXT("One index build"), First.IndexBuilds, 1);
	TestEqual(TEXT("Both world render modes are indexed"), First.WorldRoots, NumPanels);
	TestEqual(TEXT("Inactive trees excluded"), First.NonInteractiveRoots, NumPanels / 4);
	TestEqual(TEXT("Only one tree is gathered"), First.CandidateRoots, 1);
	TestEqual(TEXT("One exact test"), First.CandidateVisuals, 1);
	TestTrue(TEXT("The hierarchy rejects whole groups"), First.BoundsTested > 0 && First.BoundsTested < NumPanels / 2);

	Stage.Ray = Other;
	Stage.Pointer = NewObject<UDreamPointerEventData>();
	Other->Origin.Y = 500.0;
	TestTrue(TEXT("The other pointer has its own answer"), Stage.Only(Panels[1]));
	TestEqual(TEXT("The second raycaster reuses the index"), Other->GetLastRaycastStats().IndexReuses, 1);
	Other->SetRayLength(100.0f);
	TestEqual(TEXT("The finite ray ends before the panel"), Stage.Trace(), 0);
	TestEqual(TEXT("A panel beyond reach needs no gather"), Other->GetLastRaycastStats().CandidateRoots, 0);
	Other->SetRayLength(1000.0f);
	Other->Origin.Y = 1500.0;
	TestEqual(TEXT("A disabled target is skipped"), Stage.Trace(), 0);
	Panels[3]->GetVisual()->SetRaycastTarget(true);
	TestTrue(TEXT("Enabled between traces in the same frame"), Stage.Only(Panels[3]));
	TestEqual(TEXT("The index changed with the target"), Other->GetLastRaycastStats().IndexBuilds, 1);
	Panels[3]->GetComponent<UDreamCanvas>()->SetTraceChannel(TraceTypeQuery2);
	TestEqual(TEXT("The root changed channels immediately"), Stage.Trace(), 0);
	Other->SetTraceChannel(TraceTypeQuery2);
	TestTrue(TEXT("Follow it to the new channel"), Stage.Only(Panels[3]));
	USceneComponent* Host = Panels[3]->GetComponent<UDreamCanvas>()->GetAttachedRootSceneComponent();
	if (!TestNotNull(TEXT("A movable host"), Host))return false;
	Host->SetWorldLocation(FVector(300.0, -2500.0, 0.0));
	Other->Origin.Y = -2500.0;
	TestTrue(TEXT("One refit expands every ancestor beyond the old scene bounds"), Stage.Only(Panels[3]));
	TestEqual(TEXT("Only the moving tree is measured"), Other->GetLastRaycastStats().RootsRefit, 1);
	TestEqual(TEXT("Sparse movement does not rebuild the index"), Other->GetLastRaycastStats().IndexBuilds, 0);
	Panels[3]->DestroyWidget();
	TestEqual(TEXT("A removed tree cannot keep its old hit"), Stage.Trace(), 0);
	UDreamWidget* Replacement = Stage.Panel(FVector(300.0, -2500.0, 0.0));
	if (!TestNotNull(TEXT("A new root at the old position"), Replacement))return false;
	Replacement->GetComponent<UDreamCanvas>()->SetTraceChannel(TraceTypeQuery2);
	TestTrue(TEXT("New registry slots replace the old ones"), Stage.Only(Replacement));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldRayIndexSubtreeTest,
	"DreamGUI.WorldRaycast.SpatialIndexFollowsOverflowingSubcanvasesAndSameFrameChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldRayIndexSubtreeTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldRayIndexTestLocal;
	FStage Stage;
	if (!TestNotNull(TEXT("A pointer"), Stage.Ray))return false;
	UDreamWidget* Root = Stage.Panel(FVector(300.0, 500.0, 0.0));
	if (!TestNotNull(TEXT("A panel far to the side"), Root))return false;
	Root->GetVisual()->SetRaycastTarget(false);
	TestEqual(TEXT("The empty root is skipped"), Stage.Trace(), 0);
	UDreamWidget* Child = UDreamUIBPLibrary::ConstructWidget(Stage.Scope.World, TEXT("Child"), nullptr);
	if (!TestNotNull(TEXT("A child"), Child))return false;
	Child->SetWidth(80.0f);
	Child->SetHeight(80.0f);
	Child->TrySetParent(Root, false);
	Child->SetAnchoredPosition(FVector2D(-500.0, 0.0));
	UDreamCanvas* Subcanvas = Child->AddComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("A subcanvas outside its parent"), Subcanvas))return false;
	Child->CreateNewVisual<UDreamVisualEmpty>();
	TestFalse(TEXT("The subcanvas is part of the root tree"), Subcanvas->IsRootCanvas());
	TestTrue(TEXT("The ray hits outside the root's rect"), Stage.Only(Child));
	Child->SetAnchoredPosition(FVector2D(-300.0, 0.0));
	TestEqual(TEXT("A moved child misses"), Stage.Trace(), 0);
	Child->SetWidth(500.0f);
	TestTrue(TEXT("Resizing a previously rejected child reaches the ray"), Stage.Only(Child));
	Root->SetVisibility(EDreamWidgetVisibility::HitTestInvisible);
	TestEqual(TEXT("The ancestor suppresses all targets"), Stage.Trace(), 0);
	TestEqual(TEXT("No gather for a suppressed tree"), Stage.Ray->GetLastRaycastStats().CandidateRoots, 0);
	Root->SetVisibility(EDreamWidgetVisibility::Visible);
	TestTrue(TEXT("An ancestor can enable the tree again"), Stage.Only(Child));
	USceneComponent* Host = Root->GetComponent<UDreamCanvas>()->GetAttachedRootSceneComponent();
	if (!TestNotNull(TEXT("The moving host"), Host))return false;
	Host->SetWorldLocation(FVector(700.0, 3000.0, 0.0));
	TestEqual(TEXT("The host moved away"), Stage.Trace(), 0);
	Host->SetWorldRotation(FRotator(0.0, 30.0, 20.0));
	Stage.Ray->Origin = Child->GetWorldLocation() - FVector(1000.0, 0.0, 0.0);
	TestTrue(TEXT("The rotated tree is found at its new centre"), Stage.Only(Child));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldRayIndexCustomTest,
	"DreamGUI.WorldRaycast.SpatialIndexKeepsUnboundedShapesAndStableOrderWithWorldOcclusion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldRayIndexCustomTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldRayIndexTestLocal;
	FStage Stage;
	if (!TestNotNull(TEXT("A pointer"), Stage.Ray))return false;
	UDreamWidget* OffAxis = Stage.Panel(FVector(500.0, 5000.0, 0.0));
	UDreamWidget* OnAxis = Stage.Panel(FVector(500.0, 0.0, 0.0));
	if (!TestTrue(TEXT("Two coplanar roots"), OffAxis && OnAxis))return false;
	TestTrue(TEXT("A rect beside the ray misses"), Stage.Only(OnAxis));
	UDreamVisual* Visual = OffAxis->GetVisual();
	UDreamRingSectorRaycast* Sector = NewObject<UDreamRingSectorRaycast>(Visual);
	Visual->SetCustomRaycastObject(Sector);
	TestTrue(TEXT("Still a rect"), Stage.Only(OnAxis));
	Visual->SetRaycastType(EDreamVisualRaycastType::Custom);
	if (!TestEqual(TEXT("An unbounded custom sector can hit far outside the rect"), Stage.Trace(), 2))return false;
	TestEqual(TEXT("The custom root has no coarse reject"), Stage.Ray->GetLastRaycastStats().UnboundedRoots, 1);
	TestEqual(TEXT("A tie keeps the earlier registry slot"), Stage.Hits[0].Widget.Get(), OffAxis);
	Sector->OuterRadius = 20.0f;
	TestTrue(TEXT("A live custom test runs again even on index reuse"), Stage.Only(OnAxis));
	Sector->OuterRadius = 0.0f;

	AActor* Wall = Stage.Scope.World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("The wall actor"), Wall))return false;
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Box->SetBoxExtent(FVector(30.0));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Wall->SetRootComponent(Box);
	Box->RegisterComponent();
	Box->SetWorldLocation(FVector(200.0, 0.0, 0.0));
	Stage.Ray->SetOccludeByWorld(true);
	if (!TestEqual(TEXT("The wall and both panels"), Stage.Trace(), 3))return false;
	TestTrue(TEXT("The wall is nearest"), Stage.Ray->GetWorldHitComponent(Stage.Hits[0]) == Box);
	TestEqual(TEXT("A single ray sample"), Stage.Ray->GetLastRaycastStats().RaysGenerated, 1);
	TestEqual(TEXT("One blocking trace"), Stage.Ray->GetLastRaycastStats().WorldTraces, 1);
	TestTrue(TEXT("Wall and panel used the same segment"), Stage.Hits[0].TraceStart == Stage.Hits[1].TraceStart
		&& Stage.Hits[0].TraceEnd == Stage.Hits[1].TraceEnd);
	const TArray<FDreamUIHitResult> Indexed = Stage.Hits;
	const FScopedConsoleVariable NoIndex(TEXT("r.DreamUI.WorldRayIndex"), 0);
	if (!TestEqual(TEXT("Scanning hits the same number"), Stage.Trace(), Indexed.Num()))return false;
	for (int32 I = 0; I < Indexed.Num(); ++I)
	{
		TestTrue(TEXT("Scanning gives the same order and distances"), Indexed[I].Widget == Stage.Hits[I].Widget
			&& Indexed[I].Distance == Stage.Hits[I].Distance);
	}
	const FDreamUIHitResult OldWallHit = Stage.Hits[0];
	Stage.Ray->SetOccludeByWorld(false);
	TestEqual(TEXT("Occlusion can be disabled"), Stage.Trace(), 2);
	TestNull(TEXT("No stale world target"), Stage.Ray->GetWorldHitComponent(OldWallHit));
	return true;
}

#endif
