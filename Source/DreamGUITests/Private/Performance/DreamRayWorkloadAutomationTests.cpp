// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Components/SceneComponent.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIManager.h"
#include "Dom/JsonObject.h"
#include "DreamScopedWorld.h"
#include "DreamUIBPLibrary.h"
#include "DreamWorldRaycastTestTypes.h"
#include "Engine/World.h"
#include "Event/DreamPointerEventData.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Lifecycle/DreamLifecycleFixtures.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace DreamRayWorkloadLocal
{
	struct FPanel
	{
		USceneComponent* Host;
		UDreamWidget* Widget;
		FVector Home;
	};

	struct FPointer
	{
		UDreamWorldSpaceRaycasterFixedRay* Ray = nullptr;
		UDreamPointerEventData* Event = nullptr;
		TArray<FDreamUIHitResult> Hits;

		bool Init(UWorld* World, int32 ID)
		{
			AActor* Actor = World->SpawnActor<AActor>();
			if (!Actor)return false;
			Ray = NewObject<UDreamWorldSpaceRaycasterFixedRay>(Actor);
			Ray->RegisterComponent();
			Ray->SetPointerID(ID);
			Ray->SetOccludeByWorld(false);
			Event = NewObject<UDreamPointerEventData>();
			Event->PointerID = ID;
			return true;
		}

		void Trace()
		{
			FVector Origin, Direction, End;
			Hits.Reset();
			Ray->Raycast(Event, Origin, Direction, End, Hits);
		}
	};

	static bool Build(UWorld* World, int32 Count, TArray<FPanel>& Panels)
	{
		const int32 Columns = FMath::CeilToInt(FMath::Sqrt(Count * 0.5));
		Panels.Reserve(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			AActor* Actor = World->SpawnActor<AActor>();
			if (!Actor)return false;
			USceneComponent* Host = NewObject<USceneComponent>(Actor);
			Actor->SetRootComponent(Host);
			Host->RegisterComponent();
			const int32 Cell = I / 2;
			const FVector Home(I % 2 == 0 ? 500.0 : 900.0, (Cell % Columns) * 240.0, (Cell / Columns) * 240.0);
			Host->SetWorldLocation(Home);
			UDreamWidget* Root = UDreamUIBPLibrary::ConstructWidget(World, TEXT("RayPanel"), nullptr);
			if (!Root)return false;
			Root->SetWidth(80.0f);
			Root->SetHeight(80.0f);
			UDreamCanvas* Canvas = Root->AddComponent<UDreamCanvas>();
			if (!Canvas)return false;
			Canvas->SetRenderMode(I % 2 ? EDreamRenderMode::WorldSpace : EDreamRenderMode::WorldSpace_DreamUI);
			if (!UDreamUIBPLibrary::AttachWidgetToSceneComponent(Root, Host))return false;
			UDreamRectBlock* Block = Root->CreateNewVisual<UDreamRectBlock>();
			if (!Block)return false;
			Block->SetRaycastTarget(true);
			Panels.Add(FPanel{Host, Root, Home});
		}
		return true;
	}

	struct FSeries
	{
		TArray<double> Samples;
		TSharedRef<FJsonObject> Distribution() const
		{
			TArray<double> Sorted = Samples;
			Sorted.Sort();
			auto Result = MakeShared<FJsonObject>();
			Result->SetNumberField(TEXT("p50"), Sorted[FMath::CeilToInt32(Sorted.Num() * 0.50) - 1]);
			Result->SetNumberField(TEXT("p95"), Sorted[FMath::CeilToInt32(Sorted.Num() * 0.95) - 1]);
			TArray<TSharedPtr<FJsonValue>> Values;
			for (double Value : Samples)Values.Add(MakeShared<FJsonValueNumber>(Value));
			Result->SetArrayField(TEXT("samples"), Values);
			return Result;
		}
	};

	struct FSample
	{
		TArray<FDreamUIHitResult> Hits[2];
	};

	static bool Measure(FAutomationTestBase& Test, const TCHAR* Name, int32 Moving, bool bIndex,
		const TArray<FPanel>& Panels, FPointer (&Pointers)[2], UDreamUIManagerWorldSubsystem* Manager,
		int32 Warmup, int32 Samples, TArray<FSample>& Reference, TArray<TSharedPtr<FJsonValue>>& Rows)
	{
		const DreamTests::Lifecycle::FScopedConsoleVariable Switch(TEXT("r.DreamUI.WorldRayIndex"), bIndex ? 1 : 0);
		for (const FPanel& Panel : Panels)Panel.Host->SetWorldLocation(Panel.Home);
		Manager->BumpHitTestGeneration();
		FSeries Times, Candidates, Visuals, Tested, Builds, Reuses, Refits, Moved;
		double FirstMs = 0.0;
		for (int32 Step = 0; Step < Warmup + Samples; ++Step)
		{
			// One percent moving in the sparse case. The first target moves completely
			// outside the beam every other step, so stale bounds cannot pass unnoticed.
			for (int32 I = 0; I < Moving; ++I)
			{
				const double Y = I == 0 && Step % 2 ? 100.0 : 0.0;
				Panels[I].Host->SetWorldLocation(Panels[I].Home + FVector((Step % 16) + 1.0, Y, 0.0));
			}
			const int32 Cell = 1 + (Step * 37) % (Panels.Num() / 2 - 1);
			const FVector& Aim = Panels[2 * Cell].Home;
			Pointers[1].Ray->Origin = FVector(0.0, Aim.Y, Aim.Z);

			const uint64 Start = FPlatformTime::Cycles64();
			Pointers[0].Trace();
			Pointers[1].Trace();
			const double Elapsed = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start);
			if (Step == 0)FirstMs = Elapsed;

			const bool bNearMovedOff = Moving > 0 && Step % 2;
			if (Pointers[0].Hits.Num() != (bNearMovedOff ? 1 : 2) || Pointers[1].Hits.Num() != 2
				|| Pointers[0].Hits[0].Widget.Get() != Panels[bNearMovedOff ? 1 : 0].Widget
				|| Pointers[1].Hits[0].Widget.Get() != Panels[2 * Cell].Widget)
			{
				Test.AddError(FString::Printf(TEXT("%s step %d index %d: unexpected hits %d/%d"), Name, Step,
					bIndex ? 1 : 0, Pointers[0].Hits.Num(), Pointers[1].Hits.Num()));
				return false;
			}
			for (int32 Hand = 0; Hand < 2; ++Hand)
			{
				auto& Expected = Reference[Step].Hits[Hand];
				const auto& Actual = Pointers[Hand].Hits;
				if (!bIndex)
				{
					Expected = Actual;
					continue;
				}
				if (Expected.Num() != Actual.Num())
				{
					Test.AddError(FString::Printf(TEXT("%s step %d pointer %d hit count differs from the scan"), Name, Step, Hand));
					return false;
				}
				for (int32 I = 0; I < Actual.Num(); ++I)
				{
					if (Expected[I].Widget != Actual[I].Widget || Expected[I].Distance != Actual[I].Distance)
					{
						Test.AddError(FString::Printf(TEXT("%s step %d pointer %d hit %d differs from the scan"), Name, Step, Hand, I));
						return false;
					}
				}
			}

			const auto& A = Pointers[0].Ray->GetLastRaycastStats();
			const auto& B = Pointers[1].Ray->GetLastRaycastStats();
			if (bIndex && (B.IndexReuses != 1 || A.IndexBuilds + B.IndexBuilds > 1
				|| A.CandidateRoots > 2 || B.CandidateRoots > 2))
			{
				Test.AddError(FString::Printf(TEXT("%s step %d did not share or prune the index"), Name, Step));
				return false;
			}
			if (Step < Warmup)continue;
			if (bIndex && Moving < Panels.Num() && (A.IndexBuilds || A.RootsRefit != Moving))
			{
				Test.AddError(FString::Printf(TEXT("%s step %d expected %d refitted roots, got %d and %d builds"),
					Name, Step, Moving, A.RootsRefit, A.IndexBuilds));
				return false;
			}
			Times.Samples.Add(Elapsed);
			Candidates.Samples.Add(A.CandidateRoots + B.CandidateRoots);
			Visuals.Samples.Add(A.CandidateVisuals + B.CandidateVisuals);
			Tested.Samples.Add(A.BoundsTested + B.BoundsTested);
			Builds.Samples.Add(A.IndexBuilds + B.IndexBuilds);
			Reuses.Samples.Add(A.IndexReuses + B.IndexReuses);
			Refits.Samples.Add(A.IndexRefits + B.IndexRefits);
			Moved.Samples.Add(A.RootsRefit + B.RootsRefit);
		}
		const auto Total = Times.Distribution();
		const auto RootCounts = Candidates.Distribution();
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("scenario"), Name);
		Row->SetBoolField(TEXT("indexEnabled"), bIndex);
		Row->SetNumberField(TEXT("movingPanels"), Moving);
		Row->SetNumberField(TEXT("firstQueryPairMs"), FirstMs);
		Row->SetObjectField(TEXT("totalMs"), Total);
		Row->SetObjectField(TEXT("candidateRoots"), RootCounts);
		Row->SetObjectField(TEXT("candidateVisuals"), Visuals.Distribution());
		Row->SetObjectField(TEXT("boundsTested"), Tested.Distribution());
		Row->SetObjectField(TEXT("indexBuilds"), Builds.Distribution());
		Row->SetObjectField(TEXT("indexReuses"), Reuses.Distribution());
		Row->SetObjectField(TEXT("indexRefits"), Refits.Distribution());
		Row->SetObjectField(TEXT("rootsRefit"), Moved.Distribution());
		Rows.Add(MakeShared<FJsonValueObject>(Row));
		Test.AddInfo(FString::Printf(TEXT("WorldRay %d %s index %d two rays p50 %.4f ms p95 %.4f ms median roots %.0f"),
			Panels.Num(), Name, bIndex ? 1 : 0, Total->GetNumberField(TEXT("p50")), Total->GetNumberField(TEXT("p95")),
			RootCounts->GetNumberField(TEXT("p50"))));
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRayWorkloadTest,
	"DreamGUI.Performance.WorldRayWorkload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)

bool FDreamRayWorkloadTest::RunTest(const FString& Parameters)
{
	using namespace DreamRayWorkloadLocal;
	int32 Count = 100, Samples = 30, Warmup = 5;
	FParse::Value(FCommandLine::Get(), TEXT("DreamWorldPanels="), Count);
	FParse::Value(FCommandLine::Get(), TEXT("DreamWorldSamples="), Samples);
	FParse::Value(FCommandLine::Get(), TEXT("DreamWorldWarmup="), Warmup);
	if (!TestTrue(TEXT("Panel count"), Count == 100 || Count == 500 || Count == 1000 || Count == 3000)
		|| !TestTrue(TEXT("Measured samples"), Samples >= 1 && Samples <= 600)
		|| !TestTrue(TEXT("Warmup samples"), Warmup >= 1 && Warmup <= 120))return false;

	DreamTests::FScopedGameWorld Scope;
	if (!TestNotNull(TEXT("Game world"), Scope.World))return false;
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Scope.World);
	FPointer Pointers[2];
	TArray<FPanel> Panels;
	if (!TestNotNull(TEXT("Manager"), Manager)
		|| !TestTrue(TEXT("Two world pointers"), Pointers[0].Init(Scope.World, 0) && Pointers[1].Init(Scope.World, 1))
		|| !TestTrue(TEXT("A grid of live world canvases"), Build(Scope.World, Count, Panels)))return false;
	TArray<TSharedPtr<FJsonValue>> Rows;
	TArray<FSample> Reference;
	Reference.SetNum(Warmup + Samples);
	for (int32 Moving : {0, Count / 100, Count})
	{
		const TCHAR* Name = Moving == 0 ? TEXT("Static") : Moving == Count ? TEXT("BulkMoving") : TEXT("Moving");
		for (bool bIndex : {false, true})
		{
			if (!Measure(*this, Name, Moving, bIndex, Panels, Pointers, Manager, Warmup, Samples, Reference, Rows))return false;
		}
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("panels"), Count);
	Report->SetNumberField(TEXT("samplesPerCase"), Samples);
	Report->SetNumberField(TEXT("warmupPerCase"), Warmup);
	Report->SetNumberField(TEXT("pointers"), 2);
	Report->SetBoolField(TEXT("identicalHits"), true);
	Report->SetBoolField(TEXT("includesSceneRendering"), false);
	Report->SetStringField(TEXT("scope"), TEXT("Game thread, two fixed world rays, exact UI hits. No pose writes, physics, rendering or display."));
	Report->SetStringField(TEXT("fixture"), TEXT("Two depth layers of RectBlock panels, one fixed beam and one sweeping. Both world render modes. Counts are sums per ray pair."));
	Report->SetStringField(TEXT("percentile"), TEXT("nearest rank"));
	Report->SetArrayField(TEXT("cases"), Rows);
	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	if (!TestTrue(TEXT("serialize ray report"), FJsonSerializer::Serialize(Report, Writer)))return false;
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests/Perf"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Path = FPaths::Combine(Directory, FString::Printf(TEXT("WorldRay-%d.json"), Count));
	return TestTrue(TEXT("write ray report to ") + Path,
		FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
}

#endif
