// Copyright 2019-Present LexLiu. All Rights Reserved.
// Modified by TypeDreamMoon.

#include "SDreamWidgetAnimationEditorWidget.h"
// For the log category the read-only notice below uses; a unity blob always had it from a neighbour.
#include "DreamGUIEditorModule.h"
#include "Core/DreamWidgetTree.h"
#include "Core/DreamUserWidget.h"

#include "Animation/DreamWidgetAnimation.h"
#include "Containers/Ticker.h"
#include "ISequencer.h"
#include "ISequencerModule.h"
#include "LevelEditorSequencerIntegration.h"
#include "SSCSEditor.h"
#include "EditorUndoClient.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Editor/TransBuffer.h"
#include "Misc/ITransaction.h"
#include "Widgets/Docking/SDockTab.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Utils/DreamUIUtils.h"
#include "Animation/DreamWidgetAnimationComponent.h"
#include "Designer/DreamWidgetBlueprintEditor.h"
#include "DreamWidgetBlueprint.h"
#include "Text/DreamUITimelineWriteBack.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "LevelEditor.h"
#include "Core/DreamUIManager.h"
#include "Core/Components/DreamImage.h"
#include "Core/Components/DreamLayout.h"
#include "Core/Components/DreamText.h"
#include "Controls/DreamUIControl.h"
#include "Designer/DreamWidgetHierarchyPickerView.h"
#include "Designer/DreamWidgetPreviewHost.h"
#include "Core/Components/DreamVisualBatchMesh.h"
#include "Core/DreamUIBehaviour.h"
#include "Materials/MaterialInterface.h"
#include "Animation/DreamUIMaterialSlots.h"
#include "Animation/MovieSceneDreamUIMaterialTrack.h"
#include "DreamGUIEngineCompat.h"

#define LOCTEXT_NAMESPACE "DreamWidgetAnimationEditorWidget"

/**
 * Whether a track may be bound to InWidget at all.
 *
 * A widget instanced by a sub-prefab is not serialized into this prefab, so the only persistent half
 * of a binding -- the direct HelperWidget pointer -- is dropped when the prefab is saved. The track
 * animates correctly right up until the next load, then silently binds nothing; a cooked build does
 * not even carry the editor-only HelperWidgetPath that "Try fix object reference" repairs from. The
 * animation host search in DreamUIPrefabSequenceEditor.cpp skips sub-prefab widgets for the same
 * reason.
 *
 * Declared here rather than in the widget's header because that header describes the Slate class,
 * which no headless test can construct; DreamPanelsAuditAutomationTests declares this prototype.
 */
DREAMGUIEDITOR_API bool DreamWidgetAnimation_CanBindWidgetToSequencer(const UDreamWidget* InWidget)
{
	if (!IsValid(InWidget))
	{
		return false;
	}
	// The refusal this used to make was "a sub-prefab widget's binding does not survive a save", and
	// when the prefab model went it was rewritten to allow everything -- correct at the time, because
	// nothing was nested yet. Nesting came back as widget blueprint instances, and the same objection
	// with it: a binding is a chain of DISPLAY NAMES resolved through Children at play time, so one
	// that reaches into a nested instance is a name path through somebody else's asset. That asset's
	// author renames a widget and every host animating it silently drives nothing -- the host's
	// compiler never looks inside a class it merely places.
	//
	// Named-slot content is deliberately NOT caught by this. It sits inside the nested instance's
	// subtree but is outered to the HOST's tree, because the host authored it; it is the host's
	// widget standing in a hole, and animating your own widget is the whole point.
	for (const UDreamWidget* Ancestor = InWidget->GetParent(); Ancestor != nullptr; Ancestor = Ancestor->GetParent())
	{
		const UDreamUserWidget* Nested = Cast<UDreamUserWidget>(Ancestor);
		if (Nested == nullptr)
		{
			continue;
		}
		// The first widget blueprint instance above this widget. If it is the one being edited, the
		// widget is part of what is being edited and is bindable.
		if (DreamWidget_ShouldEditorExpandContents(Ancestor))
		{
			return true;
		}
		return !InWidget->IsIn(Nested->GetWidgetTree());
	}
	return true;
}

class SDreamWidgetAnimationEditorWidgetImpl : public SCompoundWidget, public FEditorUndoClient
{
public:

	bool bUpdatingSequencerSelection = false;

	SLATE_BEGIN_ARGS(SDreamWidgetAnimationEditorWidgetImpl){}
	SLATE_END_ARGS();

	void Close()
	{
		if (Sequencer.IsValid())
		{
			Sequencer->SetShowCurveEditor(false);
			FLevelEditorSequencerIntegration::Get().RemoveSequencer(Sequencer.ToSharedRef());
			Sequencer->Close();
			Sequencer = nullptr;
		}

		GEditor->UnregisterForUndo(this);
	}

	~SDreamWidgetAnimationEditorWidgetImpl()
	{
		if (GEditor != nullptr)
		{
			GEditor->OnBlueprintPreCompile().Remove(BlueprintPreCompileHandle);
			GEditor->OnBlueprintCompiled().Remove(BlueprintCompiledHandle);
			if (UTransBuffer* TransBuffer = Cast<UTransBuffer>(GEditor->Trans))
			{
				TransBuffer->OnTransactionStateChanged().Remove(TransactionStateHandle);
			}
		}

		Close();

		// Un-Register sequencer menu extenders.
		ISequencerModule& SequencerModule = FModuleManager::Get().LoadModuleChecked<ISequencerModule>("Sequencer");
		SequencerModule.GetAddTrackMenuExtensibilityManager()->GetExtenderDelegates().RemoveAll([this](const FAssetEditorExtender& Extender)
			{
				return SequencerAddTrackExtenderHandle == Extender.GetHandle();
			});
	}
	
	void SetToolkitHost(TSharedPtr<IToolkitHost> InToolkitHost)
	{
		if (InToolkitHost.IsValid())
		{
			ToolkitHost = InToolkitHost;
		}
	}

	void Construct(const FArguments&)
	{
		if (GEditor != nullptr)
		{
			// See EvacuateSequencerEntities: a recompile of the edited asset replaces the preview
			// objects this sequencer binds, and that is only survivable from in front of it.
			BlueprintPreCompileHandle = GEditor->OnBlueprintPreCompile().AddSP(
				this, &SDreamWidgetAnimationEditorWidgetImpl::HandleBlueprintPreCompile);
			BlueprintCompiledHandle = GEditor->OnBlueprintCompiled().AddSP(
				this, &SDreamWidgetAnimationEditorWidgetImpl::HandleBlueprintCompiled);
			// See HandleMovieSceneDataChanged: an edit made inside a transaction is written when it closes.
			if (UTransBuffer* TransBuffer = Cast<UTransBuffer>(GEditor->Trans))
			{
				TransactionStateHandle = TransBuffer->OnTransactionStateChanged().AddSP(
					this, &SDreamWidgetAnimationEditorWidgetImpl::HandleTransactionStateChanged);
			}
		}

		NoAnimationTextBlock =
			SNew(STextBlock)
			.TextStyle(FAppStyle::Get(), "UMGEditor.NoAnimationFont")
			.Text(LOCTEXT("NoAnimationSelected", "No Animation Selected"));

		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SAssignNew(Content, SBox)
				.MinDesiredHeight(200)
			]
			+SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				NoAnimationTextBlock.ToSharedRef()
			]
		];

		GEditor->RegisterForUndo(this);
		// A fallback only: the designer injects its own host via SetToolkitHost so side panels
		// (the curve editor) open in its window rather than the level editor's.
		ToolkitHost = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor").GetFirstLevelEditor();

		// Register sequencer menu extenders.
		ISequencerModule& SequencerModule = FModuleManager::Get().LoadModuleChecked<ISequencerModule>("Sequencer");
		{
			int32 NewIndex = SequencerModule.GetAddTrackMenuExtensibilityManager()->GetExtenderDelegates().Add(
				FAssetEditorExtender::CreateRaw(this, &SDreamWidgetAnimationEditorWidgetImpl::GetAddTrackSequencerExtender));
			SequencerAddTrackExtenderHandle = SequencerModule.GetAddTrackMenuExtensibilityManager()->GetExtenderDelegates()[NewIndex].GetHandle();
		}
	}


	virtual void PostUndo(bool bSuccess) override
	{
		// The undo took the animation away. Deselect rather than Close(), which would close Sequencer in
		// the middle of the undo's input event (see ReleaseSequencer) and stop listening for undo for good.
		if (!GetAnimation() && Sequencer.IsValid())
		{
			SetDreamWidgetAnimation(nullptr);
		}
	}

	FText GetDisplayLabel() const
	{
		UDreamWidgetAnimation* Sequence = WeakSequence.Get();
		return Sequence ? Sequence->GetDisplayName() : LOCTEXT("DefaultSequencerLabel", "Sequencer");
	}

	TSharedPtr<ISequencer> GetSequencer() const
	{
		return Sequencer;
	}

	UDreamWidgetAnimation* GetAnimation() const
	{
		return WeakSequence.Get();
	}

	/**
	 * The object the sequencer may actually possess, given one the author picked.
	 *
	 * The two trees are the whole of it. An animation is authored data, so it lives on the ASSET's
	 * tree, and everything that offers a widget to bind -- the hierarchy picker, the designer
	 * selection -- offers one from there. Playback is against the PREVIEW, because that is the copy
	 * that is alive and can be scrubbed. UDreamWidgetAnimation::CanPossessObject requires the object
	 * and the context to share a world, and an authoring widget lives in no world at all, so handing
	 * it straight to GetHandleToObject was refused -- silently, with no log, which is what "adding a
	 * track does nothing" looked like from the outside.
	 *
	 * Translating here rather than relaxing CanPossessObject: the world check is what keeps one
	 * designer's sequencer from possessing another's widgets, and a binding stored against an object
	 * that is not in the playback context resolves to nothing at play time anyway. The binding is
	 * name-based, so the preview and the authored widget produce the same path -- which is exactly
	 * why the sequence can answer for either tree once the handle is taken against the live one.
	 */
	UObject* ResolveBindableObject(UObject* InPicked) const
	{
		UDreamWidget* Widget = Cast<UDreamWidget>(InPicked);
		if (Widget == nullptr && InPicked != nullptr)
		{
			Widget = InPicked->GetTypedOuter<UDreamWidget>();
		}
		if (Widget == nullptr)
		{
			return InPicked;
		}
		// Already the live copy -- the selection can hand us either, depending on which panel it
		// came from -- so nothing to translate.
		if (Widget->GetWorld() != nullptr)
		{
			return InPicked;
		}
		UDreamWidget* Preview = FDreamWidgetBlueprintEditor::FindPreviewForAnimationContext(Widget);
		if (Preview == nullptr)
		{
			return nullptr;
		}
		// A sub-object of the widget (a visual, a component) has to follow its widget across, and
		// the only honest way back is by the same name the picker showed.
		if (Widget == InPicked)
		{
			return Preview;
		}
		return Preview->GetVisual() != nullptr && Preview->GetVisual()->GetClass() == InPicked->GetClass()
			? static_cast<UObject*>(Preview->GetVisual())
			: static_cast<UObject*>(Preview);
	}

	UObject* GetPlaybackContext() const
	{
		// While evacuating (see EvacuateSequencerEntities) the sequencer is parked on a childless
		// widget, under which every binding resolves to nothing. NOT null: with no context at all,
		// binding resolution falls back to its stored object pointer and quietly re-binds the very
		// objects the evacuation exists to let go of.
		if (bPlaybackContextSuppressed)
		{
			return GetSuppressionContext();
		}
		if (auto LocalAnimation = GetAnimation())
		{
			auto Component = LocalAnimation->GetTypedOuter<UDreamWidgetAnimationComponent>();
			UDreamWidget* Owner = Component != nullptr ? Component->GetWidget() : nullptr;
			// The animation is authored on the asset, where nothing is alive to watch it on. Scrub
			// against the PREVIEW instead -- possible at all because bindings resolve by name against
			// their context, so one sequence answers for either tree.
			if (UDreamWidget* Preview = FDreamWidgetBlueprintEditor::FindPreviewForAnimationContext(Owner))
			{
				return Preview;
			}
			// No preview to scrub against -- between a compile taking it down and the next tick
			// building it again, for one -- and the sentinel stands in, never the authored owner.
			// Bindings resolve against whatever context they are given, so with the owner here
			// Sequencer evaluated the animation into the ASSET's own widgets: a save in that window
			// (the designer's Save compiles first) wrote the animated pose into the asset.
			return GetSuppressionContext();
		}

		return nullptr;
	}

	/** The childless sentinel the playback context parks on. Made the first time it is needed. */
	UDreamWidget* GetSuppressionContext() const
	{
		if (!SuppressionContext.IsValid())
		{
			// Strongly held: the recompile window this parks across runs a garbage collection.
			SuppressionContext = TStrongObjectPtr<UDreamWidget>(
				NewObject<UDreamWidget>(GetTransientPackage(), NAME_None, RF_Transient));
		}
		return SuppressionContext.Get();
	}

	TArray<UObject*> GetEventContexts() const
	{
		TArray<UObject*> Contexts;
		if (auto* Context = GetPlaybackContext())
		{
			Contexts.Add(Context);
		}
		return Contexts;
	}

	auto GetNullSequence()
	{
		static UDreamWidgetAnimation* NullSequence = nullptr;
		if (!NullSequence)
		{
			NullSequence = NewObject<UDreamWidgetAnimation>(GetTransientPackage(), NAME_None);
			NullSequence->AddToRoot();
			NullSequence->GetMovieScene()->SetDisplayRate(FFrameRate(30, 1));
		}
		return NullSequence;
	}

	void SetDreamWidgetAnimation(UDreamWidgetAnimation* NewSequence)
	{
		if (UDreamWidgetAnimation* OldSequence = WeakSequence.Get())
		{
			if (OnSequenceChangedHandle.IsValid())
			{
				OldSequence->OnSignatureChanged().Remove(OnSequenceChangedHandle);
			}
		}

		WeakSequence = NewSequence;
		MarkedSignature = NewSequence != nullptr && NewSequence->GetMovieScene() != nullptr ? NewSequence->GetMovieScene()->GetSignature() : FGuid();

		if (NewSequence)
		{
			OnSequenceChangedHandle = NewSequence->OnSignatureChanged().AddSP(this, &SDreamWidgetAnimationEditorWidgetImpl::OnSequenceChanged);
		}

		if (NewSequence == nullptr)
		{
			Content->SetEnabled(false);
			NoAnimationTextBlock->SetVisibility(EVisibility::Visible);
		}
		else
		{
			Content->SetEnabled(true);
			NoAnimationTextBlock->SetVisibility(EVisibility::Collapsed);
		}

		// If we already have a sequencer open, just assign the sequence -- when it was made for this one's
		// editability. Sequencer reads read-only once, from its init params, and keeps it across
		// ResetToNewRootSequence: a `timeline` animation handed to an editable one could be edited (and
		// the edits were gone at the next compile), and an editor-made one handed to a read-only one
		// stayed locked. A change of editability gets a Sequencer of its own.
		if (Sequencer.IsValid() && NewSequence)
		{
			if (bSequencerReadOnly == !IsSequenceEditable(NewSequence))
			{
				if (Sequencer->GetRootMovieSceneSequence() != NewSequence)
				{
					Sequencer->ResetToNewRootSequence(*NewSequence);
				}
				return;
			}
			ReleaseSequencer();
		}

		// If we're setting the sequence to none, let the sequencer go
		if (!NewSequence)
		{
			if (Sequencer.IsValid())
			{
				ReleaseSequencer();
			}

			Content->SetContent(SNew(STextBlock).Text(LOCTEXT("NothingSelected", "Select a sequence")));
			return;
		}

		// We need to initialize a new sequencer instance
		FSequencerInitParams SequencerInitParams;
		{
			TWeakObjectPtr<UDreamWidgetAnimation> LocalWeakSequence = NewSequence;

			SequencerInitParams.RootSequence = NewSequence ? NewSequence : GetNullSequence();
			SequencerInitParams.EventContexts = TAttribute<TArray<UObject*>>(this, &SDreamWidgetAnimationEditorWidgetImpl::GetEventContexts);
			SequencerInitParams.PlaybackContext = TAttribute<UObject*>(this, &SDreamWidgetAnimationEditorWidgetImpl::GetPlaybackContext);

			TSharedRef<FExtender> AddMenuExtender = MakeShareable(new FExtender);

			AddMenuExtender->AddMenuExtension("AddTracks", EExtensionHook::Before, nullptr,
				FMenuExtensionDelegate::CreateRaw(this, &SDreamWidgetAnimationEditorWidgetImpl::AddPossessMenuExtensions)
			);

			// False for a `timeline` block's sequence the editor cannot write back into its .dui (see
			// IsSequenceEditable) -- the .dui owns it and every compile rebuilds it. Said out loud as well as
			// enforced: a read-only Sequencer with no explanation reads as a broken editor.
			SequencerInitParams.ViewParams.bReadOnly = !IsSequenceEditable(NewSequence);
			if (SequencerInitParams.ViewParams.bReadOnly && NewSequence->IsLanguageOwned())
			{
				UE_LOG(DreamGUIEditor, Display,
					TEXT("[%s].%d Animation \"%s\" is built from a 'timeline' block in this class's .dui, so the animation editor opens it read-only. Edit the .dui, or change the block to 'timeline %s external' to hand the animation to Sequencer for good."),
					ANSI_TO_TCHAR(__FUNCTION__), __LINE__,
					*NewSequence->GetDisplayNameString(), *NewSequence->GetDisplayNameString());
			}
			SequencerInitParams.ViewParams.AddMenuExtender = AddMenuExtender;
			SequencerInitParams.ViewParams.UniqueName = "EmbeddedDreamWidgetAnimationEditor";
			SequencerInitParams.ViewParams.ScrubberStyle = ESequencerScrubberStyle::FrameBlock;
			SequencerInitParams.ViewParams.OnReceivedFocus.BindRaw(this, &SDreamWidgetAnimationEditorWidgetImpl::OnSequencerReceivedFocus);
			SequencerInitParams.ViewParams.OnBuildCustomContextMenuForGuid = FOnBuildCustomContextMenuForGuid::CreateSP(this, &SDreamWidgetAnimationEditorWidgetImpl::BuildBindingContextMenu);
			SequencerInitParams.bEditWithinLevelEditor = false;
			SequencerInitParams.ToolkitHost = ToolkitHost.Pin();
			SequencerInitParams.HostCapabilities.bSupportsCurveEditor = true;
		}

		Sequencer = FModuleManager::LoadModuleChecked<ISequencerModule>("Sequencer").CreateSequencer(SequencerInitParams);
		bSequencerReadOnly = SequencerInitParams.ViewParams.bReadOnly;
		Content->SetContent(Sequencer->GetSequencerWidget());
		Sequencer->GetSelectionChangedObjectGuids().AddSP(this, &SDreamWidgetAnimationEditorWidgetImpl::SyncSelectedWidgetsWithSequencerSelection);
		Sequencer->OnMovieSceneDataChanged().AddSP(this, &SDreamWidgetAnimationEditorWidgetImpl::HandleMovieSceneDataChanged);
		ObserveWidgetSelection();
		ObservePreviewRebuild();
		// Weakly bound: a released sequencer outlives this panel by a frame (see ReleaseSequencer).
		Sequencer->OnMovieSceneBindingsChanged().AddSPLambda(this, [=, this]() {
			if (!WeakSequence.IsValid())return;
			auto MovieScene = WeakSequence->GetMovieScene();
			if (!IsValid(MovieScene))return;
			auto& Bindings = static_cast<const UMovieScene*>(MovieScene)->GetBindings();
			for (auto& BindingItem : Bindings)
			{
				auto ObjectArray = Sequencer->FindObjectsInCurrentSequence(BindingItem.GetObjectGuid());
				if (ObjectArray.Num() > 0)
				{
					if (auto Widget = Cast<UDreamWidget>(ObjectArray[0]))
					{
						MovieScene->SetObjectDisplayName(BindingItem.GetObjectGuid(), FText::FromString(Widget->GetDisplayName()));
					}
				}
			}
			});

		FLevelEditorSequencerIntegrationOptions Options;
		Options.bRequiresLevelEvents = false;
		Options.bRequiresActorEvents = false;
		Options.bForceRefreshDetails = false;

		FLevelEditorSequencerIntegration::Get().AddSequencer(Sequencer.ToSharedRef(), Options);
	}

	/**
	 * Let go of the sequencer now and close it a frame later.
	 *
	 * Deselecting happens inside an input event -- the list toggles, so clicking the selected row again
	 * is a deselect, and so are a list refresh and an undo -- and Slate can be holding the focused
	 * widget's whole path strongly until it has finished that frame's input (FSlateUser::StrongFocusPath,
	 * cleared in FinishedInputThisFrame). With focus still in Sequencer, which is where it is right after
	 * working in it, that path keeps SSequencer alive, and closing then failed
	 * FSequencer::DestroySequencerWidget's "last reference to SSequencer" ensure. Slate can take input
	 * again in its own tick after FinishedInputThisFrame, so the close waits for the core ticker of the
	 * NEXT frame, which runs after that frame's clear.
	 *
	 * Everything the sequencer does to the editor stops here; only the teardown waits. Nothing it still
	 * holds can call back into this panel meanwhile: its raw bindings fire only from its widget, which is
	 * already out of the tree, and the rest are bound weakly.
	 */
	void ReleaseSequencer()
	{
		StopObservingWidgetSelection();
		StopObservingPreviewRebuild();
		Sequencer->SetShowCurveEditor(false);
		FLevelEditorSequencerIntegration::Get().RemoveSequencer(Sequencer.ToSharedRef());
		Sequencer->RestorePreAnimatedState();

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[PendingSequencer = Sequencer, bWaitedAFrame = false](float) mutable
			{
				if (!bWaitedAFrame)
				{
					bWaitedAFrame = true;
					return true;
				}
				PendingSequencer->Close();
				return false;
			}));
		Sequencer = nullptr;
	}

	// sequence select widget handler
	void SyncSelectedWidgetsWithSequencerSelection(TArray<FGuid> ObjectGuids)
	{
		if (Sequencer == nullptr || bUpdatingSequencerSelection)
		{
			return;
		}

		TGuardValue<bool> Guard(bUpdatingSequencerSelection, true);

		UMovieSceneSequence* AnimationSequence = Sequencer->GetFocusedMovieSceneSequence();
		// The context a binding resolves against is a WIDGET -- UDreamWidgetAnimation::LocateBoundObjects
		// casts it to one and walks the name path from there -- and the world context is an object that
		// has a world. This passed the SEQUENCE for both: the cast to UDreamWidget silently failed, so
		// resolution fell back to the stored pointer, and CreateTransientSharedPlaybackState's
		// verify(WorldContext && Sequence) took a null, because an animation asset lives in no world.
		//
		// It had never run. Selecting a track row is what calls this, and until bindings could be
		// created there were no rows to select -- so making the picker work is what woke it up.
		UObject* PlaybackContext = GetPlaybackContext();
		if (AnimationSequence == nullptr || PlaybackContext == nullptr)
		{
			return;
		}
		UDreamWidget* SequencerSelectedWidget = nullptr;
		UDreamUIBehaviour* SequencerSelectedComponent = nullptr;
		for (FGuid Guid : ObjectGuids)
		{
			TArray<UObject*, TInlineAllocator<1>> BoundObjects;
			AnimationSequence->LocateBoundObjects(Guid, PlaybackContext,
				MovieSceneHelpers::CreateTransientSharedPlaybackState(PlaybackContext, AnimationSequence), BoundObjects);
			if (BoundObjects.Num() == 0)
				continue;

			if (auto BoundWidget = Cast<UDreamWidget>(BoundObjects[0]))
			{
				SequencerSelectedWidget = BoundWidget;
			}
			else if (auto BoundComponent = Cast<UDreamUIBehaviour>(BoundObjects[0]))
			{
				SequencerSelectedComponent = BoundComponent;
			}
		}
		if (SequencerSelectedComponent && !SequencerSelectedWidget)
		{
			SequencerSelectedWidget = SequencerSelectedComponent->GetWidget();
		}

		// The live copy again: the selection subsystem is reached through a world, and the sequence's
		// outer is the authored widget, which has none. Even with the resolution above fixed, this
		// half would have gone on selecting nothing.
		if (UDreamWidget* Widget = Cast<UDreamWidget>(PlaybackContext))
		{
			// Sync Selection
			if (auto Selection = UDreamUISelection::GetInstance(Widget->GetWorld()))
			{
				Selection->SelectNone();
				if (SequencerSelectedWidget)
				{
					Selection->SelectWidget(SequencerSelectedWidget);
				}
				if (SequencerSelectedComponent)
				{
					Selection->SelectComponent(SequencerSelectedComponent);
				}
			}
		}
	}

	// ------------------------------------------------------------------ widget selection -> sequencer

	void ObserveWidgetSelection()
	{
		StopObservingWidgetSelection();
		// And the other direction, which never subscribed at all for the same reason -- selecting a
		// widget in the designer has never highlighted its track.
		UDreamWidget* ContextWidget = Cast<UDreamWidget>(GetPlaybackContext());
		UDreamUISelection* Selection = ContextWidget ? UDreamUISelection::GetInstance(ContextWidget->GetWorld()) : nullptr;
		if (Selection)
		{
			ObservedSelection = Selection;
			WidgetSelectionChangedHandle = Selection->OnSelectionChanged.AddSP(this, &SDreamWidgetAnimationEditorWidgetImpl::SyncSequencerSelectionWithSelectedWidgets);
		}
	}

	void StopObservingWidgetSelection()
	{
		if (UDreamUISelection* Selection = ObservedSelection.Get())
		{
			Selection->OnSelectionChanged.Remove(WidgetSelectionChangedHandle);
		}
		ObservedSelection.Reset();
		WidgetSelectionChangedHandle.Reset();
	}

	// ------------------------------------------------------------------ the preview being replaced

	void ObservePreviewRebuild()
	{
		StopObservingPreviewRebuild();
		UDreamWidget* AuthoredWidget = WeakSequence.IsValid() ? WeakSequence->GetTypedOuter<UDreamWidget>() : nullptr;
		ObservedPreviewHost = FDreamWidgetBlueprintEditor::FindPreviewHostForAnimationContext(AuthoredWidget);
		if (TSharedPtr<FDreamWidgetPreviewHost> Host = ObservedPreviewHost.Pin())
		{
			PreviewAboutToRebuildHandle = Host->OnPreviewAboutToRebuild.AddSP(
				this, &SDreamWidgetAnimationEditorWidgetImpl::EvacuateSequencerEntities);
			PreviewRebuiltHandle = Host->OnPreviewRebuilt.AddSP(
				this, &SDreamWidgetAnimationEditorWidgetImpl::ResumeSequencerEvaluation);
		}
	}

	void StopObservingPreviewRebuild()
	{
		if (TSharedPtr<FDreamWidgetPreviewHost> Host = ObservedPreviewHost.Pin())
		{
			Host->OnPreviewAboutToRebuild.Remove(PreviewAboutToRebuildHandle);
			Host->OnPreviewRebuilt.Remove(PreviewRebuiltHandle);
		}
		ObservedPreviewHost.Reset();
		PreviewAboutToRebuildHandle.Reset();
		PreviewRebuiltHandle.Reset();
	}

	/**
	 * Step the sequencer's entity runtime out of every window in which its bound objects die.
	 *
	 * Sequencer groups animation entities under raw bound-object pointers and keeps two maps of
	 * those keys in lockstep. Nothing repairs them when a preview widget goes away: a preview
	 * rebuild broadcasts no replacement at all, and the map a recompile broadcasts can be worse
	 * than nothing -- re-instancing maps every instance to null when it cannot make a replacement
	 * (a failed compile leaves the class abstract), distinct widgets' keys collapse into one, and
	 * the remap's Add silently overwrites. From then on the maps disagree, and the next
	 * empty-group free fails an ensure deep in engine code with nothing of ours on the stack.
	 *
	 * The maps only desync when keys are rewritten under LIVE entities, so the cure is to hold
	 * ZERO object-keyed entities across either window. Parking the playback context on a
	 * childless sentinel widget and forcing one evaluation makes the engine itself unlink every
	 * entity and free every group through the same context-switch path it uses every day, while
	 * everything is still coherent -- and under the sentinel every binding resolves to nothing,
	 * so nothing new is keyed for the rest of the window. Resuming re-resolves against whatever
	 * tree exists by then. Two windows, and both end at the rebuild, because a recompile of this
	 * asset takes the preview down and the next tick builds it again:
	 *
	 *   recompile -- HandleBlueprintPreCompile / OnPreviewRebuilt (see HandleBlueprintCompiled)
	 *   rebuild   -- OnPreviewAboutToRebuild   / OnPreviewRebuilt
	 *
	 * The sentinel is the load-bearing half, learned the hard way: suppressing to NULL was tried
	 * first, and with no context at all binding resolution falls back to its stored object
	 * pointer -- the evacuation evaluation re-bound the very preview widgets it was letting go
	 * of, their keys sat in the maps through re-instancing and the compile's garbage collection,
	 * and the resume's evaluation then freed a group whose key the reverse map no longer agreed
	 * about. Whatever rewrite poisons the maps, an empty map is not rewritable.
	 *
	 * RestorePreAnimatedState runs before each evacuation because writing saved values back
	 * needs the objects they were saved onto; a tick later is an object too late.
	 */
	void EvacuateSequencerEntities()
	{
		if (!Sequencer.IsValid() || bPlaybackContextSuppressed)
		{
			return;
		}
		GetSuppressionContext();
		Sequencer->RestorePreAnimatedState();
		bPlaybackContextSuppressed = true;
		Sequencer->ForceEvaluate();
	}

	void ResumeSequencerEvaluation()
	{
		if (!bPlaybackContextSuppressed)
		{
			return;
		}
		bPlaybackContextSuppressed = false;
		if (Sequencer.IsValid())
		{
			// Resolved bindings still name the dead tree; UMG drops them at the same moment, at
			// the end of FWidgetBlueprintEditor::UpdatePreview.
			DreamGUICompat::EvaluationState(*Sequencer)->ClearObjectCaches(*Sequencer);
			Sequencer->ForceEvaluate();
		}
	}

	void HandleBlueprintPreCompile(UBlueprint* InBlueprint)
	{
		// Only this asset's recompile replaces objects this sequencer binds: bound objects are
		// preview widgets, and the preview's only reinstanced parts are instances of this class.
		if (InBlueprint == nullptr || !WeakSequence.IsValid()
			|| InBlueprint != WeakSequence->GetTypedOuter<UDreamWidgetBlueprint>())
		{
			return;
		}
		EvacuateSequencerEntities();
	}

	void HandleBlueprintCompiled()
	{
		// The preview's rebuild resumes, not the compile's announcement. A compile of this asset takes
		// the preview down (UDreamGUIEditorSubsystem releases it for the recompile) and builds it again
		// a tick later, so resuming here evaluated against a context with no preview behind it, for the
		// rest of the frame the designer's Save writes the asset in. Only a sequencer no preview host
		// answers to has no rebuild coming and resumes now.
		if (!ObservedPreviewHost.IsValid())
		{
			ResumeSequencerEvaluation();
		}
	}

	/** The other half of SyncSelectedWidgetsWithSequencerSelection: picking a widget highlights its tracks. */
	void SyncSequencerSelectionWithSelectedWidgets()
	{
		if (!Sequencer.IsValid() || bUpdatingSequencerSelection)
		{
			return;
		}
		UDreamUISelection* Selection = ObservedSelection.Get();
		if (Selection == nullptr)
		{
			return;
		}
		TGuardValue<bool> Guard(bUpdatingSequencerSelection, true);
		Sequencer->EmptySelection();
		for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : Selection->GetSelectedWidgets())
		{
			if (UDreamWidget* Widget = WeakWidget.Get())
			{
				const FGuid Existing = Sequencer->GetHandleToObject(Widget, /*bCreateHandleIfMissing*/false);
				if (Existing.IsValid())
				{
					Sequencer->SelectObject(Existing);
				}
			}
		}
	}

	// ------------------------------------------------------------------ binding right-click menu

	/** The designer-selected widget, if it may be bound into this sequence at all. */
	UDreamWidget* GetBindableSelectedWidget() const
	{
		// The PLAYBACK context, not the sequence's outer. The selection subsystem is found through a
		// world, and the sequence's outer is the authored widget, which has none -- so asking it for
		// the selection always answered null and every entry that reads the selection was dead.
		UDreamWidget* ContextWidget = Cast<UDreamWidget>(GetPlaybackContext());
		if (ContextWidget == nullptr)
		{
			return nullptr;
		}
		UDreamUISelection* Selection = UDreamUISelection::GetInstance(ContextWidget->GetWorld());
		if (Selection == nullptr || Selection->GetSelectedWidgets().Num() != 1)
		{
			return nullptr;
		}
		UDreamWidget* Widget = Selection->GetSelectedWidgets()[0].Get();
		if (Widget == nullptr || (Widget != ContextWidget && !Widget->IsChildOf(ContextWidget)))
		{
			return nullptr;
		}
		return DreamWidgetAnimation_CanBindWidgetToSequencer(Widget) ? Widget : nullptr;
	}

	void BuildBindingContextMenu(FMenuBuilder& MenuBuilder, FGuid ObjectBinding)
	{
		UDreamWidget* SelectedWidget = GetBindableSelectedWidget();
		if (SelectedWidget == nullptr || !Sequencer.IsValid())
		{
			return;
		}
		// Already bound elsewhere in this animation: replacing would silently merge two bindings.
		const FGuid ExistingId = Sequencer->GetHandleToObject(SelectedWidget, /*bCreateHandleIfMissing*/false);
		if (ExistingId.IsValid() && ExistingId != ObjectBinding)
		{
			return;
		}
		MenuBuilder.AddMenuSeparator();
		MenuBuilder.AddMenuEntry(
			FText::Format(LOCTEXT("ReplaceBindingWithWidget", "Replace with {0}"), FText::FromString(SelectedWidget->GetDisplayName())),
			LOCTEXT("ReplaceBindingWithWidgetTooltip", "Rebind this track to the widget selected in the designer, keeping every section and key."),
			FSlateIcon(),
			FExecuteAction::CreateSP(this, &SDreamWidgetAnimationEditorWidgetImpl::ReplaceBindingWithWidget, MakeWeakObjectPtr(SelectedWidget), ObjectBinding));
	}

	void ReplaceBindingWithWidget(TWeakObjectPtr<UDreamWidget> InWidget, FGuid ObjectBinding)
	{
		UDreamWidget* Widget = InWidget.Get();
		UDreamWidgetAnimation* Sequence = WeakSequence.Get();
		if (Widget == nullptr || Sequence == nullptr || !Sequencer.IsValid())
		{
			return;
		}
		UMovieScene* MovieScene = Sequence->GetMovieScene();
		const FScopedTransaction Transaction(LOCTEXT("ReplaceBinding_Transaction", "Replace Animation Binding"));
		Sequence->Modify();
		MovieScene->Modify();
		const FGuid NewGuid = Sequencer->GetHandleToObject(Widget, /*bCreateHandleIfMissing*/true);
		if (!NewGuid.IsValid() || NewGuid == ObjectBinding)
		{
			return;
		}
		// The children come across too. MoveBindingContents moves TRACKS; a possessable's sub-object
		// bindings -- which is how every visual, layout and behaviour of a DreamUI widget is bound,
		// parented to their widget by UDreamWidgetAnimation::GetParentObject -- are separate
		// possessables that name their parent by GUID. Left alone, they went on naming the GUID this
		// function is about to delete, and the whole sub-tree of tracks stopped resolving.
		TArray<FGuid> ChildBindings;
		for (int32 Index = 0; Index < MovieScene->GetPossessableCount(); ++Index)
		{
			const FMovieScenePossessable& Possessable = MovieScene->GetPossessable(Index);
			if (Possessable.GetParent() == ObjectBinding)
			{
				ChildBindings.Add(Possessable.GetGuid());
			}
		}
		MovieScene->MoveBindingContents(ObjectBinding, NewGuid);
		for (const FGuid& ChildGuid : ChildBindings)
		{
			// Looked up again by GUID rather than held by pointer: the array of possessables is what
			// MoveBindingContents above may have reallocated.
			if (FMovieScenePossessable* Child = MovieScene->FindPossessable(ChildGuid))
			{
				Child->SetParent(NewGuid, MovieScene);
			}
		}
		MovieScene->RemovePossessable(ObjectBinding);
		Sequence->UnbindPossessableObjects(ObjectBinding);
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	}



	void OnSequencerReceivedFocus()
	{
		if (Sequencer.IsValid())
		{
			FLevelEditorSequencerIntegration::Get().OnSequencerReceivedFocus(Sequencer.ToSharedRef());
		}
	}

	void AddPossessMenuExtensions(FMenuBuilder& MenuBuilder)
	{
		if (!WeakSequence.IsValid())return;

		DreamGUICompat::EvaluationState(*Sequencer)->ClearObjectCaches(*Sequencer);
		TSet<UObject*> AllBoundObjects;
		UMovieScene* MovieScene = Sequencer->GetFocusedMovieSceneSequence()->GetMovieScene();
		for (int32 Index = 0; Index < MovieScene->GetPossessableCount(); ++Index)
		{
			FMovieScenePossessable& Possessable = MovieScene->GetPossessable(Index);
			for (TWeakObjectPtr<> WeakObject : Sequencer->FindBoundObjects(Possessable.GetGuid(), Sequencer->GetFocusedTemplateID()))
			{
				if (UObject* Object = WeakObject.Get())
				{
					AllBoundObjects.Add(Object);
				}
			}
		}

		// The selection is where the author already is. Walking a tree picker to find the widget they
		// just clicked on is the kind of step that gets done a hundred times an afternoon, and the
		// binding context menu already reads the selection for "Replace with" -- this is the same
		// question asked before there is a binding to replace.
		if (UDreamWidget* SelectedWidget = GetBindableSelectedWidget())
		{
			const bool bAlreadyBound = AllBoundObjects.Contains(SelectedWidget);
			MenuBuilder.AddMenuEntry(
				FText::Format(LOCTEXT("AddSelectedWidget_Label", "Add Track for {0}"), FText::FromString(SelectedWidget->GetDisplayName())),
				bAlreadyBound
					? LOCTEXT("AddSelectedWidgetBound_Tooltip", "The widget selected in the designer already has a binding in this animation.")
					: LOCTEXT("AddSelectedWidget_Tooltip", "Bind the widget selected in the designer, without hunting for it in the tree below."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateSPLambda(this, [this, WeakSelected = MakeWeakObjectPtr(SelectedWidget)]()
					{
						UDreamWidget* Widget = WeakSelected.Get();
						if (Widget == nullptr || !Sequencer.IsValid())
						{
							return;
						}
						UObject* Bindable = ResolveBindableObject(Widget);
						if (Bindable == nullptr)
						{
							return;
						}
						const FScopedTransaction Transaction(LOCTEXT("AddSelectedWidgetToSequencer", "Add Selected Widget to Sequencer"));
						Sequencer->GetHandleToObject(Bindable, true);
					}),
					FCanExecuteAction::CreateLambda([bAlreadyBound]() { return !bAlreadyBound; })));
		}

		//widget menu
		{
			MenuBuilder.AddSubMenu(
				LOCTEXT("AddWidget_Label", "Add Widget Track"),
				LOCTEXT("AddWidget_Tooltip", "Add a binding to one of widget and allow it to be animated by Sequencer"),
				FNewMenuDelegate::CreateSPLambda(this, [this](FMenuBuilder& SubMenuBuilder)
				{
					SubMenuBuilder.BeginSection("ChooseWidgetSection", LOCTEXT("ChooseWidget", "Choose Widget:"));
					// Re-checked here, not only at the top of AddPossessMenuExtensions: this delegate runs
					// when the author opens the sub-menu, which can be long after the menu was built and
					// after an undo or a delete has taken the animation away. The outer widget is checked
					// for the same reason plus one of its own -- an animation need not live on a widget.
					UDreamWidgetAnimation* PinnedSequence = WeakSequence.Get();
					UDreamWidget* Widget = PinnedSequence != nullptr ? PinnedSequence->GetTypedOuter<UDreamWidget>() : nullptr;
					if (Widget == nullptr)
					{
						SubMenuBuilder.EndSection();
						return;
					}
					SubMenuBuilder.AddWidget(
						SNew(SBox)
						.Padding(4, 0)
						[
							SNew(SDreamWidgetHierarchyPickerView, Widget->GetWorld(), UDreamWidget::StaticClass(), Widget)
							.OnSelectItem_Lambda([=, this](UObject* InItem)
							{
								UDreamWidget* TargetWidget = Cast<UDreamWidget>(InItem);
								if (TargetWidget == nullptr && IsValid(InItem))
								{
									TargetWidget = InItem->GetTypedOuter<UDreamWidget>();
								}
								if (!DreamWidgetAnimation_CanBindWidgetToSequencer(TargetWidget))
								{
									FDreamUIUtils::EditorNotification(LOCTEXT("NestedWidgetNotBindable"
										, "This widget belongs to a nested widget blueprint, so a track bound to it would follow a name path through another asset and break the moment that asset renames it. Animate it inside its own blueprint instead."), false, 8);
									return;
								}
								UObject* Bindable = ResolveBindableObject(InItem);
								if (Bindable == nullptr)
								{
									FDreamUIUtils::EditorNotification(LOCTEXT("NoPreviewForWidget"
										, "This widget has no preview to animate against yet. Compile the Blueprint, or reopen the designer, and try again."), false, 8);
									return;
								}
								const FScopedTransaction Transaction(LOCTEXT("AddWidgetToSequencer", "Add Widget to Sequencer"));
								Sequencer->GetHandleToObject(Bindable, true);
							})
						]
						, FText::GetEmpty()
						, true
					);
					SubMenuBuilder.EndSection();
				}),
				false,
				FSlateIcon()
			);
		}
	}

	void OnSequenceChanged()
	{
		auto Widget = WeakSequence.IsValid() ? WeakSequence->GetTypedOuter<UDreamWidget>() : nullptr;
		// The prefab helper was what a sequence change had to mark dirty. A Widget Blueprint's own
		// dirty state is the Blueprint's, and the sequence lives on it -- marked from
		// HandleMovieSceneDataChanged rather than from here, because the signature also changes when
		// nobody edited anything: a save's PreSave repairs the bindings' editor helpers through Modify.
	}

	/**
	 * An edit made in Sequencer is an edit to the Blueprint.
	 *
	 * The class carries a copy of every animation, taken when it compiles, and PIE recompiles only a
	 * Blueprint marked dirty -- so a key changed here kept playing its old value in PIE until something
	 * else happened to dirty the asset. Marked once per dirty spell: a drag notifies on every mouse move.
	 */
	void HandleMovieSceneDataChanged(EMovieSceneDataChangeType InChangeType)
	{
		// What the view shows changed, not what the animation holds.
		if (InChangeType == EMovieSceneDataChangeType::RefreshTree || InChangeType == EMovieSceneDataChangeType::ActiveMovieSceneChanged)
		{
			return;
		}
		UDreamWidgetAnimation* Sequence = WeakSequence.Get();
		// A `timeline` block's animation: the edit is written into the block, or said to be one the file cannot hold --
		// the next compile rebuilds the animation from the file either way. A drag of keys holds a transaction open from
		// the press to the release and notifies on every mouse move, so inside one the write waits for it to close
		// (HandleTransactionStateChanged) and happens once, inside it: one file write, and one undo step for the keys and
		// the file. Asked before the signature, which Sequencer may hold back until that transaction closes; a write that
		// finds nothing changed writes nothing.
		const bool bTimeline = Sequence != nullptr && !bWritingTimeline && FDreamUITimelineWriteBack::CanWriteBack(Sequence);
		const bool bInsideTransaction = GEditor != nullptr && GEditor->IsTransactionActive();
		if (bTimeline && bInsideTransaction)
		{
			bTimelineWritePending = true;
		}
		// Only a change of what the animation holds: Sequencer re-reads its data after any undo that creates or destroys
		// an object anywhere in the editor, and notifies that too -- which marked this Blueprint for a recompile when an
		// actor was put back in the level.
		const UMovieScene* MovieScene = Sequence != nullptr ? Sequence->GetMovieScene() : nullptr;
		const FGuid Signature = MovieScene != nullptr ? MovieScene->GetSignature() : FGuid();
		if (Signature == MarkedSignature)
		{
			return;
		}
		MarkedSignature = Signature;
		UDreamWidgetBlueprint* Blueprint = Sequence != nullptr ? Sequence->GetTypedOuter<UDreamWidgetBlueprint>() : nullptr;
		// A change made outside any transaction is written as it comes.
		if (bTimeline && !bInsideTransaction)
		{
			WriteTimeline();
		}
		// A clean package as well: an edit made here has already dirtied it through Modify, and
		// Sequencer also notifies when it merely re-reads its data -- it hears every undo that touches
		// any sequence in the editor, this asset's or not.
		if (Blueprint == nullptr || Blueprint->Status == BS_Dirty || !Blueprint->GetOutermost()->IsDirty())
		{
			return;
		}
		FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	}

	/** The shown `timeline` animation written into its block, or a notice that it could not be. */
	void WriteTimeline()
	{
		UDreamWidgetAnimation* Sequence = WeakSequence.Get();
		UDreamWidgetBlueprint* Blueprint = Sequence != nullptr ? Sequence->GetTypedOuter<UDreamWidgetBlueprint>() : nullptr;
		if (Sequence == nullptr || bWritingTimeline || !FDreamUITimelineWriteBack::CanWriteBack(Sequence))
		{
			return;
		}
		// Writing re-keys the sequence to what the file now builds (and can straighten a key), which is not another edit to write.
		TGuardValue<bool> Writing(bWritingTimeline, true);
		FText Reason;
		if (!FDreamUITimelineWriteBack::WriteAnimation(Blueprint, Sequence, Reason))
		{
			const FText Message = FText::Format(LOCTEXT("TimelineNotWritten",
				"This edit of '{0}' could not be written into its timeline block, and the next compile will undo it: {1}"),
				FText::FromString(Sequence->GetDisplayNameString()), Reason);
			UE_LOG(DreamGUIEditor, Warning, TEXT("[%s].%d %s"), ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *Message.ToString());
			FNotificationInfo Info(Message);
			Info.ExpireDuration = 6.0f;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
	}

	/**
	 * The end of the transaction an edit of a `timeline` animation was made in: its write, once. PreTransactionFinalized
	 * is the last moment the transaction is still open (UTransBuffer::End), so the file joins the step that moved the
	 * keys; a cancelled one has put the keys back, and there is nothing to write.
	 */
	void HandleTransactionStateChanged(const FTransactionContext&, ETransactionStateEventType InState)
	{
		if (InState == ETransactionStateEventType::TransactionCanceled)
		{
			bTimelineWritePending = false;
		}
		else if (InState == ETransactionStateEventType::PreTransactionFinalized && bTimelineWritePending)
		{
			bTimelineWritePending = false;
			WriteTimeline();
		}
	}
private:
	TSharedRef<FExtender> GetAddTrackSequencerExtender(const TSharedRef<FUICommandList> CommandList, const TArray<UObject*> ContextSensitiveObjects)
	{
		TSharedRef<FExtender> AddTrackMenuExtender(new FExtender());
		AddTrackMenuExtender->AddMenuExtension(
			SequencerMenuExtensionPoints::AddTrackMenu_PropertiesSection,
			EExtensionHook::Before,
			CommandList,
			FMenuExtensionDelegate::CreateRaw(this, &SDreamWidgetAnimationEditorWidgetImpl::ExtendSequencerAddTrackMenu, ContextSensitiveObjects));
		return AddTrackMenuExtender;
	}

	void ExtendSequencerAddTrackMenu(FMenuBuilder& AddTrackMenuBuilder, const TArray<UObject*> ContextObjects)
	{
		if (ContextObjects.Num() != 1)return;
		// This extender is registered with the process-wide manager, so it fires for every sequencer
		// in the editor -- another designer's, the level editor's, anyone's. The entries below
		// write into *this* editor's sequencer, so only the widgets of this editor's own prefab may
		// see them; anything else got duplicate menu items whose click landed in the wrong sequence
		// (or dereferenced a null sequencer).
		{
			// The PLAYBACK context, for the same reason the selection helper uses it: a binding's
			// object is the live PREVIEW widget, and asking whether that is a child of the ASSET's
			// authored root is asking about two different trees -- the answer is always no, so this
			// returned before adding anything and every binding's track menu came up with the
			// Components and SubObjects sections missing. They were not empty; they were never built.
			UDreamWidget* ContextWidget = Cast<UDreamWidget>(GetPlaybackContext());
			UDreamWidget* TargetWidget = Cast<UDreamWidget>(ContextObjects[0]);
			if (TargetWidget == nullptr && ContextObjects[0] != nullptr)
			{
				TargetWidget = ContextObjects[0]->GetTypedOuter<UDreamWidget>();
			}
			if (!Sequencer.IsValid() || ContextWidget == nullptr || TargetWidget == nullptr
				|| !(TargetWidget == ContextWidget || TargetWidget->IsChildOf(ContextWidget)))
			{
				return;
			}
		}

		if (auto Widget = Cast<UDreamWidget>(ContextObjects[0]))
		{
			//component
			AddTrackMenuBuilder.BeginSection("Components", LOCTEXT("ComponentsSection", "Components"));
			for (auto Component : Widget->GetAllComponents())
			{
				if (Component)
				{
					AddTrackMenuBuilder.AddMenuEntry(
						FText::Format(LOCTEXT("ComponentLabelFormat", "{0} ({1})"), FText::FromString(Component->GetName()), FText::FromString(Component->GetClass()->GetName())),
						FText::FromString(Component->GetPathDisplayName()), FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([=, this]() {
							const FScopedTransaction Transaction(LOCTEXT("AddComponentToSequencer", "Add component to Sequencer"));
							Sequencer->GetHandleToObject(Component, true);
							}))
					);
				}
			}
			AddTrackMenuBuilder.EndSection();

			//sub objects
			AddTrackMenuBuilder.BeginSection("SubObjects", LOCTEXT("SubObjectsSection", "SubObjects"));
			{
				if (auto Visual = Widget->GetVisual())
				{
					AddTrackMenuBuilder.AddMenuEntry(
						FText::Format(LOCTEXT("WidgetVisualLabelFormat", "{0} ({1})"), FText::FromString(Visual->GetName()), FText::FromString(Visual->GetClass()->GetName())),
						FText::FromString(Visual->GetPathDisplayName()), FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([=, this]() {
							const FScopedTransaction Transaction(LOCTEXT("AddVisualToSequencer", "Add visual to Sequencer"));
							Sequencer->GetHandleToObject(Visual, true);
							}))
					);
				}
				if (auto LayoutContainer = Widget->GetLayoutContainer())
				{
					AddTrackMenuBuilder.AddMenuEntry(
						FText::Format(LOCTEXT("WidgetLayoutContainerLabelFormat", "{0} ({1})"), FText::FromString(LayoutContainer->GetName()), LayoutContainer->GetClass()->GetDisplayNameText()),
						FText::FromString(LayoutContainer->GetPathDisplayName()), FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([=, this]() {
							const FScopedTransaction Transaction(LOCTEXT("AddLayoutContainerToSequencer", "Add LayoutContainer to Sequencer"));
							Sequencer->GetHandleToObject(LayoutContainer, true);
							}))
					);
				}
				if (auto LayoutSelf = Widget->GetLayoutSelf())
				{
					AddTrackMenuBuilder.AddMenuEntry(
						FText::Format(LOCTEXT("WidgetLayoutSelfLabelFormat", "{0} ({1})"), FText::FromString(LayoutSelf->GetName()), FText::FromString(LayoutSelf->GetClass()->GetName())),
						FText::FromString(LayoutSelf->GetPathDisplayName()), FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([=, this]() {
							const FScopedTransaction Transaction(LOCTEXT("AddLayoutSelfToSequencer", "Add LayoutSelf to Sequencer"));
							Sequencer->GetHandleToObject(LayoutSelf, true);
							}))
					);
				}
			}
			AddTrackMenuBuilder.EndSection();

			// A control's own root is bare by construction -- UDreamButton IS its face, and the rect
			// block, the size box and the UUIButton all sit on the child named "Face" -- so the two
			// sections above come out EMPTY for one, and Sequencer has no track editor for the Style
			// struct that is nearly all a control declares. Binding a control therefore produced a
			// row with nothing that could be animated on it, which reads as "controls cannot be
			// animated" rather than as "you are one level too high".
			//
			// Offering the parts is safe where offering the whole subtree is not: a part is named by
			// CollectParts in C++, so a binding path through one is a compile-time contract, while
			// the rest of a nested instance's tree is another asset's names. The path resolves at
			// play time through the real Children -- ResolveWidgetPath never consulted the editor's
			// nested-instance boundary -- so a part binding works exactly like any other.
			if (UDreamUIControl* Control = Cast<UDreamUIControl>(Widget))
			{
				TArray<TPair<FName, UDreamWidget*>> Parts;
				Control->GetBoundParts(Parts);
				if (Parts.Num() > 0)
				{
					AddTrackMenuBuilder.BeginSection("ControlParts", LOCTEXT("ControlPartsSection", "Control Parts"));
					for (const TPair<FName, UDreamWidget*>& Part : Parts)
					{
						UDreamWidget* PartWidget = Part.Value;
						AddTrackMenuBuilder.AddMenuEntry(
							FText::Format(LOCTEXT("ControlPartLabelFormat", "{0} ({1})"),
								FText::FromName(Part.Key), FText::FromString(PartWidget->GetClass()->GetName())),
							FText::Format(LOCTEXT("ControlPartTooltip", "Bind {0}, the part this control builds under that name. Its own visual and components can then be tracked from its row."),
								FText::FromName(Part.Key)),
							FSlateIcon(),
							FUIAction(FExecuteAction::CreateLambda([=, this]()
							{
								const FScopedTransaction Transaction(LOCTEXT("AddControlPartToSequencer", "Add Control Part to Sequencer"));
								Sequencer->GetHandleToObject(PartWidget, true);
							})));
					}
					AddTrackMenuBuilder.EndSection();
				}
			}
		}
		
		{
			struct FMaterialSlotCandidate
			{
				UObject* Target = nullptr;
				FName SlotId = NAME_None;
				FText Label;
			};

			// Offer slots on the selected object itself, and -- when a widget row is selected -- on its
			// Visual and its attached behaviours so authors do not have to find the Visual sub-object first.
			TArray<UObject*> MaterialTargets;
			MaterialTargets.Add(ContextObjects[0]);
			if (UDreamWidget* Widget = Cast<UDreamWidget>(ContextObjects[0]))
			{
				if (UDreamVisual* Visual = Widget->GetVisual())
				{
					MaterialTargets.AddUnique(Visual);
				}
				for (UDreamUIBehaviour* Behaviour : Widget->GetAllComponents())
				{
					if (Behaviour != nullptr)
					{
						MaterialTargets.AddUnique(Behaviour);
					}
				}
			}

			TArray<FMaterialSlotCandidate> Candidates;
			for (UObject* Target : MaterialTargets)
			{
				if (Target == nullptr)
				{
					continue;
				}
				TArray<FDreamUIMaterialSlotInfo> Slots;
				FDreamUIMaterialSlots::GetSlots(Target, Slots);
				for (const FDreamUIMaterialSlotInfo& Info : Slots)
				{
					if (FDreamUIMaterialSlots::GetMaterial(Target, Info.SlotId) == nullptr)
					{
						continue;
					}
					FMaterialSlotCandidate Candidate;
					Candidate.Target = Target;
					Candidate.SlotId = Info.SlotId;
					Candidate.Label = Target == ContextObjects[0]
						? Info.DisplayName
						: FText::Format(LOCTEXT("MaterialSlotTargetFormat", "{0} ({1})"), Info.DisplayName, FText::FromString(Target->GetClass()->GetName()));
					Candidates.Add(Candidate);
				}
			}

			if (Candidates.Num() > 0)
			{
				AddTrackMenuBuilder.BeginSection("Materials", LOCTEXT("MaterialsSection", "Materials"));
				for (const FMaterialSlotCandidate& Candidate : Candidates)
				{
					FUIAction AddMaterialAction(FExecuteAction::CreateRaw(this, &SDreamWidgetAnimationEditorWidgetImpl::AddMaterialTrack,
						Candidate.Target, Candidate.SlotId, Candidate.Label));
					FText AddMaterialToolTip = FText::Format(LOCTEXT("MaterialSlotToolTipFormat", "Add a material track for {0}."), Candidate.Label);
					AddTrackMenuBuilder.AddMenuEntry(Candidate.Label, AddMaterialToolTip, FSlateIcon(), AddMaterialAction);
				}
				AddTrackMenuBuilder.EndSection();
			}
		}
	}

	void AddMaterialTrack(UObject* TargetObject, FName SlotId, FText MaterialPropertyDisplayName)
	{
		if (TargetObject == nullptr || SlotId == NAME_None || !Sequencer.IsValid())
		{
			return;
		}
		FGuid ObjectHandle = Sequencer->GetHandleToObject(TargetObject);
		if (ObjectHandle.IsValid() && Sequencer->GetFocusedMovieSceneSequence() != nullptr)
		{
			UMovieScene* MovieScene = Sequencer->GetFocusedMovieSceneSequence()->GetMovieScene();

			if (MovieScene == nullptr || MovieScene->IsReadOnly())
			{
				return;
			}

			bool bTrackAlreadyExists = false;
			for (UMovieSceneTrack* Track : MovieScene->FindTracks(UMovieSceneDreamUIMaterialTrack::StaticClass(), ObjectHandle))
			{
				const UMovieSceneDreamUIMaterialTrack* MaterialTrack = Cast<UMovieSceneDreamUIMaterialTrack>(Track);
				if (MaterialTrack != nullptr && (MaterialTrack->GetPropertyName() == SlotId || Track->GetTrackName() == SlotId))
				{
					bTrackAlreadyExists = true;
					break;
				}
			}
			if (!bTrackAlreadyExists)
			{
				const FScopedTransaction Transaction(LOCTEXT("AddWidgetMaterialTrack", "Add widget material track"));

				MovieScene->Modify();

				auto NewTrack = Cast<UMovieSceneDreamUIMaterialTrack>(MovieScene->AddTrack(UMovieSceneDreamUIMaterialTrack::StaticClass(), ObjectHandle));
				if (NewTrack != nullptr)
				{
					NewTrack->Modify();
					NewTrack->SetPropertyName(SlotId);
					NewTrack->SetDisplayName(FText::Format(LOCTEXT("TrackDisplayNameFormat", "{0}"), MaterialPropertyDisplayName));

					Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
				}
			}
		}
	}
private:
	TWeakObjectPtr<UDreamWidgetAnimation> WeakSequence;
	/** The animation's signature when its Blueprint was last marked for it (or when it was shown); see HandleMovieSceneDataChanged. */
	FGuid MarkedSignature;
	/** A write-back in progress: reading the sequence can straighten a key, and that is not another edit to write. */
	bool bWritingTimeline = false;
	/** An edit of the shown timeline made inside a transaction that has not closed yet: written when it does. */
	bool bTimelineWritePending = false;
	FDelegateHandle TransactionStateHandle;

	/**
	 * Whether Sequencer may edit this animation: one the animation editor made, or a `timeline` block's whose .dui the
	 * editor can write the edit back into (FDreamUITimelineWriteBack).
	 */
	static bool IsSequenceEditable(const UDreamWidgetAnimation* InSequence)
	{
		return InSequence != nullptr && (InSequence->IsEditable() || FDreamUITimelineWriteBack::CanWriteBack(InSequence));
	}
	TWeakObjectPtr<UDreamUISelection> ObservedSelection;
	FDelegateHandle WidgetSelectionChangedHandle;
	/** Weak, because the host outlives nothing here and this panel must not keep a designer alive. */
	TWeakPtr<FDreamWidgetPreviewHost> ObservedPreviewHost;
	FDelegateHandle PreviewAboutToRebuildHandle;
	FDelegateHandle PreviewRebuiltHandle;
	FDelegateHandle BlueprintPreCompileHandle;
	FDelegateHandle BlueprintCompiledHandle;
	/** True from an evacuation to its resume; GetPlaybackContext answers the sentinel throughout. */
	bool bPlaybackContextSuppressed = false;
	/** A childless widget nothing can resolve under. See EvacuateSequencerEntities and GetSuppressionContext. */
	mutable TStrongObjectPtr<UDreamWidget> SuppressionContext;
	/** What the open Sequencer was made with; it reads bReadOnly once, at creation. See SetDreamWidgetAnimation. */
	bool bSequencerReadOnly = false;

	TSharedPtr<SBox> Content;
	TSharedPtr<ISequencer> Sequencer;

	FDelegateHandle OnSequenceChangedHandle;

	TSharedPtr<STextBlock> NoAnimationTextBlock;

	/** The asset editor that created this Sequencer if any. Weak on purpose: the designer's host
	 *  strong-owns its toolkit, which strong-owns this widget -- a strong pointer here closes that loop
	 *  and the toolkit never destructs, leaving the asset registered as open after its window is gone. */
	TWeakPtr<IToolkitHost> ToolkitHost;

	FDelegateHandle SequencerAddTrackExtenderHandle;
};

void SDreamWidgetAnimationEditorWidget::Construct(const FArguments&)
{
	ChildSlot
	[
		SAssignNew(Impl, SDreamWidgetAnimationEditorWidgetImpl)
	];
}

FText SDreamWidgetAnimationEditorWidget::GetDisplayLabel() const
{
	return Impl.Pin()->GetDisplayLabel();
}

TSharedPtr<ISequencer> SDreamWidgetAnimationEditorWidget::GetSequencer() const
{
	return Impl.Pin()->GetSequencer();
}

void SDreamWidgetAnimationEditorWidget::SetToolkitHost(TSharedPtr<IToolkitHost> InToolkitHost)
{
	if (TSharedPtr<SDreamWidgetAnimationEditorWidgetImpl> PinnedImpl = Impl.Pin())
	{
		PinnedImpl->SetToolkitHost(InToolkitHost);
	}
}

void SDreamWidgetAnimationEditorWidget::AssignSequence(UDreamWidgetAnimation* NewDreamWidgetAnimation)
{
	Impl.Pin()->SetDreamWidgetAnimation(NewDreamWidgetAnimation);
}

UDreamWidgetAnimation* SDreamWidgetAnimationEditorWidget::GetSequence() const
{
	return Impl.Pin()->GetAnimation();
}

#undef LOCTEXT_NAMESPACE
