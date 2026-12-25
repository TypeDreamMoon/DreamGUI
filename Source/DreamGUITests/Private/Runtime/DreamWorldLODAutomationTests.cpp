// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/DreamUIManager.h"
#include "Core/DreamWorldLOD.h"
#include "Core/DreamWorldWidgetActor.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Core/DreamWorldWidgetUserWidget.h"
#include "Engine/World.h"
#include "Event/DreamPointerEventData.h"
#include "Event/DreamUIInputSubsystem.h"
#include "Event/DreamUIInputUser.h"

namespace DreamWorldLODTestLocal
{
	// One clipping plane is enough to put a panel completely outside one eye but inside another.
	static FDreamWorldLODView View(double CameraX = 0.0, bool bForward = true)
	{
		FDreamWorldLODView Result;
		Result.Origin = FVector(CameraX, 0.0, 0.0);
		Result.Frustum.Planes.Add(FPlane(Result.Origin, bForward ? -FVector::ForwardVector : FVector::ForwardVector));
		Result.Frustum.Init();
		return Result;
	}

	struct FPanel
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		UDreamUIManagerWorldSubsystem* Manager = nullptr;
		UDreamWorldLODSubsystem* System = nullptr;
		ADreamWorldWidgetActor* Actor = nullptr;
		UDreamWorldWidgetComponent* Host = nullptr;
		UDreamWorldWidgetUserWidget* Content = nullptr;
		FDreamWorldLODSettings Settings;

		bool Setup(FAutomationTestBase& Test)
		{
			if (!Test.TestNotNull(TEXT("game world"), World))return false;
			Manager = UDreamUIManagerWorldSubsystem::GetInstance(World);
			System = World->GetSubsystem<UDreamWorldLODSubsystem>();
			Actor = World->SpawnActor<ADreamWorldWidgetActor>();
			if (!Test.TestNotNull(TEXT("manager"), Manager) || !Test.TestNotNull(TEXT("world LOD"), System)
				|| !Test.TestNotNull(TEXT("actor"), Actor))return false;
			Host = Actor->GetWidgetComponent();
			if (!Test.TestNotNull(TEXT("host"), Host))return false;
			Host->SetDrawSize(FVector2D(80, 60));
			Host->SetWidgetClass(UDreamWorldWidgetUserWidget::StaticClass());
			Content = Cast<UDreamWorldWidgetUserWidget>(Host->GetLoadedWidget());
			if (!Test.TestNotNull(TEXT("root"), Content))return false;
			System->SetViewsForTesting({View()});
			Settings.bEnabled = true;
			Settings.BoundsPadding = 0;
			Settings.ReducedDistance = 1000;
			Settings.ReducedBelowDegrees = 0;
			Settings.SleepDelay = 0;
			return true;
		}

		void Step(double X, float Delta = 0.016f)
		{
			Actor->SetActorLocation(FVector(X, 0, 0));
			Manager->TickDreamUI(Delta);
		}

		~FPanel()
		{
			if (World)World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldLODContentTest,
	"DreamGUI.WorldLOD.ContentCadencePreservesPoseAndNotifiesBindings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldLODContentTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldLODTestLocal;
	FPanel Panel;
	if (!Panel.Setup(*this))return false;
	Panel.Step(-2000);
	TestFalse(TEXT("opt out by default"), Panel.System->HasManagedPanels());
	TestTrue(TEXT("opt out does not suppress rendering"), Panel.Content->GetRenderVisibleInHierarchy());

	const auto Field = Panel.Content->GetFieldNotificationDescriptor().GetField(Panel.Content->GetClass(), TEXT("ShowWorldSummary"));
	if (!TestTrue(TEXT("summary is bindable with FieldNotify"), Field.IsValid()))return false;
	int32 Changes = 0;
	const FDelegateHandle Handle = Panel.Content->AddFieldValueChangedDelegate(Field,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateWeakLambda(Panel.Content,
			[&Changes](UObject*, UE::FieldNotification::FFieldId) { ++Changes; }));
	// Exercise the actual manager poll loop even though this native test root has no compiled bindings.
	Panel.Manager->AddPropertyBindingUser(Panel.Content);
	Panel.Settings.ReducedRefreshInterval = 0.1f;
	Panel.Host->SetWorldLODSettings(Panel.Settings);
	Panel.Step(1100);
	TestEqual(TEXT("distance reduces"), Panel.Host->GetWorldLOD(), EDreamWorldLOD::Reduced);
	TestTrue(TEXT("show summary"), Panel.Content->ShowWorldSummary);
	TestFalse(TEXT("hide details"), Panel.Content->ShowWorldDetails);
	TestEqual(TEXT("fresh on entry"), Panel.System->GetLastFrameStats().ContentRefreshes, 1);
	Panel.Step(1000, 0.04f);
	TestEqual(TEXT("distance hysteresis retains summary"), Panel.Content->WorldLOD, EDreamWorldLOD::Reduced);
	TestEqual(TEXT("actual poll skipped"), Panel.System->GetLastFrameStats().SkippedPolls, 1);
	TestTrue(TEXT("pose still moves"), Panel.Content->GetWorldLocation().Equals(FVector(1000, 0, 0), 0.01));
	Panel.Step(1000, 0.07f);
	TestEqual(TEXT("poll resumes at interval"), Panel.System->GetLastFrameStats().SkippedPolls, 0);
	TestEqual(TEXT("content callback due"), Panel.System->GetLastFrameStats().ContentRefreshes, 1);
	Panel.Step(900);
	TestEqual(TEXT("near enough for details"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);
	TestEqual(TEXT("one announcement each way"), Changes, 2);
	Panel.Content->RemoveFieldValueChangedDelegate(Field, Handle);
	Panel.Manager->RemovePropertyBindingUser(Panel.Content);

	Panel.Settings.ReducedDistance = 0;
	Panel.Settings.ReducedBelowDegrees = 4.0f;
	Panel.Host->SetWorldLODSettings(Panel.Settings);
	Panel.Step(2000);
	TestEqual(TEXT("small angle alone reduces"), Panel.Content->WorldLOD, EDreamWorldLOD::Reduced);
	Panel.Step(500);
	TestEqual(TEXT("large angle restores"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldLODSleepTest,
	"DreamGUI.WorldLOD.SleepAndWakeRespectEveryViewAndAuthoredVisibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldLODSleepTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldLODTestLocal;
	FPanel Panel;
	if (!Panel.Setup(*this))return false;
	Panel.Settings.SleepDelay = 0.1f;
	Panel.Host->SetWorldLODSettings(Panel.Settings);
	Panel.Step(-500, 0.05f);
	TestEqual(TEXT("grace period"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);
	Panel.Step(-500, 0.06f);
	TestEqual(TEXT("all views miss"), Panel.Content->WorldLOD, EDreamWorldLOD::Sleeping);
	TestFalse(TEXT("no paint"), Panel.Content->GetRenderVisibleInHierarchy());
	TestFalse(TEXT("no layout"), Panel.Content->GetLayoutVisibleInHierarchy());
	TestFalse(TEXT("no hit"), Panel.Content->GetHitTestVisibleInHierarchy());
	TestTrue(TEXT("authored active intact"), Panel.Content->GetWidgetActive());
	TestEqual(TEXT("no content refresh"), Panel.System->GetLastFrameStats().ContentRefreshes, 0);
	Panel.System->SetViewsForTesting({View(), View(0, false)});
	Panel.Step(-500);
	TestEqual(TEXT("second view wakes immediately"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);
	TestTrue(TEXT("hit testing restored"), Panel.Content->GetHitTestVisibleInHierarchy());
	Panel.System->SetViewsForTesting({View(), View(1750)});
	Panel.Step(2000);
	TestEqual(TEXT("nearer split player wins"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);

	Panel.Settings.SleepDelay = 0;
	Panel.Settings.SleepDistance = 2000;
	Panel.Host->SetWorldLODSettings(Panel.Settings);
	Panel.Step(5000);
	TestEqual(TEXT("distance can sleep in view"), Panel.Content->WorldLOD, EDreamWorldLOD::Sleeping);
	Panel.System->SetViewsForTesting({});
	Panel.Step(5000);
	TestEqual(TEXT("no view keeps full detail"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);
	Panel.System->SetViewsForTesting({View()});
	Panel.Step(5000);
	Panel.Content->SetVisibility(EDreamWidgetVisibility::Hidden);
	Panel.Settings.bEnabled = false;
	Panel.Host->SetWorldLODSettings(Panel.Settings);
	TestFalse(TEXT("disabled leaves scheduler"), Panel.System->HasManagedPanels());
	TestTrue(TEXT("layout suppression lifted"), Panel.Content->GetLayoutVisibleInHierarchy());
	TestFalse(TEXT("authored hidden survives wake"), Panel.Content->GetRenderVisibleInHierarchy());
	TestEqual(TEXT("same root throughout"), Panel.Host->GetLoadedWidget(), static_cast<UDreamWidget*>(Panel.Content));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldLODInteractionTest,
	"DreamGUI.WorldLOD.CapturedPointerAndExplicitPriorityPreventSleep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldLODInteractionTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldLODTestLocal;
	FPanel Panel;
	if (!Panel.Setup(*this))return false;
	Panel.Host->SetWorldLODSettings(Panel.Settings);
	UDreamUIInputSubsystem* Input = UDreamUIInputSubsystem::Get(Panel.World);
	if (!TestNotNull(TEXT("input"), Input))return false;
	UDreamUIInputUser* User = Input->GetOrCreateUser(2);
	if (!TestNotNull(TEXT("another player"), User))return false;
	UDreamPointerEventData* Pointer = User->GetPointerEventData(73, true);
	if (!TestNotNull(TEXT("arbitrary pointer"), Pointer))return false;
	Pointer->bNowIsTriggerPressed = true;
	Pointer->PressWidget = Panel.Content;
	Panel.Step(-500);
	TestEqual(TEXT("held even with no hover"), Panel.System->GetLastFrameStats().InteractionPriority, 1);
	TestEqual(TEXT("capture keeps full"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);
	Pointer->PressWidget = nullptr;
	Pointer->bNowIsTriggerPressed = false;
	Pointer->bIsDragging = true;
	Pointer->DragWidget = Panel.Content;
	Panel.Step(-500);
	TestEqual(TEXT("drag keeps full"), Panel.Content->WorldLOD, EDreamWorldLOD::Full);
	Pointer->bIsDragging = false;
	Pointer->DragWidget = nullptr;
	Panel.Step(-500);
	TestEqual(TEXT("released sleeps"), Panel.Content->WorldLOD, EDreamWorldLOD::Sleeping);
	Panel.Host->SetWorldInteractionPriority(true);
	TestTrue(TEXT("external priority wakes before hit test"), Panel.Content->GetHitTestVisibleInHierarchy());
	Panel.Host->SetWorldInteractionPriority(false);
	Panel.Step(-500);
	Panel.Host->RequestWorldContentRefresh();
	Panel.Host->RequestWorldContentRefresh();
	Panel.Step(-500);
	TestEqual(TEXT("one refresh even while out of view"), Panel.System->GetLastFrameStats().ContentRefreshes, 1);
	Panel.Step(-500);
	TestEqual(TEXT("forced refresh consumed once"), Panel.Content->WorldLOD, EDreamWorldLOD::Sleeping);
	return true;
}

#endif
