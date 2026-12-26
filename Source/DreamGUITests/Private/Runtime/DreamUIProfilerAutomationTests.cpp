// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamTexture.h"
#include "Core/Components/DreamVisualEmpty.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIClipMask.h"
#include "Core/DreamUIDrawCall.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamUIProfiler.h"
#include "Dom/JsonObject.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "RHIGlobals.h"
#include "DreamWorldRaycastTestTypes.h"
#include "DreamInputPipelineTestTypes.h"
#include "DreamViewModelRuntimeTestTypes.h"
#include "Editor/DreamUITextStructureTestFixtures.h"
#include "Window/DreamUIWidgetInspector.h"
#include "Event/DreamUIInspector.h"
#include "Event/DreamUIInputSubsystem.h"
#include "Event/DreamUIInputUser.h"
#include "Event/InputModule/DreamPointerInputModule.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Event/DreamPointerEventData.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Lifecycle/DreamLifecycleFixtures.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "Misc/StringOutputDevice.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Utils/DreamUIUtils.h"

namespace DreamProfilerTestLocal
{
	using FProfiler = FDreamUIProfiler;

	struct FStage
	{
		DreamTests::Lifecycle::FScopedWorld Scope{ EWorldType::Game };
		UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Scope.World);

		UDreamWidget* Widget(const TCHAR* Name, UDreamWidget* Parent = nullptr)
		{
			auto* Result = NewObject<UDreamWidget>(Scope.World, NAME_None, RF_Transient);
			Result->SetDisplayName(Name);
			Result->SetWidth(Parent ? 40.f : 400.f);
			Result->SetHeight(Parent ? 20.f : 300.f);
			Result->OnRegister();
			if (Parent) Result->TrySetParent(Parent, false);
			return Result;
		}

		void Frame(float Delta = 0.016f) const
		{
			Manager->Tick(Delta);
			Manager->SubmitCanvasDrawCall();
		}
	};

	struct FCapture
	{
		~FCapture()
		{
			FProfiler::Stop();
			FProfiler::Clear();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerHistoryTest,
	"DreamGUI.Profiler.OnlySelectedWorldPublishesAndFreezesOnLongFrames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerHistoryTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Other;
	if (!TestNotNull(TEXT("An unrelated manager"), Other.Manager)) return false;
	const auto& History = FProfiler::GetHistory();
	{
		FStage Stage;
		if (!TestNotNull(TEXT("Selected manager"), Stage.Manager)) return false;
		TestFalse(TEXT("Reject an absent world"), FProfiler::Start(nullptr));
		if (!TestTrue(TEXT("Attach"), FProfiler::Start(Stage.Scope.World, 2, 40.0))) return false;
		Other.Frame(0.100f);
		TestTrue(TEXT("No frames from another world"), History.IsEmpty() && FProfiler::IsRecording());
		Stage.Manager->Tick(0.010f);
		TestTrue(TEXT("Wait for draw list"), History.IsEmpty());
		Stage.Manager->SubmitCanvasDrawCall();
		Stage.Manager->SubmitCanvasDrawCall();
		if (!TestEqual(TEXT("Duplicate submit adds nothing"), History.Num(), 1)) return false;
		const auto Pinned = History[0];
		Stage.Frame(0.020f);
		Stage.Manager->Tick(0.060f);
		Stage.Frame(0.010f); // A short second tick must not hide the long one before this submission.
		if (!TestEqual(TEXT("Bounded history"), History.Num(), 2)) return false;
		TestTrue(TEXT("Oldest first"), History[0]->DeltaMs < History[1]->DeltaMs);
		TestTrue(TEXT("Largest delta survived both ticks"), FMath::IsNearlyEqual(History[1]->DeltaMs, 60.0, 0.001));
		TestTrue(TEXT("Pinned snapshot survives eviction"), FMath::IsNearlyEqual(Pinned->DeltaMs, 10.0, 0.001));
		TestTrue(TEXT("Trigger frame retained"), FProfiler::IsFrozen() && FProfiler::IsPaused() && !FProfiler::IsRecording());
		const auto Trigger = History.Last();
		Stage.Frame();
		TestTrue(TEXT("Freeze leaves evidence untouched"), Trigger == History.Last());
		FProfiler::SetFreezeMs(0);
		FProfiler::Resume();
		Stage.Frame(0.100f);
		TestTrue(TEXT("Disabled threshold"), FProfiler::IsRecording() && Trigger != History.Last());
		FProfiler::Pause();
		TestTrue(TEXT("Manual pause differs from a trigger"), FProfiler::IsPaused() && !FProfiler::IsFrozen());
		FProfiler::Resume();
	}
	TestTrue(TEXT("Teardown detaches, keeps history"), !FProfiler::GetWorld() && !FProfiler::IsRecording() && History.Num() == 2);
	FProfiler::Clear();
	TestTrue(TEXT("Explicit clear"), History.IsEmpty());
	FString EmptyPath;
	TestFalse(TEXT("No empty archive"), FProfiler::ExportJson(EmptyPath));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerCanvasTest,
	"DreamGUI.Profiler.LiveCanvasCapturesCostsBoundsBatchBreaksAndUtf8Json",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerCanvasTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	if (!TestNotNull(TEXT("Manager"), Stage.Manager)) return false;
	auto* Root = Stage.Widget(TEXT("ProfileCanvas"));
	auto* Canvas = Root->AddComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("Canvas"), Canvas)) return false;
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace);
	auto* First = Stage.Widget(TEXT("A \"蓝\""), Root);
	auto* Second = Stage.Widget(TEXT("B"), Root);
	First->SetAnchoredPosition(FVector2D(-60, 0));
	Second->SetAnchoredPosition(FVector2D(60, 0));
	for (auto* Block : {First, Second})
	{
		auto* Visual = Block->CreateNewVisual<UDreamTexture>();
		if (!TestNotNull(TEXT("A drawable visual"), Visual)) return false;
		Visual->SetTexture(FDreamUIUtils::GetDefaultWhiteTexture());
		Visual->SetBlendMode(Block == First ? EDreamUIBlendMode::Alpha : EDreamUIBlendMode::Additive);
	}
	Stage.Frame();
	Stage.Frame();
	if (!TestTrue(TEXT("Start collecting"), FProfiler::Start(Stage.Scope.World))) return false;
	First->SetWidth(52.f);
	// Force an actual rebuild after capture starts so the worker can report the terminal decision.
	First->MarkCanvasUpdate(true);
	UDreamWidget::MarkLayoutForRebuild(First, EDreamLayoutInvalidation::Measure);
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestEqual(TEXT("One snapshot"), History.Num(), 1)) return false;
	const auto Snapshot = History.Last();
	const auto* Row = Snapshot->Widgets.FindByPredicate([First](const auto& Item) { return Item.Widget.Get() == First; });
	if (!TestNotNull(TEXT("Actual widget found"), Row) || !TestTrue(TEXT("Canvas link"), Snapshot->Canvases.IsValidIndex(Row->CanvasIndex))) return false;
	const auto& Surface = Snapshot->Canvases[Row->CanvasIndex];
	TestTrue(TEXT("Time from actual manager work"), Snapshot->TickMs > 0 && Snapshot->SubmitMs > 0 && Snapshot->CanvasMs >= Surface.UpdateMs);
	TestTrue(TEXT("Widget inclusive time"), Row->CpuMs > 0 && Row->CpuMs == Row->VisualMs + Row->LayoutMs);
	TestTrue(TEXT("Layout reason and passes"), Row->DirtyCount > 0 && Row->DirtyReasons.Contains(TEXT("Measure")) && Snapshot->LayoutPasses > 0);
	TestTrue(TEXT("Setter captured at the notification"), Row->DirtySources.Contains(TEXT("Width")));
	TestTrue(TEXT("Canvas-space size and placement"), (Row->Max - Row->Min).Equals(FVector2D(52, 20), 0.01) && Row->Max.X < Surface.Size.X * 0.5);
	TestEqual(TEXT("Retained draw list"), Surface.BatchCount, Canvas->GetCurrentDrawCalls().Num());
	TestTrue(TEXT("Geometry attributed"), Row->Vertices > 0 && Row->Triangles > 0 && Surface.Vertices > Row->Vertices);
	TestTrue(TEXT("Worker reported actual search stop"), Snapshot->Batches.ContainsByPredicate([](const auto& Draw)
	{
		return Draw.DrawIndex > 0 && !Draw.SearchStop.IsEmpty();
	}));
	TestTrue(TEXT("Blend incompatibility observed"), Snapshot->Batches.ContainsByPredicate([](const auto& Draw)
	{
		return Draw.BreakReason.Contains(TEXT("Blend")) && !Draw.WidgetIndices.IsEmpty();
	}));

	Stage.Frame();
	FProfiler::Stop();
	FString Path;
	if (!TestTrue(TEXT("Export one pinned frame"), FProfiler::ExportFrameJson(*Snapshot, Path))) return false;
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*Path); };
	FString Body;
	if (!TestTrue(TEXT("Read archive"), FFileHelper::LoadFileToString(Body, *Path))) return false;
	TSharedPtr<FJsonObject> Json;
	if (!TestTrue(TEXT("JSON parses"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json) && Json.IsValid())) return false;
	const auto& Frames = Json->GetArrayField(TEXT("frames"));
	if (!TestEqual(TEXT("Exactly the selected frame"), Frames.Num(), 1)) return false;
	TestTrue(TEXT("Snapshot overhead exported separately"), FMath::IsNearlyEqual(
		Frames[0]->AsObject()->GetNumberField(TEXT("captureMs")), Snapshot->CaptureMs, 1.e-6));
	TestTrue(TEXT("Payload size exported"), Frames[0]->AsObject()->GetNumberField(TEXT("storageBytes")) == double(Snapshot->StorageBytes));
	const auto& Process = Frames[0]->AsObject()->GetObjectField(TEXT("process"));
	if (!TestTrue(TEXT("Process context exported"), Process.IsValid())) return false;
	TestTrue(TEXT("Recorded uploads survive export"), Process->GetNumberField(TEXT("uploadedBytes")) == double(Snapshot->Process.UploadedBytes));
	if (!Snapshot->Process.AppGpuMs.IsSet())
	{
		TestTrue(TEXT("Unavailable application GPU time is null"), Process->HasTypedField<EJson::Null>(TEXT("appGpuMs")));
	}
	const auto& Widgets = Frames[0]->AsObject()->GetArrayField(TEXT("widgets"));
	TestTrue(TEXT("UTF-8 name and quotes survive export"), Widgets.ContainsByPredicate([First](const auto& Value)
	{
		return Value->AsObject()->GetStringField(TEXT("name")) == First->GetDisplayName();
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerMaskTest,
	"DreamGUI.Profiler.RealMaskAndMaterialChangesExplainAdjacentBatches",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerMaskTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	if (!TestNotNull(TEXT("Manager"), Stage.Manager)) return false;
	auto* Root = Stage.Widget(TEXT("Masks"));
	auto* Canvas = Root->AddComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("Canvas"), Canvas)) return false;
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace);
	UDreamTexture* LastVisual = nullptr;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		auto* Clipper = Stage.Widget(TEXT("Clipper"), Root);
		Clipper->SetClipping(EDreamWidgetClipping::ClipToBounds);
		FDreamClipMask Mask;
		Mask.Source = EDreamClipMaskSource::Texture;
		Mask.Texture = UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8);
		Clipper->SetClipMask(Mask);
		auto* Child = Stage.Widget(TEXT("Content"), Clipper);
		LastVisual = Child->CreateNewVisual<UDreamTexture>();
		if (!TestNotNull(TEXT("Masked visual"), LastVisual)) return false;
		LastVisual->SetTexture(FDreamUIUtils::GetDefaultWhiteTexture());
	}
	if (!TestTrue(TEXT("Start"), FProfiler::Start(Stage.Scope.World))) return false;
	Stage.Frame();
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestTrue(TEXT("Frames recorded"), !History.IsEmpty())) return false;
	const auto Before = History.Last();
	TestTrue(TEXT("Conflicting textures named at slot zero"), Before->Batches.ContainsByPredicate([](const auto& Batch)
	{
		return Batch.Masks.StartsWith(TEXT("0=")) && Batch.BreakReason.Contains(TEXT("mask slot"));
	}));
	LastVisual->SetOverrideMaterial(UMaterial::GetDefaultMaterial(MD_UI));
	Stage.Frame();
	Stage.Frame();
	TestTrue(TEXT("New material introduces a material boundary"), History.Last()->Batches.ContainsByPredicate([](const auto& Batch)
	{
		return Batch.BreakReason.Contains(TEXT("Material")) && !Batch.Material.IsEmpty();
	}));
	TestFalse(TEXT("Previous frame remains unchanged"), Before->Batches.ContainsByPredicate([](const auto& Batch)
	{
		return Batch.BreakReason.Contains(TEXT("Material"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerHitsTest,
	"DreamGUI.Profiler.RayIntersectionsAreBoundedAndLinkedToWidgets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerHitsTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	if (!TestNotNull(TEXT("Manager"), Stage.Manager)) return false;
	auto* Root = Stage.Widget(TEXT("RayPanel"));
	auto* Canvas = Root->AddComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("Canvas"), Canvas)) return false;
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace);
	auto* Target = Stage.Widget(TEXT("HitTarget"), Root);
	if (!TestNotNull(TEXT("Raycast visual"), Target->CreateNewVisual<UDreamVisualEmpty>())) return false;
	Stage.Frame();
	auto* Owner = Stage.Scope.World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Pointer owner"), Owner)) return false;
	auto* Ray = NewObject<UDreamWorldSpaceRaycasterFixedRay>(Owner);
	Ray->RegisterComponent();
	if (!TestTrue(TEXT("Start recording"), FProfiler::Start(Stage.Scope.World))) return false;
	const FVector At = Target->GetWorldLocation();
	const FVector Offset(100, 0, 0);
	TArray<FDreamUIHitResult> Hits;
	for (int32 Index = 0; Index < 513; ++Index)
	{
		Hits.Reset();
		Ray->RaycastUIAlongRay(Canvas, At - Offset, At + Offset, Hits);
	}
	if (!TestEqual(TEXT("The real ray still hits once"), Hits.Num(), 1)) return false;
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestEqual(TEXT("One snapshot"), History.Num(), 1)) return false;
	const auto& Frame = *History[0];
	if (!TestEqual(TEXT("Hit storage cap"), Frame.Hits.Num(), 512)) return false;
	TestTrue(TEXT("Truncation visible"), Frame.bTruncated);
	const auto& Hit = Frame.Hits[0];
	if (!TestTrue(TEXT("Hit widget link"), Frame.Widgets.IsValidIndex(Hit.WidgetIndex))) return false;
	const auto& Widget = Frame.Widgets[Hit.WidgetIndex];
	TestTrue(TEXT("Hit identity and count"), Widget.Widget.Get() == Target && Widget.HitCount == 512);
	TestTrue(TEXT("Canvas and location"), Frame.Canvases.IsValidIndex(Hit.CanvasIndex) && Hit.Location.Equals(Hits[0].Location));
	Stage.Frame();
	TestTrue(TEXT("No stale hits"), History.Last()->Hits.IsEmpty() && !History.Last()->bTruncated);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerRouteTest,
	"DreamGUI.Profiler.DedicatedRayPickAndNestedConsumptionKeepTheRightUserAndPointer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerRouteTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	UWorld* World = Stage.Scope.World;
	auto* Input = UDreamUIInputSubsystem::Get(World);
	if (!TestNotNull(TEXT("Input"), Input)) return false;
	auto* User = Input->GetOrCreateUser(2);
	auto* Root = Stage.Widget(TEXT("WorldPanel"));
	auto* Canvas = Root->AddComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("User"), User) || !TestNotNull(TEXT("Canvas"), Canvas)) return false;
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace);
	auto* Target = Stage.Widget(TEXT("Button"), Root);
	if (!TestNotNull(TEXT("Real hit surface"), Target->CreateNewVisual<UDreamVisualEmpty>())) return false;
	auto* Child = Target->AddComponent<UDreamPointerLedger>();
	auto* Parent = Root->AddComponent<UDreamPointerLedger>();
	if (!TestNotNull(TEXT("Child handler"), Child) || !TestNotNull(TEXT("Parent handler"), Parent)) return false;
	Child->bAllowBubble = true;
	Parent->ActFrom(EDreamUIPointerEventType::Down, [User, Target](UDreamPointerEventData* Data)
	{
		User->SetSelectWidget(Target, Data);
	});
	Stage.Frame();
	auto* Owner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Pointer host"), Owner)) return false;
	auto* Ray = NewObject<UDreamWorldSpaceRaycasterFixedRay>(Owner);
	constexpr int32 Id = 1023;
	Ray->SetUserIndex(2);
	Ray->SetPointerID(Id);
	Ray->RegisterComponent();
	auto* Data = User->AcquireRayPointer(Id, Ray);
	if (!TestNotNull(TEXT("Dedicated ray"), Data)) return false;
	if (!TestTrue(TEXT("Start recording"), FProfiler::Start(World))) return false;
	const FVector At = Target->GetWorldLocation();
	TArray<FDreamUIHitResult> Hits;
	Ray->RaycastUIAlongRay(Canvas, At - FVector(100, 0, 0), At + FVector(100, 0, 0), Hits);
	if (!TestEqual(TEXT("One UI hit"), Hits.Num(), 1)) return false;
	FDreamUIHitResultContainer Trace;
	Trace.HitResult = Hits[0];
	Trace.Raycaster = Ray;
	bool bHit = false;
	FDreamUIHitResult Result;
	Data->bNowIsTriggerPressed = true;
	UDreamPointerInputModule::ProcessPointerEvent(User, Data, true, Trace, bHit, Result);
	TestTrue(TEXT("Pick actual target"), DreamUIInspector::FindHit(World, 2, Id) == Target);
	TestNull(TEXT("Other player"), DreamUIInspector::FindHit(World, 1, Id));
	TestNull(TEXT("Other pointer"), DreamUIInspector::FindHit(World, 2, Id + 1));
	TestNull(TEXT("Query did not create a pointer"), User->FindPointerEventData(Id + 1));
	Data->bNowIsTriggerPressed = false;
	UDreamPointerInputModule::ProcessPointerEvent(User, Data, true, Trace, bHit, Result);
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestEqual(TEXT("One frame"), History.Num(), 1)) return false;
	const auto Snapshot = History.Last();
	const auto& Steps = Snapshot->Events;
	auto Step = [&Steps](const TCHAR* StageName, const TCHAR* EventName)
	{
		return Steps.IndexOfByPredicate([=](const auto& E)
		{
			return E.Stage == StageName && E.Event == EventName && E.UserIndex == 2 && E.PointerId == Id;
		});
	};
	const int32 Hit = Step(TEXT("Hit"), TEXT("Press"));
	const int32 Press = Step(TEXT("Capture"), TEXT("Pressed"));
	const int32 Route = Step(TEXT("Route"), TEXT("Down"));
	const int32 Handler = Step(TEXT("Handler"), TEXT("Down"));
	const int32 Stop = Step(TEXT("Consumed"), TEXT("Down"));
	const int32 Focus = Step(TEXT("Focus"), TEXT("Received"));
	const int32 Release = Step(TEXT("Capture"), TEXT("Released"));
	if (!TestTrue(TEXT("Order includes nested focus and the handler that stopped bubbling"),
		Hit >= 0 && Hit < Press && Press < Route && Route < Handler && Handler < Stop && Stop < Focus && Focus < Release)) return false;
	TestTrue(TEXT("Ray identity preserved"), Steps[Hit].Raycaster == Ray->GetPathName());
	TestTrue(TEXT("Child bubbled"), Steps[Handler].Handler == Child->GetPathName());
	TestTrue(TEXT("Parent consumed"), Steps[Stop].Handler == Parent->GetPathName());
	TestTrue(TEXT("Consumer links to its own widget"), Snapshot->Widgets.IsValidIndex(Steps[Stop].WidgetIndex)
		&& Snapshot->Widgets[Steps[Stop].WidgetIndex].Widget.Get() == Root);
	User->RetirePointer(Id);
	TestNull(TEXT("No stale pick"), DreamUIInspector::FindHit(World, 2, Id));
	FString Path;
	if (!TestTrue(TEXT("Export"), FProfiler::ExportFrameJson(*Snapshot, Path))) return false;
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*Path); };
	FString Body;
	TSharedPtr<FJsonObject> Json;
	if (!TestTrue(TEXT("Parse archive"), FFileHelper::LoadFileToString(Body, *Path)
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Json) && Json.IsValid())) return false;
	const auto& Exported = Json->GetArrayField(TEXT("frames"))[0]->AsObject()->GetArrayField(TEXT("events"));
	if (!TestEqual(TEXT("Same route length"), Exported.Num(), Steps.Num())) return false;
	TestEqual(TEXT("Handler identity survives export"), Exported[Stop]->AsObject()->GetStringField(TEXT("handler")), Steps[Stop].Handler);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerBindingSourceTest,
	"DreamGUI.Profiler.LiveTextWidgetResolvesSourceLineAndPolledVisual",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerBindingSourceTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	DreamUITextStructureFixtures::FScopedDuiFile File(TEXT("BP_ProfilerPoll.dui"));
	if (!TestTrue(TEXT("Write test source"), File.Write({
		TEXT("class /Temp/DreamGUITests/BP_ProfilerPoll"),
		TEXT("viewmodels {"),
		TEXT("    DreamTestPlayerVM Player"),
		TEXT("}"),
		TEXT("Widget Root {"),
		TEXT("    Text Size {"),
		TEXT("        FontSize <- Player.Untracked"),
		TEXT("    }"),
		TEXT("}")
	}))) return false;
	DreamUITextStructureFixtures::FScopedTextBlueprint Source(TEXT("BP_ProfilerPoll"), File.FilePath, false,
		UDreamTestViewModelWidgetBase::StaticClass());
	if (!TestNotNull(TEXT("Widget Blueprint"), Source.Blueprint) || !TestEqual(TEXT("Compile"), Source.CompileErrors, 0)) return false;
	FStage Stage;
	auto* Owner = CreateDreamWidget(Stage.Scope.World, Source.Blueprint->GeneratedClass.Get());
	if (!TestNotNull(TEXT("Owner"), Owner)) return false;
	auto* Target = Owner->GetWidgetFromName(TEXT("Size"));
	if (!TestNotNull(TEXT("Target"), Target)) return false;
	FString Path;
	int32 Line = 0;
	int32 Column = 0;
	TestTrue(TEXT("Inspector identifies the owning asset"), DreamUIInspector::ResolveSource(Target, Path, Line, Column) == Source.Blueprint);
	TestTrue(TEXT("Correct file"), FPaths::IsSamePath(Path, File.FilePath));
	TestTrue(TEXT("Exact node location"), Line == 6 && Column > 0);
	if (!TestTrue(TEXT("Start"), FProfiler::Start(Stage.Scope.World))) return false;
	auto* Player = NewObject<UDreamTestCountingPlayerVM>();
	Player->Untracked = 42.f;
	Owner->SetViewModel(TEXT("Player"), Player);
	Owner->EvaluatePolledPropertyBindings();
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestEqual(TEXT("One frame"), History.Num(), 1)) return false;
	const auto* Row = History[0]->Widgets.FindByPredicate([Target](const auto& W) { return W.Widget.Get() == Target; });
	if (!TestNotNull(TEXT("Visual cost attributed to its widget"), Row)) return false;
	TestTrue(TEXT("Polling visits and destination"), Row->PollCount > 0 && Row->PollSources.Contains(TEXT("FontSize")) && Row->PollMs >= 0);
	DreamUIInspector::ResolveSource(nullptr, Path, Line, Column);
	TestTrue(TEXT("Missing instance clears the last location"), Path.IsEmpty() && Line == 0 && Column == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerTicketTest,
	"DreamGUI.Profiler.BoundedInputTraceRejectsLateRepliesAndOtherWorlds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerTicketTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	FStage Other;
	auto Trace = [](UWorld* World) { return FProfiler::TraceInput(World, 0, 0, TEXT("Handler"), TEXT("Down"), nullptr); };
	TestTrue(TEXT("Off"), Trace(Stage.Scope.World) == 0);
	if (!TestTrue(TEXT("Start"), FProfiler::Start(Stage.Scope.World))) return false;
	TestTrue(TEXT("World isolated"), Trace(Other.Scope.World) == 0);
	const uint64 Late = Trace(Stage.Scope.World);
	FProfiler::Pause();
	TestTrue(TEXT("Paused"), Trace(Stage.Scope.World) == 0);
	FProfiler::Resume();
	for (int32 Index = 0; Index < 1025; ++Index) Trace(Stage.Scope.World);
	FProfiler::MarkConsumed(Late);
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestEqual(TEXT("A capped frame"), History.Num(), 1)) return false;
	const auto& Frame = *History[0];
	TestTrue(TEXT("Explicit truncation"), Frame.bTruncated && Frame.Events.Num() == 1024);
	TestFalse(TEXT("Late result ignored"), Frame.Events.ContainsByPredicate([](const auto& Event) { return Event.Stage == TEXT("Consumed"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerStorageTest,
	"DreamGUI.Profiler.DeepDisplayPathsAndHistoryStorageAreBounded",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerStorageTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	if (!TestNotNull(TEXT("Manager"), Stage.Manager)) return false;
	auto* Root = Stage.Widget(TEXT("Root"));
	auto* Canvas = Root->AddComponent<UDreamCanvas>();
	if (!TestNotNull(TEXT("Canvas"), Canvas)) return false;
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace);
	auto* Short = Stage.Widget(TEXT("Short"), Root);
	auto* Nested = NewObject<UDreamWidget>(Root, NAME_None, RF_Transient);
	Nested->SetDisplayName(TEXT("Nested"));
	Nested->OnRegister();
	Nested->TrySetParent(Short, false);
	auto* Parent = Root;
	for (int32 Depth = 0; Depth < 16; ++Depth)
	{
		Parent = Stage.Widget(TEXT("A repeated hierarchy segment"), Parent);
	}
	const FString LongName = FString::ChrN(180, TCHAR('x')) + TEXT("_Leaf");
	for (int32 Index = 0; Index < 256; ++Index)
	{
		Stage.Widget(*LongName, Parent);
	}
	if (!TestTrue(TEXT("Capture deep tree"), FProfiler::Start(Stage.Scope.World, 600))) return false;
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestEqual(TEXT("Initial frame"), History.Num(), 1)) return false;
	const auto First = History[0];
	const auto* Child = First->Widgets.FindByPredicate([Nested](const auto& Row) { return Row.Widget.Get() == Nested; });
	if (!TestNotNull(TEXT("Child under a different outer"), Child)) return false;
	TestEqual(TEXT("Cached path retains child's own outer"), Child->Path, Nested->GetPathDisplayName());
	TestTrue(TEXT("Truncation reported and leaf preserved"), First->bTruncated && First->Widgets.ContainsByPredicate([](const auto& Row)
	{
		return Row.Path.StartsWith(TEXT("...")) && Row.Path.EndsWith(TEXT("_Leaf")) && Row.Name.EndsWith(TEXT("_Leaf"));
	}));
	TestFalse(TEXT("String limits"), First->Widgets.ContainsByPredicate([](const auto& Row)
	{
		return Row.Path.Len() > 384 || Row.Name.Len() > 128;
	}));
	TestTrue(TEXT("Capture overhead is measured"), First->CaptureMs > 0 && FMath::IsFinite(First->CaptureMs));
	TestTrue(TEXT("String storage counted"), First->StorageBytes > 256ull * (384 + 128) * sizeof(TCHAR));

	// These frames exhaust the byte budget before either the row or the frame limit.
	for (int32 Count = 1; Count < 300 && !History.IsEmpty() && History[0] == First; ++Count) Stage.Frame();
	if (!TestTrue(TEXT("Evicted by storage"), !History.IsEmpty() && History[0] != First)) return false;
	uint64 Bytes = 0;
	for (const auto& Entry : History) Bytes += Entry->StorageBytes;
	constexpr uint64 Budget = 48ull * 1024 * 1024;
	TestTrue(TEXT("Storage fits, adding the evicted payload would exceed it"), Bytes <= Budget && Bytes + First->StorageBytes > Budget);
	FProfiler::Clear();
	Stage.Frame();
	TestEqual(TEXT("Cleared history accepts a new sample"), History.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerProcessTest,
	"DreamGUI.Profiler.ProcessCountersStaySharedAndExcludePausedWork",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerProcessTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	using DreamUIRenderStats::ECounter;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	if (!TestNotNull(TEXT("Manager"), Stage.Manager)) return false;
	const auto Total = [] { return DreamUIRenderStats::TakeSnapshot(false).Counters[static_cast<int32>(ECounter::UploadedBytes)]; };
	const int64 Before = Total();
	if (!TestTrue(TEXT("Start"), FProfiler::Start(Stage.Scope.World))) return false;
	DreamUIRenderStats::AddCount(ECounter::UploadedBytes, 7);
	Stage.Frame();
	const auto& History = FProfiler::GetHistory();
	if (!TestEqual(TEXT("First frame"), History.Num(), 1)) return false;
	const auto First = History.Last();
	const int64 After = Total();
	TestTrue(TEXT("Recorder did not clear global totals"), After >= Before + 7);
	TestTrue(TEXT("Delta from start"), !First->Process.bCountersReset && First->Process.UploadedBytes == After - Before);
	if (GUsingNullRHI) TestFalse(TEXT("No GPU frame on NullRHI"), First->Process.AppGpuMs.IsSet());
	FProfiler::Pause();
	DreamUIRenderStats::AddCount(ECounter::UploadedBytes, 31);
	const int64 ResumedAt = Total();
	FProfiler::Resume();
	DreamUIRenderStats::AddCount(ECounter::UploadedBytes, 11);
	Stage.Frame();
	TestEqual(TEXT("Resume rebaselines"), History.Last()->Process.UploadedBytes, Total() - ResumedAt);
	TestEqual(TEXT("Earlier sample stays immutable"), First->Process.UploadedBytes, After - Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerConsoleTest,
	"DreamGUI.Profiler.ConsoleOnlyControlsItsOwnWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamProfilerConsoleTest::RunTest(const FString& Parameters)
{
	using namespace DreamProfilerTestLocal;
	if (!TestNull(TEXT("No existing recording"), FProfiler::GetWorld())) return false;
	FCapture Capture;
	FStage Stage;
	FStage Other;
	if (!TestTrue(TEXT("Two worlds"), Stage.Manager && Other.Manager)) return false;
	auto* Object = IConsoleManager::Get().FindConsoleObject(TEXT("DreamGUI.Profile"));
	auto* Command = Object ? Object->AsCommand() : nullptr;
	if (!TestNotNull(TEXT("Command registered"), Command)) return false;
	FStringOutputDevice Output;
	const auto Execute = [Command, &Output](UWorld* World, const TArray<FString>& Args)
	{
		Command->Execute(Args, World, Output);
	};
	const uint64 Before = FProfiler::GetSessionId();
	Execute(Stage.Scope.World, {TEXT("Start"), TEXT("4"), TEXT("40")});
	if (!TestTrue(TEXT("Start in calling world"), FProfiler::GetWorld() == Stage.Scope.World && FProfiler::GetSessionId() == Before + 1)) return false;
	Execute(Other.Scope.World, {TEXT("Stop")});
	Execute(Other.Scope.World, {TEXT("Start")});
	Execute(Other.Scope.World, {TEXT("Freeze"), TEXT("10")});
	if (!TestTrue(TEXT("Other world cannot steal or reconfigure"), FProfiler::GetWorld() == Stage.Scope.World
		&& FProfiler::GetSessionId() == Before + 1 && FProfiler::GetFreezeMs() == 40.0)) return false;
	Stage.Frame(0.050f);
	TestTrue(TEXT("Command threshold reached"), FProfiler::IsFrozen());
	Execute(Other.Scope.World, {TEXT("Resume")});
	TestTrue(TEXT("Other world cannot resume"), FProfiler::IsFrozen());
	Execute(Stage.Scope.World, {TEXT("Freeze"), TEXT("0")});
	Execute(Stage.Scope.World, {TEXT("Resume")});
	TestTrue(TEXT("Resume on owner"), FProfiler::IsRecording() && FProfiler::GetFreezeMs() == 0.0);
	Execute(Stage.Scope.World, {TEXT("Stop")});
	TestTrue(TEXT("Stop on owner"), !FProfiler::GetWorld() && FProfiler::GetHistory().Num() == 1);
	return true;
}

#endif
