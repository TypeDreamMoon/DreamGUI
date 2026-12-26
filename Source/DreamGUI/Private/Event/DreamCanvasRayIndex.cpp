// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Event/DreamCanvasRayIndex.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamVisual.h"
#include "Core/Components/DreamWidget.h"
#include "Event/DreamBaseRaycaster.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace DreamCanvasRayIndexLocal
{
	TAutoConsoleVariable<int32> MinVisuals(
		TEXT("r.DreamUI.CanvasRayIndexMinVisuals"), 512,
		TEXT("Minimum visuals on one canvas for a reusable local ray index. 0 keeps the linear / parallel scan."));

	bool Intersects(const FBox& Box, const FVector& Start, const FVector& Delta)
	{
		if (!Box.IsValid)return false;
		double Near = 0.0, Far = 1.0;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (Delta[Axis] == 0.0)
			{
				if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])return false;
				continue;
			}
			const double A = (Box.Min[Axis] - Start[Axis]) / Delta[Axis];
			const double B = (Box.Max[Axis] - Start[Axis]) / Delta[Axis];
			Near = FMath::Max(Near, FMath::Min(A, B));
			Far = FMath::Min(Far, FMath::Max(A, B));
			if (Near > Far)return false;
		}
		return true;
	}
}

void UDreamCanvas::DirtyRayBounds(UDreamWidget* Widget)
{
	if (!RayIndex || RayIndex->bBulkDirty)return;
	const int32 Limit = FMath::Max(8, VisualList.Num() / 8);
	// Moving a panel with thousands of children is a single write, but a dense refit.
	// Keep it on the scan path while it moves, just as for many separate writes.
	if (RayIndex->Dirty.Num() >= Limit || Widget->GetChildrenCount() >= Limit)
	{
		RayIndex->bBulkDirty = true;
		return;
	}
	RayIndex->Dirty.Add(Widget);
}

bool UDreamCanvas::TryGetIndexedRayBounds(FBox& OutBounds)const
{
	const int32 Threshold = DreamCanvasRayIndexLocal::MinVisuals.GetValueOnAnyThread();
	if (Threshold <= 0 || VisualList.Num() < Threshold)return false;
	// Avoid a second full walk in the world broad phase, even on a cold or moving
	// canvas. An unknown bound keeps the root until a real gather has measured it.
	OutBounds = FBox(ForceInit);
	const UDreamWidget* Root = GetWidget();
	if (RayIndex && !RayIndex->bSuspended && !RayIndex->bBulkDirty && RayIndex->Dirty.IsEmpty() && RayIndex->Unbounded.IsEmpty()
		&& Root && !Root->HasPerspectiveApplied() && Root->GetWorldTransform().GetScale3D() == RayIndex->Scale
		&& RayIndex->Bounds.IsValid)
	{
		FTransform Frame = Root->GetWorldTransform();
		Frame.SetScale3D(FVector::OneVector);
		if (Frame.IsValid())OutBounds = RayIndex->Bounds.TransformBy(Frame);
	}
	return true;
}

void FDreamCanvasRayIndex::Measure(const UDreamCanvas& Canvas, int32 Slot, const FTransform& Frame)
{
	// Converting the entire TObjectPtr array to a raw array resolves every
	// handle in editor builds. During a build or refit we only need this slot.
	const UDreamVisual* Visual = Canvas.VisualList[Slot].Get();
	const UDreamWidget* Widget = Visual->GetWidget();
	const UDreamWidget* Root = Canvas.GetWidget();
	FBox& Box = Entries[Slot].Box;
	Box = FBox(ForceInit);
	// No target/visibility filtering here. Those switches are read live when selected.
	if (Visual->GetVisualType() == EDreamVisualType::PostProcess || !Visual->GetHitGeometryFitsWidgetRect()
		|| Widget->HasPerspectiveApplied() || Widget->GetVisual() != Visual)return;

	const UDreamWidget* Moving = nullptr;
	for (const UDreamWidget* Node = Widget; Node != Root; Node = Node->GetParent())
	{
		// Negative-scale composition can switch FTransform to its matrix path.
		if (!Node || Node->GetRenderCanvas() != &Canvas || Node->GetLocalTransform().GetScale3D().GetMin() <= 0.0
			|| Node->GetRenderScale().GetMin() <= 0.0)return;
		if (Node->bRayMotionEnvelope)Moving = Node;
	}

	FVector Center;
	double Radius;
	if (!Moving)
	{
		if (!Widget->GetWorldRectBoundingSphere(Center, Radius))return;
	}
	else
	{
		// Bound the rect about the highest moving origin. For a transform chain
		// each offset is stretched by at most the product of the maximum scales
		// above it. This also covers FTransform's component-wise nonuniform scales.
		// A moving node adds neither translation about its pivot nor expansion.
		const double W = Widget->GetWidth(), H = Widget->GetHeight();
		Radius = 0.5 * FMath::Sqrt(W * W + H * H);
		if (!(Radius > 0.0))return;
		Radius = Radius * 1.001 + Widget->GetLocalSpaceCenter().Size();
		for (const UDreamWidget* Node = Widget; Node != Moving; Node = Node->GetParent())
		{
			const FTransform Local = Node->bRayMotionEnvelope ? Node->GetLocalTransform() : Node->GetRenderLocalTransform();
			Radius = Local.GetTranslation().Size() + Radius * Local.GetScale3D().GetAbsMax();
		}
		const FTransform& Parent = Moving->GetParent()->GetWorldTransform();
		Center = Parent.TransformPosition(Moving->GetRelativeLocation());
		Radius *= Moving->GetLocalTransform().GetScale3D().GetAbsMax() * Parent.GetScale3D().GetAbsMax();
	}
	// Coordinates follow translation and rotation of the canvas, retaining world
	// lengths. A changed canvas scale invalidates the whole measurement.
	Center = Frame.InverseTransformPositionNoScale(Center);
	Radius = Radius * 1.00001 + 2.0 * UE_KINDA_SMALL_NUMBER;
	if (Center.ContainsNaN() || !FMath::IsFinite(Radius) || !(Radius > 0.0))return;
	Box = FBox(Center - FVector(Radius), Center + FVector(Radius));
}

void FDreamCanvasRayIndex::FitLeaf(int32 Leaf)
{
	FBox Box(ForceInit);
	const int32 First = Leaf * LeafSize;
	const int32 Last = FMath::Min(First + LeafSize, Order.Num());
	for (int32 I = First; I < Last; ++I)
	{
		const int32 Slot = Order[I];
		Entries[Slot].Leaf = Leaf;
		if (Entries[Slot].Box.IsValid)
		{
			Box += Entries[Slot].Box;
			Unbounded.Remove(Slot);
		}
		else
		{
			Unbounded.Add(Slot);
		}
	}
	Leaves[Leaf] = Box;
}

void FDreamCanvasRayIndex::FitRoot()
{
	Bounds = FBox(ForceInit);
	for (const FBox& Box : Leaves)
	{
		if (Box.IsValid)Bounds += Box;
	}
}

void FDreamCanvasRayIndex::Build(const UDreamCanvas& Canvas, const FTransform& Frame)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_CanvasRayIndexBuild);
	const int32 Count = Canvas.VisualList.Num();
	Scale = Frame.GetScale3D();
	Entries.SetNum(Count);
	Slots.Reset();
	Slots.Reserve(Count);
	Order.Reset(Count);
	Unbounded.Reset();
	Dirty.Reset();
	bSuspended = false;
	FBox Centers(ForceInit);
	for (int32 Slot = 0; Slot < Count; ++Slot)
	{
		const UDreamVisual* Visual = Canvas.VisualList[Slot].Get();
		UDreamWidget* Widget = Visual->GetWidget();
		if (Widget->GetVisual() == Visual)Slots.Add(Widget, Slot);
		// Prime already moving nodes on the first gather. Every descendant is
		// measured here, so a shared ancestor gets the same envelope for all.
		for (UDreamWidget* Node = Widget; Node && Node != Canvas.GetWidget() && Node->GetRenderCanvas() == &Canvas;
			Node = Node->GetParent())
		{
			Node->bRayMotionEnvelope = (Node->bHasRenderTransform || Node->RenderLayerChangeStreak > 0)
				&& Node->HasBoundedRayMotion();
		}
		Order.Add(Slot);
		Measure(Canvas, Slot, Frame);
		if (Entries[Slot].Box.IsValid)Centers += Entries[Slot].Box.GetCenter();
	}
	// Spatial order only changes the leaf packing. Restore registration order before
	// running the candidate predicate, including all unbounded entries.
	if (Centers.IsValid)
	{
		const FVector Size = Centers.GetSize();
		TArray<uint32> Keys;
		Keys.SetNumZeroed(Count);
		for (const int32 Slot : Order)
		{
			if (!Entries[Slot].Box.IsValid)continue;
			const FVector Offset = Entries[Slot].Box.GetCenter() - Centers.Min;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const double Unit = Size[Axis] > 0.0 ? Offset[Axis] / Size[Axis] : 0.0;
				Keys[Slot] |= FMath::MortonCode3(static_cast<uint32>(FMath::Clamp(Unit, 0.0, 1.0) * 1023.0)) << Axis;
			}
		}
		Order.Sort([&Keys](int32 A, int32 B) { return Keys[A] < Keys[B]; });
	}
	Leaves.SetNum(FMath::DivideAndRoundUp(Count, LeafSize));
	for (int32 Leaf = 0; Leaf < Leaves.Num(); ++Leaf)FitLeaf(Leaf);
	FitRoot();
}

bool FDreamCanvasRayIndex::Refit(const UDreamCanvas& Canvas, const FTransform& Frame)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_CanvasRayIndexRefit);
	const int32 Limit = FMath::Max(8, Entries.Num() / 8);
	TSet<int32> Changed;
	int32 Visited = 0;
	while (!Dirty.IsEmpty())
	{
		if (Dirty.Num() > Limit || ++Visited > Limit)return false;
		const TWeakObjectPtr<UDreamWidget> Key = Dirty.Pop(EAllowShrinking::No);
		const UDreamWidget* Widget = Key.Get();
		if (!Widget || Widget->GetRenderCanvas() != &Canvas)return false;
		if (const int32* Slot = Slots.Find(Key))
		{
			Measure(Canvas, *Slot, Frame);
			Changed.Add(Entries[*Slot].Leaf);
		}
		// The raw child order is sufficient. GetChildren could sort on a worker.
		for (UDreamWidget* Child : Widget->Children)
		{
			if (Dirty.Num() >= Limit)return false;
			if (Child && Child->GetRenderCanvas() == &Canvas)Dirty.Add(Child);
		}
	}
	for (const int32 Leaf : Changed)FitLeaf(Leaf);
	FitRoot();
	return true;
}

bool FDreamCanvasRayIndex::Select(UDreamCanvas& Canvas, const FVector& Origin, const FVector& End,
	TArray<int32>& Selected, FDreamCanvasRaycastStats& Stats)
{
	const int32 Threshold = DreamCanvasRayIndexLocal::MinVisuals.GetValueOnAnyThread();
	const int32 Count = Canvas.VisualList.Num();
	if (Threshold <= 0 || Count < Threshold)
	{
		if (Canvas.RayIndex)Canvas.RayIndex.Reset();
		return false;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_CanvasRayIndexQuery);
	const UDreamWidget* Root = Canvas.GetWidget();
	if (!Root || Root->HasPerspectiveApplied())return false;
	const FTransform Frame = Root->GetWorldTransform();
	if (!Frame.IsValid() || Frame.GetScale3D().GetMin() <= 0.0)return false;
	const FVector Start = Frame.InverseTransformPositionNoScale(Origin);
	const FVector Delta = Frame.InverseTransformPositionNoScale(End) - Start;
	if (Start.ContainsNaN() || Delta.ContainsNaN())return false;

	if (!Canvas.RayIndex)Canvas.RayIndex = MakeShared<FDreamCanvasRayIndex>();
	FDreamCanvasRayIndex& Index = *Canvas.RayIndex;
	if (Index.bBulkDirty || (!Index.Entries.IsEmpty() && Index.Scale != Frame.GetScale3D()))
	{
		// Keep the old parallel scan while bulk layout writes continue.
		Index.bBulkDirty = false;
		Index.bSuspended = true;
		Index.Scale = Frame.GetScale3D();
		Index.Dirty.Reset();
		return false;
	}
	if (Index.Entries.IsEmpty() || Index.bSuspended || Index.Entries.Num() != Count)
	{
		Index.Build(Canvas, Frame);
		++Stats.IndexBuilds;
	}
	else if (!Index.Dirty.IsEmpty())
	{
		if (!Index.Refit(Canvas, Frame))
		{
			Index.Dirty.Reset();
			Index.bSuspended = true;
			return false;
		}
		++Stats.IndexRefits;
	}
	else
	{
		++Stats.IndexReuses;
	}
	if (Index.Unbounded.Num() > Count / 2)return false;
	for (int32 Leaf = 0; Leaf < Index.Leaves.Num(); ++Leaf)
	{
		if (!DreamCanvasRayIndexLocal::Intersects(Index.Leaves[Leaf], Start, Delta))continue;
		const int32 First = Leaf * LeafSize;
		const int32 Last = FMath::Min(First + LeafSize, Count);
		for (int32 I = First; I < Last; ++I)
		{
			const int32 Slot = Index.Order[I];
			if (DreamCanvasRayIndexLocal::Intersects(Index.Entries[Slot].Box, Start, Delta))Selected.Add(Slot);
		}
		// Sorting most of the canvas costs more than keeping the original walk.
		if (Selected.Num() > Count / 2)return false;
	}
	for (const int32 Slot : Index.Unbounded)Selected.Add(Slot);
	Selected.Sort();
	return true;
}
