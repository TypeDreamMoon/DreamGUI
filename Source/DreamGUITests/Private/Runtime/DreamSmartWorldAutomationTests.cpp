// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/Components/DreamWidget.h"
#include "Core/DreamWorldWidgetUserWidget.h"
#include "Engine/World.h"
#include "Event/DreamPointerEventData.h"
#include "Event/DreamUIInputSubsystem.h"
#include "Event/DreamUIInputUser.h"
#include "Extensions/DreamSmartWorldComponent.h"
#include "Extensions/DreamWorldInstancesComponent.h"
#include "GameFramework/Actor.h"
#include "Lifecycle/DreamLifecycleFixtures.h"

namespace DreamSmartWorldTestLocal
{
	struct FSmartMarkerScene
	{
		DreamTests::Lifecycle::FScopedWorld World{ EWorldType::Game };
		AActor* Actor = World.World->SpawnActor<AActor>();
		UDreamSmartWorldComponent* Smart = NewObject<UDreamSmartWorldComponent>(Actor, NAME_None, RF_Transient);

		FSmartMarkerScene()
		{
			Actor->SetRootComponent(Smart);
			Actor->AddInstanceComponent(Smart);
			Smart->RegisterComponent();
			Smart->Settings.FullDistance = 100;
			Smart->Settings.BatchDistance = 200;
			Smart->Settings.Hysteresis = .1f;
		}

		void Step(double X = 0.) { Smart->RefreshForViews({FVector(X, 0, 0)}); }
	};

	FDreamSmartWorldItem Bar(int32 Id, double X)
	{
		FDreamSmartWorldItem Result;
		Result.Marker.Id = Id;
		Result.Marker.LocalTransform.SetTranslation(FVector(X, 0, 0));
		Result.bAllowInstances = true;
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSmartWorldMigrationTest,
	"DreamGUI.SmartWorld.StableIdHysteresisAndPoolSurviveTwoBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSmartWorldMigrationTest::RunTest(const FString& Parameters)
{
	using namespace DreamSmartWorldTestLocal;
	using EPath = EDreamSmartWorldPath;
	FSmartMarkerScene Scene;
	auto* Smart = Scene.Smart;
	auto Item = Bar(42, 250);
	TestTrue(TEXT("Accepted marker"), Smart->SetItem(Item));
	Scene.Step();
	TestEqual(TEXT("Far"), Smart->GetPath(42), EPath::Instances);
	Scene.Step(65);
	TestEqual(TEXT("Remain far in recovery band"), Smart->GetPath(42), EPath::Instances);
	Smart->SetProgress(42, .25f);
	Scene.Step(75);
	TestEqual(TEXT("Medium"), Smart->GetPath(42), EPath::Batch);
	FDreamWorldBatchItem Read;
	TestTrue(TEXT("One copy of the edited value"), Smart->GetInstances() && !Smart->GetInstances()->GetItem(42, Read)
		&& Smart->GetBatch() && Smart->GetBatch()->GetItem(42, Read) && Read.Progress == .25f);
	Scene.Step(155);
	TestEqual(TEXT("Remain medium in recovery band"), Smart->GetPath(42), EPath::Batch);
	Smart->RefreshForViews({FVector::ZeroVector, FVector(165, 0, 0)});
	auto* First = Smart->GetFullWidget(42);
	if (!TestNotNull(TEXT("Closer second eye promotes a real widget"), First))return false;
	TestEqual(TEXT("Old summary retired"), Smart->GetBatch()->GetBatchStats().ItemCount, 0);
	Item.Marker.Size.X = -1;
	TestFalse(TEXT("Invalid upsert"), Smart->SetItem(Item));
	TestTrue(TEXT("Edits survive"), Smart->GetItem(42, Item) && Item.Marker.Progress == .25f);
	Scene.Step();
	TestTrue(TEXT("Pooled root hidden"), !First->GetRenderVisibleInHierarchy() && Smart->GetLastStats().Pooled == 1);
	Smart->SetItem(Bar(7, 15));
	Scene.Step();
	TestTrue(TEXT("Rebound presenter"), Smart->GetFullWidget(7) == First && Smart->GetLastStats().Reused == 1);
	TestTrue(TEXT("Removing an item removes its stream slot"), Smart->RemoveItem(42) && !Smart->GetInstances()->GetItem(42, Read));
	Smart->UnregisterComponent();
	TestTrue(TEXT("No live hosts or streams after unregister"), !Smart->GetFullWidget(7) && !Smart->GetInstances() && !Smart->GetBatch());
	Smart->RegisterComponent();
	Scene.Step();
	TestNotNull(TEXT("Registered again from retained data"), Smart->GetFullWidget(7));
	Smart->ClearItems();
	TestTrue(TEXT("Clear retires all resources"), !Smart->GetFullWidget(7) && Smart->GetLastStats().Items == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSmartWorldPriorityTest,
	"DreamGUI.SmartWorld.BudgetUsesStableTiesAndPreservesCapturedRoots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSmartWorldPriorityTest::RunTest(const FString& Parameters)
{
	using namespace DreamSmartWorldTestLocal;
	FSmartMarkerScene Scene;
	auto* Smart = Scene.Smart;
	Smart->Settings.FullBudget = 1;
	Smart->SetItems({Bar(12, 50), Bar(8, 50)});
	Scene.Step();
	auto* Root = Smart->GetFullWidget(8);
	if (!TestNotNull(TEXT("Lower ID wins the tie"), Root))return false;
	TestEqual(TEXT("Peer uses a summary"), Smart->GetLastStats().BudgetDemotions, 1);
	auto* Input = UDreamUIInputSubsystem::Get(Scene.World.World);
	if (!TestNotNull(TEXT("Input"), Input))return false;
	auto* Pointer = Input->GetOrCreateUser(2)->GetPointerEventData(73, true);
	Pointer->bNowIsTriggerPressed = true;
	Pointer->PressWidget = Root;
	Smart->SetInteractionLock(12, true);
	Scene.Step(500);
	TestTrue(TEXT("Capture and explicit lock can exceed budget"), Smart->GetLastStats().Locked == 2
		&& Smart->GetFullWidget(8) == Root && Smart->GetFullWidget(12));
	Pointer->PressWidget = nullptr;
	Pointer->bNowIsTriggerPressed = false;
	Smart->SetInteractionLock(12, false);
	Scene.Step(500);
	TestEqual(TEXT("Both return to hardware"), Smart->GetLastStats().Instanced, 2);
	for (int32 I = 0; I < 5; ++I)
	{
		auto Item = Bar(100 + I, 0);
		Item.bRequiresInput = I == 0;
		Item.bRequiresClip = I == 1;
		Item.bRequiresOrder = I == 2;
		Item.bRequiresMaterial = I == 3;
		if (I == 4)Item.WidgetClass = UDreamWorldWidgetUserWidget::StaticClass();
		Smart->SetItem(Item);
	}
	auto Translucent = Bar(200, 0);
	Translucent.Marker.Color.A = 90;
	Smart->SetItem(Translucent);
	Scene.Step(500);
	TestEqual(TEXT("Constraints override distance"), Smart->GetLastStats().ForcedFull, 5);
	TestEqual(TEXT("Translucency stays on canvas"), Smart->GetPath(200), EDreamSmartWorldPath::Batch);
	TestEqual(TEXT("Reported fallback"), Smart->GetLastStats().InstanceFallbacks, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSmartWorldVisibilityTest,
	"DreamGUI.SmartWorld.HidingAndDestroyingOwnerRetireAllPresenters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSmartWorldVisibilityTest::RunTest(const FString& Parameters)
{
	using namespace DreamSmartWorldTestLocal;
	FSmartMarkerScene Scene;
	auto* Smart = Scene.Smart;
	Smart->SetItems({Bar(7, 10), Bar(8, 150), Bar(9, 250)});
	Scene.Step();
	if (!TestTrue(TEXT("Three real paths"), Smart->GetFullWidget(7) && Smart->GetBatch() && Smart->GetInstances()))return false;
	TWeakObjectPtr<UDreamWidget> OldRoot = Smart->GetFullWidget(7);
	TWeakObjectPtr<UDreamWidget> OldBatch = Smart->GetBatch()->GetWidget();
	Smart->SetHiddenInGame(true);
	TestTrue(TEXT("Both trees retired immediately"), !OldRoot.IsValid() && !OldBatch.IsValid()
		&& !Smart->GetInstances() && Smart->GetLastStats().Hidden == 3);
	Smart->SetProgress(9, .43f);
	Smart->SetHiddenInGame(false);
	Scene.Step();
	FDreamWorldBatchItem Stored;
	TestTrue(TEXT("Rebuild from current data"), Smart->GetInstances() && Smart->GetInstances()->GetItem(9, Stored)
		&& Stored.Progress == .43f);
	Scene.Actor->SetActorHiddenInGame(true);
	Scene.Step();
	TestTrue(TEXT("Actor hiding takes precedence"), Smart->GetLastStats().Hidden == 3 && !Smart->GetFullWidget(7));
	Scene.Actor->SetActorHiddenInGame(false);
	Scene.Step();
	if (!TestTrue(TEXT("Actor shown again"), Smart->GetBatch() && Smart->GetFullWidget(7)))return false;
	OldRoot = Smart->GetFullWidget(7);
	OldBatch = Smart->GetBatch()->GetWidget();
	Scene.Actor->Destroy();
	TestTrue(TEXT("Actor destruction retires both trees"), !OldRoot.IsValid() && !OldBatch.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSmartWorldBulkTest,
	"DreamGUI.SmartWorld.FiveThousandMarkersRetainSparseEdits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSmartWorldBulkTest::RunTest(const FString& Parameters)
{
	using namespace DreamSmartWorldTestLocal;
	FSmartMarkerScene Scene;
	auto* Smart = Scene.Smart;
	TArray<FDreamSmartWorldItem> Items;
	for (int32 Id = 0; Id < 5000; ++Id)
	{
		auto& Item = Items.Add_GetRef(Bar(Id, 500 + Id));
		if (Id % 5 == 0)Item.Marker.Shape = EDreamWorldBatchShape::Icon;
	}
	TestEqual(TEXT("Accepted"), Smart->SetItems(Items), 5000);
	Scene.Step();
	const auto* Renderer = Smart->GetInstances();
	if (!TestNotNull(TEXT("Renderer"), Renderer))return false;
	const auto Initial = Renderer->GetInstanceStats();
	TestTrue(TEXT("Real streams, no full presenters"), Initial.TrackInstances == 4000 && Initial.FillInstances == 4000
		&& Initial.IconInstances == 1000 && Initial.BulkAdds == 3 && Smart->GetLastStats().Created == 0);
	Smart->SetProgress(4999, .3f);
	Scene.Step();
	TestTrue(TEXT("One changed fill"), Renderer->GetInstanceStats().InstanceWrites == Initial.InstanceWrites + 1
		&& Smart->GetLastStats().Transitions == 0);
	return true;
}

#endif
