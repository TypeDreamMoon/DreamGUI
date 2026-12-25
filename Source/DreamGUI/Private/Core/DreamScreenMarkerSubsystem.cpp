// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/DreamScreenMarkerSubsystem.h"
#include "Core/DreamScreenWidgetComponent.h"
#include "Core/DreamScreenUISubsystem.h"
#include "Core/DreamUserWidget.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "SceneView.h"

namespace DreamMarkerLocal
{
	struct FView
	{
		APlayerController* Player = nullptr;
		UDreamCanvas* Canvas = nullptr;
		FVector2D Half = FVector2D::ZeroVector;
		FMatrix Projection = FMatrix::Identity;
		FIntRect Rect = FIntRect(0, 0, 0, 0);
		FVector Origin = FVector::ZeroVector;
		bool bReady = false;

		void Prepare(UWorld* World, UDreamScreenUISubsystem* Screens, int32 Index)
		{
			Player = UGameplayStatics::GetPlayerController(World, Index);
			ULocalPlayer* LP = Player ? Player->GetLocalPlayer() : nullptr;
			FSceneViewProjectionData Data;
			if (!LP || !LP->ViewportClient || !LP->ViewportClient->Viewport ||
				!LP->GetProjectionData(LP->ViewportClient->Viewport, Data)) return;
			UDreamWidget* Root = Screens->GetOrCreateScreenRoot(Player);
			Canvas = Screens->GetScreenCanvas(Player);
			if (!Root || !Canvas) return;
			Half = FVector2D(Root->GetWidth(), Root->GetHeight()) * .5;
			Rect = Data.GetConstrainedViewRect();
			Origin = Data.ViewOrigin;
			Projection = Data.ComputeViewProjectionMatrix();
			bReady = true;
		}

		bool Locate(const UDreamScreenWidgetComponent& Marker, FVector2D& Position) const
		{
			if (!bReady || !IsValid(Player) || !IsValid(Canvas)) return false;
			const FVector Point = Marker.GetComponentLocation();
			if (Marker.MaxDisplayDistance > 0 &&
				FVector::DistSquared(Origin, Point) > FMath::Square(double(Marker.MaxDisplayDistance))) return false;
			FVector2D Pixel;
			if (!FSceneView::ProjectWorldToScreen(Point, Rect, Projection, Pixel)
				|| !Player->PostProcessWorldToScreen(Point, Pixel, false)
				|| !Canvas->ConvertPositionFromViewportToCanvas(Pixel, Position)) return false;
			Position -= Half;
			const FVector2D Limit = Half + Marker.MarkerSize * .5;
			return FMath::Abs(Position.X) <= Limit.X && FMath::Abs(Position.Y) <= Limit.Y;
		}
	};

	struct FCandidate
	{
		TWeakObjectPtr<UDreamScreenWidgetComponent> Marker;
		uint64 Order;
		FVector2D Position = FVector2D::ZeroVector;
		int32 Count = 0;
		int32 Priority = 0;
		FBox2D Bounds = FBox2D(ForceInit);
	};

	struct FGroup
	{
		int32 Player;
		FName Name;
		bool operator==(const FGroup& Other) const { return Player == Other.Player && Name == Other.Name; }
		friend uint32 GetTypeHash(const FGroup& Key) { return HashCombine(GetTypeHash(Key.Player), GetTypeHash(Key.Name)); }
	};

	// Only the elected labels occupy cells. Rectangles spanning a cell boundary must also
	// compete in their neighbours. Fall back to a compact list for abnormally large labels.
	struct FGrid
	{
		TMap<FIntPoint, TArray<int32>> Cells;
		TArray<int32> Large;
		TArray<int32> Winners;

		static FIntPoint Cell(FVector2D Point)
		{
			return FIntPoint(FMath::FloorToInt32(FMath::Clamp(Point.X / 128., -1.e7, 1.e7)),
				FMath::FloorToInt32(FMath::Clamp(Point.Y / 128., -1.e7, 1.e7)));
		}

		void Place(TArray<FCandidate>& Candidates, int32 Index)
		{
			FCandidate& Item = Candidates[Index];
			const FIntPoint Min = Cell(Item.Bounds.Min);
			const FIntPoint Max = Cell(Item.Bounds.Max);
			const bool bLarge = Max.X - Min.X > 16 || Max.Y - Min.Y > 16;
			int32 First = MAX_int32;
			auto Check = [&](const TArray<int32>& Bucket)
			{
				for (int32 Other : Bucket)
				{
					if (Other < First && Candidates[Other].Bounds.Intersect(Item.Bounds)) First = Other;
				}
			};
			Check(bLarge ? Winners : Large);
			if (!bLarge)
			{
				for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
					for (int32 X = Min.X; X <= Max.X; ++X)
						if (const auto* Bucket = Cells.Find(FIntPoint(X, Y))) Check(*Bucket);
			}
			if (First != MAX_int32)
			{
				++Candidates[First].Count;
				Item.Count = 0;
				return;
			}
			Winners.Add(Index);
			if (bLarge) { Large.Add(Index); return; }
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
				for (int32 X = Min.X; X <= Max.X; ++X)
					Cells.FindOrAdd(FIntPoint(X, Y)).Add(Index);
		}
	};
}

bool UDreamScreenMarkerSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

void UDreamScreenMarkerSubsystem::Track(UDreamScreenWidgetComponent* Marker)
{
	if (!IsValid(Marker) || Marker->GetWorld() != GetWorld() || Markers.Contains(Marker)) return;
	Markers.Add(Marker, ++Serial);
	if (!TickHandle.IsValid())
		TickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UDreamScreenMarkerSubsystem::UpdateMarkers);
}

void UDreamScreenMarkerSubsystem::Untrack(UDreamScreenWidgetComponent* Marker)
{
	if (!Marker || Markers.Remove(Marker) == 0) return;
	Retire(Marker, true);
	if (Markers.IsEmpty())
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(TickHandle);
		TickHandle.Reset();
		TrimPool(0);
		LastFrame = {};
	}
}

void UDreamScreenMarkerSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldPostActorTick.Remove(TickHandle);
	TickHandle.Reset();
	Markers.Reset();
	Pool.Reset(); // the screen subsystem owns and tears down the registered pages
	Super::Deinitialize();
}

void UDreamScreenMarkerSubsystem::TrimPool(int32 Limit)
{
	while (Pool.Num() > Limit)
	{
		const FSpare Spare = Pool.Pop();
		if (UDreamWidget* Page = Spare.Page.Get())
		{
			if (UDreamScreenUISubsystem* Screens = UDreamScreenUISubsystem::Get(GetWorld()))
				Screens->RemoveFromViewport(Page);
		}
	}
}

void UDreamScreenMarkerSubsystem::SetMarkerLimits(int32 CreationsPerFrame, int32 RetainedPages)
{
	CreationBudget = FMath::Max(0, CreationsPerFrame);
	PoolBudget = FMath::Max(0, RetainedPages);
	TrimPool(PoolBudget);
}

void UDreamScreenMarkerSubsystem::Retire(UDreamScreenWidgetComponent* Marker, bool bLeaving)
{
	UDreamWidget* Page = Marker->LoadedWidget;
	if (!IsValid(Page) || !Page->HasRegistered()) return;
	if (!bLeaving && Marker->ClusterSize == 0) return;
	Marker->ClusterSize = 0;
	const bool bPool = Marker->bPoolPresentation && Marker->ViewModelName.IsNone();
	if (bPool) Marker->LoadedWidget = nullptr;
	Page->SetShown(false);
	if (IsValid(Page) && Page->HasRegistered()) Page->SetWidgetActive(false);
	if (!bPool || !IsValid(Page) || !Page->HasRegistered()) return;
	if (Pool.Num() < PoolBudget && !Markers.IsEmpty())
		Pool.Add(FSpare{Page, Page->GetOwningPlayer(), Marker->SortOrder});
	else if (UDreamScreenUISubsystem* Screens = UDreamScreenUISubsystem::Get(GetWorld()))
		Screens->RemoveFromViewport(Page);
}

void UDreamScreenMarkerSubsystem::UpdateMarkers(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	using namespace DreamMarkerLocal;
	if (World != GetWorld() || !World || World->bIsTearingDown || bUpdating || TickType == LEVELTICK_TimeOnly) return;
	UDreamScreenUISubsystem* Screens = UDreamScreenUISubsystem::Get(World);
	if (!Screens) return;
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_MarkerProjection);
	TGuardValue<bool> Guard(bUpdating, true);
	FDreamScreenMarkerStats Stats;
	TArray<FCandidate> Items;
	Items.Reserve(Markers.Num());
	for (auto It = Markers.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) { It.RemoveCurrent(); continue; }
		FCandidate& Item = Items.AddDefaulted_GetRef();
		Item.Marker = It.Key();
		Item.Order = It.Value();
		Item.Priority = It.Key()->DisplayPriority;
	}
	Stats.Tracked = Items.Num();
	Items.Sort([](const FCandidate& A, const FCandidate& B)
	{
		return A.Priority == B.Priority ? A.Order < B.Order : A.Priority > B.Priority;
	});

	// Any user callback, including projection overrides and page creation, can end a marker
	// or register another one. Never keep a registry iterator across any of those calls.
	auto Current = [this](const FCandidate& Item) -> UDreamScreenWidgetComponent*
	{
		return Markers.FindRef(Item.Marker) == Item.Order ? Item.Marker.Get() : nullptr;
	};
	TMap<int32, FView> Views;
	TMap<FGroup, FGrid> Groups;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		FCandidate& Item = Items[Index];
		UDreamScreenWidgetComponent* Marker = Current(Item);
		if (!Marker) continue;
		const int32 PlayerIndex = Marker->PlayerIndex;
		FView* View = Views.Find(PlayerIndex);
		if (!View)
		{
			View = &Views.Add(PlayerIndex);
			View->Prepare(World, Screens, PlayerIndex);
			Stats.PlayerViews += View->bReady ? 1 : 0;
		}
		if (!Current(Item)) continue;
		bool bProjected;
#if WITH_DEV_AUTOMATION_TESTS
		if (TestProjection) bProjected = TestProjection(Marker, Item.Position);
		else
#endif
		bProjected = View->Locate(*Marker, Item.Position);
		if (!bProjected || !Current(Item) || Item.Position.ContainsNaN()) continue;
		Item.Count = 1;
		++Stats.Projected;
		if (!Marker->ClusterGroup.IsNone())
		{
			const FVector2D Extent = Marker->MarkerSize.GetAbs() * .5;
			Item.Bounds = FBox2D(Item.Position - Extent, Item.Position + Extent);
			Groups.FindOrAdd(FGroup{PlayerIndex, Marker->ClusterGroup}).Place(Items, Index);
			if (Item.Count == 0) ++Stats.Clustered;
		}
	}

	// Recycle before acquiring: a newly visible label can use the page which just left.
	Pool.RemoveAllSwap([Screens](const FSpare& Spare) { return !Screens->IsInViewport(Spare.Page.Get()); });
	for (const FCandidate& Item : Items)
	{
		if (UDreamScreenWidgetComponent* Marker = Current(Item))
		{
			if (Item.Count == 0) Retire(Marker, false);
		}
	}
	int32 Remaining = CreationBudget;
	for (const FCandidate& Item : Items)
	{
		UDreamScreenWidgetComponent* Marker = Current(Item);
		if (Item.Count == 0 || !Marker || !IsValid(Marker->WidgetClass)) continue;
		const FView* View = Views.Find(Marker->PlayerIndex);
		if (!View) continue;
		if (!Screens->IsInViewport(Marker->LoadedWidget))
		{
			Marker->LoadedWidget = nullptr;
			Marker->ClusterSize = 0;
			if (Marker->bPoolPresentation && Marker->ViewModelName.IsNone())
			{
				const int32 Slot = Pool.IndexOfByPredicate([&](const FSpare& Spare)
				{
					return Spare.Player.Get() == View->Player && Spare.SortOrder == Marker->SortOrder
						&& Spare.Page.IsValid() && Spare.Page->GetClass() == Marker->WidgetClass.Get();
				});
				if (Slot != INDEX_NONE)
				{
					Marker->LoadedWidget = Pool[Slot].Page.Get();
					Pool.RemoveAtSwap(Slot);
					Marker->ConfigureMarkerGeometry();
					++Stats.Reused;
				}
			}
			if (!Marker->LoadedWidget)
			{
				if (Remaining <= 0) { ++Stats.Waiting; continue; }
				--Remaining;
				Marker->CreatePage(View->Player);
				if (!Current(Item))
				{
					if (IsValid(Marker->LoadedWidget)) Screens->RemoveFromViewport(Marker->LoadedWidget);
					Marker->LoadedWidget = nullptr;
					continue;
				}
				if (Screens->IsInViewport(Marker->LoadedWidget)) ++Stats.Created;
			}
		}
		UDreamWidget* Page = Marker->LoadedWidget;
		if (!Screens->IsInViewport(Page)) continue;
		Page->SetAnchoredPosition(Item.Position);
		if (!Current(Item) || !IsValid(Page)) continue;
		const bool bNotify = Marker->ClusterSize != Item.Count;
		Marker->ClusterSize = Item.Count;
		if (!Page->GetWidgetActive()) Page->SetWidgetActive(true);
		if (!Current(Item) || !IsValid(Page)) continue;
		if (!Page->GetShown()) Page->SetShown(true);
		++Stats.Visible;
		if (bNotify && Current(Item) && IsValid(Page))
			Marker->OnMarkerPresented.Broadcast(Page, Item.Count);
	}
	Stats.Pooled = Pool.Num();
	LastFrame = Stats;
}
