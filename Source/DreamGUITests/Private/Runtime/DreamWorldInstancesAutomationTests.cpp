// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Extensions/DreamWorldInstancesComponent.h"
#include "GameFramework/Actor.h"
#include "Lifecycle/DreamLifecycleFixtures.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DreamWorldInstancesTestLocal
{
	struct FStage
	{
		DreamTests::Lifecycle::FScopedWorld World{ EWorldType::Game };
		AActor* Owner = World.World->SpawnActor<AActor>();
		UDreamWorldInstancesComponent* Batch = nullptr;

		bool Build(FAutomationTestBase& Test)
		{
			if (!Test.TestNotNull(TEXT("A game world owner"), Owner))
			{
				return false;
			}
			Batch = NewObject<UDreamWorldInstancesComponent>(Owner, NAME_None, RF_Transient);
			Owner->SetRootComponent(Batch);
			Owner->AddInstanceComponent(Batch);
			Batch->RegisterComponent();
			return Test.TestTrue(TEXT("The presenter registered"), Batch->IsRegistered());
		}

		bool Read(int32 Id, EDreamWorldInstancePart Part, FTransform& Pose) const
		{
			const UInstancedStaticMeshComponent* Stream = Batch->GetInstanceStream(Part);
			const int32 Index = Batch->FindInstanceIndex(Id, Part);
			return Stream && Index != INDEX_NONE && Stream->GetInstanceTransform(Index, Pose);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldInstancesBulkTest,
	"DreamGUI.WorldInstances.AThousandBarsUseTwoBulkSubmissionsAndOneEditTouchesOneFill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldInstancesBulkTest::RunTest(const FString& Parameters)
{
	using EPart = EDreamWorldInstancePart;
	DreamWorldInstancesTestLocal::FStage Stage;
	if (!Stage.Build(*this))
	{
		return false;
	}
	auto* Batch = Stage.Batch;
	TArray<FDreamWorldBatchItem> Items;
	for (int32 Id = 0; Id < 1000; ++Id)
	{
		FDreamWorldBatchItem& Item = Items.AddDefaulted_GetRef();
		Item.Id = Id;
		Item.Progress = 0.75f;
		Item.LocalTransform.SetTranslation(FVector(0, 10, Id * 10));
	}
	TestEqual(TEXT("One thousand accepted items"), Batch->SetItems(Items), 1000);
	const auto Initial = Batch->GetInstanceStats();
	TestTrue(TEXT("One bulk addition per populated mesh"), Initial.BulkAdds == 2 && Initial.InstanceWrites == 2000);
	const auto* Tracks = Batch->GetInstanceStream(EPart::Track);
	const auto* Fills = Batch->GetInstanceStream(EPart::Fill);
	if (!TestTrue(TEXT("Two real ISM streams hold all bars"), Tracks && Fills && Tracks->GetInstanceCount() == 1000
		&& Fills->GetInstanceCount() == 1000 && Tracks->GetStaticMesh() && Fills->GetStaticMesh()))
	{
		return false;
	}
	TestTrue(TEXT("The default materials distinguish the track and the fill"),
		Tracks->GetMaterial(0) && Fills->GetMaterial(0) && Tracks->GetMaterial(0) != Fills->GetMaterial(0));
	TestTrue(TEXT("Both ignore collision and navigation"), Tracks->GetCollisionEnabled() == ECollisionEnabled::NoCollision
		&& Fills->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Tracks->CanEverAffectNavigation() && !Fills->CanEverAffectNavigation());
	TestFalse(TEXT("No presenter tick"), Batch->IsComponentTickEnabled());
	Batch->SetVisibility(false);
	TestFalse(TEXT("Hiding the presenter hides the fills"), Fills->IsVisible());
	Batch->SetVisibility(true);
	TestTrue(TEXT("Showing the presenter restores the tracks"), Tracks->IsVisible());
	TestTrue(TEXT("Edit a single bar"), Batch->SetProgress(600, 0.25f));
	Batch->SetProgress(600, 0.25f);
	TestEqual(TEXT("The repeated write is free and the static track stays put"), Batch->GetInstanceStats().InstanceWrites - Initial.InstanceWrites, int64(1));
	FTransform Pose;
	TestTrue(TEXT("A quarter fill is 25 units wide and still begins at -40"),
		Stage.Read(600, EPart::Fill, Pose) && FMath::IsNearlyEqual(Pose.GetScale3D().Y, 0.25, 0.0001)
		&& FMath::IsNearlyEqual(Pose.GetLocation().Y, -27.5, 0.0001));
	Batch->SetProgress(600, 0.0f);
	TestTrue(TEXT("Zero progress removes only the fill"), Fills->GetInstanceCount() == 999 && Tracks->GetInstanceCount() == 1000
		&& Batch->FindInstanceIndex(600, EPart::Fill) == INDEX_NONE);
	Batch->RemoveItem(18);
	TestTrue(TEXT("After independent swap removals, both streams retain key 999"),
		Stage.Read(999, EPart::Track, Pose) && Pose.GetLocation().Z == 9990.0
		&& Stage.Read(999, EPart::Fill, Pose) && Pose.GetLocation().Z == 9990.0);
	Batch->SetItemTransform(999, FTransform(FVector(12, 30, 40)));
	TestTrue(TEXT("Moving the swapped key moves both pieces"), Stage.Read(999, EPart::Track, Pose) && Pose.GetLocation().Z == 40.0
		&& Stage.Read(999, EPart::Fill, Pose) && Pose.GetLocation().Z == 40.0);
	Batch->ClearItems();
	TestTrue(TEXT("No stale geometry after clear"), Tracks->GetInstanceCount() == 0 && Fills->GetInstanceCount() == 0
		&& Batch->GetInstanceStats().ItemCount == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldInstancesMaterialTest,
	"DreamGUI.WorldInstances.ShapeChangesAndMeshReplacementKeepTheCustomDataAndStableKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldInstancesMaterialTest::RunTest(const FString& Parameters)
{
	using EPart = EDreamWorldInstancePart;
	DreamWorldInstancesTestLocal::FStage Stage;
	if (!Stage.Build(*this))
	{
		return false;
	}
	auto* Batch = Stage.Batch;
	FDreamWorldBatchItem Bar;
	Bar.Id = 42;
	Bar.Progress = 0.5f;
	Batch->SetItem(Bar);
	FDreamWorldBatchItem Icon = Bar;
	Icon.Shape = EDreamWorldBatchShape::Icon;
	Icon.Color = FColor(255, 0, 0, 255);
	Icon.UVMin = FVector2D(0.25, 0.5);
	Icon.UVMax = FVector2D(0.75, 1.0);
	FDreamWorldBatchItem Rejected = Icon;
	Rejected.Size.X = 0.0;
	TestEqual(TEXT("Repeated keys resolve to the last valid value"), Batch->SetItems({ Bar, Icon, Rejected }), 2);
	const auto Counts = Batch->GetInstanceStats();
	TestTrue(TEXT("An icon replaces both parts of the bar"), Counts.ItemCount == 1 && Counts.TrackInstances == 0
		&& Counts.FillInstances == 0 && Counts.IconInstances == 1);
	TestFalse(TEXT("No progress on an icon"), Batch->SetProgress(42, 0.5f));
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("An override mesh"), Mesh))
	{
		return false;
	}
	Batch->SetAppearance(Mesh, Mesh->GetMaterial(0));
	const auto* Icons = Batch->GetInstanceStream(EPart::Icon);
	if (!TestTrue(TEXT("Rebuilt stream owns the selected mesh and material"), Icons && Icons->GetStaticMesh() == Mesh
		&& Icons->GetMaterial(0) == Mesh->GetMaterial(0) && Icons->PerInstanceSMCustomData.Num() == 10))
	{
		return false;
	}
	const float Expected[] = { 1, 0, 0, 1, 0.25f, 0.5f, 0.75f, 1, 1, 2 };
	for (int32 Index = 0; Index < 10; ++Index)
	{
		TestEqual(FString::Printf(TEXT("Material float %d"), Index), Icons->PerInstanceSMCustomData[Index], Expected[Index]);
	}
	Batch->UnregisterComponent();
	TestTrue(TEXT("Transient streams are released"), !Icons->IsRegistered() && !Batch->GetInstanceStream(EPart::Icon));
	Batch->RegisterComponent();
	TestTrue(TEXT("Reregistration restores the stable key"), Batch->FindInstanceIndex(42, EPart::Icon) == 0);
	TestTrue(TEXT("Key removed exactly once"), Batch->RemoveItem(42) && !Batch->RemoveItem(42));
	return true;
}

#endif
