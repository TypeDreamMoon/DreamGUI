// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Profiler/DreamProfilerPanel.h"

#include "Profiler/DreamProfilerRows.h"
#include "Event/DreamUIInspector.h"
#include "Window/DreamUIWidgetInspector.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/IConsoleManager.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Core/Components/DreamCanvas.h"
#include "Core/DreamUIManager.h"
#include "Input/HittestGrid.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "Misc/AutomationTest.h"
#include "Rendering/DrawElements.h"
#include "Types/PaintArgs.h"
#include "Styling/WidgetStyle.h"
#include "Widgets/SWindow.h"
#endif

#define LOCTEXT_NAMESPACE "DreamProfilerPanel"

namespace DreamProfilerPanel
{
	static const FName TabId(TEXT("DreamGUIProfiler"));
	using FRecorder = FDreamUIProfiler;
	using FItem = TSharedPtr<FRecord>;

	class SRecordRow : public SMultiColumnTableRow<FItem>
	{
	public:
		SLATE_BEGIN_ARGS(SRecordRow) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, const TSharedRef<STableViewBase>& Owner, FItem InItem)
		{
			Record = MoveTemp(InItem);
			FSuperRowType::Construct(FTableRowArgs().Padding(FMargin(3, 4)), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Id) override
		{
			const FText Text = FText::FromString(Record->Cell(Id));
			return SNew(STextBlock).Text(Text).ToolTipText(Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
		}

	private:
		FItem Record;
	};

	static bool IsCandidate(UWorld* World)
	{
		return IsValid(World) && !World->bIsTearingDown &&
			(World->WorldType == EWorldType::PIE || World->WorldType == EWorldType::Game || World->WorldType == EWorldType::Editor);
	}

	static FText WorldLabel(UWorld* World)
	{
		if (!World)
		{
			return LOCTEXT("NoWorld", "No world available");
		}
		const FWorldContext* Context = GEngine ? GEngine->GetWorldContextFromWorld(World) : nullptr;
		const FString Kind = World->WorldType == EWorldType::PIE && Context
			? FString::Printf(TEXT("PIE %d"), Context->PIEInstance)
			: World->WorldType == EWorldType::Editor ? TEXT("Editor") : TEXT("Game");
		return FText::FromString(Kind + TEXT("   ") + World->GetName());
	}

	class SDreamProfiler : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDreamProfiler) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&)
		{
			ObservedSession = FRecorder::GetSessionId();
			ChildSlot.Padding(8)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ SAssignNew(ControlBar, SBox)[ SessionControls() ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
				[
					SNew(STextBlock).Text_Lambda([this] { return ProcessText; }).AutoWrapText(true)
					.Visibility_Lambda([this] { return Sample ? EVisibility::Visible : EVisibility::Collapsed; })
					.ColorAndOpacity(FLinearColor(.55f, .7f, .86f))
					.ToolTipText(LOCTEXT("ProcessHint", "Across all worlds since previous submission or resume. Render counters can lag. Texture bytes may overlap stream uploads. GPU timing covers the entire application."))
				]
				+ SVerticalBox::Slot().AutoHeight()[ Filters() ]
				+ SVerticalBox::Slot().FillHeight(1).Padding(0, 6)
				[
					SNew(SSplitter)
					+ SSplitter::Slot().Value(.65f)[ Table() ]
					+ SSplitter::Slot().Value(.35f)[ Inspector() ]
				]
				+ SVerticalBox::Slot().AutoHeight()[ Footer() ]
			];
			SetPage(EPage::Widgets);
			Refresh();
		}

		// Recording lives in DreamGUI. A hidden tab does no table work, and a visible one only samples the history.
		virtual void Tick(const FGeometry&, double Now, float) override
		{
			if (Now >= NextRefresh)
			{
				NextRefresh = Now + .15;
				Refresh();
			}
		}

		void Closed(TSharedRef<SDockTab>)
		{
			if (OwnedSession != 0 && OwnedSession == FRecorder::GetSessionId() && FRecorder::GetWorld())
			{
				FRecorder::Stop();
			}
		}

	private:
#if WITH_DEV_AUTOMATION_TESTS
		friend class FDreamProfilerPanelTest;
		friend class FDreamProfilerSessionTest;
		friend FCaptureWidgets CaptureWidgets(bool bBatches);
		bool bIsolated = false;
#endif
		TWeakObjectPtr<UWorld> PreferredWorld;
		uint64 OwnedSession = 0;
		uint64 ObservedSession = 0;
		TArray<FFrame> Samples;
		FFrame Sample;
		int32 Selected = INDEX_NONE;
		double NextRefresh = 0;
		double FreezeMs = 0;
		bool bReviewing = false;
		FText Message;
		FString ExportPath;
		FString CanvasPath;
		FString Search;
		EPage Page = EPage::Widgets;
		EMetric Metric = EMetric::CPU;
		FName SortBy;
		EColumnSortMode::Type SortMode = EColumnSortMode::Descending;
		TArray<FItem> Rows;
		FItem Focus;
		FText Details;
		FText Summary;
		FText ProcessText;
		FText HeatTitle;
		TSharedPtr<SBox> ControlBar;
		TSharedPtr<STimeline> Timeline;
		TSharedPtr<SHeatmap> Heatmap;
		TSharedPtr<SHeaderRow> Header;
		TSharedPtr<SListView<FItem>> List;
		TSharedPtr<SSearchBox> SearchBox;
		TSharedPtr<SScrollBox> DetailScroll;

		UWorld* TargetWorld() const
		{
			if (UWorld* Attached = FRecorder::GetWorld()) return Attached;
			if (IsCandidate(PreferredWorld.Get())) return PreferredWorld.Get();
			UWorld* Editor = nullptr;
			if (GEngine)
			{
				for (const FWorldContext& Context : GEngine->GetWorldContexts())
				{
					if (IsCandidate(Context.World()))
					{
						if (Context.WorldType != EWorldType::Editor) return Context.World();
						Editor = Context.World();
					}
				}
			}
			return Editor;
		}

		// An input gesture or menu can outlive both its recording and the panel's next refresh.
		// Compare the token captured by the control and the session represented by the visible data.
		bool AcceptSession(uint64 Expected)
		{
			if (Expected == ObservedSession && Expected == FRecorder::GetSessionId()) return true;
			Refresh();
			Message = LOCTEXT("Replaced", "Recording changed. The previous action was cancelled.");
			return false;
		}

		TSharedRef<SWidget> SessionControls()
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ CaptureControls(ObservedSession) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 7)[ FrameStrip(ObservedSession) ];
		}

		TSharedRef<SWidget> WorldMenu(uint64 Expected)
		{
			if (!AcceptSession(Expected)) return SNew(STextBlock).Text(Message);
			FMenuBuilder Menu(true, nullptr);
			Menu.AddMenuEntry(LOCTEXT("Automatic", "Automatic (prefer PIE)"), FText::GetEmpty(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SDreamProfiler::ChooseWorld, Expected, TWeakObjectPtr<UWorld>())));
			if (GEngine)
			{
				for (const FWorldContext& Context : GEngine->GetWorldContexts())
				{
					UWorld* World = Context.World();
					if (IsCandidate(World))
					{
						Menu.AddMenuEntry(WorldLabel(World), FText::FromString(World->GetPathName()), FSlateIcon(),
							FUIAction(FExecuteAction::CreateSP(this, &SDreamProfiler::ChooseWorld, Expected, TWeakObjectPtr<UWorld>(World))));
					}
				}
			}
			return Menu.MakeWidget();
		}

		void ChooseWorld(uint64 Expected, TWeakObjectPtr<UWorld> World)
		{
			if (!AcceptSession(Expected) || FRecorder::GetWorld()) return;
			PreferredWorld = World;
		}

		FReply Record(uint64 Expected)
		{
			if (!AcceptSession(Expected) || FRecorder::GetWorld()) return FReply::Handled();
			UWorld* World = TargetWorld();
			if (!IsCandidate(World) || !FRecorder::Start(World, 120, FreezeMs))
			{
				Message = LOCTEXT("Unavailable", "Cannot record this world. Start PIE or select another world.");
				return FReply::Handled();
			}
			OwnedSession = FRecorder::GetSessionId();
			ExportPath.Reset();
			SearchBox->SetText(FText::GetEmpty());
			Message = FText::GetEmpty();
			Refresh();
			return FReply::Handled();
		}

		FReply TogglePause(uint64 Expected)
		{
			if (!AcceptSession(Expected) || !FRecorder::GetWorld()) return FReply::Handled();
			if (FRecorder::IsPaused())
			{
				FRecorder::Resume();
			}
			else
			{
				FRecorder::Pause();
			}
			bReviewing = false;
			Refresh();
			return FReply::Handled();
		}

		FReply EndCapture(uint64 Expected)
		{
			if (!AcceptSession(Expected) || !FRecorder::GetWorld()) return FReply::Handled();
			FRecorder::Stop();
			OwnedSession = 0;
			Refresh();
			return FReply::Handled();
		}

		void SetThreshold(double Ms, uint64 Expected)
		{
			if (!AcceptSession(Expected)) return;
			FreezeMs = Ms;
			if (FRecorder::GetWorld())
			{
				FRecorder::SetFreezeMs(Ms);
			}
			Timeline->SetSamples(Samples, Selected, FreezeMs);
		}

		TSharedRef<SWidget> ExportMenu(uint64 Expected)
		{
			if (!AcceptSession(Expected) || !Sample) return SNew(STextBlock).Text(Message);
			FMenuBuilder Menu(true, nullptr);
			Menu.AddMenuEntry(LOCTEXT("Single", "Selected frame · JSON"), LOCTEXT("SingleHint", "All records in the displayed frame, regardless of filters."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SDreamProfiler::Export, Expected, Sample)));
			Menu.AddMenuEntry(LOCTEXT("All", "Recorder history · JSON"), LOCTEXT("AllHint", "All frames in the recorder at export time."), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SDreamProfiler::Export, Expected, FFrame())));
			return Menu.MakeWidget();
		}

		void Export(uint64 Expected, FFrame Pinned)
		{
			if (!AcceptSession(Expected)) return;
			FString Path;
			const bool bSaved = Pinned ? FRecorder::ExportFrameJson(*Pinned, Path) : FRecorder::ExportJson(Path);
			ExportPath = bSaved ? Path : FString();
			Message = bSaved ? FText::FromString(Path) : LOCTEXT("ExportFailed", "Export failed. Check history and write access to Saved/DreamGUI/Profiler.");
		}

		FText StateText() const
		{
			if (FRecorder::IsFrozen()) return LOCTEXT("Triggered", "Long frame");
			if (FRecorder::IsPaused()) return LOCTEXT("Paused", "Paused");
			if (FRecorder::IsRecording()) return LOCTEXT("Recording", "Recording");
			return Sample ? LOCTEXT("Stopped", "Stopped") : LOCTEXT("Idle", "Idle");
		}

		UDreamWidget* FocusedWidget() const
		{
			if (!Focus || !Sample || Focus->Frame != Sample || ObservedSession != FRecorder::GetSessionId()) return nullptr;
			const int32 Index = Focus->WidgetIndex();
			if (!Sample->Widgets.IsValidIndex(Index)) return nullptr;
			auto* Widget = Sample->Widgets[Index].Widget.Get();
			return Widget && Widget->HasRegistered() ? Widget : nullptr;
		}

		TSharedRef<SWidget> InspectorMenu()
		{
			FMenuBuilder Menu(true, nullptr);
			Menu.BeginSection(NAME_None, LOCTEXT("InspectLive", "Pick in the game viewport"));
			auto* Toggle = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamGUI.Inspect.Hotkey"));
			if (Toggle)
			{
				const bool bEnabled = Toggle->GetInt() != 0;
				Menu.AddMenuEntry(bEnabled ? LOCTEXT("DisablePick", "Disable Ctrl+Shift+I") : LOCTEXT("EnablePick", "Enable Ctrl+Shift+I"),
					LOCTEXT("PickHint", "Focus the game viewport, point at a widget and press Ctrl+Shift+I. No recording needed."),
					FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this, bEnabled]
					{
						if (auto* Option = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamGUI.Inspect.Hotkey")))
						{
							Option->Set(bEnabled ? 0 : 1, ECVF_SetByConsole);
							Message = bEnabled ? LOCTEXT("PickOff", "Viewport shortcut disabled.")
								: LOCTEXT("PickOn", "Focus the game viewport, point at a widget and press Ctrl+Shift+I.");
						}
					})));
				Menu.AddWidget(
					SNew(SSpinBox<int32>).MinDesiredWidth(96).MinValue(0).MaxValue(MAX_int32).MaxSliderValue(2048)
					.ToolTipText(LOCTEXT("RayPointerHint", "Choose 0 for mouse or the pointer ID assigned to a tracked ray."))
					.Value_Lambda([]
					{
						const auto* Option = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamGUI.Inspect.Pointer"));
						return Option ? Option->GetInt() : 0;
					})
					.OnValueChanged_Lambda([](int32 Id)
					{
						if (auto* Option = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamGUI.Inspect.Pointer")))
						{
							Option->Set(Id, ECVF_SetByConsole);
						}
					}), LOCTEXT("PickPointer", "Pointer ID (0 = mouse)"));
			}
			Menu.EndSection();
			Menu.BeginSection(NAME_None, LOCTEXT("InspectSnapshot", "From the selected frame"));
			const FItem SelectedItem = Focus;
			Menu.AddMenuEntry(LOCTEXT("InspectWidget", "Open live widget in Inspector"),
				LOCTEXT("InspectWidgetHint", "Select a linked row during PIE. Double-clicking it also opens the live widget and source."),
				FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this, SelectedItem]
				{
					if (Focus == SelectedItem) DrillDown(SelectedItem);
				}), FCanExecuteAction::CreateSPLambda(this, [this, SelectedItem]
				{
					return Focus == SelectedItem && FocusedWidget() != nullptr;
				})));
			Menu.EndSection();
			return Menu.MakeWidget();
		}

		TSharedRef<SWidget> CaptureControls(uint64 Expected)
		{
			return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 5, 0)
			[
				SNew(SComboButton)
				.IsEnabled_Lambda([] { return !FRecorder::GetWorld(); })
				.ToolTipText(LOCTEXT("ChooseWorld", "Choose a world before recording. Stop to switch worlds."))
				.OnGetMenuContent(this, &SDreamProfiler::WorldMenu, Expected)
				.ButtonContent()
				[
					SNew(STextBlock).Text_Lambda([this] { return WorldLabel(TargetWorld()); })
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "PrimaryButton").Text(LOCTEXT("Record", "Record"))
				.ToolTipText(LOCTEXT("RecordHint", "Start a new 120-frame history, replacing any previous recording."))
				.IsEnabled_Lambda([this] { return !FRecorder::GetWorld() && IsCandidate(TargetWorld()); })
				.OnClicked(this, &SDreamProfiler::Record, Expected)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
			[
				SNew(SButton).Text_Lambda([] { return FRecorder::IsPaused() ? LOCTEXT("Resume", "Resume") : LOCTEXT("Pause", "Pause"); })
				.IsEnabled_Lambda([] { return FRecorder::IsRecording() || FRecorder::IsPaused(); })
				.OnClicked(this, &SDreamProfiler::TogglePause, Expected)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Stop", "Stop")).IsEnabled_Lambda([] { return FRecorder::GetWorld() != nullptr; })
				.ToolTipText(LOCTEXT("StopHint", "Detach from the world and retain the history for inspection."))
				.OnClicked(this, &SDreamProfiler::EndCapture, Expected)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 4, 0)
			[
				SNew(STextBlock).Text(LOCTEXT("Threshold", "Freeze ≥"))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SSpinBox<double>).MinDesiredWidth(62).MinValue(0.).MaxValue(60000.).MaxSliderValue(200.)
				.Delta(.1).MaxFractionalDigits(2).Value_Lambda([this] { return FreezeMs; })
				.ToolTipText(LOCTEXT("FreezeHint", "Pause when the manager delta reaches this many milliseconds. Zero disables the trigger."))
				.OnValueChanged(this, &SDreamProfiler::SetThreshold, Expected)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 12, 0)
			[
				SNew(STextBlock).Text(LOCTEXT("Milliseconds", "ms"))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SComboButton).IsEnabled_Lambda([this] { return Sample.IsValid(); })
				.OnGetMenuContent(this, &SDreamProfiler::ExportMenu, Expected)
				.ButtonContent()[ SNew(STextBlock).Text(LOCTEXT("Export", "Export")) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
			[
				SNew(SComboButton).OnGetMenuContent(this, &SDreamProfiler::InspectorMenu)
				.ToolTipText(LOCTEXT("InspectorHint", "Enable live picking or open the selected widget in DreamUI Inspector."))
				.ButtonContent()[ SNew(STextBlock).Text(LOCTEXT("Inspector", "Inspect")) ]
			];
		}

		TSharedRef<SWidget> FrameStrip(uint64 Expected)
		{
			return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 5)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(this, &SDreamProfiler::StateText).Font(FAppStyle::GetFontStyle("BoldFont"))
					.ColorAndOpacity_Lambda([] { return FSlateColor(FRecorder::IsFrozen() ? FLinearColor(1.f, .43f, .08f)
						: FRecorder::IsRecording() ? FLinearColor(.18f, .86f, .54f) : FLinearColor(.72f, .75f, .80f)); })
				]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(12, 0)
				[
					SNew(STextBlock).Text_Lambda([this] { return Summary; }).ToolTipText_Lambda([this] { return Summary; })
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(LOCTEXT("Previous", "‹")).ToolTipText(LOCTEXT("PrevHint", "Previous frame"))
					.IsEnabled_Lambda([this] { return Selected > 0; })
					.OnClicked_Lambda([this, Expected] { PickFrame(Selected - 1, Expected); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
				[
					SNew(SButton).Text(LOCTEXT("Next", "›")).ToolTipText(LOCTEXT("NextHint", "Next frame"))
					.IsEnabled_Lambda([this] { return Samples.IsValidIndex(Selected + 1); })
					.OnClicked_Lambda([this, Expected] { PickFrame(Selected + 1, Expected); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(LOCTEXT("Latest", "Latest"))
					.ToolTipText(LOCTEXT("LatestHint", "Show the newest frame in recorder history without resuming."))
					.IsEnabled_Lambda([this] { return Sample.IsValid(); })
					.OnClicked_Lambda([this, Expected] { if (AcceptSession(Expected)) { bReviewing = false; Refresh(); } return FReply::Handled(); })
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ SAssignNew(Timeline, STimeline).OnPick(this, &SDreamProfiler::PickFrame, Expected) ]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(STextBlock).AutoWrapText(true)
					.Visibility_Lambda([this] { return Sample ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
					.Text_Lambda([]
					{
						if (FRecorder::IsPaused()) return LOCTEXT("PausedEarly", "Resume to collect the first frame.");
						return FRecorder::IsRecording()
							? LOCTEXT("Waiting", "Waiting for a DreamGUI canvas submission. Check the selected world and resume PIE if paused.")
							: LOCTEXT("Ready", "Select a world and press Record. To inspect a game screen, start PIE and open the screen there.");
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(STextBlock).ColorAndOpacity(FLinearColor(.28f, .59f, 1.f))
					.Text_Lambda([this] { return Sample ? FText::FromString(FString::Printf(TEXT("Delta  %.2f ms"), Sample->DeltaMs)) : LOCTEXT("Delta", "Frame delta"); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(14, 0)
				[
					SNew(STextBlock).ColorAndOpacity(FLinearColor(.07f, .86f, .72f))
					.Text_Lambda([this] { return Sample ? FText::FromString(FString::Printf(TEXT("UI tick  %.3f ms"), Sample->TickMs)) : LOCTEXT("Tick", "UI tick"); })
				]
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.ToolTipText(LOCTEXT("RecorderCost", "Recorder measures snapshot collection and retention after submission. KiB includes owned buffers and spare capacity. Instrumentation hooks and editor work are outside this time."))
					.AutoWrapText(true)
					.Text_Lambda([this]
					{
						return Sample ? FText::FromString(FString::Printf(TEXT("Layout  %.3f ms (%d)     Canvas  %.3f ms     Submit  %.3f ms     Recorder  %.3f ms · %.1f KiB"),
							Sample->LayoutMs, Sample->LayoutPasses, Sample->CanvasMs, Sample->SubmitMs, Sample->CaptureMs, Sample->StorageBytes / 1024.))
							: LOCTEXT("TimelineHelp", "Drag to pause and inspect · Set freeze to 0 to disable");
					})
				]
			];
		}

		void Refresh()
		{
#if WITH_DEV_AUTOMATION_TESTS
			if (bIsolated) return;
#endif
			const auto& History = FRecorder::GetHistory();
			if (ObservedSession != FRecorder::GetSessionId())
			{
				ObservedSession = FRecorder::GetSessionId();
				// Rebind to the new session. Outstanding events on the old controls still carry their original token.
				ControlBar->SetContent(SessionControls());
				ExportPath.Reset();
				Message = FText::GetEmpty();
				CanvasPath.Reset();
				bReviewing = false;
			}
			if (FRecorder::GetWorld() && FreezeMs != FRecorder::GetFreezeMs())
			{
				FreezeMs = FRecorder::GetFreezeMs();
				Timeline->SetSamples(Samples, Selected, FreezeMs);
			}
			if (bReviewing && !FRecorder::IsRecording() && !History.IsEmpty()) return;
			bReviewing = false;
			if (Samples.Num() == History.Num() && (History.IsEmpty() || (Samples.Last() == History.Last() && Sample == History.Last()))) return;
			Samples = History;
			ShowFrame(Samples.Num() - 1);
		}

		void PauseForInspection()
		{
#if WITH_DEV_AUTOMATION_TESTS
			if (bIsolated) return;
#endif
			if (FRecorder::IsRecording())
			{
				FRecorder::Pause();
			}
			// Keep the exact bars the user saw, including any that rolled off since the last refresh.
			bReviewing = true;
		}

		void PickFrame(int32 Index, uint64 Expected)
		{
			if (!AcceptSession(Expected) || !Samples.IsValidIndex(Index)) return;
			PauseForInspection();
			ShowFrame(Index);
		}

		void ShowFrame(int32 Index)
		{
			Selected = Index;
			Sample = Samples.IsValidIndex(Index) ? Samples[Index] : FFrame();
			Timeline->SetSamples(Samples, Selected, FreezeMs);
			Summary = FText::GetEmpty();
			if (Sample)
			{
				const auto& P = Sample->Process;
				const FString GPU = P.AppGpuMs.IsSet() ? FString::Printf(TEXT("%.2f ms"), P.AppGpuMs.GetValue()) : TEXT("unavailable");
				const FString Counters = P.bCountersReset ? FString(TEXT("Counters unavailable (reset)")) :
					FString::Printf(TEXT("Stream  %lld B · %lld sections    Texture  %lld regions · %lld B    Rect  %lld instances · %lld draws · %lld B    Render  %lld batches · %lld verts"),
						P.UploadedBytes, P.SectionUploads, P.DataTextureRegions, P.DataTextureRegionBytes, P.RectInstances,
						P.RectInstanceDraws, P.RectInstanceUploadBytes, P.BatchesRecorded, P.VerticesRecorded);
				ProcessText = FText::FromString(FString::Printf(TEXT("Process    %s    App GPU  %s"), *Counters, *GPU));
				double PeakMs = 0;
				for (const auto& Entry : Samples)
				{
					PeakMs = FMath::Max(PeakMs, Entry->DeltaMs);
				}
				Summary = FText::FromString(FString::Printf(TEXT("%s%s    #%llu    %d / %d    Peak delta %.2f ms"),
					Sample->bTruncated ? TEXT("TRUNCATED    ") : TEXT(""), *Sample->WorldName, Sample->FrameNumber,
					Selected + 1, Samples.Num(), PeakMs));
			}
			Populate();
		}

		int32 FilterIndex() const
		{
			if (Sample && !CanvasPath.IsEmpty())
			{
				return Sample->Canvases.IndexOfByPredicate([this](const auto& C) { return C.ObjectPath == CanvasPath; });
			}
			return INDEX_NONE;
		}

		TSharedRef<SWidget> CanvasMenu()
		{
			FMenuBuilder Menu(true, nullptr);
			Menu.AddMenuEntry(LOCTEXT("AllCanvases", "All canvases"), FText::GetEmpty(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SDreamProfiler::ChooseCanvas, ObservedSession, FString())));
			if (Sample)
			{
				for (const auto& C : Sample->Canvases)
				{
					Menu.AddMenuEntry(FText::FromString(C.Name + TEXT("   ·   ") + C.Mode), FText::FromString(C.Path + TEXT("\n") + C.ObjectPath), FSlateIcon(),
						FUIAction(FExecuteAction::CreateSP(this, &SDreamProfiler::ChooseCanvas, ObservedSession, C.ObjectPath)));
				}
			}
			return Menu.MakeWidget();
		}

		void ChooseCanvas(uint64 Expected, FString Path)
		{
			if (!AcceptSession(Expected)) return;
			CanvasPath = MoveTemp(Path);
			Populate();
		}

		TSharedRef<SWidget> Filters()
		{
			const auto Sheets = SNew(SSegmentedControl<EPage>)
				.Value_Lambda([this] { return Page; }).OnValueChanged(this, &SDreamProfiler::SetPage);
			Sheets->AddSlot(EPage::Views).Text(LOCTEXT("Views", "Views"));
			Sheets->AddSlot(EPage::Widgets).Text(LOCTEXT("Widgets", "Widgets"));
			Sheets->AddSlot(EPage::Invalidations).Text(LOCTEXT("Invalidations", "Invalidations"));
			Sheets->AddSlot(EPage::Batches).Text(LOCTEXT("Batches", "Batches"));
			Sheets->AddSlot(EPage::Hits).Text(LOCTEXT("Hits", "Hits"));
			Sheets->AddSlot(EPage::Events).Text(LOCTEXT("Events", "Events"));
			Sheets->AddSlot(EPage::Bindings).Text(LOCTEXT("Bindings", "Bindings"));
			return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Sheets ]
			+ SHorizontalBox::Slot().FillWidth(.4f).Padding(6, 0)
			[
				SNew(SComboButton).OnGetMenuContent(this, &SDreamProfiler::CanvasMenu)
				.ToolTipText_Lambda([this] { return FText::FromString(CanvasPath); })
				.ButtonContent()
				[
					SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Text_Lambda([this]
					{
						if (CanvasPath.IsEmpty()) return LOCTEXT("AllCanvases", "All canvases");
						const int32 Id = FilterIndex();
						return Id == INDEX_NONE ? LOCTEXT("Missing", "Canvas absent") : FText::FromString(Sample->Canvases[Id].Name);
					})
				]
			]
			+ SHorizontalBox::Slot().FillWidth(.6f)
			[
				SAssignNew(SearchBox, SSearchBox).DelayChangeNotificationsWhileTyping(false).HintText(LOCTEXT("Search", "Path, reason, material…"))
				.OnTextChanged_Lambda([this](const FText& Text) { Search = Text.ToString().TrimStartAndEnd(); Populate(); })
			];
		}

		void AddColumn(FName Key, const FText& Title, float Width, bool bNumeric = false)
		{
			auto Args = SHeaderRow::Column(Key);
			Args.DefaultLabel(Title).DefaultTooltip(Title).FillWidth(Width).VAlignCell(VAlign_Center);
			if (bNumeric)
			{
				Args.HAlignCell(HAlign_Right).InitialSortMode(EColumnSortMode::Descending)
					.SortMode_Lambda([this, Key] { return Key == SortBy ? SortMode : EColumnSortMode::None; })
					.OnSort(this, &SDreamProfiler::Sort);
			}
			Header->AddColumn(Args);
		}

		void SetPage(EPage InPage)
		{
			Page = InPage;
			Header->ClearColumns();
			SortBy = Column::CPU;
			SortMode = EColumnSortMode::Descending;
			if (Page == EPage::Views)
			{
				AddColumn(Column::Name, LOCTEXT("View", "Canvas"), .27f);
				AddColumn(Column::Mode, LOCTEXT("Mode", "Mode"), .19f);
				AddColumn(Column::CPU, LOCTEXT("Update", "Update ms"), .16f, true);
				AddColumn(Column::WidgetCount, LOCTEXT("Widgets", "Widgets"), .14f, true);
				AddColumn(Column::BatchCount, LOCTEXT("Batches", "Batches"), .13f, true);
				AddColumn(Column::Vertices, LOCTEXT("Verts", "Verts"), .11f, true);
			}
			else if (Page == EPage::Batches)
			{
				SortBy = NAME_None; // Keep the recorded order so adjacent entries can be compared.
				AddColumn(Column::Canvas, LOCTEXT("View", "Canvas"), .18f);
				AddColumn(Column::Draw, LOCTEXT("Draw", "Draw"), .11f, true);
				AddColumn(Column::Name, LOCTEXT("Type", "Type"), .15f);
				AddColumn(Column::Reason, LOCTEXT("Split", "Split vs previous"), .31f);
				AddColumn(Column::WidgetCount, LOCTEXT("Widgets", "Widgets"), .14f, true);
				AddColumn(Column::Vertices, LOCTEXT("Verts", "Verts"), .11f, true);
			}
			else if (Page == EPage::Hits)
			{
				SortBy = Column::Distance;
				SortMode = EColumnSortMode::Ascending;
				AddColumn(Column::Name, LOCTEXT("Widget", "Widget"), .47f);
				AddColumn(Column::Canvas, LOCTEXT("View", "Canvas"), .33f);
				AddColumn(Column::Distance, LOCTEXT("Distance", "Distance"), .2f, true);
			}
			else if (Page == EPage::Events)
			{
				SortBy = NAME_None;
				AddColumn(Column::Pointer, LOCTEXT("Pointer", "User / pointer"), .17f);
				AddColumn(Column::Reason, LOCTEXT("Stage", "Stage"), .15f);
				AddColumn(Column::Event, LOCTEXT("Event", "Event"), .16f);
				AddColumn(Column::Name, LOCTEXT("RouteTarget", "Target"), .25f);
				AddColumn(Column::Handler, LOCTEXT("Handler", "Handler"), .27f);
			}
			else if (Page == EPage::Bindings)
			{
				SortBy = Column::PollMs;
				AddColumn(Column::Name, LOCTEXT("Widget", "Widget"), .26f);
				AddColumn(Column::Polls, LOCTEXT("Polls", "Polls"), .12f, true);
				AddColumn(Column::PollMs, LOCTEXT("PollMs", "Poll ms"), .16f, true);
				AddColumn(Column::Reason, LOCTEXT("Polled", "Source, destination and reason"), .46f);
			}
			else if (Page == EPage::Invalidations)
			{
				SortBy = Column::Dirty;
				AddColumn(Column::Name, LOCTEXT("Widget", "Widget"), .29f);
				AddColumn(Column::Dirty, LOCTEXT("Count", "Count"), .12f, true);
				AddColumn(Column::Reason, LOCTEXT("Reasons", "Reasons"), .42f);
				AddColumn(Column::CPU, LOCTEXT("CPU", "CPU ms"), .17f, true);
			}
			else
			{
				AddColumn(Column::Name, LOCTEXT("Widget", "Widget"), .29f);
				AddColumn(Column::CPU, LOCTEXT("CPU", "CPU ms"), .14f, true);
				AddColumn(Column::Layout, LOCTEXT("Layout", "Layout ms"), .15f, true);
				AddColumn(Column::Visual, LOCTEXT("Visual", "Visual ms"), .15f, true);
				AddColumn(Column::Dirty, LOCTEXT("Dirty", "Dirty"), .09f, true);
				AddColumn(Column::Vertices, LOCTEXT("Verts", "Verts"), .1f, true);
				AddColumn(Column::Hits, LOCTEXT("Hits", "Hits"), .08f, true);
			}
			Populate();
		}

		void Sort(EColumnSortPriority::Type, const FName& Key, EColumnSortMode::Type Mode)
		{
			SortBy = Key;
			SortMode = Mode;
			SortRows();
		}

		void SortRows()
		{
			if (!SortBy.IsNone())
			{
				Rows.Sort([this](const FItem& A, const FItem& B)
				{
					const double L = A->Number(SortBy);
					const double R = B->Number(SortBy);
					if (L == R || SortMode == EColumnSortMode::None) return A->Index < B->Index;
					return SortMode == EColumnSortMode::Descending ? L > R : L < R;
				});
			}
			List->RequestListRefresh();
		}

		void Populate()
		{
			List->ClearSelection();
			Focus.Reset();
			Details = FText::GetEmpty();
			// Reuse offscreen records. Never mutate a record still referenced by a virtualized row.
			const int32 Canvas = FilterIndex();
			const int32 Count = Sample ? FRecord::Count(*Sample, Page) : 0;
			int32 Used = 0;
			for (int32 I = 0; I < Count; ++I)
			{
				FRecord Row{ Sample, Page, I };
				if (Row.Matches(Search, !CanvasPath.IsEmpty(), Canvas))
				{
					if (Used == Rows.Num()) Rows.AddDefaulted();
					if (Rows[Used].IsValid() && Rows[Used].IsUnique())
					{
						*Rows[Used] = MoveTemp(Row);
					}
					else
					{
						Rows[Used] = MakeShared<FRecord>(MoveTemp(Row));
					}
					++Used;
				}
			}
			Rows.SetNum(Used, EAllowShrinking::No);
			SortRows();
			UpdateHeatmap();
		}

		void Inspect(FItem Item, ESelectInfo::Type)
		{
			if (Item && (!AcceptSession(ObservedSession) || Item->Frame != Sample || Item->Page != Page || !Rows.Contains(Item))) return;
			Focus = Item;
			if (Focus)
			{
				PauseForInspection();
			}
			Details = Focus ? FText::FromString(Focus->Details()) : FText::GetEmpty();
			DetailScroll->ScrollToStart();
			UpdateHeatmap();
		}

		void DrillDown(FItem Item)
		{
			if (Item && Item->Page != EPage::Views && AcceptSession(ObservedSession) && Item->Frame == Sample &&
				Item->Page == Page && Rows.Contains(Item) && Sample && Sample->Widgets.IsValidIndex(Item->WidgetIndex()))
			{
				SDreamUIWidgetInspector::Inspect(Sample->Widgets[Item->WidgetIndex()].Widget.Get(), INDEX_NONE, INDEX_NONE);
				return;
			}
			if (Item && AcceptSession(ObservedSession) && Item->Frame == Sample && Item->Page == EPage::Views && Page == EPage::Views && Rows.Contains(Item))
			{
				CanvasPath = Sample->Canvases[Item->Index].ObjectPath;
				SearchBox->SetText(FText::GetEmpty());
				SetPage(EPage::Widgets);
			}
		}

		FText EmptyText() const
		{
			if (!Sample) return LOCTEXT("NoFrame", "No frame selected");
			if (!CanvasPath.IsEmpty() && FilterIndex() == INDEX_NONE) return LOCTEXT("MissingCanvas", "Canvas absent in this frame. Choose All canvases.");
			if (!Search.IsEmpty() || !CanvasPath.IsEmpty()) return LOCTEXT("NoMatch", "No matches. Clear the search or choose All canvases.");
			if (Page == EPage::Events) return LOCTEXT("NoEvents", "No pointer routing in this frame.");
			if (Page == EPage::Bindings) return LOCTEXT("NoPolls", "No property polls in this frame.");
			if (Page == EPage::Invalidations) return LOCTEXT("NoChanges", "No widget invalidations recorded in this frame.");
			if (Page == EPage::Hits) return LOCTEXT("NoHits", "No UI ray intersections recorded in this frame.");
			if (Page == EPage::Batches) return LOCTEXT("NoBatches", "No draw-list entries recorded in this frame.");
			return LOCTEXT("NoData", "No rows recorded. Open a DreamGUI screen in the selected world.");
		}

		TSharedRef<SWidget> Table()
		{
			return SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SAssignNew(List, SListView<FItem>).ListItemsSource(&Rows)
				.HeaderRow(SAssignNew(Header, SHeaderRow))
				.SelectionMode(ESelectionMode::Single)
				.OnGenerateRow_Lambda([](FItem Item, const TSharedRef<STableViewBase>& Owner) -> TSharedRef<ITableRow>
				{
					return SNew(SRecordRow, Owner, Item);
				})
				.OnSelectionChanged(this, &SDreamProfiler::Inspect)
				.OnMouseButtonDoubleClick(this, &SDreamProfiler::DrillDown)
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(12)
			[
				SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).AutoWrapText(true)
				.Visibility_Lambda([this] { return Rows.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				.Text(this, &SDreamProfiler::EmptyText)
			];
		}

		void UpdateHeatmap()
		{
			int32 Canvas = Focus ? Focus->CanvasIndex() : FilterIndex();
			if (Sample && !Focus && CanvasPath.IsEmpty())
			{
				// With several render targets, show the canvas of the first matching row, never overlaid canvases.
				for (const FItem& Row : Rows)
				{
					if (Sample->Canvases.IsValidIndex(Row->CanvasIndex()))
					{
						Canvas = Row->CanvasIndex();
						break;
					}
				}
				if (Canvas == INDEX_NONE && !Sample->Canvases.IsEmpty()) Canvas = 0;
			}
			Heatmap->SetCanvas(Sample, Canvas, Metric, Focus ? Focus->WidgetIndex() : INDEX_NONE);
			HeatTitle = LOCTEXT("Heatmap", "Canvas heatmap");
			if (Sample && Sample->Canvases.IsValidIndex(Canvas))
			{
				const auto& C = Sample->Canvases[Canvas];
				const FString Peak = Metric == EMetric::CPU ? FString::Printf(TEXT("%.4f ms"), Heatmap->Peak())
					: FString::FromInt(static_cast<int32>(Heatmap->Peak()));
				HeatTitle = FText::FromString(FString::Printf(TEXT("%s    %.0f × %.0f    Peak %s"), *C.Name, C.Size.X, C.Size.Y, *Peak));
			}
		}

		void PickWidget(int32 Id)
		{
			if (!AcceptSession(ObservedSession) || !Sample || !Sample->Widgets.IsValidIndex(Id)) return;
			PauseForInspection();
			SearchBox->SetText(FText::GetEmpty());
			if (Page != EPage::Widgets) SetPage(EPage::Widgets);
			for (const FItem& Row : Rows)
			{
				if (Row->Index == Id)
				{
					List->SetSelection(Row);
					List->RequestScrollIntoView(Row);
					return;
				}
			}
		}

		TSharedRef<SWidget> Inspector()
		{
			const auto Metrics = SNew(SSegmentedControl<EMetric>).Value_Lambda([this] { return Metric; })
				.OnValueChanged_Lambda([this](EMetric Value) { Metric = Value; UpdateHeatmap(); });
			Metrics->AddSlot(EMetric::CPU).Text(LOCTEXT("HeatCPU", "CPU"));
			Metrics->AddSlot(EMetric::Dirty).Text(LOCTEXT("Dirty", "Dirty"));
			Metrics->AddSlot(EMetric::Vertices).Text(LOCTEXT("Verts", "Verts"));
			Metrics->AddSlot(EMetric::Overlap).Text(LOCTEXT("Overlap", "Overlap"))
				.ToolTip(LOCTEXT("OverlapHint", "Visible widget bounds covering each cell center. A 64 × 36 estimate, independent of GPU overdraw."));
			Metrics->AddSlot(EMetric::Hits).Text(LOCTEXT("Hits", "Hits"))
				.ToolTip(LOCTEXT("HitsHint", "Sum of hit counts for widgets covering each cell. Ray locations are in world space."));
			return SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(7)
			[
				SNew(SSplitter).Orientation(Orient_Vertical)
				+ SSplitter::Slot().Value(.50f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text_Lambda([this] { return HeatTitle; }).ToolTipText_Lambda([this] { return HeatTitle; })
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis).Font(FAppStyle::GetFontStyle("BoldFont"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)[ Metrics ]
					+ SVerticalBox::Slot().FillHeight(1)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[ SAssignNew(Heatmap, SHeatmap).OnPick(this, &SDreamProfiler::PickWidget) ]
						+ SOverlay::Slot().VAlign(VAlign_Center).HAlign(HAlign_Center)
						[
							SNew(STextBlock).Text(LOCTEXT("NoRects", "No canvas bounds to show"))
							.ColorAndOpacity(FSlateColor::UseSubduedForeground())
							.Visibility_Lambda([this] { return !Heatmap || !Heatmap->HasBounds() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(STextBlock).Text(LOCTEXT("Cool", "Low")).ColorAndOpacity(FLinearColor(.19f, .54f, 1.f))
						]
						+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Center)
						[
							SNew(STextBlock).Text_Lambda([this]
							{
								if (Metric == EMetric::Overlap) return LOCTEXT("BoundCounts", "64 × 36 · Visible bounds");
								if (Metric == EMetric::Hits) return LOCTEXT("HitCounts", "64 × 36 · Hits by bounds");
								return LOCTEXT("HeatGuide", "Click to inspect");
							}).ColorAndOpacity(FSlateColor::UseSubduedForeground())
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(STextBlock).Text(LOCTEXT("Hot", "High")).ColorAndOpacity(FLinearColor(1.f, .24f, .09f))
						]
					]
				]
				+ SSplitter::Slot().Value(.50f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 5)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(LOCTEXT("Details", "Selection")).Font(FAppStyle::GetFontStyle("BoldFont"))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).Text(LOCTEXT("Copy", "Copy")).IsEnabled_Lambda([this] { return Focus.IsValid(); })
							.OnClicked_Lambda([this]
							{
								FPlatformApplicationMisc::ClipboardCopy(*Details.ToString());
								return FReply::Handled();
							})
						]
					]
					+ SVerticalBox::Slot().FillHeight(1)
					[
						SAssignNew(DetailScroll, SScrollBox)
						+ SScrollBox::Slot()
						[
							SNew(STextBlock).AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
							.Text_Lambda([this]
							{
								return Focus ? Details : LOCTEXT("Guide", "Select a row to pause. Double-click a live widget to locate its source or a view to filter its widgets.");
							})
						]
					]
				]
			];
		}

		TSharedRef<SWidget> Footer()
		{
			return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text_Lambda([this] { return FText::Format(LOCTEXT("RowCount", "{0} rows"), FText::AsNumber(Rows.Num())); })
			]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(10, 0).VAlign(VAlign_Center)
			[
				SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).ToolTipText_Lambda([this] { return Message; })
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this]
				{
					if (!Message.IsEmpty()) return Message;
					if (Page == EPage::Batches) return LOCTEXT("BatchNote", "Split compares neighbors in the original draw list. Structural entries may have no mesh section.");
					if (Page == EPage::Hits) return LOCTEXT("HitNote", "Ray intersections before input routing.");
					if (Page == EPage::Events) return LOCTEXT("EventNote", "Search U0 P0 for one pointer. Consumed means the handler blocked bubbling.");
					if (Page == EPage::Bindings) return LOCTEXT("PollNote", "Manager polling attempts only. Timings include nested setter work.");
					return LOCTEXT("CostNote", "Game-thread timings · Widget times are inclusive · Freeze uses frame delta");
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("CopyPath", "Copy path"))
				.Visibility_Lambda([this] { return ExportPath.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				.OnClicked_Lambda([this]
				{
					FPlatformApplicationMisc::ClipboardCopy(*ExportPath);
					return FReply::Handled();
				})
			];
		}
	};

	static TSharedRef<SDockTab> Spawn(const FSpawnTabArgs&)
	{
		const TSharedRef<SDreamProfiler> Panel = SNew(SDreamProfiler);
		return SNew(SDockTab).TabRole(ETabRole::NomadTab).OnTabClosed(Panel, &SDreamProfiler::Closed)[ Panel ];
	}

	static FDelegateHandle InspectorHandle;

	void Start()
	{
		if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
		{
			InspectorHandle = DreamUIInspector::OnPicked().AddStatic(&SDreamUIWidgetInspector::Inspect);
			FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateStatic(&Spawn))
				.SetDisplayName(LOCTEXT("Tab", "DreamGUI Profiler"))
				.SetTooltipText(LOCTEXT("TabHint", "Record DreamGUI frames, inspect widgets and diagnose batch splits."))
				.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Profile"))
				.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory());
		}
	}

	void Stop()
	{
		DreamUIInspector::OnPicked().Remove(InspectorHandle);
		InspectorHandle.Reset();
		if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
		{
			if (const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(TabId))
			{
				Tab->RequestCloseTab();
			}
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
		}
	}

	void Open()
	{
		if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->TryInvokeTab(TabId);
		}
	}

#if WITH_DEV_AUTOMATION_TESTS
	FCaptureWidgets CaptureWidgets(bool bBatches)
	{
		const auto Panel = SNew(SDreamProfiler);
		if (bBatches)
		{
			Panel->Metric = EMetric::Overlap;
			Panel->SetPage(EPage::Batches);
		}
		if (!Panel->Rows.IsEmpty())
		{
			Panel->List->SetSelection(Panel->Rows[bBatches && Panel->Rows.Num() > 1 ? 1 : 0]);
		}
		return { Panel, Panel->Timeline.ToSharedRef(), Panel->List.ToSharedRef(), Panel->Heatmap.ToSharedRef() };
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerSessionTest,
		"DreamGUI.Profiler.Panel.RejectsReplacedRecording",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamProfilerSessionTest::RunTest(const FString&)
	{
		if (!TestTrue(TEXT("Slate is available"), FSlateApplication::IsInitialized())) return false;
		if (!TestTrue(TEXT("No user's capture"), !FRecorder::GetWorld() && FRecorder::GetHistory().IsEmpty())) return false;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!TestNotNull(TEXT("Isolated game world"), World)) return false;
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(World);
		if (!TestNotNull(TEXT("Manager"), Manager)) return false;
		auto* Root = NewObject<UDreamWidget>(World, NAME_None, RF_Transient);
		Root->SetWidth(300.f);
		Root->SetHeight(200.f);
		Root->OnRegister();
		ON_SCOPE_EXIT { if (IsValid(Root)) Root->DestroyWidget(); };
		auto* Canvas = Root->AddComponent<UDreamCanvas>();
		if (!TestNotNull(TEXT("Canvas"), Canvas)) return false;
		Canvas->SetRenderMode(EDreamRenderMode::WorldSpace);
		ON_SCOPE_EXIT { FRecorder::Stop(); FRecorder::Clear(); };

		auto Restart = [World, Manager]
		{
			if (!FRecorder::Start(World, 4, 60.)) return false;
			Manager->Tick(.016f);
			Manager->SubmitCanvasDrawCall();
			return FRecorder::IsRecording() && !FRecorder::GetHistory().IsEmpty();
		};
		if (!TestTrue(TEXT("First session"), Restart())) return false;
		const auto Panel = SNew(SDreamProfiler);
		Panel->SetPage(EPage::Views);
		if (!TestTrue(TEXT("A real canvas row"), !Panel->Rows.IsEmpty())) return false;
		const uint64 Original = Panel->ObservedSession;
		const auto OldChart = Panel->Timeline.ToSharedRef();
		const auto OldFrame = Panel->Sample;
		const auto OldRow = Panel->Rows[0];
		// Use the original widget's delegate, not a call with the new session ID.
		const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(100, 50), FSlateLayoutTransform());
		const TSet<FKey> Buttons{ EKeys::LeftMouseButton };
		const FPointerEvent Click(0, FVector2D(10, 10), FVector2D(10, 10), Buttons, EKeys::LeftMouseButton, 0.f, FModifierKeysState());

		if (!TestTrue(TEXT("External restart before the next panel tick"), Restart())) return false;
		OldChart->OnMouseButtonDown(Geometry, Click);
		TestTrue(TEXT("Click refreshed instead of pausing"), Panel->Sample == FRecorder::GetHistory().Last() && FRecorder::IsRecording());
		OldChart->OnMouseButtonDown(Geometry, Click);
		Panel->Inspect(OldRow, ESelectInfo::OnMouseClick);
		Panel->DrillDown(OldRow);
		Panel->ChooseCanvas(Original, TEXT("Old menu item"));
		TestTrue(TEXT("Stale chart, row and menu ignored after refresh"), FRecorder::IsRecording() && !Panel->Focus &&
			Panel->Page == EPage::Views && Panel->CanvasPath.IsEmpty());

		Panel->Export(Original, OldFrame);
		TestTrue(TEXT("No selected-frame export from a stale menu"), Panel->ExportPath.IsEmpty());
		Panel->Export(Original, FFrame());
		TestTrue(TEXT("No history export from a stale menu"), Panel->ExportPath.IsEmpty());
		Panel->SetThreshold(1., Original);
		Panel->TogglePause(Original);
		Panel->EndCapture(Original);
		TestTrue(TEXT("Old controls leave the new recording unchanged"), FRecorder::IsRecording() && FRecorder::GetFreezeMs() == 60.);

		if (!TestTrue(TEXT("New canvas row"), !Panel->Rows.IsEmpty())) return false;
		const auto BeforeRestart = Panel->Rows[0];
		if (!TestTrue(TEXT("Restart while clicking a row"), Restart())) return false;
		Panel->Inspect(BeforeRestart, ESelectInfo::OnMouseClick);
		TestTrue(TEXT("Row refreshed without pausing"), FRecorder::IsRecording() && !Panel->Focus && Panel->Sample == FRecorder::GetHistory().Last());
		if (!TestTrue(TEXT("Restart while clicking the map"), Restart())) return false;
		Panel->PickWidget(0);
		TestTrue(TEXT("Heatmap refreshed without pausing"), FRecorder::IsRecording() && Panel->Sample == FRecorder::GetHistory().Last());

		Panel->Timeline->OnMouseButtonDown(Geometry, Click);
		TestTrue(TEXT("Fresh chart still pauses"), FRecorder::IsPaused());
		Panel->TogglePause(Panel->ObservedSession);
		TestTrue(TEXT("Fresh controls still resume"), FRecorder::IsRecording());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamProfilerPanelTest,
		"DreamGUI.Profiler.Panel.ScrubFilterInspectAndPaint",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamProfilerPanelTest::RunTest(const FString&)
	{
		if (!TestTrue(TEXT("Slate is available"), FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer() != nullptr)) return false;
		const auto Window = SNew(SWindow).ClientSize(FVector2D(1100, 720));
		const auto Panel = SNew(SDreamProfiler);
		Panel->bIsolated = true;
		Window->SetContent(Panel);

		// No world, live recorder or GPU required. Exercise a rolled history, duplicate names, overlap and a missing link.
		const auto First = MakeShared<FDreamUIProfileFrame>();
		First->FrameNumber = 41;
		First->DeltaMs = 16;
		First->Process.bCountersReset = true;
		const auto Last = MakeShared<FDreamUIProfileFrame>();
		Last->FrameNumber = 42;
		Last->DeltaMs = 60;
		Last->TickMs = 2;
		Last->Process.AppGpuMs = 8.25;
		Last->Process.UploadedBytes = 2048;
		for (int32 I = 0; I < 2; ++I)
		{
			auto& C = Last->Canvases.AddDefaulted_GetRef();
			C.Name = TEXT("HUD");
			C.Path = TEXT("HUD");
			C.ObjectPath = I == 0 ? TEXT("/Left/HUD") : TEXT("/Right/HUD");
			C.Size = FVector2D(200, 100);
		}
		for (int32 I = 0; I < 3; ++I)
		{
			auto& W = Last->Widgets.AddDefaulted_GetRef();
			W.CanvasIndex = I == 2 ? 1 : 0;
			W.bVisible = true;
			W.HitCount = I + 1;
			W.Name = I == 1 ? TEXT("Score") : TEXT("Panel");
			W.Path = Last->Canvases[W.CanvasIndex].ObjectPath + TEXT("/") + W.Name;
			W.Min = I == 1 ? FVector2D(50, 0) : FVector2D(-10, 0);
			W.Max = FVector2D(200, 100);
			W.CpuMs = I == 1 ? 1.5 : .1;
		}
		Last->Widgets[1].DirtyCount = 3;
		Last->Widgets[1].DirtyReasons = TEXT("Layout");
		Last->Widgets[1].PollCount = 2;
		Last->Widgets[1].PollSources = TEXT("GetPoints -> SetScore");
		auto& Route = Last->Events.AddDefaulted_GetRef();
		Route.UserIndex = 2;
		Route.PointerId = 700;
		Route.Handler = TEXT("Button.Handler");
		Route.Stage = TEXT("Consumed");
		Route.Target = TEXT("/Detached");
		Last->Events.AddDefaulted();
		auto& B = Last->Batches.AddDefaulted_GetRef();
		B.CanvasIndex = 0;
		B.WidgetIndices = { 1, INDEX_NONE };
		B.BreakReason = TEXT("Texture");
		B.Texture = TEXT("Atlas_B");
		Last->Hits.AddDefaulted_GetRef().WidgetPath = TEXT("/Detached");
		Panel->Samples = { First, Last };
		Panel->FreezeMs = 33;
		Panel->ShowFrame(1);
		const auto& Chart = Panel->Timeline;
		TestEqual(TEXT("Left edge"), Chart->IndexAt(-1, 40), 0);
		TestEqual(TEXT("Right edge"), Chart->IndexAt(40, 40), 1);
		TestEqual(TEXT("Zero width"), Chart->IndexAt(0, 0), INDEX_NONE);
		Panel->PickFrame(0, Panel->ObservedSession);
		TestTrue(TEXT("First sample has no widgets"), Panel->Rows.IsEmpty());
		TestTrue(TEXT("Unavailable counter interval"), Panel->ProcessText.ToString().Contains(TEXT("Counters unavailable")));
		TestTrue(TEXT("Missing GPU sample"), Panel->ProcessText.ToString().Contains(TEXT("GPU  unavailable")));
		Panel->PickFrame(1, Panel->ObservedSession);
		TestTrue(TEXT("Stream bytes"), Panel->ProcessText.ToString().Contains(TEXT("2048 B")));
		TestTrue(TEXT("Whole app GPU frame"), Panel->ProcessText.ToString().Contains(TEXT("8.25 ms")));
		if (!TestEqual(TEXT("All widgets"), Panel->Rows.Num(), 3)) return false;
		TestEqual(TEXT("Most expensive widget first"), Panel->Rows[0]->Index, 1);
		TestEqual(TEXT("Letterbox excluded"), Panel->Heatmap->WidgetAt(FVector2D(100, 10), FVector2D(200, 200)), INDEX_NONE);
		TestEqual(TEXT("Hottest overlapping rect"), Panel->Heatmap->WidgetAt(FVector2D(100, 100), FVector2D(200, 200)), 1);
		Panel->Metric = EMetric::Overlap;
		Panel->UpdateHeatmap();
		TestEqual(TEXT("One visible bound"), Panel->Heatmap->CoverageAt(FVector2D(20, 50)), 1);
		TestEqual(TEXT("Overlap excludes other canvas"), Panel->Heatmap->CoverageAt(FVector2D(120, 50)), 2);
		Panel->Metric = EMetric::Hits;
		Panel->UpdateHeatmap();
		TestEqual(TEXT("Hits summed over overlapping bounds"), Panel->Heatmap->CoverageAt(FVector2D(120, 50)), 3);
		Panel->Metric = EMetric::CPU;
		Panel->ChooseCanvas(Panel->ObservedSession, TEXT("/Missing/HUD"));
		TestTrue(TEXT("A missing canvas never falls back to another canvas"), Panel->Rows.IsEmpty());
		Panel->ChooseCanvas(Panel->ObservedSession, TEXT("/Right/HUD"));
		TestEqual(TEXT("Unique canvas by path"), Panel->Rows.Num(), 1);
		Panel->ChooseCanvas(Panel->ObservedSession, FString());
		Panel->SetPage(EPage::Views);
		if (!TestEqual(TEXT("Both canvas views"), Panel->Rows.Num(), 2)) return false;
		Panel->DrillDown(Panel->Rows[0]);
		TestEqual(TEXT("Drill down into one canvas"), Panel->Rows.Num(), 2);
		Panel->ChooseCanvas(Panel->ObservedSession, FString());
		Panel->SetPage(EPage::Invalidations);
		TestEqual(TEXT("Only dirty rows"), Panel->Rows.Num(), 1);
		Panel->SetPage(EPage::Bindings);
		if (!TestEqual(TEXT("Only polled rows"), Panel->Rows.Num(), 1)) return false;
		TestTrue(TEXT("Binding source"), Panel->Rows[0]->Details().Contains(TEXT("GetPoints")));
		Panel->SetPage(EPage::Events);
		Panel->SearchBox->SetText(FText::FromString(TEXT("U2 P700")));
		if (!TestEqual(TEXT("Filter by user and pointer"), Panel->Rows.Num(), 1)) return false;
		TestTrue(TEXT("Detached event retains handler"), Panel->Rows[0]->Details().Contains(TEXT("Button.Handler")));
		TestEqual(TEXT("Detached event fallback"), Panel->Rows[0]->Cell(Column::Name), FString(TEXT("/Detached")));
		Panel->SearchBox->SetText(FText::GetEmpty());
		Panel->SetPage(EPage::Hits);
		if (!TestEqual(TEXT("Detached hit"), Panel->Rows.Num(), 1)) return false;
		TestEqual(TEXT("Hit fallback"), Panel->Rows[0]->Cell(Column::Name), FString(TEXT("/Detached")));
		Panel->SetPage(EPage::Batches);
		Panel->SearchBox->SetText(FText::FromString(TEXT("atlas_a")));
		TestTrue(TEXT("No match hides the batch"), Panel->Rows.IsEmpty());
		Panel->SearchBox->SetText(FText::FromString(TEXT("atlas_b")));
		if (!TestEqual(TEXT("Texture search"), Panel->Rows.Num(), 1)) return false;
		TestTrue(TEXT("Batch details link to the widget"), Panel->Rows[0]->Details().Contains(TEXT("/Left/HUD/Score")));
		Panel->PickWidget(1);
		TestTrue(TEXT("Heatmap opens widget details"), Panel->Details.ToString().Contains(TEXT("/Left/HUD/Score")));
		TestTrue(TEXT("Focus cleared the search"), Panel->Search.IsEmpty());

		// Exercise the real Slate tree, including both custom painters, without creating a native window.
		const FVector2D Size(1100, 720);
		FHittestGrid& Grid = Window->GetHittestGrid();
		Grid.SetHittestArea(FVector2D::ZeroVector, Size);
		Panel->SlatePrepass(1.f);
		const FGeometry Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
		FSlateWindowElementList Elements(Window);
		const FPaintArgs Args(&Window.Get(), Grid, FVector2D::ZeroVector, FPlatformTime::Seconds(), 1.f / 60.f);
		const int32 LastLayer = Panel->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
		TestTrue(TEXT("Panel painted layers"), LastLayer > 0);
		TestTrue(TEXT("Timeline allocated space"), Chart->GetPaintSpaceGeometry().GetLocalSize().X > 0);
		TestTrue(TEXT("Heatmap allocated space"), Panel->Heatmap->GetPaintSpaceGeometry().GetLocalSize().Y > 0);
		return true;
	}
#endif
}

#undef LOCTEXT_NAMESPACE
