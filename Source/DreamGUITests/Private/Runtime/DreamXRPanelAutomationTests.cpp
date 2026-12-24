// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "DreamScopedWorld.h"
#include "DreamXRPanelComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Core/DreamUserWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamXRAnchorTest,
	"DreamGUI.XR.Panel.FloatingStaysPutSoftFollowHasADeadZoneAndWristLosesTracking",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRAnchorTest::RunTest(const FString& Parameters)
{
	DreamTests::FScopedGameWorld TestWorld;
	AActor* Owner = TestWorld.World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("panel host"), Owner)) return false;
	auto* View = NewObject<USceneComponent>(Owner);
	auto* Hand = NewObject<USceneComponent>(Owner);
	auto* Panel = NewObject<UDreamXRPanelComponent>(Owner);
	View->RegisterComponent();
	Hand->RegisterComponent();
	Panel->RegisterComponent();
	Panel->SetDrawSize(FVector2D(1000, 600));
	Panel->SetWidgetClass(UDreamUserWidget::StaticClass());
	const double Metre = TestWorld.World->GetWorldSettings()->WorldToMeters;
	Panel->DistanceMetres = 1;
	Panel->WidthMetres = .4f;
	Panel->SetViewSource(View);
	Panel->SetPanelOpen(true);
	TestTrue(TEXT("metres to world units"), Panel->GetComponentLocation().Equals(FVector(Metre, 0, 0), .001));
	TestTrue(TEXT("physical width"), FMath::IsNearlyEqual(Panel->GetComponentScale().Y * 1000, .4 * Metre, .01));
	View->SetWorldRotation(FRotator(0, 90, 0));
	Panel->RefreshPanel(1);
	TestTrue(TEXT("panel remains anchored"), Panel->GetComponentLocation().Equals(FVector(Metre, 0, 0), .001));
	Panel->Placement = EDreamXRPanelPlacement::SoftFollow;
	Panel->RecenterPanel();
	View->SetWorldRotation(FRotator(0, 95, 0));
	Panel->RefreshPanel(1);
	TestTrue(TEXT("small head movement ignored"), Panel->GetComponentLocation().Equals(FVector(0, Metre, 0), .001));
	View->SetWorldRotation(FRotator::ZeroRotator);
	Panel->HoldPanelPose(true);
	Panel->RefreshPanel(1);
	TestTrue(TEXT("capture holds pose"), Panel->GetComponentLocation().Equals(FVector(0, Metre, 0), .001));
	Panel->HoldPanelPose(false);
	Panel->RefreshPanel(.01f);
	TestTrue(TEXT("not an instant snap"), Panel->GetComponentLocation().Y > .1);
	Panel->RefreshPanel(1);
	TestTrue(TEXT("settles"), Panel->GetComponentLocation().Equals(FVector(Metre, 0, 0), .01));
	Panel->Placement = EDreamXRPanelPlacement::Wrist;
	Hand->SetWorldLocation(FVector(40, 0, 0));
	Panel->SetWristSource(Hand);
	TestTrue(TEXT("visible watch"), Panel->IsPanelPresented());
	Hand->SetWorldRotation(FRotator(0, 50, 0));
	Panel->RefreshPanel(0);
	TestTrue(TEXT("hysteresis retains watch"), Panel->IsPanelPresented());
	Hand->SetWorldRotation(FRotator(0, 65, 0));
	Panel->RefreshPanel(0);
	TestFalse(TEXT("turned away"), Panel->IsPanelPresented());
	Hand->SetWorldRotation(FRotator(0, 50, 0));
	Panel->RefreshPanel(0);
	TestFalse(TEXT("does not flutter back"), Panel->IsPanelPresented());
	Hand->SetWorldRotation(FRotator::ZeroRotator);
	Panel->RefreshPanel(0);
	TestTrue(TEXT("watch returns"), Panel->IsPanelPresented());
	Hand->DestroyComponent();
	Panel->RefreshPanel(0);
	TestFalse(TEXT("no stale wrist when the tracked component is gone"), Panel->IsPanelPresented());
	Panel->SetPanelOpen(false);
	return true;
}

#endif
