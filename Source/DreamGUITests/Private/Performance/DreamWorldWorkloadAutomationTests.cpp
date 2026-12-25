// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "DreamScopedWorld.h"
#include "DreamWorldWorkloadWidget.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamWorldLOD.h"
#include "Core/DreamWorldWidgetActor.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Dom/JsonObject.h"
#include "Editor/DreamUITextStructureTestFixtures.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace DreamWorldWorkloadLocal
{
	// Synchronous game thread samples. A fixed perspective frustum avoids dependence on editor
	// focus, viewport resolution, camera input or a map. No scene is rendered or read back.
	constexpr float StepSeconds = 1.0f / 60.0f;

	struct FPanel
	{
		ADreamWorldWidgetActor* Actor;
		UDreamWorldWidgetComponent* Host;
		UDreamWorldWorkloadWidget* Content;
		FVector Home;
	};

	enum class EWork : uint8 { Static, Dynamic, Moving, Offscreen };

	struct FCase
	{
		const TCHAR* Name;
		EWork Work;
	};

	static FDreamWorldLODView MakeView()
	{
		FDreamWorldLODView View;
		// 90 degrees horizontally and vertically, looking along X from the origin.
		for (const double Sign : {-1.0, 1.0})
		{
			View.Frustum.Planes.Add(FPlane(View.Origin, FVector(-1, Sign, 0).GetSafeNormal()));
			View.Frustum.Planes.Add(FPlane(View.Origin, FVector(-1, 0, Sign).GetSafeNormal()));
		}
		View.Frustum.Init();
		return View;
	}

	static bool BuildPanels(FAutomationTestBase& Test, UWorld* World, UClass* WidgetClass, int32 Count, TArray<FPanel>& Panels)
	{
		const int32 Columns = FMath::CeilToInt(FMath::Sqrt(static_cast<double>(Count / 2)));
		Panels.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			ADreamWorldWidgetActor* Actor = World->SpawnActor<ADreamWorldWidgetActor>();
			UDreamWorldWidgetComponent* Host = Actor ? Actor->GetWidgetComponent() : nullptr;
			if (!Host)
			{
				Test.AddError(FString::Printf(TEXT("No host for panel %d"), Index));
				return false;
			}
			// Two identical grids. Exactly half the panels qualify for reduced content.
			const int32 Cell = Index / 2;
			const double Center = (Columns - 1) * 0.5;
			const FVector Home(Index % 2 == 0 ? 900.0 : 3200.0,
				(Cell % Columns - Center) * 32.0, (Cell / Columns - Center) * 16.0);
			Actor->SetActorLocation(Home);
			Host->SetDrawSize(FVector2D(24, 12));
			Host->SetWidgetClass(WidgetClass);
			UDreamWorldWorkloadWidget* Content = Cast<UDreamWorldWorkloadWidget>(Host->GetLoadedWidget());
			if (!Content || !Host->GetLoadedCanvas() || !Content->HasPolledPropertyBindings())
			{
				Test.AddError(FString::Printf(TEXT("Panel %d has no live canvas or polled opacity binding"), Index));
				return false;
			}
			Panels.Add(FPanel{Actor, Host, Content, Home});
		}
		return Test.TestEqual(TEXT("both .dui visibility bindings subscribed to native fields"),
			Panels[0].Content->GetBindingCounts().Subscribed, 2);
	}

	struct FTimings
	{
		TArray<double> Update;
		TArray<double> Submit;
		TArray<double> Total;
		int32 SkippedPolls = 0;
		int32 ContentRefreshes = 0;

		static TSharedRef<FJsonObject> Distribution(const TArray<double>& Values)
		{
			TArray<double> Sorted = Values;
			Sorted.Sort();
			TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
			Result->SetNumberField(TEXT("p50"), Sorted[FMath::CeilToInt32(Sorted.Num() * 0.50) - 1]);
			Result->SetNumberField(TEXT("p95"), Sorted[FMath::CeilToInt32(Sorted.Num() * 0.95) - 1]);
			TArray<TSharedPtr<FJsonValue>> Samples;
			for (double Value : Values)Samples.Add(MakeShared<FJsonValueNumber>(Value));
			Result->SetArrayField(TEXT("samples"), Samples);
			return Result;
		}
	};

	static TSharedPtr<FJsonObject> Measure(FAutomationTestBase& Test, const FCase& Scenario, bool bEnabled,
		const TArray<FPanel>& Panels, UDreamUIManagerWorldSubsystem* Manager, UDreamWorldLODSubsystem* System,
		int32 Warmup, int32 Samples)
	{
		FDreamWorldLODSettings Settings;
		Settings.bEnabled = bEnabled;
		Settings.ReducedDistance = 1600.0f;
		Settings.ReducedBelowDegrees = 0.0f;
		Settings.ReducedRefreshInterval = 0.1f;
		Settings.SleepDelay = 0.0f;
		const bool bOffscreen = Scenario.Work == EWork::Offscreen;
		for (const FPanel& Panel : Panels)
		{
			Panel.Host->SetWorldLODSettings(Settings);
			Panel.Actor->SetActorLocation(bOffscreen ? -Panel.Home : Panel.Home);
			Panel.Content->SampleOpacity = 1.0f;
		}

		FTimings Timings;
		Timings.Update.Reserve(Samples);
		Timings.Submit.Reserve(Samples);
		Timings.Total.Reserve(Samples);
		for (int32 Step = 0; Step < Warmup + Samples; ++Step)
		{
			if (Step == Warmup)
			{
				for (const FPanel& Panel : Panels)Panel.Content->GetterCalls = 0;
			}
			const double Start = FPlatformTime::Seconds();
			if (Scenario.Work == EWork::Moving)
			{
				const FVector Offset(0, Step % 16, 0);
				for (const FPanel& Panel : Panels)Panel.Actor->SetActorLocation(Panel.Home + Offset);
			}
			if (Scenario.Work == EWork::Dynamic || bOffscreen)
			{
				const float Value = 0.2f + 0.01f * (Step % 71);
				for (const FPanel& Panel : Panels)Panel.Content->SampleOpacity = Value;
			}
			Manager->TickDreamUI(StepSeconds);
			const double Updated = FPlatformTime::Seconds();
			Manager->SubmitCanvasDrawCall();
			const double Submitted = FPlatformTime::Seconds();
			if (Step >= Warmup)
			{
				Timings.Update.Add((Updated - Start) * 1000.0);
				Timings.Submit.Add((Submitted - Updated) * 1000.0);
				Timings.Total.Add((Submitted - Start) * 1000.0);
				const FDreamWorldLODStats Stats = System->GetLastFrameStats();
				Timings.SkippedPolls += Stats.SkippedPolls;
				Timings.ContentRefreshes += Stats.ContentRefreshes;
			}
		}

		const FDreamWorldLODStats End = System->GetLastFrameStats();
		const int32 Count = Panels.Num();
		const int32 ExpectedReduced = bEnabled && !bOffscreen ? Count / 2 : 0;
		const int32 ExpectedSleeping = bEnabled && bOffscreen ? Count : 0;
		int32 GetterCalls = 0;
		int32 DrawCalls = 0;
		int32 VisibleRoots = 0;
		for (const FPanel& Panel : Panels)
		{
			GetterCalls += Panel.Content->GetterCalls;
			DrawCalls += Panel.Host->GetLoadedCanvas()->GetDrawCallCount();
			if (Panel.Content->GetRenderVisibleInHierarchy())++VisibleRoots;
		}
		// A missing binding or a scene that accidentally never sleeps should fail independently of speed.
		const FString Label = FString::Printf(TEXT("%s LOD %s"), Scenario.Name, bEnabled ? TEXT("on") : TEXT("off"));
		Test.TestEqual(Label + TEXT(" getter and skip accounting"), GetterCalls + Timings.SkippedPolls, Count * Samples);
		Test.TestEqual(Label + TEXT(" visible root count"), VisibleRoots, Count - ExpectedSleeping);
		Test.TestEqual(Label + TEXT(" reduced count"), End.Reduced, ExpectedReduced);
		Test.TestEqual(Label + TEXT(" sleep count"), End.Sleeping, ExpectedSleeping);
		if (ExpectedSleeping > 0)Test.TestEqual(Label + TEXT(" no dormant polls"), GetterCalls, 0);
		if (ExpectedReduced > 0 && Samples >= 2)Test.TestTrue(Label + TEXT(" some polls saved"), Timings.SkippedPolls > 0);
		const UDreamWidget* Summary = Panels[1].Content->GetWidgetFromName(TEXT("SummaryBlock"));
		const UDreamWidget* Detail = Panels[1].Content->GetWidgetFromName(TEXT("DetailBlock"));
		if (Test.TestNotNull(TEXT("compiled summary"), Summary) && Test.TestNotNull(TEXT("compiled detail"), Detail))
		{
			Test.TestEqual(Label + TEXT(" live summary binding"), Summary->GetShown(), ExpectedReduced > 0);
			Test.TestEqual(Label + TEXT(" live detail binding"), Detail->GetShown(), !bEnabled);
		}

		TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("scenario"), Scenario.Name);
		Row->SetBoolField(TEXT("lodEnabled"), bEnabled);
		Row->SetNumberField(TEXT("full"), Count - End.Reduced - End.Sleeping);
		Row->SetNumberField(TEXT("reduced"), End.Reduced);
		Row->SetNumberField(TEXT("sleeping"), End.Sleeping);
		Row->SetNumberField(TEXT("renderVisibleRoots"), VisibleRoots);
		Row->SetNumberField(TEXT("canvasDrawCallsAtEnd"), DrawCalls);
		Row->SetNumberField(TEXT("getterCalls"), GetterCalls);
		Row->SetNumberField(TEXT("skippedPolls"), Timings.SkippedPolls);
		Row->SetNumberField(TEXT("managedContentRefreshes"), Timings.ContentRefreshes);
		Row->SetObjectField(TEXT("updateMs"), FTimings::Distribution(Timings.Update));
		Row->SetObjectField(TEXT("submitMs"), FTimings::Distribution(Timings.Submit));
		const TSharedRef<FJsonObject> Total = FTimings::Distribution(Timings.Total);
		Row->SetObjectField(TEXT("totalMs"), Total);
		Test.AddInfo(FString::Printf(TEXT("WorldLOD %d %s GT update + submit p50 %.4f ms p95 %.4f ms getters %d skipped %d sleeping %d"),
			Count, *Label, Total->GetNumberField(TEXT("p50")), Total->GetNumberField(TEXT("p95")),
			GetterCalls, Timings.SkippedPolls, End.Sleeping));
		return Row;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldWorkloadTest,
	"DreamGUI.Performance.WorldLOD.ManagedPanelsReportUpdateCosts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)

bool FDreamWorldWorkloadTest::RunTest(const FString& Parameters)
{
	using namespace DreamWorldWorkloadLocal;
	int32 Count = 100;
	int32 Samples = 30;
	int32 Warmup = 5;
	FParse::Value(FCommandLine::Get(), TEXT("DreamWorldPanels="), Count);
	FParse::Value(FCommandLine::Get(), TEXT("DreamWorldSamples="), Samples);
	FParse::Value(FCommandLine::Get(), TEXT("DreamWorldWarmup="), Warmup);
	if (!TestTrue(TEXT("DreamWorldPanels must be 100, 500, 1000 or 3000"), Count == 100 || Count == 500 || Count == 1000 || Count == 3000)
		|| !TestTrue(TEXT("DreamWorldSamples must be in 1..600"), Samples >= 1 && Samples <= 600)
		|| !TestTrue(TEXT("DreamWorldWarmup must be in 1..120"), Warmup >= 1 && Warmup <= 120))return false;

	const FString Name = TEXT("BP_WorldWorkload_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	DreamUITextStructureFixtures::FScopedDuiFile File(*(Name + TEXT(".dui")));
	if (!TestTrue(TEXT("write the temporary panel source"), File.Write({
		FString::Printf(TEXT("class /Temp/DreamGUITests/%s"), *Name),
		TEXT("Widget Root {"),
		TEXT("    AnchorData.AnchorMin = (0, 0)"),
		TEXT("    AnchorData.AnchorMax = (1, 1)"),
		TEXT("    AnchorData.SizeDelta = (0, 0)"),
		TEXT("    RenderOpacity <- ReadPanelOpacity()"),
		TEXT("    RectBlock DetailBlock {"),
		TEXT("        AnchorData.SizeDelta = (24, 12)"),
		TEXT("        Shown <- ShowWorldDetails"),
		TEXT("    }"),
		TEXT("    RectBlock SummaryBlock {"),
		TEXT("        AnchorData.SizeDelta = (12, 4)"),
		TEXT("        Shown <- ShowWorldSummary"),
		TEXT("    }"),
		TEXT("}")})))return false;

	DreamUITextStructureFixtures::FScopedTextBlueprint Scoped(*Name, File.FilePath, false, UDreamWorldWorkloadWidget::StaticClass());
	if (!TestNotNull(TEXT("workload blueprint"), Scoped.Blueprint)
		|| !TestEqual(TEXT("panel compiles"), Scoped.CompileErrors, 0)
		|| !TestNotNull(TEXT("panel class"), Scoped.Blueprint->GeneratedClass.Get()))return false;
	DreamTests::FScopedGameWorld Stage;
	if (!TestNotNull(TEXT("workload world"), Stage.World))return false;
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Stage.World);
	auto* System = Stage.World->GetSubsystem<UDreamWorldLODSubsystem>();
	if (!TestNotNull(TEXT("UI manager"), Manager) || !TestNotNull(TEXT("LOD manager"), System))return false;
	System->SetViewsForTesting({MakeView()});
	TArray<FPanel> Panels;
	if (!BuildPanels(*this, Stage.World, Scoped.Blueprint->GeneratedClass.Get(), Count, Panels))return false;

	const FCase Cases[] = {
		{TEXT("Static"), EWork::Static},
		{TEXT("Dynamic"), EWork::Dynamic},
		{TEXT("Moving"), EWork::Moving},
		{TEXT("Offscreen"), EWork::Offscreen},
	};
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (const FCase& Scenario : Cases)
	{
		for (const bool bManaged : {false, true})
		{
			Rows.Add(MakeShared<FJsonValueObject>(Measure(*this, Scenario, bManaged, Panels, Manager, System, Warmup, Samples)));
		}
	}
	const TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("panels"), Count);
	Report->SetNumberField(TEXT("samplesPerCase"), Samples);
	Report->SetNumberField(TEXT("warmupPerCase"), Warmup);
	Report->SetNumberField(TEXT("deltaSeconds"), StepSeconds);
	Report->SetBoolField(TEXT("includesSceneRendering"), false);
	Report->SetStringField(TEXT("scope"), TEXT("GT source/pose changes + TickDreamUI + SubmitCanvasDrawCall. No viewport, scene draw, GPU wait or presentation."));
	Report->SetStringField(TEXT("fixture"), TEXT("One 90 degree test frustum, equal near/far grids. One opacity poll per panel even when static. Dynamic and Offscreen vary opacity. Moving translates every actor."));
	Report->SetStringField(TEXT("percentile"), TEXT("nearest rank"));
	Report->SetArrayField(TEXT("cases"), Rows);
	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	if (!TestTrue(TEXT("serialize workload report"), FJsonSerializer::Serialize(Report, Writer)))return false;
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests/Perf"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Path = FPaths::Combine(Directory, FString::Printf(TEXT("WorldLOD-%d.json"), Count));
	return TestTrue(TEXT("write workload report to ") + Path,
		FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
}

#endif
