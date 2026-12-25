// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCanvas;
class UDreamWidget;
struct FDreamCanvasRaycastStats;

/**
 * One per large canvas, under the same exclusive tree access as the candidate gather.
 * Slots are registration indices. Membership changes discard the index. No hit, channel,
 * visibility flag or owning reference survives a query.
 */
struct FDreamCanvasRayIndex
{
	static bool Select(UDreamCanvas& Canvas, const FVector& Origin, const FVector& End,
		TArray<int32>& Selected, FDreamCanvasRaycastStats& Stats);

private:
	friend class UDreamCanvas;
	static constexpr int32 LeafSize = 16;
	struct FEntry
	{
		FBox Box = FBox(ForceInit);
		int32 Leaf = INDEX_NONE;
	};

	void Measure(const UDreamCanvas& Canvas, int32 Slot, const FTransform& Frame);
	void Build(const UDreamCanvas& Canvas, const FTransform& Frame);
	bool Refit(const UDreamCanvas& Canvas, const FTransform& Frame);
	void FitLeaf(int32 Leaf);
	void FitRoot();

	FVector Scale = FVector::ZeroVector;
	FBox Bounds = FBox(ForceInit);
	TArray<FEntry> Entries;
	TArray<int32> Order;
	TArray<FBox> Leaves;
	TSet<int32> Unbounded;
	TMap<TWeakObjectPtr<UDreamWidget>, int32> Slots;
	TArray<TWeakObjectPtr<UDreamWidget>> Dirty;
	bool bBulkDirty = false;
	bool bSuspended = false;
};
