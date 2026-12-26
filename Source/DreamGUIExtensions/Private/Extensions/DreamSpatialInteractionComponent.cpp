// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamSpatialInteractionComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamText.h"
#include "Core/Components/DreamVisualEmpty.h"
#include "Core/DreamUIFontData_BaseObject.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Engine/World.h"
#include "Extensions/DreamSpatialInteractionTrigger.h"
#include "GameFramework/Actor.h"

namespace DreamSpatialInteractionLocal
{
	bool ValidSize(FVector2D Size)
	{
		return !Size.ContainsNaN() && Size.X > 0 && Size.Y > 0;
	}

	bool ValidZone(const FDreamSpatialZone& Zone)
	{
		return !Zone.Id.IsNone() && ValidSize(Zone.Size)
			&& (!Zone.WidgetClass || !Zone.WidgetClass->HasAnyClassFlags(CLASS_Abstract));
	}

	// Input may arrive after visibility or registration changed, before the next transform tick.
	bool LiveTarget(const USceneComponent* Target, const UWorld* World)
	{
		// Collision-only shapes are hidden by default and still make valid anchors.
		if (!IsValid(Target) || !Target->IsRegistered() || Target->IsBeingDestroyed() || Target->GetWorld() != World)
		{
			return false;
		}
		const AActor* Owner = Target->GetOwner();
		return !Owner || (IsValid(Owner) && !Owner->IsActorBeingDestroyed() && !Owner->IsHidden());
	}

	bool VisibleSource(const UDreamSpatialInteractionComponent* Source)
	{
		return Source->GetVisibleFlag() && !Source->bHiddenInGame && !Source->GetOwner()->IsHidden();
	}

	bool LivePanel(const UDreamWorldWidgetComponent* Panel)
	{
		const auto* Root = IsValid(Panel) && Panel->IsRegistered() && Panel->GetWidgetVisible()
			? Panel->GetLoadedWidget() : nullptr;
		return IsValid(Root) && Root->GetWidgetActiveInHierarchy() && Root->GetIsEnabled();
	}

	void Release(UDreamWorldWidgetComponent* Panel)
	{
		if (IsValid(Panel) && !Panel->IsBeingDestroyed() && !Panel->HasAnyFlags(RF_BeginDestroyed))
		{
			Panel->DestroyComponent();
		}
	}

	UDreamWidget* Child(UDreamWidget* Parent, FName Id, FVector2D Size, double Z = 0)
	{
		auto* Widget = NewObject<UDreamWidget>(Parent, NAME_None, RF_Transient);
		Widget->SetDisplayName(Id.ToString());
		Widget->SetSizeDelta(Size);
		Widget->SetParentBeforeRegister(Parent);
		RegisterDreamWidgetHierarchy(Widget);
		Widget->SetAnchoredPosition(FVector2D(0, Z));
		return Widget;
	}

	void StyleButton(UDreamWidget* Button, FVector2D Size, const FText& Caption, FLinearColor Color,
		UDreamUIFontData_BaseObject* Font = nullptr)
	{
		auto* Background = Button->GetVisual<UDreamRectBlock>();
		if (!Background)
		{
			Background = Button->CreateNewVisual<UDreamRectBlock>();
			Background->SetRaycastTarget(true);
			Background->SetCornerRadiusUnitMode(EDreamRectBlockUnitMode::Value);
			Background->SetCornerRadius(FVector4(10, 10, 10, 10));
		}
		Background->SetBodyColor(Color.ToFColorSRGB());
		Button->SetAccessibleText(Caption);
		const FVector2D TextSize(Size.X * 0.94, Size.Y);
		UDreamWidget* Label = Button->GetChildren().IsEmpty() ? Child(Button, TEXT("Caption"), TextSize) : Button->GetChildren()[0];
		Label->SetSizeDelta(TextSize);
		auto* Text = Label->GetVisual<UDreamText>();
		if (!Text)
		{
			Text = Label->CreateNewVisual<UDreamText>();
			Text->SetRaycastTarget(false);
			Text->SetOverflowType(EDreamUITextOverflowType::Ellipsis);
			Text->SetParagraphHorizontalAlignment(EDreamUITextParagraphHorizontalAlign::Center);
			Text->SetParagraphVerticalAlignment(EDreamUITextParagraphVerticalAlign::Middle);
		}
		Text->SetFont(Font ? Font : UDreamUIFontData_BaseObject::GetDefaultFont());
		Text->SetFontSize(static_cast<float>(Size.Y * 0.44));
		const FColor Ink = Color.GetLuminance() > 0.18f ? FColor(9, 16, 25) : FColor::White;
		Text->SetColor(Ink);
		Background->SetBorderColor(Ink);
		Text->SetText(Caption);
	}

	void HighlightButton(UUIEventTrigger* Trigger, UDreamRectBlock* Background)
	{
		Trigger->GetOnPointerEnterEvent().AddWeakLambda(Background,
			[Background](UDreamPointerEventData*) { Background->SetEnableBorder(true); });
		Trigger->GetOnPointerExitEvent().AddWeakLambda(Background,
			[Background](UDreamPointerEventData*) { Background->SetEnableBorder(false); });
	}
}

UDreamSpatialInteractionComponent::UDreamSpatialInteractionComponent()
{
	bAutoActivate = true;
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

USceneComponent* UDreamSpatialInteractionComponent::ResolveTarget() const
{
	// Expired explicit targets stay unresolved instead of jumping back to the owner's root.
	if (!TargetComponent.IsExplicitlyNull())
	{
		return TargetComponent.Get();
	}
	if (USceneComponent* Parent = GetAttachParent())
	{
		return Parent;
	}
	const AActor* Owner = GetOwner();
	return Owner && Owner->GetRootComponent() ? Owner->GetRootComponent() : const_cast<UDreamSpatialInteractionComponent*>(this);
}

bool UDreamSpatialInteractionComponent::GetZoneWorldTransform(int32 ZoneIndex, FTransform& OutWorld) const
{
	return Zones.IsValidIndex(ZoneIndex) && Zones[ZoneIndex].Anchor.Resolve(ResolveTarget(), OutWorld);
}

bool UDreamSpatialInteractionComponent::SetZoneWorldTransform(int32 ZoneIndex, const FTransform& World)
{
	if (!Zones.IsValidIndex(ZoneIndex) || !Zones[ZoneIndex].Anchor.SetFromWorld(ResolveTarget(), World))
	{
		return false;
	}
	if (CanPresent() && !bRefreshing)
	{
		UpdateTransforms();
	}
	return true;
}

void UDreamSpatialInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	bShuttingDown = false;
	RefreshZones();
}

void UDreamSpatialInteractionComponent::Activate(bool bReset)
{
	Super::Activate(bReset);
	if (HasBegunPlay() || bRefreshing)
	{
		RefreshZones();
	}
}

void UDreamSpatialInteractionComponent::Deactivate()
{
	Super::Deactivate();
	if (!IsActive())
	{
		ReleasePanels();
	}
}

void UDreamSpatialInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bShuttingDown = true;
	ReleasePanels();
	Super::EndPlay(EndPlayReason);
}

void UDreamSpatialInteractionComponent::OnUnregister()
{
	TGuardValue<bool> Guard(bShuttingDown, true);
	if (!HasAnyFlags(RF_BeginDestroyed))
	{
		ReleasePanels();
	}
	Super::OnUnregister();
}

bool UDreamSpatialInteractionComponent::CanPresent() const
{
	const UWorld* World = GetWorld();
	return !bShuttingDown && IsRegistered() && IsActive() && !IsBeingDestroyed() && IsValid(GetOwner())
		&& !GetOwner()->IsActorBeingDestroyed() && IsValid(World) && World->IsGameWorld()
		&& !World->bIsTearingDown && World->GetNetMode() != NM_DedicatedServer;
}

void UDreamSpatialInteractionComponent::ReleasePanels()
{
	TGuardValue<bool> Guard(bShuttingDown, true);
	DismissContext();
	ZoneSlots.Reset();
	auto OldPanels = MoveTemp(Panels);
	for (const auto& Pair : OldPanels)
	{
		DreamSpatialInteractionLocal::Release(Pair.Value);
	}
}

UDreamWorldWidgetComponent* UDreamSpatialInteractionComponent::CreatePanel(const FTransform& World,
	FVector2D Size, TSubclassOf<UDreamUserWidget> Class)
{
	auto* Panel = NewObject<UDreamWorldWidgetComponent>(GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
	Panel->SetWorldTransform(World);
	Panel->SetDrawSize(Size);
	// A game host loads its class on BeginPlay. Set it after registration so the tree is built only once.
	Panel->RegisterComponent();
	Panel->SetWidgetClass(Class);
	if (!IsValid(Panel) || !IsValid(Panel->GetLoadedWidget()) || !CanPresent())
	{
		DreamSpatialInteractionLocal::Release(Panel);
		return nullptr;
	}
	return Panel;
}

void UDreamSpatialInteractionComponent::RefreshZones()
{
	using namespace DreamSpatialInteractionLocal;
	if (bRefreshing)
	{
		bRefreshPending = true;
		return;
	}
	if (!CanPresent())
	{
		return;
	}
	bRefreshPending = false;
	TGuardValue<bool> Guard(bRefreshing, true);
	ZoneSlots.Reset();
	for (int32 Index = 0; Index < Zones.Num(); ++Index)
	{
		const FDreamSpatialZone& Zone = Zones[Index];
		if (ValidZone(Zone) && !ZoneSlots.Contains(Zone.Id))
		{
			ZoneSlots.Add(Zone.Id, Index);
		}
	}
	if (!MenuZone.IsNone())
	{
		DismissContext();
	}
	// Tree creation and destruction can run user code. Never keep an iterator into a live
	// collection across these calls. Nested refresh requests are coalesced into the next tick.
	TArray<FName> PreviousIds;
	Panels.GetKeys(PreviousIds);
	for (const FName Id : PreviousIds)
	{
		if (!ZoneSlots.Contains(Id))
		{
			UDreamWorldWidgetComponent* Old = Panels.FindRef(Id);
			Panels.Remove(Id);
			Release(Old);
		}
	}
	for (int32 Index = 0; Index < Zones.Num() && CanPresent() && !bRefreshPending; ++Index)
	{
		const int32* Slot = ZoneSlots.Find(Zones[Index].Id);
		if (!Slot || *Slot != Index)
		{
			continue;
		}
		const FDreamSpatialZone Zone = Zones[Index];
		TSubclassOf<UDreamUserWidget> WidgetType = Zone.WidgetClass;
		if (!WidgetType)
		{
			WidgetType = UDreamUserWidget::StaticClass();
		}
		UDreamWorldWidgetComponent* Panel = Panels.FindRef(Zone.Id);
		if (!IsValid(Panel) || !IsValid(Panel->GetLoadedWidget()) || Panel->GetWidgetClass() != WidgetType)
		{
			Panels.Remove(Zone.Id);
			Release(Panel);
			FTransform World = FTransform::Identity;
			if (!CanPresent() || bRefreshPending) break;
			GetZoneWorldTransform(Index, World);
			Panel = CreatePanel(World, Zone.Size, WidgetType);
			if (!Panel)
			{
				continue;
			}
			Panels.Add(Zone.Id, Panel);
		}
		ConfigureZone(Zone, Panel);
	}
	if (CanPresent())
	{
		UpdateTransforms();
	}
}

void UDreamSpatialInteractionComponent::UpdateTransforms()
{
	TGuardValue<bool> Guard(bRefreshing, true);
	const USceneComponent* Target = ResolveTarget();
	using namespace DreamSpatialInteractionLocal;
	const bool bShow = bZonesVisible && VisibleSource(this);
	const bool bTargetLive = bShow && LiveTarget(Target, GetWorld());
	// Transform and activation listeners can release every panel and request a fresh set.
	// Snapshot only the names, keeping the common small set on the stack.
	TArray<FName, TInlineAllocator<16>> PanelIds;
	Panels.GenerateKeyArray(PanelIds);
	for (const FName Id : PanelIds)
	{
		auto* Panel = Panels.FindRef(Id).Get();
		if (!IsValid(Panel))
		{
			continue;
		}
		const int32* Slot = ZoneSlots.Find(Id);
		FTransform World;
		const bool bResolved = bTargetLive && Slot && Zones.IsValidIndex(*Slot) && Zones[*Slot].Id == Id
			&& Zones[*Slot].Anchor.Resolve(Target, World);
		if (bResolved && !Panel->GetComponentTransform().Equals(World))
		{
			Panel->SetWorldTransform(World);
			if (bRefreshPending || !CanPresent() || Panels.FindRef(Id).Get() != Panel) return;
		}
		if (IsValid(Panel) && Panel->GetWidgetVisible() != bResolved)
		{
			Panel->SetWidgetVisible(bResolved);
			if (bRefreshPending || !CanPresent() || Panels.FindRef(Id).Get() != Panel) return;
		}
	}
	if (Menu && (!IsValid(Menu) || !bShow || !LiveTarget(MenuTarget.Get(), GetWorld())
		|| Menu->GetAttachParent() != MenuTarget.Get()
		|| (!Menu->GetAttachSocketName().IsNone() && !MenuTarget->DoesSocketExist(Menu->GetAttachSocketName()))
		|| (!MenuZone.IsNone() && (!bTargetLive || !LivePanel(Panels.FindRef(MenuZone).Get())))))
	{
		DismissContext();
	}
}

void UDreamSpatialInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bRefreshPending)
	{
		RefreshZones();
	}
	else if (CanPresent())
	{
		UpdateTransforms();
	}
}

int32 UDreamSpatialInteractionComponent::FindZone(FName ZoneId) const
{
	return Zones.IndexOfByPredicate([ZoneId](const FDreamSpatialZone& Zone)
	{
		return Zone.Id == ZoneId && DreamSpatialInteractionLocal::ValidZone(Zone);
	});
}

bool UDreamSpatialInteractionComponent::UpsertZone(const FDreamSpatialZone& Zone)
{
	if (!DreamSpatialInteractionLocal::ValidZone(Zone))
	{
		return false;
	}
	const int32 Index = FindZone(Zone.Id);
	if (Index == INDEX_NONE)
	{
		Zones.Add(Zone);
	}
	else
	{
		Zones[Index] = Zone;
	}
	RefreshZones();
	return true;
}

bool UDreamSpatialInteractionComponent::RemoveZone(FName ZoneId)
{
	const int32 Index = FindZone(ZoneId);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Zones.RemoveAt(Index);
	RefreshZones();
	return true;
}

bool UDreamSpatialInteractionComponent::SetZoneAppearance(FName ZoneId, const FText& Label, FLinearColor Color)
{
	const int32 Index = FindZone(ZoneId);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Zones[Index].Label = Label;
	Zones[Index].Color = Color;
	if (bRefreshing)
	{
		bRefreshPending = true;
	}
	else if (auto* Panel = Panels.FindRef(ZoneId).Get(); IsValid(Panel) && Panel->GetLoadedWidget())
	{
		TGuardValue<bool> Guard(bRefreshing, true);
		const FDreamSpatialZone Updated = Zones[Index];
		ConfigureZone(Updated, Panel);
	}
	return true;
}

bool UDreamSpatialInteractionComponent::SetZoneEnabled(FName ZoneId, bool bEnabled)
{
	const int32 Index = FindZone(ZoneId);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Zones[Index].bEnabled = bEnabled;
	if (bRefreshing)
	{
		bRefreshPending = true;
	}
	else if (auto* Panel = Panels.FindRef(ZoneId).Get(); IsValid(Panel) && Panel->GetLoadedWidget())
	{
		Panel->GetLoadedWidget()->SetIsEnabled(bEnabled);
	}
	if (!bEnabled && MenuZone == ZoneId)
	{
		DismissContext();
	}
	return true;
}

void UDreamSpatialInteractionComponent::SetZonesVisible(bool bInVisible)
{
	bZonesVisible = bInVisible;
	if (CanPresent() && !bRefreshing)
	{
		UpdateTransforms();
	}
}

UDreamUserWidget* UDreamSpatialInteractionComponent::GetZoneWidget(FName ZoneId) const
{
	const auto* Panel = Panels.FindRef(ZoneId).Get();
	return IsValid(Panel) ? Cast<UDreamUserWidget>(Panel->GetLoadedWidget()) : nullptr;
}

void UDreamSpatialInteractionComponent::StyleZonePreview(UDreamWorldWidgetComponent* Panel, const FDreamSpatialZone& Zone,
	UDreamUIFontData_BaseObject* Font)
{
	if (IsValid(Panel) && IsValid(Panel->GetLoadedWidget()) && !Zone.WidgetClass
		&& Panel->GetWidgetClass() == UDreamUserWidget::StaticClass())
	{
		auto* Root = Panel->GetLoadedWidget();
		DreamSpatialInteractionLocal::StyleButton(Root, Zone.Size, Zone.Label.IsEmpty() ? FText::FromName(Zone.Id) : Zone.Label, Zone.Color, Font);
		Root->GetVisual()->SetRaycastTarget(false);
	}
}

void UDreamSpatialInteractionComponent::ConfigureZone(const FDreamSpatialZone& Zone, UDreamWorldWidgetComponent* Panel)
{
	auto* Root = Panel->GetLoadedWidget();
	if (Panel->GetDrawSize() != Zone.Size)
	{
		Panel->SetDrawSize(Zone.Size);
	}
	Root->SetIsEnabled(Zone.bEnabled);
	const FName Id = Zone.Id;
	if (!Zone.WidgetClass)
	{
		DreamSpatialInteractionLocal::StyleButton(Root, Zone.Size, Zone.Label.IsEmpty() ? FText::FromName(Id) : Zone.Label, Zone.Color, LabelFont);
	}
	else if (!Root->GetVisual())
	{
		// A hit plane behind the authored tree. Controls above it can still consume their own input.
		Root->CreateNewVisual<UDreamVisualEmpty>()->SetRaycastTarget(true);
	}
	if (Root->GetComponent<UDreamSpatialInteractionTrigger>())
	{
		return;
	}
	auto* Trigger = Root->AddComponent<UDreamSpatialInteractionTrigger>();
	if (!Zone.WidgetClass)
	{
		DreamSpatialInteractionLocal::HighlightButton(Trigger, Root->GetVisual<UDreamRectBlock>());
	}
	const auto IsLive = [this, Id, Source = TWeakObjectPtr<UDreamWidget>(Root)]()
	{
		using namespace DreamSpatialInteractionLocal;
		return CanPresent() && bZonesVisible && Source.IsValid() && Source.Get() == GetZoneWidget(Id)
			&& VisibleSource(this) && LiveTarget(ResolveTarget(), GetWorld()) && LivePanel(Panels.FindRef(Id).Get());
	};
	const auto Hover = [this, Id, IsLive](UDreamPointerEventData* Pointer, bool bEntered)
	{
		if (IsLive())
		{
			OnZoneHoverChanged.Broadcast(Id, bEntered, Pointer);
		}
	};
	Trigger->GetOnPointerEnterEvent().AddWeakLambda(this, [Hover](UDreamPointerEventData* Pointer) { Hover(Pointer, true); });
	Trigger->GetOnPointerExitEvent().AddWeakLambda(this, [Hover](UDreamPointerEventData* Pointer) { Hover(Pointer, false); });
	Trigger->GetOnPointerClickEvent().AddWeakLambda(this, [this, Id, IsLive](UDreamPointerEventData* Pointer)
	{
		if (IsLive() && (!Pointer || !Pointer->bIsLongPressFiredForThisPress))
		{
			HandleZoneInput(Id, Pointer, false);
		}
	});
	Trigger->OnHeld.AddWeakLambda(this, [this, Id, IsLive](UDreamPointerEventData* Pointer)
	{
		if (IsLive())
		{
			HandleZoneInput(Id, Pointer, true);
		}
	});
}

void UDreamSpatialInteractionComponent::HandleZoneInput(FName ZoneId, UDreamPointerEventData* Pointer, bool bHeld)
{
	const int32 Index = FindZone(ZoneId);
	if (Index == INDEX_NONE || !Zones[Index].bEnabled)
	{
		return;
	}
	const FName Action = Zones[Index].Action.IsNone() ? ZoneId : Zones[Index].Action;
	if (bHeld || (Pointer && Pointer->MouseButtonType == EDreamUIMouseButtonType::Right))
	{
		ShowZoneContext(ZoneId);
		if (bHeld)
		{
			OnZoneHeld.Broadcast(ZoneId, Action, Pointer);
		}
		return;
	}
	DismissContext();
	OnZoneActivatedNative.Broadcast(ZoneId);
	OnZoneActivated.Broadcast(ZoneId, Action, Pointer);
}

bool UDreamSpatialInteractionComponent::HitTestZones(FVector Origin, FVector Direction, double Range,
	FName& OutZoneId, FVector& OutPoint) const
{
	OutZoneId = NAME_None;
	OutPoint = FVector::ZeroVector;
	using namespace DreamSpatialInteractionLocal;
	if (!CanPresent() || !bZonesVisible || !VisibleSource(this) || !LiveTarget(ResolveTarget(), GetWorld())
		|| !FMath::IsFinite(Range) || Range <= 0
		|| Origin.ContainsNaN() || Direction.ContainsNaN() || !Direction.Normalize())
	{
		return false;
	}
	for (const auto& Slot : ZoneSlots)
	{
		const auto* Panel = Panels.FindRef(Slot.Key).Get();
		if (!Zones.IsValidIndex(Slot.Value) || Zones[Slot.Value].Id != Slot.Key || !Zones[Slot.Value].bEnabled
			|| !LivePanel(Panel))
		{
			continue;
		}
		const FTransform& World = Panel->GetComponentTransform();
		const FVector Normal = World.GetUnitAxis(EAxis::X);
		const double Denominator = FVector::DotProduct(Direction, Normal);
		if (FMath::IsNearlyZero(Denominator))
		{
			continue;
		}
		const double Distance = FVector::DotProduct(World.GetLocation() - Origin, Normal) / Denominator;
		if (Distance < 0 || Distance > Range)
		{
			continue;
		}
		const FVector Point = Origin + Direction * Distance;
		const FVector Local = World.InverseTransformPosition(Point);
		const FVector2D Size = Panel->GetDrawSize();
		if (FMath::Abs(Local.Y) <= Size.X * 0.5 && FMath::Abs(Local.Z) <= Size.Y * 0.5)
		{
			Range = Distance;
			OutZoneId = Slot.Key;
			OutPoint = Point;
		}
	}
	return !OutZoneId.IsNone();
}

bool UDreamSpatialInteractionComponent::ShowZoneContext(FName ZoneId)
{
	const int32 Index = FindZone(ZoneId);
	auto* Panel = Panels.FindRef(ZoneId).Get();
	if (Index == INDEX_NONE || !Zones[Index].bEnabled || !DreamSpatialInteractionLocal::LivePanel(Panel)
		|| !DreamSpatialInteractionLocal::LiveTarget(ResolveTarget(), GetWorld()))
	{
		return false;
	}
	FTransform World = Panel->GetComponentTransform();
	const double Side = Zones[Index].bContextOnLeft ? -1.0 : 1.0;
	World.SetLocation(World.TransformPosition(FVector(-2, Side * (Panel->GetDrawSize().X * 0.5 + 122), 0)));
	return OpenMenu(ZoneId, Panel, NAME_None, World, Zones[Index].ContextActions);
}

bool UDreamSpatialInteractionComponent::ShowContextAtHit(const FHitResult& Hit, const TArray<FDreamSpatialAction>& Actions)
{
	FDreamSpatialAnchor Anchor;
	FTransform World;
	if (!FMath::IsFinite(SurfaceMenuScale) || SurfaceMenuScale <= 0
		|| !UDreamSpatialAnchorLibrary::AnchorFromHit(Hit, Anchor) || !Anchor.Resolve(Hit.GetComponent(), World))
	{
		return false;
	}
	World.AddToTranslation(FVector(Hit.ImpactNormal) * 0.5);
	World.SetScale3D(FVector(SurfaceMenuScale));
	return OpenMenu(NAME_None, Hit.GetComponent(), Anchor.SocketName, World, Actions);
}

bool UDreamSpatialInteractionComponent::OpenMenu(FName ZoneId, USceneComponent* Follow, FName Socket,
	const FTransform& World, const TArray<FDreamSpatialAction>& Actions)
{
	using namespace DreamSpatialInteractionLocal;
	if (!CanPresent() || !bZonesVisible || !VisibleSource(this) || !LiveTarget(Follow, GetWorld()))
	{
		return false;
	}
	TArray<FDreamSpatialAction> Rows;
	TSet<FName> Seen;
	for (const FDreamSpatialAction& Choice : Actions)
	{
		if (!Choice.Id.IsNone() && !Seen.Contains(Choice.Id))
		{
			Rows.Add(Choice);
			Seen.Add(Choice.Id);
		}
	}
	if (Rows.IsEmpty())
	{
		return false;
	}
	auto& Close = Rows.AddDefaulted_GetRef();
	Close.Label = ContextCloseLabel.IsEmpty() ? NSLOCTEXT("DreamSpatialInteraction", "CloseMenu", "Close") : ContextCloseLabel;
	Close.Color = FLinearColor(0.017f, 0.024f, 0.04f);
	constexpr double Pitch = 54;
	auto* NewMenu = CreatePanel(World, FVector2D(220, Rows.Num() * Pitch), UDreamUserWidget::StaticClass());
	if (!NewMenu || !NewMenu->AttachToComponent(Follow, FAttachmentTransformRules::KeepWorldTransform, Socket))
	{
		Release(NewMenu);
		return false;
	}
	DismissContext();
	Menu = NewMenu;
	MenuZone = ZoneId;
	MenuTarget = Follow;
	Menu->SetSortOrder(1);
	UDreamWidget* Root = Menu->GetLoadedWidget();
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const auto& Choice = Rows[Index];
		const FVector2D Size(220, Pitch - 4);
		auto* Row = Child(Root, Choice.Id, Size, (0.5 * (Rows.Num() - 1) - Index) * Pitch);
		StyleButton(Row, Size, Choice.Label.IsEmpty() ? FText::FromName(Choice.Id) : Choice.Label, Choice.Color, LabelFont);
		auto* Trigger = Row->AddComponent<UUIEventTrigger>();
		HighlightButton(Trigger, Row->GetVisual<UDreamRectBlock>());
		Trigger->GetOnPointerClickEvent().AddWeakLambda(this,
			[this, Choice, ZoneId, Source = TWeakObjectPtr<UDreamWorldWidgetComponent>(NewMenu)](UDreamPointerEventData* Pointer)
		{
			if (!CanPresent() || !bZonesVisible || !VisibleSource(this) || !Source.IsValid()
				|| Source.Get() != Menu.Get() || !LivePanel(Source.Get()) || !LiveTarget(MenuTarget.Get(), GetWorld())
				|| Source->GetAttachParent() != MenuTarget.Get()
				|| (!Source->GetAttachSocketName().IsNone() && !MenuTarget->DoesSocketExist(Source->GetAttachSocketName()))
				|| (!ZoneId.IsNone() && (!LiveTarget(ResolveTarget(), GetWorld()) || !LivePanel(Panels.FindRef(ZoneId).Get()))))
			{
				return;
			}
			// Destruction can run listeners. Copy the selected command before releasing the emitting tree.
			const FDreamSpatialAction Selection = Choice;
			DismissContext();
			if (!Selection.Id.IsNone())
			{
				OnContextActionNative.Broadcast(ZoneId, Selection);
				OnContextAction.Broadcast(ZoneId, Selection, Pointer);
			}
		});
	}
	return true;
}

void UDreamSpatialInteractionComponent::DismissContext()
{
	auto* OldMenu = Menu.Get();
	Menu = nullptr;
	MenuTarget.Reset();
	MenuZone = NAME_None;
	DreamSpatialInteractionLocal::Release(OldMenu);
}

UDreamUserWidget* UDreamSpatialInteractionComponent::GetContextWidget() const
{
	return IsValid(Menu) ? Cast<UDreamUserWidget>(Menu->GetLoadedWidget()) : nullptr;
}
