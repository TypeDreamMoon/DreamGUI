// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "DreamScopedWorld.h"
#include "Core/DreamScreenMarkerSubsystem.h"
#include "Core/DreamScreenWidgetComponent.h"
#include "Core/DreamScreenUISubsystem.h"
#include "Core/DreamUserWidget.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamManagedMarkerBudgetTest,
	"DreamGUI.ScreenWidget.ManagedMarkersResolveOverlapBeforeAllocatingAndRecycleInFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamManagedMarkerBudgetTest::RunTest(const FString& Parameters)
{
	DreamTests::FScopedGameWorld TestWorld;
	UDreamScreenMarkerSubsystem* Scheduler = TestWorld.World->GetSubsystem<UDreamScreenMarkerSubsystem>();
	UDreamScreenUISubsystem* Screens = TestWorld.World->GetSubsystem<UDreamScreenUISubsystem>();
	if (!TestNotNull(TEXT("scheduler"), Scheduler) || !TestNotNull(TEXT("screens"), Screens)) return false;
	Scheduler->SetMarkerLimits(1, 2);
	TArray<UDreamScreenWidgetComponent*> Markers;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		AActor* Actor = TestWorld.World->SpawnActor<AActor>();
		if (!TestNotNull(TEXT("host"), Actor)) return false;
		auto* Target = NewObject<UDreamScreenWidgetComponent>(Actor);
		Target->WidgetClass = UDreamUserWidget::StaticClass();
		Target->bPoolPresentation = true;
		Target->bManagedMarker = true;
		Target->DisplayPriority = Index;
		Target->MarkerSize = FVector2D(20, 20);
		Target->ClusterGroup = TEXT("Labels");
		Target->RegisterComponent();
		Actor->AddInstanceComponent(Target);
		Target->BeginPlay();
		Markers.Add(Target);
		TestNull(TEXT("no page before projection"), Target->GetLoadedWidget());
	}
	bool bFarVisible = true;
	Scheduler->SetTestProjection([&](UDreamScreenWidgetComponent* InTarget, FVector2D& Out)
	{
		// Two labels across a cell edge, one in a separate cell.
		Out = FVector2D(InTarget == Markers[0] ? -500 : (InTarget == Markers[1] ? 127 : 129), 0);
		return bFarVisible || InTarget != Markers[2];
	});
	Scheduler->UpdateForTest();
	UDreamWidget* Winner = Markers[2]->GetLoadedWidget();
	TestNotNull(TEXT("highest priority wins"), Winner);
	TestEqual(TEXT("cross-cell group"), Markers[2]->ClusterSize, 2);
	TestEqual(TEXT("one pending"), Scheduler->GetMarkerStats().Waiting, 1);
	TestEqual(TEXT("only one creation"), Scheduler->GetMarkerStats().Created, 1);
	TestNull(TEXT("clustered page never allocated"), Markers[1]->GetLoadedWidget());
	bFarVisible = false;
	Scheduler->UpdateForTest();
	TestEqual(TEXT("page reassigned"), Markers[1]->GetLoadedWidget(), Winner);
	TestEqual(TEXT("reused"), Scheduler->GetMarkerStats().Reused, 1);
	TestEqual(TEXT("new slot still available"), Scheduler->GetMarkerStats().Visible, 2);
	TestNull(TEXT("previous owner released"), Markers[2]->GetLoadedWidget());
	if (Winner) TestTrue(TEXT("no stale position"), Winner->GetAnchoredPosition().Equals(FVector2D(127, 0)));
	Scheduler->SetTestProjection([](UDreamScreenWidgetComponent*, FVector2D&) { return false; });
	Scheduler->UpdateForTest();
	TestEqual(TEXT("bounded spare pool"), Scheduler->GetMarkerStats().Pooled, 2);
	Scheduler->SetMarkerLimits(0, 0);
	TestEqual(TEXT("shrinking releases pages"), Screens->GetPageEntryCount(), 0);
	for (UDreamScreenWidgetComponent* Marker : Markers) Marker->EndPlay(EEndPlayReason::Destroyed);
	TestEqual(TEXT("no stale registry"), Scheduler->GetMarkerStats().Tracked, 0);
	return true;
}

#endif
