// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Extensions/DreamWorldBatch.h"

/** Build a group of line and arc segments for one UDreamWorldBatch in its local Y/Z plane. */
class DREAMGUIEXTENSIONS_API FDreamWorldGuide
{
public:
	explicit FDreamWorldGuide(int32 FirstId = 0) : NextId(FirstId) {}

	/** Advance along the eye-to-target ray to clear the model, preserving angular size and projection.
	 * FocalUnits is the projection focal length in design units. The world transform has no camera scale. */
	static bool FacePoint(FVector Eye, FQuat View, FVector Target, double FocalUnits, double Clearance,
		FTransform& OutTransform);

	void Stroke(FVector2D Start, FVector2D End, double Thickness, FColor Tint);

	/** Angles are degrees counter-clockwise from local +Y, in a plane with +Z up. Negative sweeps are supported. */
	void Arc(FVector2D Center, double Radius, double StartDegrees, double SweepDegrees, double Thickness,
		FColor Tint, int32 Segments, double Fill = 1.);

	/** The last mark is omitted on closed circles. Every MajorStep-th mark has full length. */
	void Ticks(FVector2D Center, double Radius, double Length, double StartDegrees, double SweepDegrees,
		double Thickness, FColor Tint, int32 Divisions, int32 MajorStep);

	const TArray<FDreamWorldBatchItem>& GetItems() const { return Items; }

private:
	TArray<FDreamWorldBatchItem> Items;
	int32 NextId;
};
