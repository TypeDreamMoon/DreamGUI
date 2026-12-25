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

		UDreamWidget* Tile(UDreamWidget* Parent, int32 Slot)
		{
			UDreamWidget* Child = UDreamUIBPLibrary::ConstructWidget(Scope.World, FString::Printf(TEXT("Tile%d"), Slot), nullptr);
			if (!Child)return nullptr;
			Child->SetSizeDelta(FVector2D(9.1, 6.3));
			Child->TrySetParent(Parent, false);
			Child->SetAnchoredPosition(FVector2D(16.0 * Slot, 0.0));
			Child->CreateNewVisual<UDreamVisualEmpty>();
			return Child->GetVisual() ? Child : nullptr;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCanvasRayIndexMotionTest,
	"DreamGUI.CanvasRayIndex.SpinAndShrinkReuseBoundsAcrossObliqueRaysAndHostMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCanvasRayIndexMotionTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldRayIndexTestLocal;
	const FScopedConsoleVariable Index(TEXT("r.DreamUI.CanvasRayIndexMinVisuals"), 32);
	const FScopedConsoleVariable Parallel(TEXT("r.DreamUI.ParallelRaycastMinCanvases"), 1);
	FStage Stage;
	if (!TestNotNull(TEXT("Ray"), Stage.Ray))return false;
	UDreamWidget* Root = Stage.Panel(FVector(300, 0, 0));
	if (!TestNotNull(TEXT("Host"), Root))return false;
	Root->GetVisual()->SetRaycastTarget(false);
	TArray<UDreamWidget*> Tiles;
	Tiles.SetNumZeroed(128);
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		const int32 Slot = I * 37 % Tiles.Num();
		UDreamWidget* Tile = Stage.Tile(Root, Slot);
		if (!TestNotNull(TEXT("A shuffled tile"), Tile))return false;
		Tiles[Slot] = Tile;
		Tile->SetRenderTransformAngle(17.f);
		Tile->SetRenderScale(FVector(1, .63, .63));
	}
	const FDreamCanvasRaycastStats Before = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("Cold query"), Stage.Only(Tiles[0]));
	const FDreamCanvasRaycastStats Built = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("Built exactly once"), Built.IndexBuilds == Before.IndexBuilds + 1);
	for (int32 I = 0; I < Tiles.Num(); ++I)
	{
		Tiles[I]->SetRenderTransformAngle(90.f);
		Tiles[I]->SetRenderScale(FVector(1, .995, .995));
	}
	Stage.Ray->Origin = FVector(0, 16 * 80, 4);
	TestTrue(TEXT("A new corner outside the original shrunken sphere is reachable"), Stage.Only(Tiles[80]));
	USceneComponent* Host = Root->GetComponent<UDreamCanvas>()->GetAttachedRootSceneComponent();
	if (!TestNotNull(TEXT("Movable host"), Host))return false;
	Host->SetWorldLocationAndRotation(FVector(900, 100, 200), FRotator(10, 23, 31));
	Stage.Ray->Direction = FVector(1, .15, .05).GetSafeNormal();
	Stage.Ray->Origin = Tiles[93]->GetWorldLocation() - Stage.Ray->Direction * 500.0;
	TestTrue(TEXT("A different tile on the tilted plane"), Stage.Only(Tiles[93]));
	const FDreamCanvasRaycastStats Moved = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("No index maintenance on two animated poses"), Moved.IndexBuilds == Built.IndexBuilds
		&& Moved.IndexRefits == Built.IndexRefits && Moved.IndexReuses == Built.IndexReuses + 2);
	TestTrue(TEXT("Spatial rejection before the original predicate"), Moved.VisualsTested - Built.VisualsTested < 12);
	Stage.Ray->SetRayLength(100.f);
	TestEqual(TEXT("Finite segment misses"), Stage.Trace(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCanvasRayIndexDirtyTest,
	"DreamGUI.CanvasRayIndex.SameFrameRefitCustomOverflowOrderAndDisabledScanAgree",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCanvasRayIndexDirtyTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldRayIndexTestLocal;
	const FScopedConsoleVariable Index(TEXT("r.DreamUI.CanvasRayIndexMinVisuals"), 16);
	FStage Stage;
	if (!TestNotNull(TEXT("Ray"), Stage.Ray))return false;
	UDreamWidget* Root = Stage.Panel(FVector(300, 0, 0));
	if (!TestNotNull(TEXT("Root"), Root))return false;
	Root->GetVisual()->SetRaycastTarget(false);
	TArray<UDreamWidget*> Tiles;
	for (int32 I = 0; I < 64; ++I)
	{
		Tiles.Add(Stage.Tile(Root, I));
		if (!TestNotNull(TEXT("Tile"), Tiles.Last()))return false;
	}
	TestTrue(TEXT("Cold query"), Stage.Only(Tiles[0]));
	const FDreamCanvasRaycastStats Before = UDreamBaseRaycaster::GetCanvasRaycastStats();
	Tiles[48]->SetRenderTranslation(FVector(0, -16 * 48, 0));
	TestEqual(TEXT("Translation brings another hit into the stack"), Stage.Trace(), 2);
	Tiles[1]->SetWidth(40.f);
	TestEqual(TEXT("Resize expands a missed bound"), Stage.Trace(), 3);
	UDreamVisual* Visual = Tiles[60]->GetVisual();
	UDreamRingSectorRaycast* Sector = NewObject<UDreamRingSectorRaycast>(Visual);
	Visual->SetCustomRaycastObject(Sector);
	Visual->SetRaycastType(EDreamVisualRaycastType::Custom);
	if (!TestEqual(TEXT("A custom shape reaches outside its old rect"), Stage.Trace(), 4))return false;
	const FDreamCanvasRaycastStats After = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("Only sparse refits"), After.IndexBuilds == Before.IndexBuilds && After.IndexRefits == Before.IndexRefits + 3);
	Sector->OuterRadius = 10.f;
	TestEqual(TEXT("Custom geometry is evaluated on every trace"), Stage.Trace(), 3);
	Sector->OuterRadius = 0.f;
	Tiles[0]->SetVisibility(EDreamWidgetVisibility::HitTestInvisible);
	if (!TestEqual(TEXT("Live visibility"), Stage.Trace(), 3))return false;
	const TArray<FDreamUIHitResult> Indexed = Stage.Hits;
	const FScopedConsoleVariable Off(TEXT("r.DreamUI.CanvasRayIndexMinVisuals"), 0);
	const FDreamCanvasRaycastStats AtSwitch = UDreamBaseRaycaster::GetCanvasRaycastStats();
	if (!TestEqual(TEXT("Same hit count with the scan"), Stage.Trace(), Indexed.Num()))return false;
	for (int32 I = 0; I < Indexed.Num(); ++I)
	{
		TestTrue(TEXT("Identical widget order and distances"), Indexed[I].Widget == Stage.Hits[I].Widget
			&& Indexed[I].Distance == Stage.Hits[I].Distance);
	}
	const FDreamCanvasRaycastStats Scanned = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("Switch restores full scan"), Scanned.FallbackCanvases > AtSwitch.FallbackCanvases
		&& Scanned.VisualsTested - AtSwitch.VisualsTested == Scanned.Visuals - AtSwitch.Visuals);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCanvasRayIndexSubcanvasTest,
	"DreamGUI.CanvasRayIndex.OverlaySubcanvasFollowsParentAndRecoversFromBulkEdits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCanvasRayIndexSubcanvasTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldRayIndexTestLocal;
	const FScopedConsoleVariable Index(TEXT("r.DreamUI.CanvasRayIndexMinVisuals"), 16);
	FStage Stage;
	if (!TestNotNull(TEXT("Ray"), Stage.Ray))return false;
	UDreamWidget* Root = Stage.Panel(FVector(300, 0, 0), EDreamRenderMode::ScreenSpaceOverlay);
	if (!TestNotNull(TEXT("Overlay"), Root))return false;
	Root->GetVisual()->SetRaycastTarget(false);
	UDreamWidget* Child = Stage.Tile(Root, 100);
	if (!TestNotNull(TEXT("Outside the overlay rect"), Child))return false;
	Child->GetVisual()->SetRaycastTarget(false);
	if (!TestNotNull(TEXT("Nested canvas"), Child->AddComponent<UDreamCanvas>()))return false;
	TArray<UDreamWidget*> Tiles;
	for (int32 I = 0; I < 48; ++I)
	{
		Tiles.Add(Stage.Tile(Child, I));
		if (!TestNotNull(TEXT("Tile"), Tiles.Last()))return false;
	}
	const auto Trace = [&Stage, Root](UDreamWidget* Target)
	{
		const FVector At = Target->GetWorldLocation();
		const FVector Offset(100, 0, 0);
		Stage.Hits.Reset();
		Stage.Ray->RaycastUIAlongRay(Root->GetComponent<UDreamCanvas>(), At - Offset, At + Offset, Stage.Hits);
		return Stage.Hits.Num() == 1 && Stage.Hits[0].Widget.Get() == Target;
	};
	TestTrue(TEXT("Nested hit"), Trace(Tiles[40]));
	const FDreamCanvasRaycastStats Built = UDreamBaseRaycaster::GetCanvasRaycastStats();
	Child->SetRenderTranslation(FVector(0, -500, 100));
	TestTrue(TEXT("Moved subcanvas"), Trace(Tiles[4]));
	const FDreamCanvasRaycastStats Before = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("A moving subcanvas keeps its local bounds"), Before.IndexReuses == Built.IndexReuses + 1);
	for (UDreamWidget* Tile : Tiles)Tile->SetRenderTranslation(FVector(0, 0, 250));
	TestTrue(TEXT("Bulk edit uses the scan"), Trace(Tiles[23]));
	const FDreamCanvasRaycastStats Fallback = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("Both canvases fell back"), Fallback.FallbackCanvases == Before.FallbackCanvases + 2);
	for (UDreamWidget* Tile : Tiles)Tile->SetRenderTranslation(FVector(0, 0, 500));
	TestTrue(TEXT("Bulk movement continues"), Trace(Tiles[33]));
	TestTrue(TEXT("No build during sustained writes"), UDreamBaseRaycaster::GetCanvasRaycastStats().IndexBuilds == Fallback.IndexBuilds);
	TestTrue(TEXT("Same answer after rebuilding"), Trace(Tiles[23]));
	const FDreamCanvasRaycastStats Rebuilt = UDreamBaseRaycaster::GetCanvasRaycastStats();
	TestTrue(TEXT("Quiet canvas recovered"), Rebuilt.IndexBuilds == Fallback.IndexBuilds + 1);
	Tiles[23]->DestroyWidget();
	TestTrue(TEXT("Removal cannot shift old slots onto another widget"), Trace(Tiles[36]));
	return true;
}

#endif
