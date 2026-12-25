// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Event/DreamWorldRayIndex.h"

#include "Async/ParallelFor.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamVisual.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIManager.h"
#include "Event/DreamWorldSpaceRaycaster.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace DreamWorldRayIndexLocal
{
	// A finite segment, including both ends. A parallel axis on a face is inside.
	bool Intersects(const FBox& Box, const FVector& Start, const FVector& Delta)
	{
		double NearT = 0.0;
		double FarT = 1.0;
		for (int32 Axis = 0; Axis != 3; ++Axis)
		{
			if (Delta[Axis] == 0.0)
			{
				if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])
				{
					return false;
				}
				continue;
			}
			const double A = (Box.Min[Axis] - Start[Axis]) / Delta[Axis];
			const double B = (Box.Max[Axis] - Start[Axis]) / Delta[Axis];
			NearT = FMath::Max(NearT, FMath::Min(A, B));
			FarT = FMath::Min(FarT, FMath::Max(A, B));
			if (NearT > FarT)
			{
				return false;
			}
		}
		return true;
	}
}

void FDreamWorldRayIndex::Measure(UDreamCanvas* Root, FRoot& Out)
{
	// Neither the canvas rect nor its drawn mesh encloses all hit areas. A child can
	// overflow, and an empty visual has no mesh. Walk the same tree as GatherRaycastCandidates.
	TArray<UDreamCanvas*, TInlineAllocator<8>> Pending;
	Pending.Add(Root);
	while (!Pending.IsEmpty())
	{
		const UDreamCanvas* Canvas = Pending.Pop(EAllowShrinking::No);
		FBox Indexed(ForceInit);
		if (Canvas->TryGetIndexedRayBounds(Indexed))
		{
			if (!Indexed.IsValid)
			{
				Out.Kind = ERoot::Unbounded;
				return;
			}
			Out.Bounds += Indexed;
		}
		else
		{
			for (const UDreamVisual* Visual : Canvas->GetVisualArray())
			{
				if (!Visual->GetRaycastTarget())
				{
					continue;
				}
				const UDreamWidget* Widget = Visual->GetWidget();
				if (!Widget->GetRaycastableInHierarchy() || !Widget->GetHitTestVisibleInHierarchy())
				{
					continue;
				}
				FVector Center;
				double Radius;
				// Post-process shapes can change their coverage at runtime (a glass blend).
				// A mesh, custom shape, perspective scope or missing bound keeps the whole root.
				if (Visual->GetVisualType() == EDreamVisualType::PostProcess
					|| !Visual->GetHitGeometryFitsWidgetRect()
					|| !Widget->GetWorldRectBoundingSphere(Center, Radius)
					|| !FMath::IsFinite(Radius) || Center.ContainsNaN())
				{
					Out.Kind = ERoot::Unbounded;
					return;
				}
				Out.Bounds += Center - FVector(Radius);
				Out.Bounds += Center + FVector(Radius);
			}
		}
		for (const TWeakObjectPtr<UDreamCanvas>& Child : Canvas->GetChildrenCanvasArray())
		{
			if (UDreamCanvas* Resolved = Child.Get())
			{
				Pending.Add(Resolved);
			}
		}
	}
	Out.Kind = Out.Bounds.IsValid ? ERoot::Bounded : ERoot::Inactive;
}

void FDreamWorldRayIndex::Rebuild(const TArray<UDreamCanvas*>& Canvases, bool bParallel)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_WorldRayIndexBuild);
	Roots.Reset(Canvases.Num());
	Roots.SetNum(Canvases.Num());
	const auto Classify = [this, &Canvases](int32 Index)
	{
		UDreamCanvas* Canvas = Canvases[Index];
		if (Canvas && Canvas->IsRootCanvas() && Canvas->IsRenderToWorldSpace())
		{
			const UDreamWidget* Widget = Canvas->GetWidget();
			Roots[Index].Kind = Widget && !Widget->GetParent() ? ERoot::Standalone : ERoot::SharedParent;
		}
	};
	if (bParallel)
	{
		ParallelFor(TEXT("DreamUI_ClassifyWorldRoots"), Canvases.Num(), 64, Classify);
		// Materialise shared ancestors once on the owning thread, as in the exact gather.
		for (int32 Index = 0; Index < Roots.Num(); ++Index)
		{
			if (Roots[Index].Kind == ERoot::SharedParent)
			{
				UDreamWorldSpaceRaycaster::PrepareRaycastTree(Canvases[Index]);
			}
		}
		ParallelFor(TEXT("DreamUI_MeasureWorldRoots"), Canvases.Num(), 16, [this, &Canvases](int32 Index)
		{
			if (Roots[Index].Kind == ERoot::Standalone)
			{
				UDreamWorldSpaceRaycaster::PrepareRaycastTree(Canvases[Index]);
			}
			if (Roots[Index].Kind != ERoot::Other)
			{
				Measure(Canvases[Index], Roots[Index]);
			}
		});
	}
	else
	{
		for (int32 Index = 0; Index < Roots.Num(); ++Index)
		{
			Classify(Index);
			if (Roots[Index].Kind != ERoot::Other)
			{
				Measure(Canvases[Index], Roots[Index]);
			}
		}
	}

	NumWorldRoots = NumInactive = 0;
	Unbounded.Reset();
	RootSlots.Reset();
	RootSlots.Reserve(Roots.Num());
	for (int32 Index = 0; Index < Roots.Num(); ++Index)
	{
		const ERoot Kind = Roots[Index].Kind;
		if (Kind == ERoot::Other)continue;
		RootSlots.Add(Canvases[Index], Index);
		++NumWorldRoots;
		NumInactive += Kind == ERoot::Inactive;
		if (Kind == ERoot::Unbounded)
		{
			Unbounded.Add(Index);
		}
	}
	const int32 NumBounded = NumWorldRoots - NumInactive - Unbounded.Num();
	// Moving roots refit in linear time. Reorder when membership changes. A panel
	// moving far from its old neighbours can make a box looser, never incorrect.
	if (SpatialOrder.Num() != NumBounded || SpatialOrder.ContainsByPredicate([this](int32 Index)
		{ return !Roots.IsValidIndex(Index) || Roots[Index].Kind != ERoot::Bounded; }))
	{
		OrderRoots(NumBounded);
	}
	Nodes.Reset();
	if (NumBounded != 0)
	{
		Fit(0, NumBounded);
	}
}

void FDreamWorldRayIndex::OrderRoots(int32 NumBounded)
{
	// Morton order keeps nearby panel centres in the same small leaf even when the
	// panels were registered in random order. Only ordering uses quantised coordinates.
	FBox Centers(ForceInit);
	SpatialOrder.Reset(NumBounded);
	for (int32 Index = 0; Index < Roots.Num(); ++Index)
	{
		if (Roots[Index].Kind == ERoot::Bounded)
		{
			SpatialOrder.Add(Index);
			Centers += Roots[Index].Bounds.GetCenter();
		}
	}
	if (NumBounded <= 8)
	{
		return;
	}
	const FVector Size = Centers.GetSize();
	TArray<uint32> Keys;
	Keys.SetNumUninitialized(Roots.Num());
	for (const int32 Index : SpatialOrder)
	{
		const FVector Offset = Roots[Index].Bounds.GetCenter() - Centers.Min;
		uint32 Key = 0;
		for (int32 Axis = 0; Axis != 3; ++Axis)
		{
			const double Unit = Size[Axis] > 0.0 ? Offset[Axis] / Size[Axis] : 0.0;
			Key |= FMath::MortonCode3(static_cast<uint32>(FMath::Clamp(Unit, 0.0, 1.0) * 1023.0)) << Axis;
		}
		Keys[Index] = Key;
	}
	SpatialOrder.Sort([&Keys](int32 A, int32 B) { return Keys[A] < Keys[B]; });
}

FBox FDreamWorldRayIndex::Fit(int32 First, int32 Count, int32 Parent)
{
	const int32 NodeIndex = Nodes.AddDefaulted();
	Nodes[NodeIndex].Parent = Parent;
	FBox Bounds(ForceInit);
	if (Count <= 8)
	{
		Nodes[NodeIndex].First = First;
		Nodes[NodeIndex].Count = Count;
		for (int32 I = First; I < First + Count; ++I)
		{
			Roots[SpatialOrder[I]].Leaf = NodeIndex;
			Bounds += Roots[SpatialOrder[I]].Bounds;
		}
	}
	else
	{
		const int32 Left = Count / 2;
		Bounds = Fit(First, Left, NodeIndex);
		Bounds += Fit(First + Left, Count - Left, NodeIndex);
	}
	Nodes[NodeIndex].Bounds = Bounds;
	Nodes[NodeIndex].SkipTo = Nodes.Num();
	return Bounds;
}

bool FDreamWorldRayIndex::Refit(const TArray<TWeakObjectPtr<UDreamCanvas>>& Changed,
	const TArray<UDreamCanvas*>& Canvases, FDreamWorldRaycastStats& Stats)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_WorldRayIndexRefit);
	TArray<int32, TInlineAllocator<32>> Dirty;
	for (const TWeakObjectPtr<UDreamCanvas>& Entry : Changed)
	{
		UDreamCanvas* Canvas = Entry.Get();
		// A nested canvas can also render to a separate target. Walk both trees in
		// the regular rebuild rather than guessing who else owns its hit geometry.
		if (!Canvas || Canvas->GetParentCanvas().IsValid())return false;
		if (!Canvas->IsRenderToWorldSpace())continue;
		const int32* Slot = RootSlots.Find(Entry);
		if (!Slot || Canvases[*Slot] != Canvas)return false;
		Dirty.AddUnique(*Slot);
	}
	// For many moving trees the parallel pass is cheaper than refitting their paths individually.
	if (Dirty.Num() > FMath::Max(8, NumWorldRoots / 8))return false;
	for (const int32 Slot : Dirty)
	{
		FRoot Updated;
		Measure(Canvases[Slot], Updated);
		FRoot& Root = Roots[Slot];
		if (Updated.Kind != Root.Kind)return false;
		if (Root.Kind != ERoot::Bounded || Root.Bounds == Updated.Bounds)continue;
		Root.Bounds = Updated.Bounds;
		for (int32 NodeIndex = Root.Leaf; NodeIndex != INDEX_NONE; NodeIndex = Nodes[NodeIndex].Parent)
		{
			FNode& Node = Nodes[NodeIndex];
			FBox Bounds(ForceInit);
			if (Node.Count == 0)
			{
				const FNode& Left = Nodes[NodeIndex + 1];
				Bounds = Left.Bounds + Nodes[Left.SkipTo].Bounds;
			}
			else
			{
				for (int32 I = Node.First; I < Node.First + Node.Count; ++I)
				{
					Bounds += Roots[SpatialOrder[I]].Bounds;
				}
			}
			if (Bounds == Node.Bounds)break;
			Node.Bounds = Bounds;
		}
	}
	++Stats.IndexRefits;
	Stats.RootsRefit = Dirty.Num();
	return true;
}

void FDreamWorldRayIndex::Query(UDreamUIManagerWorldSubsystem& Manager, const TArray<UDreamCanvas*>& Canvases, bool bParallel,
	ETraceTypeQuery Channel, const FVector& Origin, const FVector& End,
	TArray<UDreamCanvas*>& OutCanvases, FDreamWorldRaycastStats& Stats)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_WorldRayIndexQuery);
	const uint64 Generation = Manager.GetHitTestGeneration();
	if (IndexedGeneration != Generation || Roots.Num() != Canvases.Num())
	{
		const auto* Changed = Manager.GetHitBoundsChangedSince(IndexedGeneration);
		if (!Changed || Roots.Num() != Canvases.Num() || !Refit(*Changed, Canvases, Stats))
		{
			Rebuild(Canvases, bParallel);
			++Stats.IndexBuilds;
		}
		IndexedGeneration = Generation;
		Manager.TrackHitBoundsChanges();
	}
	else
	{
		++Stats.IndexReuses;
	}
	Stats.WorldRoots = NumWorldRoots;
	Stats.NonInteractiveRoots = NumInactive;
	Stats.UnboundedRoots = Unbounded.Num();
	const FVector Delta = End - Origin;
	const bool bFinite = !Origin.ContainsNaN() && !Delta.ContainsNaN();
	TArray<int32, TInlineAllocator<16>> Selected;
	Selected.Append(Unbounded);
	for (int32 NodeIndex = 0; NodeIndex < Nodes.Num();)
	{
		const FNode& Node = Nodes[NodeIndex];
		++Stats.BoundsTested;
		if (bFinite && !DreamWorldRayIndexLocal::Intersects(Node.Bounds, Origin, Delta))
		{
			NodeIndex = Node.SkipTo;
			continue;
		}
		for (int32 I = Node.First; I < Node.First + Node.Count; ++I)
		{
			const int32 Index = SpatialOrder[I];
			++Stats.BoundsTested;
			if (!bFinite || DreamWorldRayIndexLocal::Intersects(Roots[Index].Bounds, Origin, Delta))
			{
				Selected.Add(Index);
			}
		}
		++NodeIndex;
	}
	// Restore registry order before exact tests. The stable distance sort uses that
	// order for ties. Channels are read live, including changes between two hands.
	Selected.Sort();
	for (const int32 Index : Selected)
	{
		UDreamCanvas* Canvas = Canvases[Index];
		if (Canvas && Canvas->GetTraceChannel() == Channel)
		{
			OutCanvases.Add(Canvas);
		}
	}
}
