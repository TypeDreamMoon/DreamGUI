// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamSmartWorldComponent.h"

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamTexture.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIInputServices.h"
#include "Core/DreamWorldLOD.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Core/DreamWorldWidgetUserWidget.h"
#include "DreamUIBPLibrary.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Extensions/DreamWorldInstancesComponent.h"
#include "GameFramework/Actor.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace DreamSmartWorldLocal
{
	using EPath = EDreamSmartWorldPath;

	struct FCandidate
	{
		int32 Id;
		int32 Priority;
		double DistanceSquared;

		bool operator<(const FCandidate& Other) const
		{
			if (Priority != Other.Priority)return Priority > Other.Priority;
			if (DistanceSquared != Other.DistanceSquared)return DistanceSquared < Other.DistanceSquared;
			return Id < Other.Id;
		}
	};

	bool NeedsWidget(const FDreamSmartWorldItem& Item)
	{
		return Item.bRequiresInput || Item.bRequiresClip || Item.bRequiresMaterial || Item.bRequiresOrder
			|| Item.SortOrder != 0 || (Item.WidgetClass && !Item.bAllowWidgetSummary);
	}

	bool CanInstance(const FDreamSmartWorldItem& Item, bool bHasAtlas)
	{
		const auto& Marker = Item.Marker;
		return Item.bAllowInstances && Marker.Color.A == 255
			&& (Marker.Shape == EDreamWorldBatchShape::Bar ? Marker.TrackColor.A == 255 : !bHasAtlas);
	}

	template<typename T>
	T* MakePresenter(UDreamSmartWorldComponent& Parent)
	{
		auto* Result = NewObject<T>(Parent.GetOwner(), NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
		Result->SetupAttachment(&Parent);
		Result->RegisterComponent();
		return Result;
	}

	// Only the built-in presentation is pooled. Every drawable and hit property is rebound on acquisition.
	void BindBuiltIn(UDreamWidget* Root, const FDreamSmartWorldItem& Item, UTexture2D* Atlas)
	{
		auto* Track = Root->GetVisual<UDreamRectBlock>();
		if (!Track)
		{
			Track = Root->CreateNewVisual<UDreamRectBlock>();
			auto* Fill = NewObject<UDreamWidget>(Root, NAME_None, RF_Transient);
			Fill->SetParentBeforeRegister(Root);
			Fill->CreateNewVisual<UDreamRectBlock>()->SetRaycastTarget(false);
			RegisterDreamWidgetHierarchy(Fill);
			auto* Icon = NewObject<UDreamWidget>(Root, NAME_None, RF_Transient);
			Icon->SetParentBeforeRegister(Root);
			Icon->CreateNewVisual<UDreamTexture>()->SetRaycastTarget(false);
			RegisterDreamWidgetHierarchy(Icon);
		}
		auto* Fill = Root->GetChildren()[0];
		auto* Icon = Root->GetChildren()[1];
		const auto& Marker = Item.Marker;
		const bool bBar = Marker.Shape == EDreamWorldBatchShape::Bar;
		Track->SetBodyColor(bBar ? Marker.TrackColor : (Atlas ? FColor::Transparent : Marker.Color));
		Track->SetRaycastTarget(Item.bRequiresInput);
		Fill->SetShown(bBar && Marker.Progress > 0.f);
		Fill->SetSizeDelta(FVector2D(Marker.Size.X * Marker.Progress, Marker.Size.Y));
		Fill->SetAnchoredPosition(FVector2D((Marker.Progress - 1.) * Marker.Size.X * .5, 0.));
		Fill->GetVisual<UDreamRectBlock>()->SetBodyColor(Marker.Color);
		Icon->SetShown(!bBar && Atlas);
		if (!bBar && Atlas)
		{
			Icon->SetSizeDelta(Marker.Size);
			auto* Image = Icon->GetVisual<UDreamTexture>();
			Image->SetTexture(Atlas);
			Image->SetColor(Marker.Color);
			const FVector2D Extent = Marker.UVMax - Marker.UVMin;
			Image->SetUVRect(FVector4f(float(Marker.UVMin.X), float(Marker.UVMin.Y), float(Extent.X), float(Extent.Y)));
		}
	}
}

UDreamSmartWorldComponent::UDreamSmartWorldComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

bool UDreamSmartWorldComponent::SetItem(const FDreamSmartWorldItem& Item)
{
	const auto& Marker = Item.Marker;
	if (bBusy || (Marker.Shape != EDreamWorldBatchShape::Bar && Marker.Shape != EDreamWorldBatchShape::Icon)
		|| !Marker.LocalTransform.IsValid() || Marker.Size.ContainsNaN() || Marker.Size.X <= 0 || Marker.Size.Y <= 0
		|| Marker.UVMin.ContainsNaN() || Marker.UVMax.ContainsNaN() || !FMath::IsFinite(Marker.Progress)
		|| (Item.WidgetClass && Item.WidgetClass->HasAnyClassFlags(CLASS_Abstract)))return false;
	auto& Value = Records.Add(Marker.Id, Item);
	Value.Marker.Progress = FMath::Clamp(Marker.Progress, 0.f, 1.f);
	States.FindOrAdd(Marker.Id).bDirty = true;
	return true;
}

int32 UDreamSmartWorldComponent::SetItems(const TArray<FDreamSmartWorldItem>& Items)
{
	int32 Count = 0;
	for (const auto& Item : Items)Count += SetItem(Item);
	return Count;
}

bool UDreamSmartWorldComponent::SetProgress(int32 Id, float Progress)
{
	auto* Item = Records.Find(Id);
	if (bBusy || !Item || Item->Marker.Shape != EDreamWorldBatchShape::Bar || !FMath::IsFinite(Progress))return false;
	Item->Marker.Progress = FMath::Clamp(Progress, 0.f, 1.f);
	States.FindChecked(Id).bDirty = true;
	return true;
}

bool UDreamSmartWorldComponent::SetItemTransform(int32 Id, const FTransform& LocalTransform)
{
	auto* Item = Records.Find(Id);
	if (bBusy || !Item || !LocalTransform.IsValid())return false;
	Item->Marker.LocalTransform = LocalTransform;
	States.FindChecked(Id).bDirty = true;
	return true;
}

void UDreamSmartWorldComponent::SetAtlas(UTexture2D* Texture, FVector2D WhiteUV)
{
	if (bBusy || WhiteUV.ContainsNaN())return;
	Atlas = Texture;
	AtlasWhiteUV = WhiteUV;
	if (Batch)Batch->SetAtlas(Texture, WhiteUV);
	for (auto& Pair : States)Pair.Value.bDirty = true;
}

bool UDreamSmartWorldComponent::SetInteractionLock(int32 Id, bool bLocked)
{
	FState* State = States.Find(Id);
	if (bBusy || !State)return false;
	State->bLocked = bLocked;
	return true;
}

bool UDreamSmartWorldComponent::GetItem(int32 Id, FDreamSmartWorldItem& OutItem) const
{
	const auto* Item = Records.Find(Id);
	if (!Item)return false;
	OutItem = *Item;
	return true;
}

EDreamSmartWorldPath UDreamSmartWorldComponent::GetPath(int32 Id) const
{
	const auto* State = States.Find(Id);
	return State ? State->Active : EDreamSmartWorldPath::Hidden;
}

UDreamWidget* UDreamSmartWorldComponent::GetFullWidget(int32 Id) const
{
	const auto* Host = Hosts.Find(Id);
	return Host && IsValid(Host->Get()) ? (*Host)->GetLoadedWidget() : nullptr;
}

void UDreamSmartWorldComponent::ReleaseHost(int32 Id, bool bRecycle)
{
	TObjectPtr<UDreamWorldWidgetComponent> Host;
	if (!Hosts.RemoveAndCopyValue(Id, Host) || !IsValid(Host))return;
	if (bRecycle && !States.FindChecked(Id).bCustom && Host->GetLoadedWidget() && Pool.Num() < Settings.PoolCapacity)
	{
		Host->GetLoadedWidget()->SetLayoutVisibilitySuppressed(true);
		Pool.Add(Host);
	}
	else Host->DestroyComponent();
}

bool UDreamSmartWorldComponent::RemoveItem(int32 Id)
{
	if (bBusy || !States.Contains(Id))return false;
	TGuardValue<bool> Guard(bBusy, true);
	ReleaseHost(Id, false);
	if (Batch)Batch->RemoveItem(Id);
	if (Instances)Instances->RemoveItem(Id);
	Records.Remove(Id);
	States.Remove(Id);
	return true;
}

void UDreamSmartWorldComponent::ReleaseRenderers()
{
	TGuardValue<bool> Guard(bBusy, true);
	if (!HasAnyFlags(RF_BeginDestroyed))
	{
		for (auto& Pair : Hosts)if (IsValid(Pair.Value))Pair.Value->DestroyComponent();
		for (UDreamWorldWidgetComponent* Host : Pool)if (IsValid(Host))Host->DestroyComponent();
		if (IsValid(BatchRoot))BatchRoot->DestroyWidget();
		if (IsValid(Instances))Instances->DestroyComponent();
	}
	Hosts.Reset();
	Pool.Reset();
	BatchRoot = nullptr;
	Batch = nullptr;
	Instances = nullptr;
	PendingInstances.Reset();
	Stats = {};
}

void UDreamSmartWorldComponent::ClearItems()
{
	if (bBusy)return;
	ReleaseRenderers();
	Records.Reset();
	States.Reset();
}

void UDreamSmartWorldComponent::SuspendPresentation()
{
	if (bBusy)return;
	ReleaseRenderers();
	for (auto& Pair : States)
	{
		Pair.Value.Active = EDreamSmartWorldPath::Hidden;
		Pair.Value.bDirty = true;
	}
	Stats.Items = Stats.Hidden = Records.Num();
}

void UDreamSmartWorldComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Release the independently registered batch tree while the world's UI manager is still available.
	SuspendPresentation();
	Super::EndPlay(EndPlayReason);
}

void UDreamSmartWorldComponent::OnUnregister()
{
	SuspendPresentation();
	Super::OnUnregister();
}

void UDreamSmartWorldComponent::OnVisibilityChanged()
{
	Super::OnVisibilityChanged();
	if (!GetVisibleFlag())SuspendPresentation();
}

void UDreamSmartWorldComponent::OnHiddenInGameChanged()
{
	Super::OnHiddenInGameChanged();
	if (bHiddenInGame)SuspendPresentation();
}

void UDreamSmartWorldComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Records.IsEmpty() || Stats.Items > 0)Refresh();
}

void UDreamSmartWorldComponent::Refresh()
{
	TArray<FDreamWorldLODView, TInlineAllocator<4>> Views;
	UDreamWorldLODSubsystem::GetLocalViews(GetWorld(), Views);
	TArray<FVector> Origins;
	for (const auto& View : Views)Origins.Add(View.Origin);
	RefreshForViews(Origins);
}

bool UDreamSmartWorldComponent::EnsureBatch()
{
	if (IsValid(Batch))return true;
	BatchRoot = UDreamUIBPLibrary::ConstructWidget(this, TEXT("Smart World Summary"), nullptr);
	if (!BatchRoot)return false;
	auto* Canvas = BatchRoot->AddComponent<UDreamCanvas>();
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace_DreamUI);
	Canvas->SetBlendDepth(0.f);
	if (!UDreamUIBPLibrary::AttachWidgetToSceneComponent(BatchRoot, this))
	{
		BatchRoot->DestroyWidget();
		BatchRoot = nullptr;
		return false;
	}
	Batch = BatchRoot->CreateNewVisual<UDreamWorldBatch>();
	Batch->SetAtlas(Atlas, AtlasWhiteUV);
	return true;
}

void UDreamSmartWorldComponent::EnsureInstances()
{
	if (!IsValid(Instances))Instances = DreamSmartWorldLocal::MakePresenter<UDreamWorldInstancesComponent>(*this);
}

bool UDreamSmartWorldComponent::ApplyWidget(const FDreamSmartWorldItem& Item, FState& State)
{
	using namespace DreamSmartWorldLocal;
	const auto& Marker = Item.Marker;
	auto* Host = Hosts.FindRef(Marker.Id).Get();
	const bool bNew = !IsValid(Host);
	if (bNew)
	{
		State.bCustom = Item.WidgetClass != nullptr;
		if (!State.bCustom && !Pool.IsEmpty())
		{
			Host = Pool.Pop(EAllowShrinking::No);
			++Stats.Reused;
		}
		else
		{
			Host = MakePresenter<UDreamWorldWidgetComponent>(*this);
			++Stats.Created;
			Host->SetDrawSize(Marker.Size);
			Host->SetWidgetClass(State.bCustom ? Item.WidgetClass.Get() : UDreamWorldWidgetUserWidget::StaticClass());
		}
		Hosts.Add(Marker.Id, Host);
	}
	auto* Root = Host->GetLoadedWidget();
	if (!Root)
	{
		ReleaseHost(Marker.Id, false);
		return false;
	}
	if (bNew || State.bDirty)
	{
		if (Host->GetDrawSize() != Marker.Size)Host->SetDrawSize(Marker.Size);
		Host->SetSortOrder(Item.SortOrder);
		Host->SetRelativeTransform(Marker.LocalTransform);
		if (!State.bCustom)
		{
			Host->GetLoadedCanvas()->SetBlendDepth(0.f);
			BindBuiltIn(Root, Item, Atlas);
			Root->SetLayoutVisibilitySuppressed(false);
		}
	}
	return true;
}

void UDreamSmartWorldComponent::RefreshForViews(const TArray<FVector>& Origins)
{
	using namespace DreamSmartWorldLocal;
	if (bBusy || !IsRegistered() || !IsValid(GetOwner()) || !GetWorld() || !GetWorld()->IsGameWorld()
		|| GetWorld()->bIsTearingDown || GetWorld()->GetNetMode() == NM_DedicatedServer)return;

	if (!GetVisibleFlag() || bHiddenInGame || GetOwner()->IsHidden() || GetOwner()->IsActorBeingDestroyed())
	{
		if (!Hosts.IsEmpty() || !Pool.IsEmpty() || BatchRoot || Instances)SuspendPresentation();
		Stats.Items = Stats.Hidden = Records.Num();
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_SmartWorld);
	TGuardValue<bool> Guard(bBusy, true);
	Stats = {};
	Stats.Items = Records.Num();
	TSet<const UDreamWidget*> InteractionRoots;
	if (const auto* Input = UDreamUIInputServices::Get(this))Input->GatherInteractionRoots(InteractionRoots);
	const double Full = FMath::Max(0.f, Settings.FullDistance);
	const double Medium = FMath::Max(Full, double(Settings.BatchDistance));
	const double Recover = 1. - FMath::Clamp(Settings.Hysteresis, 0.f, .5f);
	TArray<FCandidate, TInlineAllocator<64>> Candidates;
	const FTransform WorldPose = GetComponentTransform();
	// Keep distance history independent of budget, visibility, pointer capture and backend availability.
	for (const auto& Pair : Records)
	{
		const int32 Id = Pair.Key;
		const auto& Item = Pair.Value;
		auto& State = States.FindChecked(Id);
		const auto* Root = GetFullWidget(Id);
		const bool bHeld = State.bLocked || (Root && InteractionRoots.Contains(Root));
		if (bHeld || (Item.bVisible && NeedsWidget(Item)))
		{
			State.Desired = EPath::Widget;
			if (bHeld)++Stats.Locked;
			else ++Stats.ForcedFull;
			continue;
		}
		if (!Item.bVisible)
		{
			State.Desired = EPath::Hidden;
			continue;
		}
		double D2 = Origins.IsEmpty() ? 0. : TNumericLimits<double>::Max();
		const FVector Position = WorldPose.TransformPosition(Item.Marker.LocalTransform.GetTranslation());
		for (const auto& Eye : Origins)
		{
			D2 = Eye.ContainsNaN() ? 0. : FMath::Min(D2, FVector::DistSquared(Position, Eye));
		}
		const bool bFar = State.DistanceTier == EPath::Instances;
		const bool bReduced = bFar || State.DistanceTier == EPath::Batch;
		State.DistanceTier = D2 > FMath::Square(Medium * (bFar ? Recover : 1.)) ? EPath::Instances
			: D2 > FMath::Square(Full * (bReduced ? Recover : 1.)) ? EPath::Batch : EPath::Widget;
		State.Desired = State.DistanceTier;
		if (State.Desired == EPath::Widget)Candidates.Add({Id, Item.Priority, D2});
		else if (State.Desired == EPath::Instances && !CanInstance(Item, Atlas != nullptr))
		{
			State.Desired = EPath::Batch;
			if (Item.bAllowInstances)++Stats.InstanceFallbacks;
		}
	}

	const int32 Slots = FMath::Max(0, FMath::Max(0, Settings.FullBudget) - Stats.ForcedFull - Stats.Locked);
	if (Slots < Candidates.Num())
	{
		Candidates.Sort();
		Stats.BudgetDemotions = Candidates.Num() - Slots;
		for (int32 I = Slots; I < Candidates.Num(); ++I)States.FindChecked(Candidates[I].Id).Desired = EPath::Batch;
	}
	// Release first so an ID crossing out of the full tier can supply a presenter to another this tick.
	for (auto& Pair : States)
	{
		auto& State = Pair.Value;
		const int32 Id = Pair.Key;
		if (State.Active == EPath::Widget)
		{
			const auto* Host = Hosts.FindRef(Id).Get();
			const UClass* NewClass = Records.FindChecked(Id).WidgetClass.Get();
			const bool bChangedClass = !IsValid(Host) || !Host->GetLoadedWidget()
				|| State.bCustom != bool(NewClass) || (NewClass && Host->GetWidgetClass().Get() != NewClass);
			if (State.Desired != EPath::Widget || (bChangedClass && !State.bLocked && !InteractionRoots.Contains(GetFullWidget(Id))))
			{
				ReleaseHost(Id, true);
			}
		}
		if (State.Active == State.Desired)continue;
		if (State.Active == EPath::Batch && Batch)Batch->RemoveItem(Id);
		if (State.Active == EPath::Instances && Instances)Instances->RemoveItem(Id);
	}
	while (Pool.Num() > FMath::Max(0, Settings.PoolCapacity))Pool.Pop(EAllowShrinking::No)->DestroyComponent();
	PendingInstances.Reset();
	for (auto& Pair : States)
	{
		auto& State = Pair.Value;
		if (State.Active == State.Desired && !State.bDirty && State.Active != EPath::Widget)continue;
		const auto& Item = Records.FindChecked(Pair.Key);
		switch (State.Desired)
		{
		case EPath::Widget:
			if (!ApplyWidget(Item, State))State.Desired = EPath::Unavailable;
			break;
		case EPath::Batch:
			if (!EnsureBatch() || !Batch->SetItem(Item.Marker))State.Desired = EPath::Unavailable;
			break;
		case EPath::Instances:
			PendingInstances.Add(Item.Marker);
			break;
		default:
			break;
		}
	}

	if (!PendingInstances.IsEmpty())
	{
		EnsureInstances();
		Instances->SetItems(PendingInstances);
		// Records alone do not demonstrate that a stream exists, e.g. a cooked build missing the default mesh.
		if (!Instances->GetInstanceStream(EDreamWorldInstancePart::Track))
		{
			Instances->ClearItems();
			for (const auto& Marker : PendingInstances)
			{
				States.FindChecked(Marker.Id).Desired = EnsureBatch() && Batch->SetItem(Marker) ? EPath::Batch : EPath::Unavailable;
				++Stats.InstanceFallbacks;
			}
		}
	}
	for (auto& Pair : States)
	{
		auto& State = Pair.Value;
		if (State.Active != State.Desired)++Stats.Transitions;
		State.Active = State.Desired;
		State.bDirty = false;
		switch (State.Active)
		{
		case EPath::Hidden: ++Stats.Hidden; break;
		case EPath::Widget: ++Stats.Full; break;
		case EPath::Batch: ++Stats.Batched; break;
		case EPath::Instances: ++Stats.Instanced; break;
		case EPath::Unavailable: ++Stats.Failed; break;
		}
	}
	Stats.Pooled = Pool.Num();
}
