// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Extensions/DreamSpatialAnchor.h"
#include "Extensions/DreamSurfacePicker.h"

class UStaticMesh;

/** Owns a rigid surface. One-shot picks and layout previews release their arrays on scope exit. */
struct FDreamSpatialAnchorQuery
{
	bool BuildTriangles(const TArray<FVector>& LocalVertices, const TArray<int32>& Indices, const TArray<int32>& TriangleTags);
	bool BuildStaticMesh(const UStaticMeshComponent* Target, int32 LODIndex);
	bool Trace(const USceneComponent* Target, FVector Origin, FVector Direction, double Range,
		FDreamSpatialAnchor& OutAnchor, FDreamSpatialHit& OutHit) const;

private:
	FDreamSurfacePicker Picker;
	TArray<FVector> Positions;
	TArray<uint32> VertexIndices;
	TWeakObjectPtr<UStaticMesh> SourceMesh;
	int32 SourceLOD = INDEX_NONE;
};
