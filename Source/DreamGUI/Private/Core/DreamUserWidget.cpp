// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/DreamUserWidget.h"
#include "Core/DreamUIEachBindingHandler.h"
#include "Core/DreamUIForAdapter.h"
#include "Core/DreamWidgetTree.h"
#include "Core/DreamVisualState.h"
#include "Core/DreamWidgetGeneratedClass.h"
#include "Core/DreamUIInputServices.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamUIProfilerInternal.h"
#include "Core/DreamUIRuntimeObject.h"
#include "Core/DreamScreenUISubsystem.h"
#include "Core/Components/DreamCanvas.h"
#include "Event/DreamGestureEventData.h"
#include "Event/DreamKeyEventData.h"
#include "Interaction/DreamDragDropOperation.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Animation/DreamWidgetAnimation.h"
#include "Animation/DreamWidgetAnimationPlayer.h"
#include "Animation/DreamUISequence.h"
#include "Interaction/DreamContentWidget.h"
// BindEventBindings routes to FDreamUIEventDelegate events as well as to multicast delegates.
#include "Event/DreamUIEventDelegate.h"
#include "DreamGUI.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Core/DreamUIBindingObserver.h"
#include "Core/DreamWidgetViewModelSlot.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"
#include "ViewModel/DreamViewModel.h"
#include "ViewModel/DreamViewModelSubsystem.h"
#include "DreamGUIEngineCompat.h"

namespace DreamUserWidgetBindingLocal
{
	/**
	 * Read when a widget's bindings resolve (Initialize), so it decides for the widgets made after it is set. The
	 * subscribe-or-poll ruling is the one behaviour change recompiling into recorded dependencies brings: a FieldNotify
	 * member written without a broadcast is no longer picked up by a poll. This puts the poll back to tell the two
	 * failures apart -- "nothing announces it" from "it never changes".
	 */
	static TAutoConsoleVariable<int32> CVarForcePoll(
		TEXT("DreamUI.Binding.ForcePoll"),
		0,
		TEXT("1: every property binding compiled with recorded dependencies is polled every frame instead of subscribed to ")
		TEXT("the paths it reads. Applies to widgets initialized after it is set. For finding a value that does not update ")
		TEXT("because nothing announces its change."),
		ECVF_Default);

	/** DreamUI.Binding.Dump: every live user widget with bindings, how they are driven, and why each polled one is. */
	static void DumpBindings()
	{
		int32 WidgetCount = 0;
		UDreamUserWidget::FBindingCounts Totals;
		for (TObjectIterator<UDreamUserWidget> It; It; ++It)
		{
			UDreamUserWidget* Widget = *It;
			// Instances only: a class default object or an archetype resolves nothing and is not on screen.
			if (!IsValid(Widget) || Widget->IsTemplate() || !Widget->HasPropertyBindings())
			{
				continue;
			}
			++WidgetCount;
			const UDreamUserWidget::FBindingCounts Counts = Widget->GetBindingCounts();
			Totals.Subscribed += Counts.Subscribed;
			Totals.Polled += Counts.Polled;
			Totals.Constant += Counts.Constant;
			Totals.Legacy += Counts.Legacy;
			Totals.LegacyPolled += Counts.LegacyPolled;
			UE_LOG(DreamGUI, Display, TEXT("%s (%s): %d subscribed, %d polled, %d constant, %d legacy (%d of them polled)"),
				*Widget->GetClass()->GetName(), *Widget->GetPathName(),
				Counts.Subscribed, Counts.Polled, Counts.Constant, Counts.Legacy, Counts.LegacyPolled);
			TArray<FString> Lines;
			Widget->DescribePolledBindings(Lines);
			for (const FString& Line : Lines)
			{
				UE_LOG(DreamGUI, Display, TEXT("    polled  %s"), *Line);
			}
		}
		UE_LOG(DreamGUI, Display, TEXT("DreamUI.Binding.Dump: %d widget(s) with bindings; %d subscribed, %d polled, %d constant, %d legacy (%d of them polled)."),
			WidgetCount, Totals.Subscribed, Totals.Polled, Totals.Constant, Totals.Legacy, Totals.LegacyPolled);
	}

	static FAutoConsoleCommand DumpCommand(
		TEXT("DreamUI.Binding.Dump"),
		TEXT("Log every live DreamGUI user widget with property bindings: how many are subscribed, polled, constant and legacy, ")
		TEXT("and for each polled one with recorded dependencies, the member that keeps it on the poll."),
		FConsoleCommandDelegate::CreateStatic(&DumpBindings));
}

namespace DreamUserWidgetViewModelLocal
{
	/**
	 * The user widget whose contents InWidget belongs to: the nearest UDreamUserWidget up the parent chain -- or, where
	 * the chain ends at a content root not yet hung under its owner, the user widget whose tree object holds that root.
	 *
	 * The second half is what makes a component's `= parent` entry findable while it initializes. A nested user widget
	 * is initialized inside its host's InitializeWidgetStatic, after the instanced tree's parent links are rebuilt but
	 * before its root is parented under the host; the tree object, outered to the host and already the host's
	 * WidgetTree, is the one link up that exists at that moment.
	 */
	UDreamUserWidget* FindEnclosingUserWidget(const UDreamWidget* InWidget)
	{
		const UDreamWidget* Current = InWidget;
		// Bounded: a parent chain is only acyclic while nothing has corrupted it.
		for (int32 Guard = 0; Current != nullptr && Guard < 4096; ++Guard)
		{
			if (UDreamWidget* Parent = Current->GetParent())
			{
				if (UDreamUserWidget* UserWidget = Cast<UDreamUserWidget>(Parent))
				{
					return UserWidget;
				}
				Current = Parent;
				continue;
			}
			const UDreamWidgetTree* Tree = Cast<UDreamWidgetTree>(Current->GetOuter());
			UDreamUserWidget* Owner = Tree != nullptr ? Cast<UDreamUserWidget>(Tree->GetOuter()) : nullptr;
			return Owner != nullptr && Owner != InWidget && Owner->GetWidgetTree() == Tree ? Owner : nullptr;
		}
		return nullptr;
	}

	/**
	 * The nearest enclosing user widget with a `viewmodels` entry whose objects fit InClass -- declared as InClass or
	 * below it -- and, with InSourceName, of that name. OutVariable receives the entry's variable.
	 */
	UDreamUserWidget* FindParentViewModelSource(const UDreamUserWidget* InWidget, const UClass* InClass, FName InSourceName, FName& OutVariable)
	{
		OutVariable = NAME_None;
		if (InClass == nullptr)
		{
			return nullptr;
		}
		TArray<FDreamWidgetViewModelSlot> Slots;
		int32 Guard = 0;
		for (UDreamUserWidget* Ancestor = FindEnclosingUserWidget(InWidget); Ancestor != nullptr && Guard < 256;
			Ancestor = FindEnclosingUserWidget(Ancestor), ++Guard)
		{
			UDreamWidgetGeneratedClass::CollectViewModelSlots(Ancestor->GetClass(), Slots);
			for (const FDreamWidgetViewModelSlot& Slot : Slots)
			{
				if (Slot.Class != nullptr && Slot.Class->IsChildOf(InClass)
					&& (InSourceName.IsNone() || Slot.VariableName == InSourceName))
				{
					OutVariable = Slot.VariableName;
					return Ancestor;
				}
			}
		}
		return nullptr;
	}
}

/**
 * Bring a freshly built hierarchy to life, exactly as the prefab loader does at the end of a load.
 *
 * BeginPlay is gated on the MANAGER having begun play, not the world. The prefab loader learned
 * that the hard way and left a note: World->HasBegunPlay() returns false even when called from
 * BeginPlay. When it has not, the manager's own OnWorldBeginPlay picks these up later.
 */
bool DreamWidget_ShouldEditorExpandContents(const UDreamWidget* InWidget)
{
	if (!IsValid(InWidget))
	{
		return false;
	}
	if (!InWidget->IsA<UDreamUserWidget>())
	{
		// A plain widget's children are its own hierarchy. Nothing to hide.
		return true;
	}
	// Walk up rather than asking the editor which asset is open: the outermost instance on this path
	// is the one being edited, and that is decidable from the widget alone. In the designer the walk
	// stops at the design canvas's root agent; at runtime, at whatever the screen was added to.
	for (const UDreamWidget* Ancestor = InWidget->GetParent(); Ancestor != nullptr; Ancestor = Ancestor->GetParent())
	{
		if (Ancestor->IsA<UDreamUserWidget>())
		{
			return false;
		}
	}
	return true;
}

void CollectDreamEditorChildren(UDreamWidget* InWidget, TArray<UDreamWidget*>& OutChildren)
{
	if (!IsValid(InWidget))
	{
		return;
	}
	if (DreamWidget_ShouldEditorExpandContents(InWidget))
	{
		OutChildren.Append(InWidget->GetChildren());
		return;
	}
	// A nested instance. Its own contents are another asset's; its slots are holes this host is
	// invited to fill, so those are the only thing it shows -- named, in the order the class declares
	// them, and present whether or not anything is in them yet. An empty slot the author cannot see
	// is a slot nobody uses.
	const UDreamUserWidget* Nested = Cast<UDreamUserWidget>(InWidget);
	if (Nested == nullptr)
	{
		return;
	}
	// The CLASS, not this instance's tree: a native control has no tree object to read slots off,
	// and asking the instance would show the author no rows at all for one.
	TArray<FName> Declared;
	UDreamUserWidget::CollectDeclaredSlotNames(Nested->GetClass(), Declared);
	for (const FName& SlotName : Declared)
	{
		if (UDreamWidget* SlotWidget = Nested->FindSlotWidget(SlotName))
		{
			OutChildren.Add(SlotWidget);
		}
	}
}

void CollectDreamWidgetsToNestedBoundary(UDreamWidget* InRoot, TArray<UDreamWidget*>& OutWidgets, bool bIncludeRoot)
{
	if (!IsValid(InRoot))
	{
		return;
	}
	if (bIncludeRoot)
	{
		OutWidgets.Add(InRoot);
	}
	TArray<UDreamWidget*> Children;
	CollectDreamEditorChildren(InRoot, Children);
	for (UDreamWidget* Child : Children)
	{
		CollectDreamWidgetsToNestedBoundary(Child, OutWidgets, true);
	}
}

void ReconcileDreamWidgetHierarchy(UDreamWidget* InRoot)
{
	// Everything this subtree inherits from the parent it was just attached to. OnRegister does
	// this itself only for a hierarchy ROOT; a subtree parented through SetParentBeforeRegister
	// raises no attach event, so without this it registers holding its birth defaults -- visible
	// under a hidden parent, raycastable under a disabled one, off the parent's render canvas, and
	// placed wherever it was last composed instead of on its parent (a control made at its default
	// position on a world-space panel sat at the world origin).
	// One call here rather than at each of the four call sites, because this function IS the seam
	// every one of them goes through. After the OnRegister loop rather than before it: registration
	// is what refreshes the render-transform bits the world transform is composed from.
	if (InRoot->GetParent() != nullptr)
	{
		InRoot->RefreshInheritedStateFromParentChain();
	}
	else
	{
		// A hierarchy root inherits no state -- OnRegister ran the state walks for it -- but it still has a
		// place: its own transform, over the scene component its canvas follows or over nothing, and
		// nothing had composed that either. A root's contents are hung under it before this point
		// (instancing, duplication, the rebuild after a recompile), each part composed against whatever the
		// root was at that moment, and a copy's world transforms are not copied at all -- only what a widget
		// serializes is -- so a copy of a root standing off the origin sat AT the origin, its whole subtree
		// with it, until something moved it. The same recompute the parented branch ends with, after the
		// same OnRegister loop and for the same reason.
		InRoot->CalculateObjectToWorldTransform(true);
	}

	if (UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(InRoot->GetWorld()))
	{
		// A layout tree is collected once and cached against the widget it is rooted at, and nothing
		// invalidates that cache when a widget appears -- so a subtree registered after its ancestor's
		// tree was cached is laid out by nobody, and keeps its authored defaults until something
		// re-dirties everything top-down (a viewport resize). That is how a list cell created on a
		// second pass ends up drawn as a 100x100 block of overlapping text.
		//
		// Only ancestors: a cached tree not rooted above this subtree cannot contain it. Bounded,
		// because a parent chain is only acyclic while nothing has corrupted it.
		UDreamWidget* Parent = InRoot->GetParent();
		int32 DepthGuard = 0;
		for (UDreamWidget* Ancestor = Parent;
			Ancestor != nullptr && DepthGuard < 256;
			Ancestor = Ancestor->GetParent(), ++DepthGuard)
		{
			Manager->MarkRebuildLayoutTree(Ancestor);
		}
		// Dropping the cache only decides what the next pass would see; something still has to ask for
		// a pass. Ask on the parent, since that is the widget whose contents just changed.
		if (Parent != nullptr)
		{
			Manager->AddLayoutDirtyWidget(Parent);
		}

	}
}

void BeginRegisteredDreamWidget(UDreamWidget* Widget)
{
	if (IsValid(Widget) && Widget->HasRegistered() && !Widget->HasBegunPlay()) Widget->BeginPlay();
}

void RegisterDreamWidgetHierarchy(UDreamWidget* InRoot)
{
	if (!IsValid(InRoot))
	{
		return;
	}
	TArray<UDreamWidget*> AllWidgets;
	UDreamWidget::CollectChildrenWidgets(InRoot, AllWidgets, true);

	// Parents before children, which CollectChildrenWidgets already gives us: OnRegister reads the
	// parent link to reconcile panel slots.
	for (UDreamWidget* Widget : AllWidgets)
	{
		if (IsValid(Widget))
		{
			Widget->OnRegister();
		}
	}

	ReconcileDreamWidgetHierarchy(InRoot);
	const auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(InRoot->GetWorld());
	if (Manager && Manager->HasBegunPlay())
	{
		for (UDreamWidget* Widget : AllWidgets) BeginRegisteredDreamWidget(Widget);
	}
}

namespace DreamUserWidgetDuplicateLocal
{
	/**
	 * Hand every DUPLICATED user widget the copy it was actually given.
	 *
	 * UDreamWidget::DuplicateSubtree deep-copies contents and re-aims intra-subtree references, but a
	 * nested user widget's WidgetTree is neither: it is a plain object property holding a
	 * UDreamWidgetTree, which the counterpart map does not cover, so the copy came out pointing at
	 * the SOURCE's tree -- and nothing ever initialized it. The consequences were all silent:
	 * GetContentRoot, FindSlotWidget and every animation verb answered about the template instead of
	 * the copy, and the copy's own `<-`, `->` and `each` bindings were never resolved at all, which
	 * is every Prefab list cell, dropdown row and ring-menu wedge.
	 *
	 * Pairs are found structurally, walking both hierarchies in step. Both sides are read through
	 * GetChildren(), which sorts by SiblingIndex: the copy's array starts out as the source's array
	 * minus its invalid entries, the keys are the same values on both sides, and a stable sort of a
	 * subsequence is the subsequence of the sorted sequence -- so the two walks stay aligned whether
	 * or not the source had been sorted before it was copied.
	 *
	 * Collected first and initialized afterwards: initializing resolves `each` blocks, which build
	 * list cells, which adds children to a hierarchy this walk would otherwise still be iterating.
	 */
	void AdoptDuplicatedUserWidgets(UDreamWidget* InSource, UDreamWidget* InCopy)
	{
		if (!IsValid(InSource) || !IsValid(InCopy))
		{
			return;
		}
		TMap<const UDreamWidget*, UDreamWidget*> SourceToCopy;
		TArray<TPair<TWeakObjectPtr<UDreamUserWidget>, TWeakObjectPtr<UDreamUserWidget>>> Pairs;
		struct FPairWalk
		{
			static void Walk(UDreamWidget* InFrom, UDreamWidget* InTo,
				TMap<const UDreamWidget*, UDreamWidget*>& OutMap,
				TArray<TPair<TWeakObjectPtr<UDreamUserWidget>, TWeakObjectPtr<UDreamUserWidget>>>& OutPairs)
			{
				OutMap.Add(InFrom, InTo);
				UDreamUserWidget* FromUserWidget = Cast<UDreamUserWidget>(InFrom);
				UDreamUserWidget* ToUserWidget = Cast<UDreamUserWidget>(InTo);
				if (FromUserWidget != nullptr && ToUserWidget != nullptr)
				{
					OutPairs.Emplace(FromUserWidget, ToUserWidget);
				}
				const TArray<UDreamWidget*> FromChildren = InFrom->GetChildren();
				const TArray<UDreamWidget*> ToChildren = InTo->GetChildren();
				int32 ToIndex = 0;
				for (UDreamWidget* FromChild : FromChildren)
				{
					if (!IsValid(FromChild))
					{
						continue;
					}
					while (ToChildren.IsValidIndex(ToIndex) && !IsValid(ToChildren[ToIndex]))
					{
						++ToIndex;
					}
					if (!ToChildren.IsValidIndex(ToIndex))
					{
						break;
					}
					Walk(FromChild, ToChildren[ToIndex++], OutMap, OutPairs);
				}
			}
		};
		FPairWalk::Walk(InSource, InCopy, SourceToCopy, Pairs);

		// Copy every identity table before any initialization hook can mutate another copied
		// widget. The source's current component order may already differ from its authored order.
		for (const TPair<TWeakObjectPtr<UDreamUserWidget>, TWeakObjectPtr<UDreamUserWidget>>& Pair : Pairs)
		{
			if (Pair.Key.IsValid() && Pair.Value.IsValid())
			{
				Pair.Value->CopyBindingComponentIdentities(Pair.Key.Get(), SourceToCopy);
			}
		}

		for (const TPair<TWeakObjectPtr<UDreamUserWidget>, TWeakObjectPtr<UDreamUserWidget>>& Pair : Pairs)
		{
			UDreamUserWidget* SourceUserWidget = Pair.Key.Get();
			UDreamUserWidget* CopyUserWidget = Pair.Value.Get();
			if (!IsValid(SourceUserWidget) || !IsValid(CopyUserWidget))
			{
				continue;
			}
			// A source with no tree of its own is a NATIVE control, whose contents are code-built
			// children rather than an instanced hierarchy. The copy of one already works, and
			// running the class's build road over it would give it a second set of contents.
			const UDreamWidgetTree* SourceTree = SourceUserWidget->GetWidgetTree();
			const UDreamWidget* SourceContentRoot = IsValid(SourceTree) ? SourceTree->RootWidget.Get() : nullptr;
			if (!IsValid(SourceContentRoot))
			{
				continue;
			}
			UDreamWidget** ContentRootCopy = SourceToCopy.Find(SourceContentRoot);
			if (ContentRootCopy == nullptr || !IsValid(*ContentRootCopy))
			{
				UE_LOG(DreamGUI, Warning,
					TEXT("[%s].%d Duplicated '%s' has no counterpart for its content root; it keeps the template's tree."),
					ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *SourceUserWidget->GetPathDisplayName());
				continue;
			}
			CopyUserWidget->InitializeAsDuplicate(*ContentRootCopy);
		}
	}
}

UDreamWidget* DuplicateDreamWidgetHierarchy(UObject* InOuter, UDreamWidget* InTemplate, UDreamWidget* InParent)
{
	if (!IsValid(InTemplate))
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Nothing to duplicate."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return nullptr;
	}
	UObject* Outer = InOuter != nullptr ? InOuter : InTemplate->GetOuter();
	if (Outer == nullptr)
	{
		return nullptr;
	}
	// The deep copy, and the parent back-pointers with it.
	UDreamWidget* Copy = UDreamWidget::DuplicateSubtree(Outer, InTemplate);
	if (!IsValid(Copy))
	{
		return nullptr;
	}
	// Before parenting and before registration, which is where Initialize sits on the other road.
	DreamUserWidgetDuplicateLocal::AdoptDuplicatedUserWidgets(InTemplate, Copy);
	if (InParent != nullptr)
	{
		Copy->SetParentBeforeRegister(InParent);
	}
	// Registration now re-derives everything the copy inherits from its new parent, the render
	// canvas among it -- which is what kept duplicated list cells built, laid out, active and
	// invisible until it was found.
	RegisterDreamWidgetHierarchy(Copy);
	return Copy;
}

void UDreamUserWidget::Initialize()
{
	// Walk up for the tree: a subclass that only adds logic declares none of its own, and has to
	// instance its parent's. Resolving this on the class rather than here keeps a native subclass
	// (which never gets a generated class at all) working the same way.
	InitializeFromArchetype(UDreamWidgetGeneratedClass::FindWidgetTreeArchetype(GetClass()));
}

void UDreamUserWidget::InitializeFromArchetype(UDreamWidgetTree* InArchetype)
{
	InitializeFromArchetype(InArchetype, nullptr);
}

void UDreamUserWidget::InitializeFromArchetype(UDreamWidgetTree* InArchetype, const TFunction<void(UDreamUserWidget*)>& InViewModelsReady)
{
	if (!BeginTreeInitialization()) return;
	UDreamWidgetGeneratedClass::InitializeWidgetStatic(this, GetClass(), InArchetype);
	FinishTreeCallbacks(InViewModelsReady);
	FinishTreeSlots();
	FinishTreeBindings();
}

bool UDreamUserWidget::BeginTreeInitialization()
{
	if (bInitialized || IsTemplate())
	{
		return false;
	}
	bInitialized = true;

	// UMG's PreConstruct: the moment before this widget has any contents, which is where a graph sets
	// the properties those contents are about to be built from. It runs in the designer preview too,
	// and unlike On Initialized it is told which one it is in.
	PreConstruct(IsDesignTime());

	// What the HOST hung on this widget, taken before this widget makes anything of its own. Both
	// roads that produce contents run below -- InitializeWidgetStatic instances an archetype,
	// NativeOnInitialized realizes a native control's tree -- so this snapshot is exactly "not
	// mine", and AdoptUnslottedChildren needs no other rule to tell guests from furniture.
	HostSuppliedChildren.Reset();
	for (UDreamWidget* Child : GetChildren())
	{
		HostSuppliedChildren.Add(Child);
	}

	return true;
}

void UDreamUserWidget::FinishTreeCallbacks(const TFunction<void(UDreamUserWidget*)>& InViewModelsReady)
{
	// The `viewmodels` entries nobody handed an object, filled before anything reads them: On Initialized below, and
	// every binding's first value after it, already see the view model. The nested widgets the line above initialized
	// have linked their `= parent` entries to this widget by now, so what is written here reaches them too.
	ResolveViewModels(/*bInDuplicate*/ false);
	if (InViewModelsReady)
	{
		InViewModelsReady(this);
	}

	// The Blueprint surface's wiring, before NativeOnInitialized so OnInitialized code can already
	// SetWantsTick or SetAllowEventBubbleUp and have it hold. The bridge carries lifecycle, pointer,
	// drag and navigation delivery (see UDreamUserWidgetEventBridge); focus rides this widget's own
	// existing broadcasts, bound here because Initialize is the one moment every instance passes
	// through exactly once.
	EnsureEventBridge();
	OnFocusReceived.AddUniqueDynamic(this, &UDreamUserWidget::HandleFocusReceivedBroadcast);
	OnFocusLost.AddUniqueDynamic(this, &UDreamUserWidget::HandleFocusLostBroadcast);
	{
		// Whether the Blueprint actually implemented OnTick: the UFunction on a Blueprint-compiled
		// class is an override, the one on the native declaring class is the empty stub. Same probe
		// UDreamUIBehaviour runs for ReceiveTick, cached for the same per-frame reason.
		static const FName OnTickName(TEXT("OnTick"));
		const UFunction* TickFunction = GetClass()->FindFunctionByName(OnTickName);
		bHasBlueprintOnTick = TickFunction != nullptr
			&& TickFunction->GetOuterUClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint);
		ProbeBlueprintPointerMove();
	}

	// UMG's TickFrequency=Auto, translated: implementing On Tick IS opting in. bWantsTick stays
	// off by default because the widgets that never tick should pay nothing, but a Blueprint that
	// put the event in its graph means it -- without this the graph compiles, PIE runs, and nothing
	// fires, with no line anywhere saying why. Before NativeOnInitialized, so an OnInitialized that
	// explicitly calls SetWantsTick(false) still wins.
	// On Mouse Move opts a widget in as surely as On Tick does: it is derived from the pointer on the
	// bridge's own tick, so without a tick it would never fire and the graph would compile, run and do
	// nothing with no line anywhere saying why.
	if ((bHasBlueprintOnTick || bHasBlueprintPointerMove) && !bWantsTick)
	{
		SetWantsTick(true);
	}

	// Before anything reads this widget's data. Everything below pulls from it -- a binding reads a
	// property, an `each` list asks its source how many rows there are -- so a subclass filling a list
	// source gets the floor here. Later is after the first frame has already been composed from
	// whatever the source held, which for a list built at Begin Play is nothing.
	InitializeVisualStates();
	NativeOnInitialized();

}

void UDreamUserWidget::FinishTreeSlots()
{
	// Both kinds of contents now exist, and nothing is registered yet: the one moment that works for
	// an archetype-instanced tree and a code-built one alike.
	AttachNamedSlotContent();
	AdoptUnslottedChildren();
	NativeOnSlotContentAttached();
	// Whoever wanted it has had it. Kept any longer it is a list of widgets that have since moved,
	// been reparented or been destroyed, answering a question nobody should still be asking.
	HostSuppliedChildren.Reset();

}

void UDreamUserWidget::FinishTreeBindings()
{
	// After the tree exists: the bindings name widgets in it.
	ResolvePropertyBindings();
	BindEventBindings();
	ResolveEachBindings();
	if (ResolvedBindings.Num() > 0)
	{
		// Once now, so the first frame shows bound values rather than the authored ones. All of
		// them: a subscribed binding's broadcast only fires on the NEXT change, and the current
		// value has to reach the widget too.
		EvaluatePropertyBindings();
		if (HasPolledPropertyBindings())
		{
			// Only the polled remainder needs the per-frame visit; the subscribed bindings
			// re-evaluate from their field's broadcast.
			if (UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(GetWorld()))
			{
				Manager->AddPropertyBindingUser(this);
			}
		}
	}
	// After the first evaluation, which already showed every current value: from here on a change along a path is
	// what re-evaluates.
	StartBindingObservers();
}

void UDreamUserWidget::InitializeAsDuplicate(UDreamWidget* InContentRoot)
{
	if (bInitialized || IsTemplate() || !IsValid(InContentRoot))
	{
		return;
	}
	bInitialized = true;

	// A duplicate's contents already exist -- they were deep-copied with it -- so the one thing
	// missing is a tree OBJECT of its own to call them. Built the same shape InitializeWidgetStatic
	// builds one: outered to this widget, transactional and transient taken from this widget, so a
	// copy of a preview does not become saveable and a copy of an authored widget stays undoable.
	UDreamWidgetTree* OwnTree = NewObject<UDreamWidgetTree>(this, UDreamWidgetTree::StaticClass(), NAME_None,
		GetMaskedFlags(RF_Transactional));
	OwnTree->SetFlags(GetMaskedFlags(RF_Transient));
	OwnTree->RootWidget = InContentRoot;
	if (IsValid(WidgetTree))
	{
		OwnTree->VisualStates = WidgetTree->VisualStates;
	}
	WidgetTree = OwnTree;

	// Transient and therefore copied verbatim from the source, where they drive the SOURCE's list
	// views. ResolveEachBindings below makes this widget's own.
	EachAdapters.Reset();

	// The same wiring Initialize does, for the same reasons, minus the two steps that only make
	// sense for freshly built contents: nothing here instances an archetype, and the host's named
	// slot content came across with the copy already placed, so re-attaching it would move widgets
	// that are exactly where they belong.
	EnsureEventBridge();
	OnFocusReceived.AddUniqueDynamic(this, &UDreamUserWidget::HandleFocusReceivedBroadcast);
	OnFocusLost.AddUniqueDynamic(this, &UDreamUserWidget::HandleFocusLostBroadcast);
	{
		static const FName OnTickName(TEXT("OnTick"));
		const UFunction* TickFunction = GetClass()->FindFunctionByName(OnTickName);
		bHasBlueprintOnTick = TickFunction != nullptr
			&& TickFunction->GetOuterUClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint);
		ProbeBlueprintPointerMove();
	}
	// On Mouse Move opts a widget in as surely as On Tick does: it is derived from the pointer on the
	// bridge's own tick, so without a tick it would never fire and the graph would compile, run and do
	// nothing with no line anywhere saying why.
	if ((bHasBlueprintOnTick || bHasBlueprintPointerMove) && !bWantsTick)
	{
		SetWantsTick(true);
	}

	// The copy's `viewmodels` variables came across with the source's values, and those stand -- it shares what its
	// source was given, as it shares every other reference -- except the source's own `= new` object, made afresh
	// here, and a `= parent` entry, which follows the copy's own ancestor (once it has one: a copy is parented after
	// this, so that is usually at construct). See ResolveViewModels.
	ResolveViewModels(/*bInDuplicate*/ true);

	InitializeVisualStates();
	NativeOnInitialized();

	// After the tree exists: the bindings name widgets in it. This is the whole point of the
	// exercise -- a duplicated cell used to resolve none of them.
	ResolvePropertyBindings();
	BindEventBindings();
	ResolveEachBindings();
	if (ResolvedBindings.Num() > 0)
	{
		EvaluatePropertyBindings();
		if (HasPolledPropertyBindings())
		{
			if (UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(GetWorld()))
			{
				Manager->AddPropertyBindingUser(this);
			}
		}
	}
	StartBindingObservers();
}

void UDreamUserWidget::NativeOnSlotContentAttached()
{
	OnSlotContentAttached();
}

UDreamWidget* UDreamUserWidget::GetWidgetFromName(FName InVariableName) const
{
	// The tree's own resolver, which is the same one the compiler declares variables with -- so a
	// graph asking by name and a binding resolving by name cannot disagree.
	if (IsValid(WidgetTree))
	{
		if (UDreamWidget* Found = WidgetTree->FindWidgetByVariableName(InVariableName))
		{
			return Found;
		}
	}
	// A native control has no tree; its contents are its own children, and display name is the only
	// name they have.
	return FindChildByDisplayName(InVariableName.ToString(), true);
}

TArray<FName> UDreamUserWidget::K2_GetDeclaredSlotNames() const
{
	TArray<FName> Names;
	CollectDeclaredSlotNames(GetClass(), Names);
	return Names;
}

void UDreamUserWidget::ProbeBlueprintPointerMove()
{
	// Same probe as On Tick, and for the same reason: the UFunction on a Blueprint-compiled class is
	// an override, the one on this native class is the empty stub.
	static const FName OnMouseMoveName(TEXT("OnMouseMove"));
	const UFunction* MoveFunction = GetClass()->FindFunctionByName(OnMouseMoveName);
	bHasBlueprintPointerMove = MoveFunction != nullptr
		&& MoveFunction->GetOuterUClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint);
}

void UDreamUserWidget::NativeOnInitialized()
{
	OnInitialized();
}

#pragma region BlueprintSurface
void UDreamUserWidget::EnsureEventBridge()
{
	UWorld* World = GetWorld();
	if (World == nullptr || !World->IsGameWorld())
	{
		// Edit worlds -- the designer's preview above all -- never get a bridge: behaviour lifecycle
		// refuses edit mode anyway, and a component the author did not add has no business in a
		// preview whose component list the editor reads back.
		return;
	}
	if (GetComponent<UDreamUserWidgetEventBridge>() != nullptr)
	{
		// A duplicated instance (a list cell) arrives with its copy through the Instanced Components
		// array; a second bridge would double every event.
		return;
	}
	if (UDreamUIBehaviour* Bridge = AddComponent<UDreamUserWidgetEventBridge>())
	{
		// The class is already Transient; the instance flag keeps even the REFERENCE out of any
		// serializer that ever walks a live game-world tree.
		Bridge->SetFlags(RF_Transient);
	}
}

void UDreamUserWidget::NativeOnConstruct()
{
	bConstructed = true;
	// Paired with the unregister in NativeOnDestruct. Construct/destruct is the window in which the
	// widget is live on screen, which is exactly when a culture change is worth hearing about, and
	// pairing it here is what spares every Blueprint the manual register/unregister the interface
	// used to demand.
	UDreamUIManagerWorldSubsystem::RegisterDreamUICultureChangedEvent(this);
	// The widget is where it will be shown now. A `= parent` entry that found no enclosing widget at Initialize -- a
	// widget created and then parented, a copy -- finds it here, and one that found a farther one re-aims at the
	// nearest. A `= global` entry that had no registry to wait on at Initialize starts waiting.
	RefreshParentViewModels();
	ListenForGlobalViewModels();
	OnConstruct();
}

void UDreamUserWidget::NativeOnDestruct()
{
	bConstructed = false;
	OnDestruct();
	// Input action bindings die with the widget that asked for them. Leaving them would fire a
	// callback into a destroyed widget the next time the key was pressed -- the same defect the
	// polled bindings had below, in the one other list this widget puts itself on.
	StopListeningForAllInputActions();
	UDreamUIManagerWorldSubsystem::UnregisterDreamUICultureChangedEvent(this);
	// Stop being polled, from the moment play ends rather than from the unregister that follows it:
	// between the two a binding source function would be called on a widget that has run EndPlay. The
	// manager drops it on unregister as well.
	if (UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(GetWorld()))
	{
		Manager->RemovePropertyBindingUser(this);
	}
}

void UDreamUserWidget::OnCultureChanged_Implementation()
{
	// A culture that reads the other way mirrors every layout that asked to follow the culture.
	// GetResolvedFlowDirection already answers the new way -- it reads the culture each time -- so
	// what is left is to make the containers below here ask it again.
	RefreshCultureFlowDirection();
}

#pragma region OwningPlayer
APlayerController* UDreamUserWidget::GetOwningPlayer() const
{
	if (APlayerController* Explicit = OwningPlayer.Get(); IsValid(Explicit))
	{
		return Explicit;
	}
	// Inherit from whoever hosts this widget. A nested instance, a list cell and a dialog pushed on a
	// player's stack all belong to the player whose hierarchy they are in, and saying so once here
	// spares every one of them a SetOwningPlayer call. The base walks the ancestors and asks each
	// host user widget the same question, so the nearest EXPLICIT owner up the chain still wins.
	return Super::GetOwningPlayer();
}

void UDreamUserWidget::SetOwningPlayer(APlayerController* InPlayerController)
{
	OwningPlayer = InPlayerController;
}

APawn* UDreamUserWidget::GetOwningPlayerPawn() const
{
	const APlayerController* PlayerController = GetOwningPlayer();
	return IsValid(PlayerController) ? PlayerController->GetPawn() : nullptr;
}

void UDreamUserWidget::PlaySound(USoundBase* InSound, float InVolumeMultiplier, float InPitchMultiplier)
{
	// The same gate the controls' own hover and click sounds use: nothing outside a game world, so a
	// designer preview stays silent whatever it instances.
	UWorld* World = GetWorld();
	if (!IsValid(InSound) || !IsValid(World) || !World->IsGameWorld())
	{
		return;
	}
	UGameplayStatics::PlaySound2D(World, InSound, InVolumeMultiplier, InPitchMultiplier);
}
#pragma endregion

#pragma region ViewportPlacementAndGeometry
void UDreamUserWidget::AddToViewport(int32 ZOrder)
{
	UDreamScreenUISubsystem* Screen = UDreamScreenUISubsystem::Get(GetWorld());
	if (Screen == nullptr)
	{
		UE_LOG(DreamGUI, Warning, TEXT("[%s].%d '%s' is in a world with no DreamUI screen, so it cannot be added to the viewport."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetPathDisplayName());
		return;
	}
	// A page already on screen has a screen root for its parent; that is a re-add, which the subsystem
	// turns into "move to this sort order and show it". Any other parent is a hierarchy the widget
	// would be pulled out of without being told -- UMG's "already has a parent widget".
	if (GetParent() != nullptr && !Screen->IsInViewport(this))
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' already has a parent ('%s'), so it cannot also be added to the viewport. RemoveFromParent first."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetPathDisplayName(), *GetParent()->GetPathDisplayName());
		return;
	}
	Screen->AddToViewport(this, ZOrder);
}

bool UDreamUserWidget::AddToPlayerScreen(int32 ZOrder)
{
	// GetOwningPlayer already falls back to the first local player, so this only refuses when there is
	// no local player at all -- the case UMG refuses as "no owning player".
	if (GetOwningPlayer() == nullptr)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' has no owning player, so it has no player screen to go on."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetPathDisplayName());
		return false;
	}
	AddToViewport(ZOrder);
	UDreamScreenUISubsystem* Screen = UDreamScreenUISubsystem::Get(GetWorld());
	return Screen != nullptr && Screen->IsInViewport(this);
}

FVector2D UDreamUserWidget::GetLocalSize() const
{
	return FVector2D(GetWidth(), GetHeight());
}

FBox2D UDreamUserWidget::GetScreenSpaceRect() const
{
	// The root canvas is the screen's space; without one there is no screen rectangle to report and an
	// empty box is the honest answer rather than a rectangle at the origin.
	const UDreamCanvas* RootCanvas = GetRenderCanvas();
	if (!IsValid(RootCanvas))
	{
		return FBox2D(ForceInit);
	}
	// The widget's own rectangle, pivot included -- not a half-size guess around the origin.
	const FVector2D LeftBottom = GetLocalSpaceLeftBottomPoint();
	const FVector2D RightTop = GetLocalSpaceRightTopPoint();
	const FTransform& WidgetToWorld = GetWorldTransform();
	// The four corners rather than two, because a rotated widget's screen rectangle is the bounds of
	// its corners and not the transform of its min and max. X is depth in this framework's UI space;
	// the plane is YZ, which is what every other local-to-world conversion here assumes.
	FBox2D Result(ForceInit);
	const FVector2D LocalCorners[4] = {
		LeftBottom, FVector2D(RightTop.X, LeftBottom.Y), RightTop, FVector2D(LeftBottom.X, RightTop.Y) };
	for (const FVector2D& LocalCorner : LocalCorners)
	{
		const FVector WorldCorner = WidgetToWorld.TransformPosition(FVector(0.0, LocalCorner.X, LocalCorner.Y));
		Result += FVector2D(WorldCorner.Y, WorldCorner.Z);
	}
	return Result;
}

void UDreamUserWidget::SetPositionInViewport(FVector2D InPosition)
{
	MarkViewportPlacementCustom();
	SetAnchoredPosition(InPosition);
}

void UDreamUserWidget::SetDesiredSizeInViewport(FVector2D InSize)
{
	MarkViewportPlacementCustom();
	SetSizeDelta(InSize);
}

void UDreamUserWidget::SetAlignmentInViewport(FVector2D InAlignment)
{
	MarkViewportPlacementCustom();
	SetPivot(InAlignment);
}

void UDreamUserWidget::SetAnchorsInViewport(FVector2D InAnchorMin, FVector2D InAnchorMax)
{
	MarkViewportPlacementCustom();
	SetHorizontalAndVerticalAnchorMinMax(InAnchorMin, InAnchorMax, false, false);
}

void UDreamUserWidget::ClearPlacementInViewport()
{
	if (UDreamScreenUISubsystem* Screen = UDreamScreenUISubsystem::Get(GetWorld()))
	{
		Screen->SetPageHasCustomPlacement(this, false);
	}
}

void UDreamUserWidget::MarkViewportPlacementCustom()
{
	// Tell the screen subsystem to stop re-applying full-bleed to this page. Without it the stack
	// restored anchors 0..1 and a zero inset on its next refresh, which is what made "a window that is
	// not full screen" impossible to keep on the page stack.
	if (UDreamScreenUISubsystem* Screen = UDreamScreenUISubsystem::Get(GetWorld()))
	{
		Screen->SetPageHasCustomPlacement(this, true);
	}
}
#pragma endregion

#pragma region InputActions
FDreamUIActionHandle UDreamUserWidget::ListenForInputAction(const FDataTableRowHandle& InAction,
	FDreamUIActionExecutedDelegate InCallback, bool bDisplayInActionBar)
{
	FDreamUIActionHandle Handle;
	UDreamUIInputServices* Services = UDreamUIInputServices::Get(this);
	if (Services == nullptr || !Services->CanListenForActions())
	{
		UE_LOG(DreamGUI, Warning, TEXT("[%s].%d No action router in this world; '%s' heard nothing."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetPathDisplayName());
		return Handle;
	}
	// Scoped by the input system to the screen this widget is inside, so the binding is live only while
	// that screen is in front; with no screen above it, it binds globally.
	Handle = Services->RegisterWidgetAction(this, InAction, InCallback, GetOwningPlayerIndex(), bDisplayInActionBar);
	if (Handle.IsValidHandle())
	{
		ListenedInputActions.Add(Handle);
	}
	return Handle;
}

void UDreamUserWidget::StopListeningForInputAction(const FDreamUIActionHandle& InHandle)
{
	if (UDreamUIInputServices* Services = UDreamUIInputServices::Get(this))
	{
		Services->UnregisterAction(InHandle);
	}
	ListenedInputActions.RemoveAll([&InHandle](const FDreamUIActionHandle& Held) { return Held == InHandle; });
}

void UDreamUserWidget::StopListeningForAllInputActions()
{
	UDreamUIInputServices* Services = UDreamUIInputServices::Get(this);
	// A copy: UnregisterAction is free to do anything, and the array is this widget's own bookkeeping.
	const TArray<FDreamUIActionHandle> Held = ListenedInputActions;
	ListenedInputActions.Reset();
	if (Services == nullptr)
	{
		return;
	}
	for (const FDreamUIActionHandle& Handle : Held)
	{
		Services->UnregisterAction(Handle);
	}
}

bool UDreamUserWidget::IsListeningForInputAction(const FDreamUIActionHandle& InHandle) const
{
	return ListenedInputActions.ContainsByPredicate(
		[&InHandle](const FDreamUIActionHandle& Held) { return Held == InHandle; });
}
#pragma endregion

void UDreamUserWidget::NativeOnEnable()
{
	OnEnable();
}

void UDreamUserWidget::NativeOnDisable()
{
	OnDisable();
}

void UDreamUserWidget::NativeOnTick(float DeltaTime)
{
	if (bHasBlueprintOnTick)
	{
		OnTick(DeltaTime);
	}
}

void UDreamUserWidget::SetWantsTick(bool Value)
{
	if (bWantsTick == Value)
	{
		return;
	}
	bWantsTick = Value;
	if (UDreamUserWidgetEventBridge* Bridge = GetComponent<UDreamUserWidgetEventBridge>())
	{
		Bridge->SyncTickEnabled(Value || NeedsVisualStateTick());
	}
	// No bridge -- a template, an edit world, or before Initialize -- means nothing is registered
	// anywhere; the bridge reads bWantsTick when it awakes.
}

bool UDreamUserWidget::NativeOnPointerEnter(UDreamPointerEventData* EventData)
{
	OnPointerEnter(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerExit(UDreamPointerEventData* EventData)
{
	OnPointerExit(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerDown(UDreamPointerEventData* EventData)
{
	OnPointerDown(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerUp(UDreamPointerEventData* EventData)
{
	OnPointerUp(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerClick(UDreamPointerEventData* EventData)
{
	OnPointerClick(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnBeginDrag(UDreamPointerEventData* EventData)
{
	OnBeginDrag(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnDrag(UDreamPointerEventData* EventData)
{
	OnDrag(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnEndDrag(UDreamPointerEventData* EventData)
{
	OnEndDrag(EventData);
	// UMG's OnDragCancelled, on the widget that STARTED the drag: the drop has already run by the time
	// the drag ends, so an operation nobody handled is a drag that was cancelled. Same reading
	// UDreamUIDragSource makes one line later when it tells the operation the same thing.
	if (UDreamDragDropOperation* Operation = EventData != nullptr ? EventData->DragOperation.Get() : nullptr)
	{
		if (!Operation->bDropWasHandled)
		{
			NativeOnDragCancelled(Operation);
		}
	}
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnDrop(UDreamPointerEventData* EventData)
{
	OnDrop(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerScroll(UDreamPointerEventData* EventData)
{
	OnMouseWheel(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerDoubleClick(UDreamPointerEventData* EventData)
{
	OnDoubleClick(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerLongPress(UDreamPointerEventData* EventData)
{
	OnLongPress(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerPinch(UDreamGestureEventData* EventData)
{
	OnPinch(EventData);
	return bAllowEventBubbleUp;
}

bool UDreamUserWidget::NativeOnPointerSwipe(UDreamGestureEventData* EventData)
{
	OnSwipe(EventData);
	return bAllowEventBubbleUp;
}

void UDreamUserWidget::NativeOnPointerMove(UDreamPointerEventData* EventData)
{
	OnMouseMove(EventData);
}

void UDreamUserWidget::NativeOnDragEnter(UDreamPointerEventData* EventData, UDreamDragDropOperation* Operation)
{
	OnDragEnter(EventData, Operation);
}

void UDreamUserWidget::NativeOnDragOver(UDreamPointerEventData* EventData, UDreamDragDropOperation* Operation)
{
	OnDragOver(EventData, Operation);
}

void UDreamUserWidget::NativeOnDragLeave(UDreamPointerEventData* EventData, UDreamDragDropOperation* Operation)
{
	OnDragLeave(EventData, Operation);
}

void UDreamUserWidget::NativeOnDragCancelled(UDreamDragDropOperation* Operation)
{
	OnDragCancelled(Operation);
}

// The key channels answer HANDLED rather than "may this bubble": a key somebody kept must not also be
// read as navigation or fire a bound action, so the Blueprint event's own return value is the answer
// and EventData->bHandled is the other way to say the same thing.
bool UDreamUserWidget::NativeOnKeyDown(UDreamKeyEventData* EventData)
{
	return ReceiveKeyDown(EventData);
}

bool UDreamUserWidget::NativeOnKeyUp(UDreamKeyEventData* EventData)
{
	return ReceiveKeyUp(EventData);
}

bool UDreamUserWidget::NativeOnKeyChar(UDreamKeyEventData* EventData)
{
	return ReceiveKeyChar(EventData);
}

bool UDreamUserWidget::NativeOnAnalogValueChanged(UDreamKeyEventData* EventData)
{
	return ReceiveAnalogValueChanged(EventData);
}

void UDreamUserWidget::NativeOnFocusReceived(int32 UserIndex, int32 PointerId)
{
	ReceiveFocusReceived(UserIndex, PointerId);
}

void UDreamUserWidget::NativeOnFocusLost(int32 UserIndex, int32 PointerId)
{
	ReceiveFocusLost(UserIndex, PointerId);
}

void UDreamUserWidget::HandleFocusReceivedBroadcast(int32 UserIndex, int32 PointerId)
{
	NativeOnFocusReceived(UserIndex, PointerId);
}

void UDreamUserWidget::HandleFocusLostBroadcast(int32 UserIndex, int32 PointerId)
{
	NativeOnFocusLost(UserIndex, PointerId);
}

void UDreamUserWidget::NativeOnNavigate(EDreamUINavigationDirection Direction, UDreamWidget*& OutNextWidget)
{
	OutNextWidget = OnNavigate(Direction);
}
#pragma endregion

#pragma region EventBridge
UDreamUserWidgetEventBridge::UDreamUserWidgetEventBridge()
{
	// Opt-in cost: never in the tick list until the widget asks. Awake re-reads the widget's
	// bWantsTick, so these are only the values for the window before Awake -- both lowered so
	// IsTickForwardingEnabled cannot claim ticking that is not armed.
	bStartWithTickEnabled = false;
	bCanExecuteTick = false;
	// Nothing of a move is forwarded to the user widget.
	DeclareTransformChangedUnused(StaticClass());
}

UDreamUserWidget* UDreamUserWidgetEventBridge::GetUserWidget() const
{
	return Cast<UDreamUserWidget>(GetWidget());
}

void UDreamUserWidgetEventBridge::SyncTickEnabled(bool bValue)
{
	bStartWithTickEnabled = bValue;
	if (bIsEnableCalled || bForwardingDisable)
	{
		// Enabled: the standard door, which adds to or removes from the manager's tick list once
		// Start has run and leaves the flag for the start pass to read when it has not.
		// Call_OnDisable lowers bIsEnableCalled BEFORE forwarding NativeOnDisable, but removes
		// its tick registration AFTER it. Opting out inside that callback must still detach it.
		SetCanExecuteTick(bValue);
	}
	else
	{
		// Disabled (or not yet begun): no tick registration exists, so going through
		// SetCanExecuteTick on a started behaviour would try to remove what OnDisable already
		// removed and log a spurious warning. OnEnable reads the flag and registers.
		bCanExecuteTick = bValue;
	}
}

void UDreamUserWidgetEventBridge::Awake()
{
	Super::Awake();
	if (UDreamUserWidget* UserWidget = GetUserWidget())
	{
		// Before UDreamUIBehaviour::BeginPlay copies bStartWithTickEnabled into bCanExecuteTick,
		// which happens right after Awake returns.
		bStartWithTickEnabled = UserWidget->GetWantsTick() || UserWidget->NeedsVisualStateTick();
		UserWidget->NativeOnConstruct();
		++ConstructForwardCount;
	}
}

void UDreamUserWidgetEventBridge::OnEnable()
{
	Super::OnEnable();
	if (UDreamUserWidget* UserWidget = GetUserWidget())
	{
		UserWidget->NativeOnEnable();
		++EnableForwardCount;
	}
}

void UDreamUserWidgetEventBridge::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (UDreamUserWidget* UserWidget = GetUserWidget())
	{
		if (UserWidget->NeedsVisualStateTick())
		{
			UserWidget->AdvanceVisualStates(DeltaTime);
		}
		if (UserWidget->GetWantsTick())
		{
			UserWidget->NativeOnTick(DeltaTime);
			++TickForwardCount;
		}
	}
	// The derived mouse-move event. Costs one flag read on a widget that did not ask for it.
	TickPointerMoveWatch();
}

void UDreamUserWidgetEventBridge::OnDisable()
{
	TGuardValue<bool> DisableGuard(bForwardingDisable, true);
	Super::OnDisable();
	if (UDreamUserWidget* UserWidget = GetUserWidget())
	{
		UserWidget->NativeOnDisable();
		++DisableForwardCount;
	}
}

void UDreamUserWidgetEventBridge::OnDestroy()
{
	Super::OnDestroy();
	if (UDreamUserWidget* UserWidget = GetUserWidget())
	{
		UserWidget->NativeOnDestruct();
		++DestructForwardCount;
	}
}

namespace DreamUserWidgetBridgeLocal
{
	/** The operation a pointer is carrying, or null when this pointer is not a live, meaningful drag. */
	UDreamDragDropOperation* LiveDragOperation(const UDreamPointerEventData* InEventData)
	{
		return InEventData != nullptr && InEventData->bIsDragging ? InEventData->DragOperation.Get() : nullptr;
	}
}

bool UDreamUserWidgetEventBridge::OnPointerEnter_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget == nullptr)
	{
		return true;
	}
	// A pointer entering while it carries a drag IS the drag entering -- UMG's OnDragEnter, which
	// arrives on the widget under the pointer rather than on the one being dragged. The enter/exit
	// channel keeps running through a drag, so this needs no second dispatch of its own.
	if (UDreamDragDropOperation* Operation = DreamUserWidgetBridgeLocal::LiveDragOperation(EventData))
	{
		UserWidget->NativeOnDragEnter(EventData, Operation);
	}
	return UserWidget->NativeOnPointerEnter(EventData);
}

bool UDreamUserWidgetEventBridge::OnPointerExit_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget == nullptr)
	{
		return true;
	}
	if (UDreamDragDropOperation* Operation = DreamUserWidgetBridgeLocal::LiveDragOperation(EventData))
	{
		UserWidget->NativeOnDragLeave(EventData, Operation);
	}
	return UserWidget->NativeOnPointerExit(EventData);
}

bool UDreamUserWidgetEventBridge::OnPointerDown_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerDown(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerUp_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerUp(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerClick_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerClick(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerBeginDrag_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnBeginDrag(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerDrag_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnDrag(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerEndDrag_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnEndDrag(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerDragDrop_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnDrop(EventData) : true;
}

bool UDreamUserWidgetEventBridge::CanNavigateHere_Implementation() const
{
	const UDreamUserWidget* UserWidget = Cast<UDreamUserWidget>(GetWidget());
	return UserWidget != nullptr
		&& UserWidget->GetCanNavigateHere()
		&& UserWidget->GetWidgetActiveInHierarchy()
		&& UserWidget->GetInteractableInHierarchy();
}

bool UDreamUserWidgetEventBridge::OnNavigate_Implementation(EDreamUINavigationDirection direction, TScriptInterface<IDreamNavigationInterface>& result)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget == nullptr)
	{
		return false;
	}
	UDreamWidget* NextWidget = nullptr;
	UserWidget->NativeOnNavigate(direction, NextWidget);
	if (IsValid(NextWidget))
	{
		// The navigation module speaks to behaviours (its result is cast to UDreamUIBehaviour), so a
		// widget answer resolves to that widget's navigation-capable component -- a UISelectable, a
		// nested user widget's own bridge, or any custom handler.
		if (UDreamUIBehaviour* NextHandler = NextWidget->GetComponentByInterface(UDreamNavigationInterface::StaticClass()))
		{
			result.SetObject(NextHandler);
			result.SetInterface(Cast<IDreamNavigationInterface>(NextHandler));
		}
		else
		{
			UE_LOG(DreamGUI, Warning,
				TEXT("[%s].%d OnNavigate on '%s' returned '%s', which has no navigation-capable behaviour; staying put."),
				ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *UserWidget->GetPathDisplayName(), *NextWidget->GetPathDisplayName());
		}
	}
	// True with a null result keeps the highlight here: an opted-in widget that names no successor
	// is a navigation sink, which is what it opted in to be.
	return true;
}

bool UDreamUserWidgetEventBridge::OnPointerScroll_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerScroll(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerDoubleClick_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerDoubleClick(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerLongPress_Implementation(UDreamPointerEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerLongPress(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerPinch_Implementation(UDreamGestureEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerPinch(EventData) : true;
}

bool UDreamUserWidgetEventBridge::OnPointerSwipe_Implementation(UDreamGestureEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	return UserWidget != nullptr ? UserWidget->NativeOnPointerSwipe(EventData) : true;
}

void UDreamUserWidgetEventBridge::OnKeyDown_Implementation(UDreamKeyEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget != nullptr && EventData != nullptr && UserWidget->NativeOnKeyDown(EventData))
	{
		EventData->bHandled = true;
	}
}

void UDreamUserWidgetEventBridge::OnKeyUp_Implementation(UDreamKeyEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget != nullptr && EventData != nullptr && UserWidget->NativeOnKeyUp(EventData))
	{
		EventData->bHandled = true;
	}
}

void UDreamUserWidgetEventBridge::OnKeyChar_Implementation(UDreamKeyEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget != nullptr && EventData != nullptr && UserWidget->NativeOnKeyChar(EventData))
	{
		EventData->bHandled = true;
	}
}

void UDreamUserWidgetEventBridge::OnAnalogValueChanged_Implementation(UDreamKeyEventData* EventData)
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget != nullptr && EventData != nullptr && UserWidget->NativeOnAnalogValueChanged(EventData))
	{
		EventData->bHandled = true;
	}
}

void UDreamUserWidgetEventBridge::TickPointerMoveWatch()
{
	UDreamUserWidget* UserWidget = GetUserWidget();
	if (UserWidget == nullptr || !UserWidget->HasBlueprintPointerMove())
	{
		bHasWatchedPointerPoint = false;
		return;
	}
	const UDreamUIInputServices* Services = UDreamUIInputServices::Get(UserWidget);
	UDreamPointerEventData* PointerEvent = Services != nullptr ? Services->FindPointer(UserWidget->GetOwningPlayerIndex(), 0) : nullptr;
	// Over this widget means over it or anything inside it, which is what the enter stack records and
	// what "the mouse is over my button" means to the widget that owns the button.
	const bool bIsOverThisWidget = PointerEvent != nullptr
		&& PointerEvent->EnterWidgetStack.ContainsByPredicate(
			[UserWidget](const UDreamWidget* Entry) { return Entry == UserWidget; });
	if (!bIsOverThisWidget)
	{
		bHasWatchedPointerPoint = false;
		return;
	}
	const FVector CurrentPoint = PointerEvent->WorldPoint;
	if (bHasWatchedPointerPoint && CurrentPoint.Equals(LastWatchedPointerWorldPoint))
	{
		return;
	}
	const bool bWasMove = bHasWatchedPointerPoint;
	LastWatchedPointerWorldPoint = CurrentPoint;
	bHasWatchedPointerPoint = true;
	if (bWasMove)
	{
		// The first frame over the widget is the ENTER, which has its own event; a move needs a
		// previous position to be a move at all.
		UserWidget->NativeOnPointerMove(PointerEvent);
		// And the same move while a drag is overhead is UMG's OnDragOver -- the middle of a hover,
		// never its start, which is why it rides the move and not the enter.
		if (UDreamDragDropOperation* Operation = DreamUserWidgetBridgeLocal::LiveDragOperation(PointerEvent))
		{
			UserWidget->NativeOnDragOver(PointerEvent, Operation);
		}
	}
}
#pragma endregion

void UDreamUserWidget::FFieldNotificationClassDescriptor::ForEachField(const UClass* Class, TFunctionRef<bool(::UE::FieldNotification::FFieldId FieldId)> Callback) const
{
	if (const UBlueprintGeneratedClass* BPClass = Cast<const UBlueprintGeneratedClass>(Class))
	{
		BPClass->ForEachFieldNotify(Callback, true);
	}
}

FDelegateHandle UDreamUserWidget::AddFieldValueChangedDelegate(UE::FieldNotification::FFieldId InFieldId, FFieldValueChangedDelegate InNewDelegate)
{
	return NotificationDelegates.AddFieldValueChangedDelegate(this, InFieldId, MoveTemp(InNewDelegate));
}

bool UDreamUserWidget::RemoveFieldValueChangedDelegate(UE::FieldNotification::FFieldId InFieldId, FDelegateHandle InHandle)
{
	return NotificationDelegates.RemoveFieldValueChangedDelegate(this, InFieldId, InHandle);
}

int32 UDreamUserWidget::RemoveAllFieldValueChangedDelegates(FDelegateUserObjectConst InUserObject)
{
	return NotificationDelegates.RemoveAllFieldValueChangedDelegates(this, InUserObject);
}

int32 UDreamUserWidget::RemoveAllFieldValueChangedDelegates(UE::FieldNotification::FFieldId InFieldId, FDelegateUserObjectConst InUserObject)
{
	return NotificationDelegates.RemoveAllFieldValueChangedDelegates(this, InFieldId, InUserObject);
}

const UE::FieldNotification::IClassDescriptor& UDreamUserWidget::GetFieldNotificationDescriptor() const
{
	static FFieldNotificationClassDescriptor Local;
	return Local;
}

void UDreamUserWidget::BroadcastFieldValueChanged(UE::FieldNotification::FFieldId InFieldId)
{
	NotificationDelegates.BroadcastFieldValueChanged(this, InFieldId);
}

void UDreamUserWidget::K2_AddFieldValueChangedDelegate(FFieldNotificationId InFieldId, FFieldValueChangedDynamicDelegate InDelegate)
{
	if (InFieldId.IsValid())
	{
		const UE::FieldNotification::FFieldId FieldId = GetFieldNotificationDescriptor().GetField(GetClass(), InFieldId.FieldName);
		if (FieldId.IsValid())
		{
			NotificationDelegates.AddFieldValueChangedDelegate(this, FieldId, InDelegate);
		}
	}
}

void UDreamUserWidget::K2_RemoveFieldValueChangedDelegate(FFieldNotificationId InFieldId, FFieldValueChangedDynamicDelegate InDelegate)
{
	if (InFieldId.IsValid())
	{
		const UE::FieldNotification::FFieldId FieldId = GetFieldNotificationDescriptor().GetField(GetClass(), InFieldId.FieldName);
		if (FieldId.IsValid())
		{
			NotificationDelegates.RemoveFieldValueChangedDelegate(this, FieldId, InDelegate);
		}
	}
}

void UDreamUserWidget::K2_BroadcastFieldValueChanged(FFieldNotificationId InFieldId)
{
	// The same two guards the add and the remove use, and for the same reason: a name that this
	// class has no field for is an authoring mistake, not a reason to broadcast to nobody under an
	// invalid id.
	if (InFieldId.IsValid())
	{
		const UE::FieldNotification::FFieldId FieldId = GetFieldNotificationDescriptor().GetField(GetClass(), InFieldId.FieldName);
		if (FieldId.IsValid())
		{
			BroadcastFieldValueChanged(FieldId);
		}
	}
}

void UDreamUserWidget::CaptureBindingComponentIdentities(UDreamWidgetTree* InTree, const TArray<UDreamWidget*>& InWidgets)
{
	BindingComponentIdentities.Reset();
	// Only a binding to a component reads the table, by its widget's name; every other binding resolves without it.
	// Every instance is captured -- each cell of a list, too -- so a tree with no such binding records nothing.
	TSet<FName, DefaultKeyFuncs<FName>, TInlineSetAllocator<8>> ComponentBindingWidgets;
	for (const UClass* Class = GetClass(); Class != nullptr; Class = Class->GetSuperClass())
	{
		if (const UDreamWidgetGeneratedClass* Generated = Cast<UDreamWidgetGeneratedClass>(Class))
		{
			for (const FDreamWidgetPropertyBinding& Binding : Generated->GetPropertyBindings())
			{
				if (Binding.Target == EDreamWidgetBindingTarget::Behaviour)ComponentBindingWidgets.Add(Binding.WidgetName);
			}
			for (const FDreamWidgetEventBinding& Binding : Generated->GetEventBindings())
			{
				if (Binding.Target == EDreamWidgetBindingTarget::Behaviour)ComponentBindingWidgets.Add(Binding.WidgetName);
			}
		}
	}
	if (ComponentBindingWidgets.IsEmpty())
	{
		return;
	}
	for (UDreamWidget* Widget : InWidgets)
	{
		if (!IsValid(Widget) || Widget->GetTypedOuter<UDreamWidgetTree>() != InTree)
		{
			continue;
		}
		const FName WidgetName = UDreamWidgetTree::MakeWidgetVariableName(Widget);
		if (!ComponentBindingWidgets.Contains(WidgetName))
		{
			continue;
		}
		FBindingComponentIdentities& Identities = BindingComponentIdentities.Add(WidgetName);
		Identities.Widget = Widget;
		for (UDreamUIBehaviour* Component : Widget->GetAllComponents())
		{
			Identities.Components.Add(Component);
		}
	}
}

void UDreamUserWidget::CopyBindingComponentIdentities(const UDreamUserWidget* InSource,
	const TMap<const UDreamWidget*, UDreamWidget*>& InSourceToCopy)
{
	BindingComponentIdentities.Reset();
	for (const TPair<FName, FBindingComponentIdentities>& Pair : InSource->BindingComponentIdentities)
	{
		// Retain missing entries: a removed target must not fall back to the next component.
		FBindingComponentIdentities& CopyIdentities = BindingComponentIdentities.Add(Pair.Key);
		CopyIdentities.Components.SetNum(Pair.Value.Components.Num());
		const UDreamWidget* SourceWidget = Pair.Value.Widget.Get();
		UDreamWidget* const* CopyWidget = InSourceToCopy.Find(SourceWidget);
		if (!IsValid(SourceWidget) || CopyWidget == nullptr || !IsValid(*CopyWidget))
		{
			continue;
		}
		CopyIdentities.Widget = *CopyWidget;
		const TArray<UDreamUIBehaviour*>& SourceComponents = SourceWidget->GetAllComponents();
		const TArray<UDreamUIBehaviour*>& CopyComponents = (*CopyWidget)->GetAllComponents();
		for (int32 AuthoredIndex = 0; AuthoredIndex < Pair.Value.Components.Num(); ++AuthoredIndex)
		{
			UDreamUIBehaviour* SourceComponent = Pair.Value.Components[AuthoredIndex].Get();
			if (!IsValid(SourceComponent) || SourceComponent->GetOuter() != SourceWidget)
			{
				continue;
			}
			const int32 CurrentIndex = SourceComponents.IndexOfByKey(SourceComponent);
			if (CopyComponents.IsValidIndex(CurrentIndex))
			{
				UDreamUIBehaviour* CopyComponent = CopyComponents[CurrentIndex];
				if (IsValid(CopyComponent) && CopyComponent->GetOuter() == *CopyWidget
					&& CopyComponent->GetClass() == SourceComponent->GetClass())
				{
					CopyIdentities.Components[AuthoredIndex] = CopyComponent;
				}
			}
		}
	}
}

UObject* UDreamUserWidget::ResolveBindingTarget(FName InWidgetName, UDreamWidget* InWidget,
	EDreamWidgetBindingTarget InTarget, int32 InBehaviourIndex) const
{
	if (InTarget == EDreamWidgetBindingTarget::Behaviour)
	{
		if (const FBindingComponentIdentities* Identities = BindingComponentIdentities.Find(InWidgetName))
		{
			if (!IsValid(InWidget) || Identities->Widget.Get() != InWidget
				|| !Identities->Components.IsValidIndex(InBehaviourIndex))
			{
				return nullptr;
			}
			UDreamUIBehaviour* Component = Identities->Components[InBehaviourIndex].Get();
			return IsValid(Component) && Component->GetOuter() == InWidget
				&& InWidget->GetAllComponents().Contains(Component) ? Component : nullptr;
		}
	}
	// Native controls realize their parts in OnInitialized, after the authored tree snapshot.
	return ResolveDreamWidgetBindingTarget(InWidget, InTarget, InBehaviourIndex);
}

void UDreamUserWidget::BindEventBindings()
{
	TArray<FDreamWidgetEventBinding> Bindings;
	UDreamWidgetGeneratedClass::CollectEventBindings(GetClass(), Bindings);
	for (const FDreamWidgetEventBinding& Binding : Bindings)
	{
		FObjectPropertyBase* WidgetProperty = FindFProperty<FObjectPropertyBase>(GetClass(), Binding.WidgetName);
		if (WidgetProperty == nullptr)
		{
			continue;
		}
		UDreamWidget* TargetWidget = Cast<UDreamWidget>(WidgetProperty->GetObjectPropertyValue_InContainer(this));
		UObject* Target = ResolveBindingTarget(Binding.WidgetName, TargetWidget, Binding.Target, Binding.BehaviourIndex);
		if (!IsValid(Target) || FindFunction(Binding.FunctionName) == nullptr)
		{
			// The compiler checked all of this; reaching here means the class moved underneath us,
			// which is the property bindings' rule too: skip, never guess.
			continue;
		}
		FProperty* EventProperty = Target->GetClass()->FindPropertyByName(Binding.EventName);
		// The OTHER kind of event this plugin has. `Controls/*` declares BlueprintAssignable dynamic
		// multicast delegates; the older `Interaction/*` behaviours declare FDreamUIEventDelegate
		// struct properties instead, and until this branch existed a `->` route could not name one --
		// which left that whole family of controls with no canonical way to be handled at all, and the
		// legacy per-instance event list as the only option. Both are routed the same way now.
		if (FStructProperty* StructEvent = CastField<FStructProperty>(EventProperty);
			StructEvent != nullptr && StructEvent->Struct == FDreamUIEventDelegate::StaticStruct())
		{
			if (FDreamUIEventDelegate* Delegate = StructEvent->ContainerPtrToValuePtr<FDreamUIEventDelegate>(Target))
			{
				Delegate->AddRuntimeRoute(this, Binding.FunctionName);
			}
			continue;
		}
		// A single-cast dynamic delegate (DECLARE_DYNAMIC_DELEGATE*): `Event = Handler`, or `->`. It holds ONE
		// listener, so binding this route replaces whatever it held -- a default the control bound, a graph's earlier
		// bind -- and that is exactly what `=` says. The builder lets only `=` and `->` reach a delegate of this kind
		// (`+=` is RouteOperatorMismatch), because appending is not something it can do.
		if (FDelegateProperty* SingleCastEvent = CastField<FDelegateProperty>(EventProperty))
		{
			if (FScriptDelegate* Delegate = SingleCastEvent->GetPropertyValuePtr_InContainer(Target))
			{
				Delegate->BindUFunction(this, Binding.FunctionName);
			}
			continue;
		}
		FMulticastDelegateProperty* Event = CastField<FMulticastDelegateProperty>(EventProperty);
		if (Event == nullptr)
		{
			continue;
		}
		// AddDelegate, not Set: an event can have other listeners, and a route from the file is one
		// more of them, not a replacement. The delegate holds this widget weakly, so an instance
		// dying does not need an unbind pass -- broadcast skips dead entries.
		FScriptDelegate Route;
		Route.BindUFunction(this, Binding.FunctionName);
		Event->AddDelegate(MoveTemp(Route), Target);
	}
}

void UDreamUserWidget::ResolvePropertyBindings()
{
	// Its subscriptions are on the view models the old bindings read, and its client ids are indices into the array
	// about to be rebuilt: dropped (which stops it) rather than added to.
	PropertyBindingObserver.Reset();
	ResolvedBindings.Reset();
	PolledBindingCount = 0;

	TArray<FDreamWidgetPropertyBinding> Bindings;
	UDreamWidgetGeneratedClass::CollectPropertyBindings(GetClass(), Bindings);
	if (Bindings.Num() == 0)
	{
		return;
	}

	// One subscription per distinct source field, no matter how many bindings read it; the handler
	// fans out to every binding carrying that id.
	TSet<int32> SubscribedFieldIndices;
	const bool bForcePoll = DreamUserWidgetBindingLocal::CVarForcePoll.GetValueOnAnyThread() != 0;

	for (int32 BindingIndex = 0; BindingIndex < Bindings.Num(); ++BindingIndex)
	{
		const FDreamWidgetPropertyBinding& Binding = Bindings[BindingIndex];
		// The target widget is reached the same way everything else reaches one: the class property
		// the compiler named after it, which InitializeWidgetStatic has already filled in.
		FObjectPropertyBase* WidgetProperty = FindFProperty<FObjectPropertyBase>(GetClass(), Binding.WidgetName);
		if (WidgetProperty == nullptr)
		{
			continue;
		}
		UDreamWidget* TargetWidget = Cast<UDreamWidget>(WidgetProperty->GetObjectPropertyValue_InContainer(this));
		UObject* Target = ResolveBindingTarget(Binding.WidgetName, TargetWidget, Binding.Target, Binding.BehaviourIndex);
		if (!IsValid(Target))
		{
			continue;
		}
		UFunction* SourceFunction = FindFunction(Binding.FunctionName);
		UFunction* Setter = Binding.SetterName.IsNone() ? nullptr : Target->FindFunction(Binding.SetterName);
		// No setter named: a user widget's variable, written directly (see FDreamWidgetPropertyBinding::SetterName).
		FProperty* DirectProperty = Binding.SetterName.IsNone() && Target->IsA<UDreamUserWidget>()
			? Target->GetClass()->FindPropertyByName(Binding.PropertyName) : nullptr;
		if (SourceFunction == nullptr || (Setter == nullptr && DirectProperty == nullptr))
		{
			continue;
		}

		const int32 ResolvedIndex = ResolvedBindings.Num();
		FResolvedBinding& Resolved = ResolvedBindings.AddDefaulted_GetRef();
		Resolved.Target = Target;
		Resolved.SourceFunction = SourceFunction;
		Resolved.Setter = Setter;
		Resolved.DirectProperty = DirectProperty;
		Resolved.SourceIndex = BindingIndex;

		if (Binding.bDependenciesRecorded)
		{
			// The compiler listed what the source reads, so FunctionName is not looked up as a field at all: the
			// paths decide. See FDreamWidgetPropertyBinding::Dependencies for the three outcomes.
			Resolved.Dependencies.Reserve(Binding.Dependencies.Num());
			for (const FDreamWidgetBindingPath& Path : Binding.Dependencies)
			{
				Resolved.Dependencies.Add(Path.Segments);
			}
			Resolved.bDependenciesIncomplete = !Binding.bDependenciesComplete;

			bool bAnnounceable = Binding.bDependenciesComplete;
			for (int32 PathIndex = 0; bAnnounceable && PathIndex < Binding.Dependencies.Num(); ++PathIndex)
			{
				// From this widget's class: the ruling is made once, from declared types, and does not flip with
				// whichever object a path happens to hold right now.
				bAnnounceable = DreamUIBindingPath::CanNotifyAlong(GetClass(), Binding.Dependencies[PathIndex].Segments);
			}

			if (bForcePoll)
			{
				Resolved.Drive = EBindingDrive::Polled;
				Resolved.bForcedToPoll = true;
				++PolledBindingCount;
			}
			else if (Binding.bDependenciesComplete && Binding.Dependencies.Num() == 0)
			{
				// Reads nothing that can change: the first evaluation is the only one it needs.
				Resolved.Drive = EBindingDrive::Constant;
			}
			else if (bAnnounceable)
			{
				Resolved.Drive = EBindingDrive::Subscribed;
				if (!PropertyBindingObserver.IsValid())
				{
					// Root and lifetime owner both this widget: the paths start on its own variables, and a broadcast
					// arriving after it died is dropped by the weak binding. Started after the first evaluation.
					PropertyBindingObserver = MakeUnique<FDreamUIBindingObserver>();
					PropertyBindingObserver->Initialize(this, this,
						FDreamUIBindingObserver::FOnClientChanged::CreateUObject(this, &UDreamUserWidget::HandlePropertyDependencyChanged));
				}
				for (const FDreamWidgetBindingPath& Path : Binding.Dependencies)
				{
					PropertyBindingObserver->AddPath(Path.Segments, ResolvedIndex);
				}
			}
			else
			{
				Resolved.Drive = EBindingDrive::Polled;
				++PolledBindingCount;
			}
			continue;
		}

		// A source function the class marked FieldNotify tells us when it changes; everything else
		// can change silently and stays on the per-frame poll. The classification is per instance
		// only because the resolution is -- the answer is a pure function of the class. A two-way
		// binding names its VARIABLE in NotifyField -- the function is only its generated getter,
		// which no broadcast will ever carry -- so the subscription keys on the variable instead.
		Resolved.SourceFieldId = GetFieldNotificationDescriptor().GetField(GetClass(),
			Binding.NotifyField.IsNone() ? Binding.FunctionName : Binding.NotifyField);
		if (Resolved.SourceFieldId.IsValid())
		{
			bool bAlreadySubscribed = false;
			SubscribedFieldIndices.Add(Resolved.SourceFieldId.GetIndex(), &bAlreadySubscribed);
			if (!bAlreadySubscribed)
			{
				// Bound to self: the delegate store lives on this same object, so lifetime is
				// co-terminal and no unbind pass is owed.
				AddFieldValueChangedDelegate(Resolved.SourceFieldId,
					FFieldValueChangedDelegate::CreateUObject(this, &UDreamUserWidget::HandleSourceFieldValueChanged));
			}
		}
		else
		{
			++PolledBindingCount;
		}
	}
}

void UDreamUserWidget::EvaluateBinding(const FResolvedBinding& Binding)
{
	// A `<->` binding's push can come straight back: the control's setter fires OnValueChanged,
	// the generated setter writes the variable, the FieldNotify broadcast re-enters here for the
	// very same binding with the value it was just handed. Controls without a ...WithoutNotify
	// setter only break that loop by early-outing on an equal value, and not all of them do.
	// Refusing to re-enter a binding that is mid-push ends the echo regardless of the control.
	if (Binding.bEvaluating)
	{
		return;
	}
	// A recorded binding is not evaluated through a broken chain: with a view model not given yet, or cleared, its
	// getter could only answer the type's default, and the target keeps what it shows -- the authored value, or the
	// last one -- instead of flashing empty. Every evaluation, whoever asks: the first, a report, the poll, by hand.
	if (Binding.Drive != EBindingDrive::Legacy && !AreDependenciesComplete(Binding))
	{
		return;
	}
	TGuardValue<bool> EvaluatingGuard(Binding.bEvaluating, true);

	UObject* Target = Binding.Target.Get();
	if (!IsValid(Target) || Binding.SourceFunction == nullptr || (Binding.Setter == nullptr && Binding.DirectProperty == nullptr))
	{
		return;
	}

	// FStructOnScope rather than a raw buffer: a returned FText or FString has to be constructed
	// before ProcessEvent writes it and destroyed afterwards, and this does both.
	FStructOnScope SourceFrame(Binding.SourceFunction);
	ProcessEvent(Binding.SourceFunction, SourceFrame.GetStructMemory());

	FProperty* ReturnProperty = Binding.SourceFunction->GetReturnProperty();
	if (Binding.Setter == nullptr)
	{
		// A component's variable: written into the instance only when it changed -- a polled binding comes here every
		// frame -- and then announced, which is what its own bindings on it (FieldNotify, as `props` compile) hear.
		if (ReturnProperty == nullptr)
		{
			return;
		}
		const void* SourceValue = ReturnProperty->ContainerPtrToValuePtr<void>(SourceFrame.GetStructMemory());
		void* TargetValue = Binding.DirectProperty->ContainerPtrToValuePtr<void>(Target);
		if (Binding.DirectProperty->SameType(ReturnProperty) && Binding.DirectProperty->Identical(TargetValue, SourceValue))
		{
			return;
		}
		if (!CopyDreamWidgetBoundValue(ReturnProperty, SourceValue, Binding.DirectProperty, TargetValue))
		{
			return;
		}
		if (UDreamUserWidget* WrittenWidget = Cast<UDreamUserWidget>(Target))
		{
			const UE::FieldNotification::FFieldId FieldId =
				WrittenWidget->GetFieldNotificationDescriptor().GetField(WrittenWidget->GetClass(), Binding.DirectProperty->GetFName());
			if (FieldId.IsValid())
			{
				WrittenWidget->BroadcastFieldValueChanged(FieldId);
			}
		}
		return;
	}
	FProperty* SetterParameter = nullptr;
	if (TFieldIterator<FProperty> It(Binding.Setter); It && (It->PropertyFlags & CPF_Parm))
	{
		SetterParameter = *It;
	}
	if (ReturnProperty == nullptr || SetterParameter == nullptr)
	{
		// The compiler checked this pairing; reaching here means the class moved underneath us.
		return;
	}

	FStructOnScope SetterFrame(Binding.Setter);
	// Through the shared conversion rather than a raw CopyCompleteValue, which is what makes the
	// compiler's widened check safe: an exact pair is still copied whole, and a numeric pair of two
	// different widths is converted instead of memcpy'd. Its false is the old SameType refusal --
	// the class moved underneath us -- and leaves the setter uncalled.
	if (!CopyDreamWidgetBoundValue(ReturnProperty,
		ReturnProperty->ContainerPtrToValuePtr<void>(SourceFrame.GetStructMemory()),
		SetterParameter, SetterParameter->ContainerPtrToValuePtr<void>(SetterFrame.GetStructMemory())))
	{
		return;
	}
	Target->ProcessEvent(Binding.Setter, SetterFrame.GetStructMemory());
}

void UDreamUserWidget::EvaluatePropertyBindings()
{
	for (const FResolvedBinding& Binding : ResolvedBindings)
	{
		EvaluateBinding(Binding);
	}
}

void UDreamUserWidget::EvaluatePolledPropertyBindings()
{
	for (const FResolvedBinding& Binding : ResolvedBindings)
	{
		if (Binding.IsPolled())
		{
			if (DreamUIProfile::Active() && DreamUIProfile::Captures(this))
			{
				const TWeakObjectPtr<UObject> Target = Binding.Target;
				const TCHAR* Why = Binding.bForcedToPoll ? TEXT("forced") : Binding.bDependenciesIncomplete ? TEXT("expression")
					: Binding.Drive == EBindingDrive::Legacy ? TEXT("legacy") : TEXT("no notification");
				const FString Destination = Binding.Setter ? Binding.Setter->GetName()
					: Binding.DirectProperty ? Binding.DirectProperty->GetName() : FString(TEXT("?"));
				const FString Source = FString::Printf(TEXT("%s -> %s (%s)"), *GetNameSafe(Binding.SourceFunction), *Destination, Why);
				const DreamUIProfile::FPropertyScope ProfileProperty(*Source);
				const DreamUIProfile::FClock Clock(true);
				EvaluateBinding(Binding);
				DreamUIProfile::Poll(Target.Get(), Source, Clock.ElapsedMs());
				continue;
			}
			EvaluateBinding(Binding);
		}
	}
}

void UDreamUserWidget::HandleSourceFieldValueChanged(UObject* InObject, UE::FieldNotification::FFieldId InFieldId)
{
	for (const FResolvedBinding& Binding : ResolvedBindings)
	{
		if (Binding.SourceFieldId.IsValid() && Binding.SourceFieldId.GetName() == InFieldId.GetName())
		{
			EvaluateBinding(Binding);
		}
	}
}

void UDreamUserWidget::ResolveEachBindings()
{
	// A `for` adapter's copies are widgets in this tree, so an adapter dropped without a word leaves them standing
	// with nothing left to refresh or remove them. Only this widget's own: a duplicate arrives with EachAdapters
	// copied verbatim from its source (InitializeAsDuplicate empties it before calling here for exactly that reason),
	// and the copies those adapters made are the source's.
	for (UObject* Adapter : EachAdapters)
	{
		UDreamUIForAdapter* ForAdapter = Cast<UDreamUIForAdapter>(Adapter);
		if (IsValid(ForAdapter) && ForAdapter->GetOwningWidget() == this)
		{
			ForAdapter->ReleaseCopies();
		}
	}
	EachAdapters.Reset();
	// Its clients are indices into the array just emptied, and its subscriptions are on the objects the old sources'
	// paths passed through.
	EachSourceObserver.Reset();

	TArray<FDreamWidgetEachBinding> Bindings;
	UDreamWidgetGeneratedClass::CollectEachBindings(GetClass(), Bindings);
	if (Bindings.Num() == 0)
	{
		return;
	}
	// Null when the module with the list views is not loaded: an `each` then has nothing to bind to. A `for` needs no
	// handler at all -- it is the core's -- which is why this no longer returns early.
	const IDreamUIEachBindingHandler* Handler = DreamUI::GetEachBindingHandler();

	TSet<int32> SubscribedFieldIndices;
	for (const FDreamWidgetEachBinding& Binding : Bindings)
	{
		auto FindWidgetByVariable = [this](FName InName) -> UDreamWidget*
		{
			FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(GetClass(), InName);
			return Property != nullptr ? Cast<UDreamWidget>(Property->GetObjectPropertyValue_InContainer(this)) : nullptr;
		};
		UDreamWidget* Host = FindWidgetByVariable(Binding.HostWidgetName);
		UDreamWidget* Template = FindWidgetByVariable(Binding.TemplateWidgetName);

		UObject* Adapter = nullptr;
		if (Binding.bInPanel)
		{
			// A `for`: copies made by this widget itself, beside the template, wherever the template ended up (a
			// component may have routed it into one of its slots, so the host is not asked to be its parent).
			//
			// Not in the designer's preview. The preview is the authored hierarchy, paired widget by widget with
			// the Blueprint's tree; copies have no authored counterpart to pair with and no designer row, and a
			// collapsed template would leave the author nothing to see or select while the source is still empty,
			// which at design time it usually is. The template is left as it was written, one row standing for all
			// of them -- what a `for` looks like before there is any data.
			if (!IsValid(Template) || Template->GetParent() == nullptr || IsDesignTime())
			{
				continue;
			}
			UDreamUIForAdapter* ForAdapter = NewObject<UDreamUIForAdapter>(this);
			ForAdapter->Initialize(this, Binding, Host, Template);
			Adapter = ForAdapter;
		}
		else
		{
			if (Handler == nullptr || !Handler->HasListView(Host) || !IsValid(Template))
			{
				// The compiler and builder vetted all of this; the class moved underneath us, or the list views'
				// module is not loaded. Skip.
				continue;
			}

			// The view's Content pointer was authored against the archetype; the handler re-aims it at
			// THIS instance's content, the same per-instance re-wiring the template gets. Without it every
			// cell the view clones lands in the invisible archetype tree. The synthesized content may not
			// have earned a class variable, so the template's own parent -- which IS that content whenever
			// the builder synthesized one -- is the fallback.
			UDreamWidget* Content = nullptr;
			if (!Binding.ContentWidgetName.IsNone())
			{
				Content = FindWidgetByVariable(Binding.ContentWidgetName);
				if (!IsValid(Content) && Template->GetParent() != Host)
				{
					Content = Template->GetParent();
				}
			}
			Adapter = Handler->Bind(this, Binding, Host, Template, Content);
		}
		if (Adapter == nullptr)
		{
			continue;
		}
		EachAdapters.Add(Adapter);

		// A member-path source (`in Inventory.Items`): refreshed when anything along the path changes -- Inventory
		// replaced, or Items announced. Watched as far as it can be announced: the whole path when every hop is
		// FieldNotify, else its longest announceable beginning, so a source that ends in a function nothing announces
		// (`in Inventory.Filtered()`) still refreshes when the object it is called on is replaced. Reading the items
		// through the path is the adapter's (FetchItems); this only says when.
		if (Binding.SourcePath.Num() > 0)
		{
			const TConstArrayView<FName> SourcePath(Binding.SourcePath);
			int32 Watched = SourcePath.Num();
			while (Watched > 0 && !DreamUIBindingPath::CanNotifyAlong(GetClass(), SourcePath.Left(Watched)))
			{
				--Watched;
			}
			if (Watched > 0)
			{
				if (!EachSourceObserver.IsValid())
				{
					// Started with the property bindings' observer, once the widget has finished initializing.
					EachSourceObserver = MakeUnique<FDreamUIBindingObserver>();
					EachSourceObserver->Initialize(this, this,
						FDreamUIBindingObserver::FOnClientChanged::CreateUObject(this, &UDreamUserWidget::HandleEachSourcePathChanged));
				}
				EachSourceObserver->AddPath(SourcePath.Left(Watched), EachAdapters.Num() - 1);
			}
			continue;
		}

		// A variable source that broadcasts refreshes its list -- or its copies -- the way a FieldNotify binding
		// re-evaluates: from the change, not from a poll.
		if (!Binding.bSourceIsFunction)
		{
			const UE::FieldNotification::FFieldId FieldId = GetFieldNotificationDescriptor().GetField(GetClass(), Binding.SourceName);
			if (FieldId.IsValid())
			{
				bool bAlreadySubscribed = false;
				SubscribedFieldIndices.Add(FieldId.GetIndex(), &bAlreadySubscribed);
				if (!bAlreadySubscribed)
				{
					AddFieldValueChangedDelegate(FieldId,
						FFieldValueChangedDelegate::CreateUObject(this, &UDreamUserWidget::HandleEachSourceChanged));
				}
			}
		}
	}
}

void UDreamUserWidget::HandleEachSourceChanged(UObject* InObject, UE::FieldNotification::FFieldId InFieldId)
{
	const IDreamUIEachBindingHandler* Handler = DreamUI::GetEachBindingHandler();
	// Walked over a snapshot. A refresh makes and destroys widgets and runs their graphs, and one of those calling
	// back into this widget's `for` or `each` set-up must not pull the array out from under the loop.
	const TArray<TObjectPtr<UObject>> Adapters = EachAdapters;
	for (UObject* Adapter : Adapters)
	{
		// Only a one-segment source is a field of this widget. A path source's SourceName is its LAST segment, a member
		// of some other object, and is EachSourceObserver's to watch -- a field of this widget that happens to share
		// the name is not it.
		if (UDreamUIForAdapter* ForAdapter = Cast<UDreamUIForAdapter>(Adapter))
		{
			const FDreamWidgetEachBinding& ForBinding = ForAdapter->GetBinding();
			if (ForBinding.SourcePath.Num() == 0 && !ForBinding.bSourceIsFunction && ForBinding.SourceName == InFieldId.GetName())
			{
				ForAdapter->Refresh();
			}
			continue;
		}
		const FDreamWidgetEachBinding* Binding = Handler != nullptr ? Handler->GetBinding(Adapter) : nullptr;
		if (Binding != nullptr && Binding->SourcePath.Num() == 0 && !Binding->bSourceIsFunction && Binding->SourceName == InFieldId.GetName())
		{
			Handler->Refresh(Adapter);
		}
	}
}

void UDreamUserWidget::HandleEachSourcePathChanged(int32 InClientId)
{
	if (!EachAdapters.IsValidIndex(InClientId))
	{
		return;
	}
	// Read out of the array before the call: a refresh makes and destroys widgets and runs their graphs, and nothing
	// below touches EachAdapters again.
	UObject* Adapter = EachAdapters[InClientId].Get();
	if (!IsValid(Adapter))
	{
		return;
	}
	if (UDreamUIForAdapter* ForAdapter = Cast<UDreamUIForAdapter>(Adapter))
	{
		ForAdapter->Refresh();
	}
	else if (const IDreamUIEachBindingHandler* Handler = DreamUI::GetEachBindingHandler())
	{
		Handler->Refresh(Adapter);
	}
}

void UDreamUserWidget::RefreshEachBindings()
{
	const IDreamUIEachBindingHandler* Handler = DreamUI::GetEachBindingHandler();
	// A snapshot, for HandleEachSourceChanged's reason.
	const TArray<TObjectPtr<UObject>> Adapters = EachAdapters;
	for (UObject* Adapter : Adapters)
	{
		if (UDreamUIForAdapter* ForAdapter = Cast<UDreamUIForAdapter>(Adapter))
		{
			ForAdapter->Refresh();
		}
		else if (Handler != nullptr)
		{
			Handler->Refresh(Adapter);
		}
	}
}

// ---------------------------------------------------------------------------------- bindings: paths and diagnostics

void UDreamUserWidget::StartBindingObservers()
{
	if (PropertyBindingObserver.IsValid())
	{
		PropertyBindingObserver->Start();
	}
	if (EachSourceObserver.IsValid())
	{
		EachSourceObserver->Start();
	}
}

void UDreamUserWidget::HandlePropertyDependencyChanged(int32 InClientId)
{
	// Something along one of this binding's paths changed: a field it reads announced itself, or an object a path
	// passes through was replaced (the observer has already re-aimed the rest of the path at the new one).
	if (ResolvedBindings.IsValidIndex(InClientId))
	{
		EvaluateBinding(ResolvedBindings[InClientId]);
	}
}

bool UDreamUserWidget::AreDependenciesComplete(const FResolvedBinding& InBinding)
{
	for (const TArray<FName>& Path : InBinding.Dependencies)
	{
		if (!DreamUIBindingPath::IsComplete(this, Path))
		{
			return false;
		}
	}
	return true;
}

UDreamUserWidget::FBindingCounts UDreamUserWidget::GetBindingCounts() const
{
	FBindingCounts Counts;
	for (const FResolvedBinding& Binding : ResolvedBindings)
	{
		switch (Binding.Drive)
		{
		case EBindingDrive::Legacy:
			++Counts.Legacy;
			Counts.LegacyPolled += Binding.IsPolled() ? 1 : 0;
			break;
		case EBindingDrive::Subscribed:
			++Counts.Subscribed;
			break;
		case EBindingDrive::Polled:
			++Counts.Polled;
			break;
		case EBindingDrive::Constant:
			++Counts.Constant;
			break;
		}
	}
	return Counts;
}

void UDreamUserWidget::DescribePolledBindings(TArray<FString>& OutLines) const
{
	// Named the way the file wrote it -- widget, property -- off the class's own record, which ResolvedBindings keeps
	// only the position of.
	TArray<FDreamWidgetPropertyBinding> Bindings;
	UDreamWidgetGeneratedClass::CollectPropertyBindings(GetClass(), Bindings);
	for (const FResolvedBinding& Binding : ResolvedBindings)
	{
		if (Binding.Drive != EBindingDrive::Polled)
		{
			continue;
		}
		const FString Name = Bindings.IsValidIndex(Binding.SourceIndex)
			? FString::Printf(TEXT("%s.%s"), *Bindings[Binding.SourceIndex].WidgetName.ToString(), *Bindings[Binding.SourceIndex].PropertyName.ToString())
			: FString(TEXT("(binding)"));
		FString Why;
		if (Binding.bForcedToPoll)
		{
			Why = TEXT("DreamUI.Binding.ForcePoll was on when it resolved");
		}
		else if (Binding.bDependenciesIncomplete)
		{
			Why = TEXT("the expression reads more than its member paths (a call with arguments)");
		}
		else
		{
			for (const TArray<FName>& Path : Binding.Dependencies)
			{
				if (DreamUIBindingPath::CanNotifyAlong(GetClass(), Path, &Why))
				{
					continue;
				}
				break;
			}
		}
		if (Why.IsEmpty())
		{
			// Every path announces now: the class changed since the binding resolved (a live recompile).
			Why = TEXT("no hop is unannounced any more; it resolved against an older class");
		}
		OutLines.Add(FString::Printf(TEXT("%s: %s"), *Name, *Why));
	}
}

// ---------------------------------------------------------------------------------- view models

FObjectPropertyBase* UDreamUserWidget::FindViewModelProperty(FName InVariableName) const
{
	return InVariableName.IsNone() ? nullptr : FindFProperty<FObjectPropertyBase>(GetClass(), InVariableName);
}

bool UDreamUserWidget::WriteViewModel(FName InVariableName, UObject* InValue, bool bInEvenIfSame)
{
	FObjectPropertyBase* Property = FindViewModelProperty(InVariableName);
	if (Property == nullptr || (InValue != nullptr && !InValue->IsA(Property->PropertyClass)))
	{
		return false;
	}
	if (!bInEvenIfSame && Property->GetObjectPropertyValue_InContainer(this) == InValue)
	{
		return false;
	}
	Property->SetObjectPropertyValue_InContainer(this, InValue);
	// The compiler declares the variable FieldNotify, so this is what every binding reading through it hears -- the
	// same announcement a Blueprint Set node makes.
	const UE::FieldNotification::FFieldId FieldId = GetFieldNotificationDescriptor().GetField(GetClass(), InVariableName);
	if (FieldId.IsValid())
	{
		BroadcastFieldValueChanged(FieldId);
	}
	return true;
}

void UDreamUserWidget::ResolveViewModels(bool bInDuplicate)
{
	// This widget's own set-up from any earlier pass is replaced, not added to.
	ParentViewModelLinks.Reset();
	PendingGlobalViewModels.Reset();
	StopListeningForGlobalViewModels();

	TArray<FDreamWidgetViewModelSlot> Slots;
	UDreamWidgetGeneratedClass::CollectViewModelSlots(GetClass(), Slots);
	if (Slots.Num() == 0)
	{
		return;
	}

	const bool bDesignTime = IsDesignTime();
	for (const FDreamWidgetViewModelSlot& Slot : Slots)
	{
		FObjectPropertyBase* Property = FindViewModelProperty(Slot.VariableName);
		UClass* SlotClass = Slot.Class;
		if (Property == nullptr || SlotClass == nullptr)
		{
			// The class moved underneath the record; the compiler reported it. Skip, never guess.
			continue;
		}
		UObject* Held = Property->GetObjectPropertyValue_InContainer(this);
		if (!IsValid(Held))
		{
			Held = nullptr;
		}

		switch (Slot.Source)
		{
		case EDreamViewModelSource::Host:
			// Whoever makes the widget supplies it -- or has, already.
			break;

		case EDreamViewModelSource::New:
		{
			// Given one (Expose on Spawn, SetViewModel before Initialize): that one. A duplicate's copied value is
			// given too, unless it is the source's own `= new` object -- outered to another widget -- which a copy
			// does not share.
			const bool bSourcesOwn = bInDuplicate && Held != nullptr && Held->GetOuter() != this && Held->GetOuter() != nullptr
				&& Held->GetOuter()->IsA<UDreamUserWidget>();
			if (Held != nullptr && !bSourcesOwn)
			{
				break;
			}
			if (SlotClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
			{
				// ViewModelPolicyInvalid, reported by the compiler.
				break;
			}
			// Outered to this widget, so it lives exactly as long and its GetWorld is this widget's. Transient: it is this
			// run's object, never saved with anything that saves the widget. Made in the designer's preview too, so the
			// preview shows the view model's defaults -- flagged, for a view model that reaches into the game.
			UObject* Made = NewObject<UObject>(this, SlotClass, NAME_None, RF_Transient);
			if (UDreamViewModel* ViewModel = Cast<UDreamViewModel>(Made))
			{
				ViewModel->SetDesignTimeInstance(bDesignTime);
			}
			WriteViewModel(Slot.VariableName, Made, /*bInEvenIfSame*/ false);
			break;
		}

		case EDreamViewModelSource::Global:
		{
			// Not in the designer's preview: no game runs there, so no registry exists to be asked.
			if (Held != nullptr || bDesignTime)
			{
				break;
			}
			UDreamViewModelSubsystem* Registry = UDreamViewModelSubsystem::Get(this);
			UObject* Found = Registry != nullptr ? Registry->Find(SlotClass, Slot.SourceName) : nullptr;
			if (Found != nullptr)
			{
				WriteViewModel(Slot.VariableName, Found, /*bInEvenIfSame*/ false);
			}
			else
			{
				// Left empty -- its bindings keep their authored values -- and filled when the registry gets one.
				PendingGlobalViewModels.Add(Slot.VariableName);
			}
			break;
		}

		case EDreamViewModelSource::Parent:
		{
			if (Held != nullptr && !bInDuplicate)
			{
				break;
			}
			FParentViewModelLink& Link = ParentViewModelLinks.AddDefaulted_GetRef();
			Link.VariableName = Slot.VariableName;
			Link.DeclaredClass = SlotClass;
			Link.SourceName = Slot.SourceName;
			break;
		}
		}
	}

	// Linked after the loop, with the array in its final shape: a link's index is its watch's client id.
	for (int32 LinkIndex = 0; LinkIndex < ParentViewModelLinks.Num(); ++LinkIndex)
	{
		LinkParentViewModel(LinkIndex);
	}
	ListenForGlobalViewModels();
}

bool UDreamUserWidget::SetViewModel(FName Name, UObject* ViewModel)
{
	TArray<FDreamWidgetViewModelSlot> Slots;
	UDreamWidgetGeneratedClass::CollectViewModelSlots(GetClass(), Slots);
	const FDreamWidgetViewModelSlot* Slot = Slots.FindByPredicate([Name](const FDreamWidgetViewModelSlot& Candidate)
	{
		return Candidate.VariableName == Name;
	});
	FObjectPropertyBase* Property = Slot != nullptr ? FindViewModelProperty(Name) : nullptr;
	if (Property == nullptr)
	{
		UE_LOG(DreamGUI, Warning, TEXT("[%s].%d %s has no viewmodels entry named '%s'; nothing was set."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetClass()->GetName(), *Name.ToString());
		return false;
	}
	const UClass* Required = Slot->Class != nullptr ? Slot->Class.Get() : Property->PropertyClass.Get();
	if (ViewModel != nullptr && (!ViewModel->IsA(Required) || !ViewModel->IsA(Property->PropertyClass)))
	{
		UE_LOG(DreamGUI, Warning, TEXT("[%s].%d The viewmodels entry '%s' of %s holds a %s; %s is a %s, so it was not set."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *Name.ToString(), *GetClass()->GetName(),
			Required != nullptr ? *Required->GetName() : TEXT("?"), *ViewModel->GetName(), *ViewModel->GetClass()->GetName());
		return false;
	}
	// A hand-over decides the entry from now on: a `= parent` entry stops following its ancestor, a `= global` one stops
	// waiting for the registry. Before Initialize there is nothing to stop, and Initialize leaves a given entry alone.
	ForgetViewModelSource(Name);
	// Announced even when it is the object already held: whoever calls this means "re-read it".
	WriteViewModel(Name, ViewModel, /*bInEvenIfSame*/ true);
	return true;
}

UObject* UDreamUserWidget::GetViewModel(FName Name) const
{
	TArray<FDreamWidgetViewModelSlot> Slots;
	UDreamWidgetGeneratedClass::CollectViewModelSlots(GetClass(), Slots);
	const bool bIsEntry = Slots.ContainsByPredicate([Name](const FDreamWidgetViewModelSlot& Candidate)
	{
		return Candidate.VariableName == Name;
	});
	return bIsEntry ? DreamUIBindingPath::ReadObjectMember(this, Name) : nullptr;
}

void UDreamUserWidget::RefreshParentViewModels()
{
	for (int32 LinkIndex = 0; LinkIndex < ParentViewModelLinks.Num(); ++LinkIndex)
	{
		LinkParentViewModel(LinkIndex);
	}
}

void UDreamUserWidget::LinkParentViewModel(int32 InLinkIndex)
{
	if (!ParentViewModelLinks.IsValidIndex(InLinkIndex))
	{
		return;
	}
	const UClass* DeclaredClass = ParentViewModelLinks[InLinkIndex].DeclaredClass.Get();
	if (DeclaredClass == nullptr)
	{
		// Handed an object since (ForgetViewModelSource), or the class is gone.
		return;
	}
	FName AncestorVariable;
	UDreamUserWidget* Ancestor = DreamUserWidgetViewModelLocal::FindParentViewModelSource(
		this, DeclaredClass, ParentViewModelLinks[InLinkIndex].SourceName, AncestorVariable);

	FParentViewModelLink& Link = ParentViewModelLinks[InLinkIndex];
	if (Ancestor == nullptr)
	{
		// No enclosing widget offers one: not yet (a widget is initialized before it is parented, and NativeOnConstruct
		// asks again), or not any more (moved out from under it). Nothing is followed, and the entry keeps what it holds
		// -- the rule a broken chain follows everywhere.
		Link.Observer.Reset();
		Link.Ancestor.Reset();
		Link.AncestorVariable = NAME_None;
		return;
	}
	if (Link.Observer.IsValid() && Link.Ancestor.Get() == Ancestor && Link.AncestorVariable == AncestorVariable)
	{
		// Already following exactly that.
		return;
	}

	Link.Ancestor = Ancestor;
	Link.AncestorVariable = AncestorVariable;
	// Watching the ancestor's variable: root = the ancestor, lifetime owner = this widget, so the ancestor's broadcast
	// after this widget died is dropped. The ancestor is often still being built -- this runs inside its
	// InitializeWidgetStatic -- and fills its own entry a moment later; that write is a broadcast this hears.
	Link.Observer = MakeUnique<FDreamUIBindingObserver>();
	Link.Observer->Initialize(Ancestor, this,
		FDreamUIBindingObserver::FOnClientChanged::CreateUObject(this, &UDreamUserWidget::HandleParentViewModelChanged));
	Link.Observer->AddPath(MakeArrayView(&Link.AncestorVariable, 1), InLinkIndex);
	Link.Observer->Start();
	// And what it holds already.
	HandleParentViewModelChanged(InLinkIndex);
}

void UDreamUserWidget::HandleParentViewModelChanged(int32 InLinkIndex)
{
	if (!ParentViewModelLinks.IsValidIndex(InLinkIndex))
	{
		return;
	}
	// Read out before the write: it announces the entry, and what hears that may refresh or drop this very link.
	const FParentViewModelLink& Link = ParentViewModelLinks[InLinkIndex];
	const FName VariableName = Link.VariableName;
	const UClass* DeclaredClass = Link.DeclaredClass.Get();
	UDreamUserWidget* Ancestor = Link.Ancestor.Get();
	if (Ancestor == nullptr || DeclaredClass == nullptr)
	{
		return;
	}
	UObject* Value = DreamUIBindingPath::ReadObjectMember(Ancestor, Link.AncestorVariable);
	if (Value != nullptr && !Value->IsA(DeclaredClass))
	{
		// The entries fit by declaration; an object that does not is a class that moved underneath them.
		return;
	}
	// Null too: the ancestor's entry was cleared, and so is this one -- its bindings keep their last values.
	WriteViewModel(VariableName, Value, /*bInEvenIfSame*/ false);
}

void UDreamUserWidget::ForgetViewModelSource(FName InVariableName)
{
	for (FParentViewModelLink& Link : ParentViewModelLinks)
	{
		if (Link.VariableName == InVariableName)
		{
			// Emptied rather than removed: link indices are the watches' client ids. With no class it is never linked again.
			Link.Observer.Reset();
			Link.Ancestor.Reset();
			Link.AncestorVariable = NAME_None;
			Link.DeclaredClass.Reset();
		}
	}
	if (PendingGlobalViewModels.Remove(InVariableName) > 0 && PendingGlobalViewModels.Num() == 0)
	{
		StopListeningForGlobalViewModels();
	}
}

void UDreamUserWidget::ListenForGlobalViewModels()
{
	if (PendingGlobalViewModels.Num() == 0 || GlobalViewModelRegistry.IsValid() || IsDesignTime())
	{
		return;
	}
	UDreamViewModelSubsystem* Registry = UDreamViewModelSubsystem::Get(this);
	if (Registry == nullptr)
	{
		// No game instance to ask yet; NativeOnConstruct asks again.
		return;
	}
	GlobalViewModelRegistry = Registry;
	GlobalViewModelRegisteredHandle = Registry->OnRegisteredNative.AddUObject(this, &UDreamUserWidget::HandleGlobalViewModelRegistered);
	// What the registry got between the lookup at Initialize and now -- when there was no registry to look in then.
	HandleGlobalViewModelRegistered(nullptr, NAME_None);
}

void UDreamUserWidget::HandleGlobalViewModelRegistered(UObject* InViewModel, FName InName)
{
	// The registry is ASKED rather than the arrival matched: Find's rules (a name; unnamed entries first) decide what
	// fits an entry, here as at Initialize, and the arrival may have replaced something an entry would have preferred.
	UDreamViewModelSubsystem* Registry = GlobalViewModelRegistry.Get();
	if (Registry == nullptr)
	{
		return;
	}
	TArray<FDreamWidgetViewModelSlot> Slots;
	UDreamWidgetGeneratedClass::CollectViewModelSlots(GetClass(), Slots);
	// A copy: the write below announces the entry, and what hears it may hand this widget objects of its own.
	const TArray<FName> Pending = PendingGlobalViewModels;
	for (const FName& VariableName : Pending)
	{
		const FDreamWidgetViewModelSlot* Slot = Slots.FindByPredicate([&VariableName](const FDreamWidgetViewModelSlot& Candidate)
		{
			return Candidate.VariableName == VariableName;
		});
		const FObjectPropertyBase* Property = FindViewModelProperty(VariableName);
		if (Slot == nullptr || Slot->Class == nullptr || Property == nullptr || Property->GetObjectPropertyValue_InContainer(this) != nullptr)
		{
			// Gone from the class, or filled meanwhile by someone else -- a host, a graph: not waited for any more.
			PendingGlobalViewModels.Remove(VariableName);
			continue;
		}
		if (UObject* Found = Registry->Find(Slot->Class.Get(), Slot->SourceName))
		{
			PendingGlobalViewModels.Remove(VariableName);
			WriteViewModel(VariableName, Found, /*bInEvenIfSame*/ false);
		}
	}
	if (PendingGlobalViewModels.Num() == 0)
	{
		// Filled is filled: a later swap in the registry is the game's to hand over (SetViewModel), as it is for every
		// entry that found its object at Initialize.
		StopListeningForGlobalViewModels();
	}
}

void UDreamUserWidget::StopListeningForGlobalViewModels()
{
	if (UDreamViewModelSubsystem* Registry = GlobalViewModelRegistry.Get())
	{
		Registry->OnRegisteredNative.Remove(GlobalViewModelRegisteredHandle);
	}
	GlobalViewModelRegistry.Reset();
	GlobalViewModelRegisteredHandle.Reset();
}

void UDreamUserWidget::StopExternalSubscriptions()
{
	if (PropertyBindingObserver.IsValid())
	{
		PropertyBindingObserver->Stop();
	}
	if (EachSourceObserver.IsValid())
	{
		EachSourceObserver->Stop();
	}
	for (FParentViewModelLink& Link : ParentViewModelLinks)
	{
		if (Link.Observer.IsValid())
		{
			Link.Observer->Stop();
		}
	}
	StopListeningForGlobalViewModels();
}

void UDreamUserWidget::BeginDestroy()
{
	// The delegates this widget placed on objects that outlive it -- the view models its bindings read, the host its
	// `= parent` entries follow, the registry -- come off here. Every one is bound weakly to this widget and would
	// never call into it again; taking them off is what leaves a view model with no listeners once its screens are
	// gone. Inside a collection an object that is itself being collected answers its weak pointer with null and is
	// skipped, which covers this widget's own fields and anything outered to it.
	StopExternalSubscriptions();
	Super::BeginDestroy();
}

UDreamWidget* UDreamUserWidget::GetContentRoot() const
{
	return IsValid(WidgetTree) ? WidgetTree->RootWidget : nullptr;
}

TArray<UDreamWidget*> UDreamUserWidget::GetWidgetsByTag(FName InTag) const
{
	TArray<UDreamWidget*> Found;
	ForEachWidgetWithTag(InTag, [&Found](UDreamWidget* InWidget) { Found.Add(InWidget); });
	return Found;
}

void UDreamUserWidget::ForEachWidgetWithTag(FName InTag, TFunctionRef<void(UDreamWidget*)> InVisitor) const
{
	if (InTag.IsNone())
	{
		return;
	}
	// Whose content each widget is, as a depth: 0 is this widget's own, 1 is the insides of a component it holds, 2 a
	// component inside that one, and so on. Entering a component's contents goes one deeper; the children of a named
	// slot go one back up, because a slot is filled by the host of the class that opens it. Ownership is decided by
	// SHAPE rather than by outer: a list cell is a duplicate whose widgets all share one outer, and the run time hangs a
	// component's contents and its host's slot content in one Children chain.
	struct FEntry
	{
		UDreamWidget* Widget = nullptr;
		int32 Depth = 0;
	};
	TArray<FEntry> Pending;
	TSet<const UDreamWidget*> Visited;
	auto PushInOrder = [&Pending](TConstArrayView<UDreamWidget*> InWidgets, TFunctionRef<int32(const UDreamWidget*)> InDepthOf)
	{
		// Reversed onto the stack, so siblings come off it in their own order.
		for (int32 Index = InWidgets.Num() - 1; Index >= 0; --Index)
		{
			Pending.Push({ InWidgets[Index], InDepthOf(InWidgets[Index]) });
		}
	};

	if (UDreamWidget* Root = GetContentRoot())
	{
		Pending.Push({ Root, 0 });
	}
	else
	{
		// A native control has no tree: its contents are the children it built, which are its own.
		PushInOrder(GetChildren(), [](const UDreamWidget*) { return 0; });
	}

	while (Pending.Num() > 0)
	{
		const FEntry Entry = Pending.Pop(EAllowShrinking::No);
		UDreamWidget* Widget = Entry.Widget;
		if (!IsValid(Widget))
		{
			continue;
		}
		bool bAlreadyVisited = false;
		Visited.Add(Widget, &bAlreadyVisited);
		if (bAlreadyVisited)
		{
			continue;
		}
		if (Entry.Depth == 0 && Widget->HasTag(InTag))
		{
			InVisitor(Widget);
		}

		const int32 ChildDepth = Widget->GetComponent<UDreamNamedSlot>() != nullptr ? Entry.Depth - 1 : Entry.Depth;
		if (ChildDepth < 0)
		{
			// What a host put into one of THIS widget's slots. Nothing under it can be this widget's again: from there,
			// slots only lead further out.
			continue;
		}
		const UDreamUserWidget* Nested = Widget != this ? Cast<UDreamUserWidget>(Widget) : nullptr;
		if (Nested == nullptr)
		{
			PushInOrder(Widget->GetChildren(), [ChildDepth](const UDreamWidget*) { return ChildDepth; });
			continue;
		}
		if (!Nested->IsInitialized())
		{
			// Nothing of the component's own exists yet: its children, and its slot content (which hangs off the map until
			// Initialize places it), are all what this widget's tree put there.
			PushInOrder(Widget->GetChildren(), [ChildDepth](const UDreamWidget*) { return ChildDepth; });
			for (const TPair<FName, TObjectPtr<UDreamWidget>>& Binding : Nested->NamedSlotContent)
			{
				Pending.Push({ Binding.Value.Get(), ChildDepth });
			}
			continue;
		}
		// Built: its content root is its own (a native control's built children are all its own), and a child no slot
		// adopted is still what this widget hung on it.
		const UDreamWidget* NestedRoot = Nested->GetContentRoot();
		PushInOrder(Widget->GetChildren(), [ChildDepth, NestedRoot](const UDreamWidget* InChild)
		{
			return NestedRoot == nullptr || InChild == NestedRoot ? ChildDepth + 1 : ChildDepth;
		});
	}
}

void UDreamUserWidget::CollectDeclaredSlotNames(const UDreamWidgetTree* InTree, TArray<FName>& OutNames)
{
	if (!IsValid(InTree))
	{
		return;
	}
	InTree->ForEachWidget([&OutNames](UDreamWidget* Widget)
	{
		if (const UDreamNamedSlot* Slot = Widget->GetComponent<UDreamNamedSlot>())
		{
			const FName SlotName = Slot->GetSlotName();
			// A duplicate slot name is a mistake the class author has to see; the compiler reports it
			// (DreamWidgetBlueprintCompiler). Listing it once here keeps every consumer agreeing on
			// what the class offers rather than each de-duplicating differently.
			if (!SlotName.IsNone())
			{
				OutNames.AddUnique(SlotName);
			}
		}
	});
}

void UDreamUserWidget::CollectDeclaredSlotNames(const UClass* InClass, TArray<FName>& OutNames)
{
	if (InClass == nullptr || !InClass->IsChildOf(UDreamUserWidget::StaticClass()))
	{
		return;
	}
	// The archetype's slots first, so an archetype-built class is answered exactly as before.
	CollectDeclaredSlotNames(UDreamWidgetGeneratedClass::FindWidgetTreeArchetype(InClass), OutNames);

	// Then what the class declares for itself. The CDO, because this is a question about the class
	// and is asked before any instance exists -- the compiler asks it, and so does a designer
	// hierarchy row for a control nobody has placed yet.
	if (const UDreamUserWidget* Defaults = InClass->GetDefaultObject<UDreamUserWidget>())
	{
		for (const FName& SlotName : Defaults->GetNativeSlotNames())
		{
			if (!SlotName.IsNone())
			{
				OutNames.AddUnique(SlotName);
			}
		}
	}
}

TArray<FName> UDreamUserWidget::GetNativeSlotNames() const
{
	// Nothing by default: a class built from an archetype declares its slots in that archetype, and
	// answering for it here would be a second source for the same question.
	return TArray<FName>();
}

FName UDreamUserWidget::GetDefaultSlotName() const
{
	// The slot the class's own tree marks as the default (`slot Rows default` in its .dui); a class that overrides this
	// in C++ answers for itself. The tree of THIS instance, not a nested one's: a component's default slot is its own.
	FName Default = NAME_None;
	if (IsValid(WidgetTree))
	{
		WidgetTree->ForEachWidget([&Default](UDreamWidget* Widget)
		{
			const UDreamNamedSlot* Slot = Default.IsNone() && IsValid(Widget) ? Widget->GetComponent<UDreamNamedSlot>() : nullptr;
			if (Slot != nullptr && Slot->bIsDefaultSlot)
			{
				Default = Slot->GetSlotName();
			}
		});
	}
	return Default;
}

UDreamWidget* UDreamUserWidget::FindSlotWidget(FName InSlotName) const
{
	if (InSlotName.IsNone())
	{
		return nullptr;
	}
	UDreamWidget* Found = nullptr;
	const auto Consider = [&Found, InSlotName](UDreamWidget* Widget)
	{
		if (Found != nullptr || !IsValid(Widget))
		{
			return;
		}
		if (const UDreamNamedSlot* Slot = Widget->GetComponent<UDreamNamedSlot>())
		{
			if (Slot->GetSlotName() == InSlotName)
			{
				Found = Widget;
			}
		}
	};

	if (IsValid(WidgetTree))
	{
		WidgetTree->ForEachWidget(Consider);
		return Found;
	}

	// A native control: no tree object, because nothing instanced a template to make its contents --
	// it built them under itself. A plain structural walk, and NOT CollectDreamWidgetsToNestedBoundary,
	// whose children are editor-semantic: for a nested instance that function returns the very slot
	// rows this function is being asked for, so using it here would ask the question to answer it.
	//
	// Stopping at a nested instance is the same boundary either way. A slot inside a Button placed
	// inside this control is that Button's hole, and answering with it would let a host fill it from
	// outside the asset that opened it.
	TArray<UDreamWidget*> Pending(GetChildren());
	while (Pending.Num() > 0 && Found == nullptr)
	{
		UDreamWidget* Widget = Pending.Pop(EAllowShrinking::No);
		if (!IsValid(Widget))
		{
			continue;
		}
		Consider(Widget);
		if (!Widget->IsA<UDreamUserWidget>())
		{
			Pending.Append(Widget->GetChildren());
		}
	}
	return Found;
}

void UDreamUserWidget::AttachNamedSlotContent()
{
	// The content objects belong to the host's tree and arrived with it; all that is left is to hang
	// each under the UDreamNamedSlot of that name inside this instance. Done by this widget rather
	// than by the host, because only it knows where its own slots are.
	for (const TPair<FName, TObjectPtr<UDreamWidget>>& Binding : NamedSlotContent)
	{
		UDreamWidget* Content = Binding.Value;
		if (!IsValid(Content))
		{
			continue;
		}
		UDreamWidget* SlotWidget = FindSlotWidget(Binding.Key);
		if (!IsValid(SlotWidget))
		{
			// The class dropped or renamed a slot the host still binds. Silently discarding it is how
			// content disappears from a screen with nothing in the log to say why; the compiler
			// reports this as an error on the host too, but a class can change after that compile.
			UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' has no slot named '%s'; the content bound to it is not shown."),
				ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetClass()->GetName(), *Binding.Key.ToString());
			continue;
		}
		if (Content->HasRegistered())
		{
			Content->TrySetParent(SlotWidget, false);
		}
		else
		{
			Content->SetParentBeforeRegister(SlotWidget);
		}
	}
}

void UDreamUserWidget::AdoptUnslottedChildren()
{
	const FName DefaultSlot = GetDefaultSlotName();
	if (DefaultSlot.IsNone() || HostSuppliedChildren.Num() == 0)
	{
		return;
	}
	UDreamWidget* SlotWidget = FindSlotWidget(DefaultSlot);
	if (!IsValid(SlotWidget))
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' names '%s' as its default slot but opens no slot of that name."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetClass()->GetName(), *DefaultSlot.ToString());
		return;
	}
	for (UDreamWidget* Content : HostSuppliedChildren)
	{
		// Still a child of this widget means no named binding claimed it: AttachNamedSlotContent
		// re-parents what it places, so anything it took is already somewhere else.
		if (!IsValid(Content) || Content->GetParent() != this || SlotWidget->IsChildOf(Content))
		{
			continue;
		}
		if (Content->HasRegistered())
		{
			// Try, not Set: a refusal is real (a cycle, or a slot already holding its one child) and
			// silent otherwise -- the content would vanish from a hierarchy that still looks right.
			// World position dropped on purpose, the same call AddChild makes: content handed to a
			// slot is handed to that slot's arrangement.
			if (!Content->TrySetParent(SlotWidget, false))
			{
				UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' refused '%s' as default-slot content."),
					ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *SlotWidget->GetDisplayName(), *Content->GetDisplayName());
			}
		}
		else
		{
			Content->SetParentBeforeRegister(SlotWidget);
		}
	}
}

UDreamWidget* UDreamUserWidget::GetContentForNamedSlot(FName InSlotName) const
{
	const TObjectPtr<UDreamWidget>* Found = NamedSlotContent.Find(InSlotName);
	return Found != nullptr && IsValid(*Found) ? Found->Get() : nullptr;
}

bool UDreamUserWidget::SetContentForNamedSlot(FName InSlotName, UDreamWidget* InContent)
{
	if (InSlotName.IsNone())
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Cannot bind content to an unnamed slot on '%s'."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *GetPathDisplayName());
		return false;
	}
	if (InContent == nullptr)
	{
		NamedSlotContent.Remove(InSlotName);
		return true;
	}
	// Only the direction that would be a cycle. Content already UNDER this widget is the ordinary
	// case, not a mistake: a host nests its widget on the instance -- the .dui form, and what the
	// designer writes for a drop into a slot row -- and AttachNamedSlotContent then moves it from
	// there into the hole, after which it is under this widget again, one level down. Refusing
	// "content inside this instance" refused both, so the designer could not bind what it had just
	// parented. What that half of the check used to catch -- one of this instance's OWN widgets
	// offered as content -- is the typed-outer test below: furniture lives in this instance's tree,
	// never in the host's.
	if (InContent == this || this->IsChildOf(InContent))
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' cannot go into a slot of '%s': it contains that widget."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *InContent->GetPathDisplayName(), *GetPathDisplayName());
		return false;
	}
	// The content must be the host's own. Taking a widget out of a third asset would make this a
	// cross-asset difference record, which is the thing P4 deleted and is not coming back.
	if (InContent->GetTypedOuter<UDreamWidgetTree>() != this->GetTypedOuter<UDreamWidgetTree>())
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' belongs to another hierarchy; a slot is filled by the host that placed '%s'."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *InContent->GetPathDisplayName(), *GetPathDisplayName());
		return false;
	}
	NamedSlotContent.Add(InSlotName, InContent);
	return true;
}

namespace DreamUserWidgetCreateLocal
{
	/**
	 * What both creation verbs share, in the two halves BeginCreateDreamWidget and FinishCreateDreamWidget
	 * expose. InTreeOuter is where a minted tree lives -- a host, the manager's pool, or the world when
	 * there is no manager -- and OutTree receives it; neither is used when the widget joins InParent's
	 * tree instead.
	 */
	UDreamUserWidget* MakeUnder(TSubclassOf<UDreamUserWidget> InClass, UDreamWidget* InParent, UObject* InTreeOuter,
		UDreamWidgetTree** OutTree);
	void BringToLife(UDreamUserWidget* InWidget, UDreamWidget* InParent, const TFunction<void(UDreamUserWidget*)>& InCallbackBeforeAlive,
		const TFunction<void(UDreamUserWidget*)>& InViewModelsReady = nullptr);

	UDreamUserWidget* CreateUnder(TSubclassOf<UDreamUserWidget> InClass, UDreamWidget* InParent, UObject* InTreeOuter,
		UDreamWidgetTree** OutTree, const TFunction<void(UDreamUserWidget*)>& InCallbackBeforeAlive,
		const TFunction<void(UDreamUserWidget*)>& InViewModelsReady = nullptr)
	{
		UDreamUserWidget* UserWidget = MakeUnder(InClass, InParent, InTreeOuter, OutTree);
		if (UserWidget != nullptr)
		{
			BringToLife(UserWidget, InParent, InCallbackBeforeAlive, InViewModelsReady);
		}
		return UserWidget;
	}

	/**
	 * Where a tree with no host lives: the manager's, held in its pool of free roots until something
	 * takes it; the world only where there is no manager to hold it, which is a world no widget lives in
	 * for long. Null, said, for no world.
	 */
	UObject* FreeTreeOuter(UWorld* InWorld, const TCHAR* InCaller)
	{
		if (!IsValid(InWorld))
		{
			UE_LOG(DreamGUI, Error, TEXT("%s needs a valid world."), InCaller);
			return nullptr;
		}
		UObject* TreeOuter = UDreamUIManagerWorldSubsystem::GetInstance(InWorld);
		return TreeOuter != nullptr ? TreeOuter : InWorld;
	}
}

UDreamUserWidget* CreateDreamWidget(UWorld* InWorld, TSubclassOf<UDreamUserWidget> InClass, UDreamWidget* InParent,
	const TFunction<void(UDreamUserWidget*)>& InCallbackBeforeAlive)
{
	return CreateDreamWidget(InWorld, InClass, InParent, InCallbackBeforeAlive, nullptr);
}

UDreamUserWidget* CreateDreamWidget(UWorld* InWorld, TSubclassOf<UDreamUserWidget> InClass, UDreamWidget* InParent,
	const TFunction<void(UDreamUserWidget*)>& InCallbackBeforeAlive,
	const TFunction<void(UDreamUserWidget*)>& InViewModelsReady)
{
	UObject* TreeOuter = DreamUserWidgetCreateLocal::FreeTreeOuter(InWorld, TEXT("CreateDreamWidget"));
	return TreeOuter != nullptr
		? DreamUserWidgetCreateLocal::CreateUnder(InClass, InParent, TreeOuter, nullptr, InCallbackBeforeAlive, InViewModelsReady)
		: nullptr;
}

UDreamUserWidget* BeginCreateDreamWidget(UWorld* InWorld, TSubclassOf<UDreamUserWidget> InClass)
{
	UObject* TreeOuter = DreamUserWidgetCreateLocal::FreeTreeOuter(InWorld, TEXT("BeginCreateDreamWidget"));
	return TreeOuter != nullptr ? DreamUserWidgetCreateLocal::MakeUnder(InClass, nullptr, TreeOuter, nullptr) : nullptr;
}

UDreamUserWidget* FinishCreateDreamWidget(UDreamUserWidget* InWidget)
{
	// Only what BeginCreateDreamWidget hands out: a second Finish, or one on a widget made any other way,
	// would initialize or register it twice.
	if (!IsValid(InWidget) || InWidget->IsInitialized() || InWidget->HasRegistered() || InWidget->GetParent() != nullptr)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d '%s' is not a widget BeginCreateDreamWidget made and nothing has finished yet."),
			ANSI_TO_TCHAR(__FUNCTION__), __LINE__, InWidget != nullptr ? *InWidget->GetPathName() : TEXT("None"));
		return nullptr;
	}
	DreamUserWidgetCreateLocal::BringToLife(InWidget, nullptr, nullptr);
	return InWidget;
}

UDreamUserWidget* CreateDreamWidgetForHost(UObject& InHost, TSubclassOf<UDreamUserWidget> InClass, UDreamWidgetTree*& OutTree,
	const TFunction<void(UDreamUserWidget*)>& InCallbackBeforeAlive)
{
	OutTree = nullptr;
	UWorld* World = InHost.GetWorld();
	if (!IsValid(World))
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d %s is in no world to create a widget in."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *InHost.GetPathName());
		return nullptr;
	}
	return DreamUserWidgetCreateLocal::CreateUnder(InClass, nullptr, &InHost, &OutTree, InCallbackBeforeAlive);
}

UDreamUserWidget* DreamUserWidgetCreateLocal::MakeUnder(TSubclassOf<UDreamUserWidget> InClass, UDreamWidget* InParent,
	UObject* InTreeOuter, UDreamWidgetTree** OutTree)
{
	if (!IsValid(InClass))
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d CreateDreamWidget needs a valid class."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return nullptr;
	}
	// NewObject asserts on an abstract class. A class picked from a list cannot be one, but a class pin
	// fed from a variable can, and that has to be an error in the log, not a crash.
	if (InClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d %s is abstract, so it cannot be created."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__, *InClass->GetName());
		return nullptr;
	}

	// Same ownership rule a prefab load follows: join the parent's tree, or mint one where the caller
	// says -- somewhere whose outer chain reaches a level or a world, so UDreamWidget::GetWorld resolves
	// for everything inside.
	UObject* Owner = nullptr;
	UDreamWidgetTree* OwnedTree = nullptr;
	if (IsValid(InParent) && InParent->GetOuter() != nullptr)
	{
		Owner = InParent->GetOuter();
	}
	else
	{
		// A tree made here lives only as long as the world runs it: whatever the world or the host is
		// saved, duplicated or copied into never gets it.
		OwnedTree = NewObject<UDreamWidgetTree>(InTreeOuter, NAME_None, DreamUI::RuntimeObjectFlags);
		Owner = OwnedTree;
		if (OutTree != nullptr)
		{
			*OutTree = OwnedTree;
		}
	}

	// Transactional only inside an authored tree; a widget made in a world is not undo's to restore.
	UDreamUserWidget* UserWidget = NewObject<UDreamUserWidget>(Owner, InClass, NAME_None, DreamUI::TransactionalFlagFor(Owner));
	if (OwnedTree != nullptr)
	{
		OwnedTree->RootWidget = UserWidget;
	}
	return UserWidget;
}

void DreamUserWidgetCreateLocal::BringToLife(UDreamUserWidget* InWidget, UDreamWidget* InParent,
	const TFunction<void(UDreamUserWidget*)>& InCallbackBeforeAlive,
	const TFunction<void(UDreamUserWidget*)>& InViewModelsReady)
{
	InWidget->InitializeFromArchetype(UDreamWidgetGeneratedClass::FindWidgetTreeArchetype(InWidget->GetClass()), InViewModelsReady);
	// Parent first, then registration: OnRegister reconciles the panel slot against the parent, so
	// registering an orphan and attaching it afterwards produces a widget the parent never laid out.
	if (IsValid(InParent))
	{
		InWidget->SetParentBeforeRegister(InParent);
	}
	// Last chance to reshape what was built before anything observes it. See the header.
	if (InCallbackBeforeAlive)
	{
		InCallbackBeforeAlive(InWidget);
	}
	RegisterDreamWidgetHierarchy(InWidget);
}

// ---------------------------------------------------------------------------------- animation
//
// Forwarding, not reimplementation. Every one of these finds the UDreamWidgetAnimationComponent
// that owns the thing it was handed and calls the component's own method, because the component's
// bookkeeping (its live players, its finished delegates) is what makes stopping and querying work.
// Routing a handle to the WRONG component would not error -- the component's guard would simply
// find the player is not one of its own and do nothing at all -- so the outer chain, which is
// exact, is used in preference to searching.

void UDreamUserWidget::CollectAnimationComponents(TArray<UDreamWidgetAnimationComponent*>& OutComponents) const
{
	// This widget's OWN components first. GetContentRoot is the root of the tree this widget builds
	// and is never the widget itself, so an animation component placed directly on the user widget was
	// invisible to everything routed through here -- StopAllAnimations, IsAnyAnimationPlaying,
	// FlushAnimations, QueueStopAllAnimations, PlayAnimationByName -- even though PlayAnimation finds
	// it through the outer chain and GetOwningUserWidget recognises that placement on purpose.
	for (UDreamUIBehaviour* Component : GetAllComponents())
	{
		if (UDreamWidgetAnimationComponent* Animator = Cast<UDreamWidgetAnimationComponent>(Component))
		{
			OutComponents.Add(Animator);
		}
	}

	UDreamWidget* ContentRoot = GetContentRoot();
	if (!IsValid(ContentRoot))
	{
		// Every animation verb on this widget routes through here, so with no contents of its own
		// all six of them are no-ops -- and five of the six did that in complete silence, which is
		// how "my list cell's animation never plays" became unanswerable from a log. Two ways to
		// land here: a widget that was never initialized (a hand-made NewObject, or a duplicate
		// that has not been through Initialize), and a native control, whose tree is null by design
		// and whose animations live on the control's own components rather than in a tree.
		if (!bWarnedMissingAnimationRoot)
		{
			bWarnedMissingAnimationRoot = true;
			UE_LOG(DreamGUI, Warning,
				TEXT("Animation API used on '%s', which has no content root, so it does nothing. Initialized: %s."),
				*GetPathName(), bInitialized ? TEXT("yes, this class declares no hierarchy of its own") : TEXT("no"));
		}
		return;
	}
	// To the nested boundary: a nested instance's animations are its own to stop and to name, and
	// it exposes this same API for doing it.
	TArray<UDreamWidget*> Widgets;
	CollectDreamWidgetsToNestedBoundary(ContentRoot, Widgets);
	for (UDreamWidget* Widget : Widgets)
	{
		if (!IsValid(Widget))
		{
			continue;
		}
		for (UDreamUIBehaviour* Component : Widget->GetAllComponents())
		{
			if (UDreamWidgetAnimationComponent* Animator = Cast<UDreamWidgetAnimationComponent>(Component))
			{
				OutComponents.Add(Animator);
			}
		}
	}
}

UDreamWidgetAnimationComponent* UDreamUserWidget::FindAnimationComponentFor(UMovieSceneSequence* InAnimation) const
{
	if (!IsValid(InAnimation))
	{
		return nullptr;
	}
	// An embedded animation is a sub-object of its component, so the outer chain names the owner
	// outright -- and names the INSTANCED component when handed the instanced animation, which is
	// what the generated variables hold.
	if (UDreamWidgetAnimationComponent* Owner = InAnimation->GetTypedOuter<UDreamWidgetAnimationComponent>())
	{
		return Owner;
	}
	// A standalone sequence asset is outer'd to its own package, so it has to be looked for among
	// the components that reference it.
	UDreamUISequence* Asset = Cast<UDreamUISequence>(InAnimation);
	if (Asset == nullptr)
	{
		return nullptr;
	}
	TArray<UDreamWidgetAnimationComponent*> Animators;
	CollectAnimationComponents(Animators);
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		if (Component->GetSequenceAssets().Contains(Asset))
		{
			return Component;
		}
	}
	return nullptr;
}

UMovieSceneSequence* UDreamUserWidget::GetAnimationByName(const FString& Name) const
{
	// The same two-step lookup PlayAnimationByName does: embedded animations answer to their display
	// name, standalone sequence assets to their asset name.
	TArray<UDreamWidgetAnimationComponent*> Animators;
	CollectAnimationComponents(Animators);
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		if (UDreamWidgetAnimation* Embedded = Component->GetSequenceByDisplayName(Name))
		{
			return Embedded;
		}
		for (UDreamUISequence* Asset : Component->GetSequenceAssets())
		{
			if (IsValid(Asset) && Asset->GetName() == Name)
			{
				return Asset;
			}
		}
	}
	return nullptr;
}

FDreamUIAnimationHandle UDreamUserWidget::PlayAnimation(
	UMovieSceneSequence* Animation,
	float StartAtTime,
	int32 NumLoopsToPlay,
	EDreamUIAnimationPlayMode PlayMode,
	float PlaybackSpeed,
	bool bRestoreState)
{
	UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation);
	if (Component == nullptr)
	{
		UE_LOG(DreamGUI, Warning, TEXT("PlayAnimation on '%s': '%s' does not belong to this widget."),
			*GetPathName(), IsValid(Animation) ? *Animation->GetName() : TEXT("(none)"));
		return FDreamUIAnimationHandle();
	}
	return Component->PlayAnimation(Animation, StartAtTime, NumLoopsToPlay, PlayMode, PlaybackSpeed, bRestoreState);
}

FDreamUIAnimationHandle UDreamUserWidget::PlayAnimationByName(
	const FString& Name,
	float StartAtTime,
	int32 NumLoopsToPlay,
	EDreamUIAnimationPlayMode PlayMode,
	float PlaybackSpeed,
	bool bRestoreState)
{
	TArray<UDreamWidgetAnimationComponent*> Animators;
	CollectAnimationComponents(Animators);
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		// Asked of the component that HAS it, so a component without it stays silent instead of
		// logging a not-found for every animation this widget owns but that one does not.
		if (Component->GetSequenceByDisplayName(Name) != nullptr)
		{
			return Component->PlayAnimationByDisplayName(Name, StartAtTime, NumLoopsToPlay, PlayMode, PlaybackSpeed, bRestoreState);
		}
	}
	// Embedded animations keep priority across the whole widget. Standalone assets must then be
	// searched on every component as well, so playback uses the component that references the asset.
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		for (UDreamUISequence* Asset : Component->GetSequenceAssets())
		{
			if (IsValid(Asset) && Asset->GetName() == Name)
			{
				return Component->PlayAnimation(Asset, StartAtTime, NumLoopsToPlay, PlayMode, PlaybackSpeed, bRestoreState);
			}
		}
	}
	// Preserve a single component-level warning when none of the components owns this name.
	if (Animators.Num() > 0)
	{
		return Animators[0]->PlayAnimationByDisplayName(Name, StartAtTime, NumLoopsToPlay, PlayMode, PlaybackSpeed, bRestoreState);
	}
	UE_LOG(DreamGUI, Warning, TEXT("PlayAnimationByName on '%s': no animation component in this widget."), *GetPathName());
	return FDreamUIAnimationHandle();
}

namespace
{
	/** The component a handle's player was created under; see the note above. */
	UDreamWidgetAnimationComponent* ComponentForHandle(const FDreamUIAnimationHandle& InHandle)
	{
		return IsValid(InHandle.Player) ? InHandle.Player->GetTypedOuter<UDreamWidgetAnimationComponent>() : nullptr;
	}
}

UDreamWidgetAnimationComponent* UDreamUserWidget::RequireAnimationComponentFor(UMovieSceneSequence* InAnimation, const TCHAR* Caller) const
{
	UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(InAnimation);
	if (Component == nullptr)
	{
		UE_LOG(DreamGUI, Warning, TEXT("%s on '%s': '%s' does not belong to this widget."),
			Caller, *GetPathName(), IsValid(InAnimation) ? *InAnimation->GetName() : TEXT("(none)"));
	}
	return Component;
}

FDreamUIAnimationHandle UDreamUserWidget::PlayAnimationTimeRange(
	UMovieSceneSequence* Animation,
	float StartAtTime,
	float EndAtTime,
	int32 NumLoopsToPlay,
	EDreamUIAnimationPlayMode PlayMode,
	float PlaybackSpeed,
	bool bRestoreState)
{
	UDreamWidgetAnimationComponent* Component = RequireAnimationComponentFor(Animation, TEXT("PlayAnimationTimeRange"));
	return Component != nullptr
		? Component->PlayAnimationTimeRange(Animation, StartAtTime, EndAtTime, NumLoopsToPlay, PlayMode, PlaybackSpeed, bRestoreState)
		: FDreamUIAnimationHandle();
}

FDreamUIAnimationHandle UDreamUserWidget::PlayAnimationForward(UMovieSceneSequence* Animation, float PlaybackSpeed, bool bRestoreState)
{
	UDreamWidgetAnimationComponent* Component = RequireAnimationComponentFor(Animation, TEXT("PlayAnimationForward"));
	return Component != nullptr ? Component->PlayAnimationForward(Animation, PlaybackSpeed, bRestoreState) : FDreamUIAnimationHandle();
}

FDreamUIAnimationHandle UDreamUserWidget::PlayAnimationReverse(UMovieSceneSequence* Animation, float PlaybackSpeed, bool bRestoreState)
{
	UDreamWidgetAnimationComponent* Component = RequireAnimationComponentFor(Animation, TEXT("PlayAnimationReverse"));
	return Component != nullptr ? Component->PlayAnimationReverse(Animation, PlaybackSpeed, bRestoreState) : FDreamUIAnimationHandle();
}

void UDreamUserWidget::QueuePlayAnimation(UMovieSceneSequence* Animation, float StartAtTime, int32 NumLoopsToPlay, EDreamUIAnimationPlayMode PlayMode, float PlaybackSpeed, bool bRestoreState)
{
	if (UDreamWidgetAnimationComponent* Component = RequireAnimationComponentFor(Animation, TEXT("QueuePlayAnimation")))
	{
		Component->QueuePlayAnimation(Animation, StartAtTime, NumLoopsToPlay, PlayMode, PlaybackSpeed, bRestoreState);
	}
}

void UDreamUserWidget::QueuePlayAnimationTimeRange(UMovieSceneSequence* Animation, float StartAtTime, float EndAtTime, int32 NumLoopsToPlay, EDreamUIAnimationPlayMode PlayMode, float PlaybackSpeed, bool bRestoreState)
{
	if (UDreamWidgetAnimationComponent* Component = RequireAnimationComponentFor(Animation, TEXT("QueuePlayAnimationTimeRange")))
	{
		Component->QueuePlayAnimationTimeRange(Animation, StartAtTime, EndAtTime, NumLoopsToPlay, PlayMode, PlaybackSpeed, bRestoreState);
	}
}

void UDreamUserWidget::QueueStopAnimation(FDreamUIAnimationHandle Handle)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->QueueStopAnimation(Handle);
	}
}

void UDreamUserWidget::QueueStopAllAnimations()
{
	TArray<UDreamWidgetAnimationComponent*> Animators;
	CollectAnimationComponents(Animators);
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		Component->QueueStopAllAnimations();
	}
}

void UDreamUserWidget::QueuePauseAnimation(FDreamUIAnimationHandle Handle)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->QueuePauseAnimation(Handle);
	}
}

float UDreamUserWidget::PauseAnimation(FDreamUIAnimationHandle Handle)
{
	UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle);
	return Component != nullptr ? Component->PauseAnimation(Handle) : 0.0f;
}

void UDreamUserWidget::ResumeAnimation(FDreamUIAnimationHandle Handle)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->ResumeAnimation(Handle);
	}
}

void UDreamUserWidget::StopAnimation(FDreamUIAnimationHandle Handle)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->StopAnimation(Handle);
	}
}

void UDreamUserWidget::ReverseAnimation(FDreamUIAnimationHandle Handle)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->ReverseAnimation(Handle);
	}
}

bool UDreamUserWidget::IsAnimationPlaying(FDreamUIAnimationHandle Handle) const
{
	UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle);
	return Component != nullptr && Component->IsAnimationPlaying(Handle);
}

bool UDreamUserWidget::IsAnimationPaused(FDreamUIAnimationHandle Handle) const
{
	UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle);
	return Component != nullptr && Component->IsAnimationPaused(Handle);
}

bool UDreamUserWidget::IsAnimationPlayingForward(FDreamUIAnimationHandle Handle) const
{
	UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle);
	return Component != nullptr && Component->IsAnimationPlayingForward(Handle);
}

float UDreamUserWidget::GetAnimationCurrentTime(FDreamUIAnimationHandle Handle) const
{
	UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle);
	return Component != nullptr ? Component->GetAnimationCurrentTime(Handle) : 0.0f;
}

void UDreamUserWidget::SetAnimationCurrentTime(FDreamUIAnimationHandle Handle, float InTime)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->SetAnimationCurrentTime(Handle, InTime);
	}
}

void UDreamUserWidget::SetNumLoopsToPlay(FDreamUIAnimationHandle Handle, int32 NumLoopsToPlay)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->SetNumLoopsToPlay(Handle, NumLoopsToPlay);
	}
}

void UDreamUserWidget::SetPlaybackSpeed(FDreamUIAnimationHandle Handle, float PlaybackSpeed)
{
	if (UDreamWidgetAnimationComponent* Component = ComponentForHandle(Handle))
	{
		Component->SetPlaybackSpeed(Handle, PlaybackSpeed);
	}
}

FDreamUIAnimationHandle UDreamUserWidget::FindAnimationInstance(UMovieSceneSequence* Animation) const
{
	UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation);
	return Component != nullptr ? Component->FindAnimationInstance(Animation) : FDreamUIAnimationHandle();
}

bool UDreamUserWidget::HasPlayingAnimation(UMovieSceneSequence* Animation) const
{
	UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation);
	return Component != nullptr && Component->HasPlayingAnimation(Animation);
}

void UDreamUserWidget::StopAnimationsOf(UMovieSceneSequence* Animation)
{
	if (UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation))
	{
		Component->StopAnimationsOf(Animation);
	}
}

float UDreamUserWidget::PauseAnimationsOf(UMovieSceneSequence* Animation)
{
	UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation);
	return Component != nullptr ? Component->PauseAnimationsOf(Animation) : 0.0f;
}

bool UDreamUserWidget::IsAnyAnimationPlaying() const
{
	TArray<UDreamWidgetAnimationComponent*> Animators;
	CollectAnimationComponents(Animators);
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		if (Component->IsAnyAnimationPlaying())
		{
			return true;
		}
	}
	return false;
}

void UDreamUserWidget::StopAllAnimations()
{
	TArray<UDreamWidgetAnimationComponent*> Animators;
	CollectAnimationComponents(Animators);
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		Component->StopAllAnimations();
	}
}

void UDreamUserWidget::FlushAnimations()
{
	TArray<UDreamWidgetAnimationComponent*> Animators;
	CollectAnimationComponents(Animators);
	for (UDreamWidgetAnimationComponent* Component : Animators)
	{
		Component->FlushAnimations();
	}
}

void UDreamUserWidget::BindToAnimationStarted(UMovieSceneSequence* Animation, FDreamUIAnimationDynamicEvent Delegate)
{
	BindToAnimationEvent(Animation, Delegate, EDreamUIAnimationEvent::Started);
}

void UDreamUserWidget::UnbindFromAnimationStarted(UMovieSceneSequence* Animation, FDreamUIAnimationDynamicEvent Delegate)
{
	if (UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation))
	{
		Component->UnbindFromAnimationStarted(Animation, Delegate);
	}
}

void UDreamUserWidget::UnbindAllFromAnimationStarted(UMovieSceneSequence* Animation)
{
	if (UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation))
	{
		Component->UnbindAllFromAnimationStarted(Animation);
	}
}

void UDreamUserWidget::BindToAnimationFinished(UMovieSceneSequence* Animation, FDreamUIAnimationDynamicEvent Delegate)
{
	BindToAnimationEvent(Animation, Delegate, EDreamUIAnimationEvent::Finished);
}

void UDreamUserWidget::UnbindFromAnimationFinished(UMovieSceneSequence* Animation, FDreamUIAnimationDynamicEvent Delegate)
{
	if (UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation))
	{
		Component->UnbindFromAnimationFinished(Animation, Delegate);
	}
}

void UDreamUserWidget::UnbindAllFromAnimationFinished(UMovieSceneSequence* Animation)
{
	if (UDreamWidgetAnimationComponent* Component = FindAnimationComponentFor(Animation))
	{
		Component->UnbindAllFromAnimationFinished(Animation);
	}
}

void UDreamUserWidget::BindToAnimationEvent(UMovieSceneSequence* Animation, FDreamUIAnimationDynamicEvent Delegate, EDreamUIAnimationEvent AnimationEvent)
{
	if (UDreamWidgetAnimationComponent* Component = RequireAnimationComponentFor(Animation, TEXT("BindToAnimationEvent")))
	{
		Component->BindToAnimationEvent(Animation, Delegate, AnimationEvent);
	}
}

void UDreamUserWidget::NotifyAnimationStarted(UMovieSceneSequence* Animation)
{
	OnAnimationStarted(Animation);
}

void UDreamUserWidget::NotifyAnimationFinished(UMovieSceneSequence* Animation)
{
	OnAnimationFinished(Animation);
}

void UDreamUserWidget::NotifyAnimationEvent(FName EventName)
{
	OnAnimationEvent.Broadcast(EventName);
}
