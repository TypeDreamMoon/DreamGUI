// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

class UDreamCanvas;
class UDreamUIManagerWorldSubsystem;
struct FDreamWorldRaycastStats;

/**
 * One world, all channels. Only bounds, weak keys and registry indices outlive the query.
 * Its generation changes when entries come or go, and resolved entries are checked again
 * when selected. The index never holds a widget alive or shares a pointer's hits with another.
 */
struct FDreamWorldRayIndex
{
	void Query(UDreamUIManagerWorldSubsystem& Manager, const TArray<UDreamCanvas*>& Canvases, bool bParallel,
		ETraceTypeQuery Channel, const FVector& Origin, const FVector& End,
		TArray<UDreamCanvas*>& OutCanvases, FDreamWorldRaycastStats& Stats);

private:
	enum class ERoot : uint8 { Other, Standalone, SharedParent, Inactive, Unbounded, Bounded };

	struct FRoot
	{
		FBox Bounds = FBox(ForceInit);
		int32 Leaf = INDEX_NONE;
		ERoot Kind = ERoot::Other;
	};

	/** Preorder. A miss skips the entire subtree. Leaves cover a run in SpatialOrder. */
	struct FNode
	{
		FBox Bounds = FBox(ForceInit);
		int32 Parent = INDEX_NONE;
		int32 SkipTo = 0;
		int32 First = 0;
		int32 Count = 0;
	};

	static void Measure(UDreamCanvas* Root, FRoot& Out);
	void Rebuild(const TArray<UDreamCanvas*>& Canvases, bool bParallel);
	void OrderRoots(int32 NumBounded);
	FBox Fit(int32 First, int32 Count, int32 Parent = INDEX_NONE);
	bool Refit(const TArray<TWeakObjectPtr<UDreamCanvas>>& Changed, const TArray<UDreamCanvas*>& Canvases,
		FDreamWorldRaycastStats& Stats);

	uint64 IndexedGeneration = MAX_uint64;
	int32 NumWorldRoots = 0;
	int32 NumInactive = 0;
	TMap<TWeakObjectPtr<UDreamCanvas>, int32> RootSlots;
	TArray<FRoot> Roots;
	TArray<int32> Unbounded;
	TArray<int32> SpatialOrder;
	TArray<FNode> Nodes;
};
