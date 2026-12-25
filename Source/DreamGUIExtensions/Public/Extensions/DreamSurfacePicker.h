// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** One nearest front or back face. Distances are measured along a unit world ray. */
struct DREAMGUIEXTENSIONS_API FDreamSurfaceHit
{
	double Distance = 0.;
	FVector LocalPoint = FVector::ZeroVector;
	FVector WorldPoint = FVector::ZeroVector;
	FVector WorldNormal = FVector::ZeroVector;
	int32 Triangle = INDEX_NONE;
	int32 Tag = INDEX_NONE;
};

/**
 * Collision-free pointer queries on a rigid triangle mesh. Build once, then
 * supply the current component transform for each ray. An optional tag per
 * triangle can distinguish a selectable surface from a nearer occluder.
 * The snapshot owns its geometry. Rebuild it after deforming the source.
 */
class DREAMGUIEXTENSIONS_API FDreamSurfacePicker
{
public:
	/** Invalid indices, non-finite points or a mismatched tag count leave the previous snapshot intact. */
	bool Build(TConstArrayView<FVector> Vertices, TConstArrayView<uint32> Indices,
		TConstArrayView<int32> TriangleTags = {});

	/** A miss leaves OutHit untouched. The ray need not be normalized. */
	bool Trace(const FVector& Origin, const FVector& Direction, const FTransform& LocalToWorld,
		double Range, FDreamSurfaceHit& OutHit) const;
	int32 Num() const { return Faces.Num(); }

private:
	struct FFace
	{
		FVector A, B, C;
		int32 Index, Tag;
	};
	struct FNode
	{
		FBox Bounds = FBox(ForceInit);
		int32 First = 0, Count = 0;
		int32 Left = INDEX_NONE, Right = INDEX_NONE;
	};
	int32 Subdivide(int32 First, int32 Count, int32 Depth);
	TArray<FFace> Faces;
	TArray<FNode> Nodes;
};
