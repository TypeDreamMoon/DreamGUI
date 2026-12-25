// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamWorldGuide.h"

namespace DreamGuideLocal
{
	FVector2D Radial(double Degrees)
	{
		const double Angle = FMath::DegreesToRadians(Degrees);
		return { FMath::Cos(Angle), FMath::Sin(Angle) };
	}

	bool Valid(double Radius, double Start, double Sweep, int32 Count)
	{
		return Count > 0 && Count <= 4096 && FMath::IsFinite(Radius) && Radius > 0. &&
			FMath::IsFinite(Start) && FMath::IsFinite(Sweep) && !FMath::IsNearlyZero(Sweep);
	}
}

bool FDreamWorldGuide::FacePoint(FVector Eye, FQuat View, FVector Target, double FocalUnits, double Clearance,
	FTransform& OutTransform)
{
	if (!View.IsNormalized() || Eye.ContainsNaN() || Target.ContainsNaN() ||
		!FMath::IsFinite(FocalUnits) || FocalUnits <= 0. || !FMath::IsFinite(Clearance)) return false;
	const FVector Ray = Target-Eye;
	const double Depth = FVector::DotProduct(View.GetAxisX(), Ray);
	if (Depth <= UE_DOUBLE_SMALL_NUMBER || !FMath::IsFinite(Depth)) return false;
	const double Fraction = 1.-FMath::Clamp(Clearance / Ray.Size(), 0., .95);
	const double Scale = Depth*Fraction/FocalUnits;
	if (!FMath::IsFinite(Scale) || Scale < UE_DOUBLE_SMALL_NUMBER) return false;
	OutTransform = FTransform(View, Eye+Ray*Fraction, FVector(Scale));
	return true;
}

void FDreamWorldGuide::Stroke(FVector2D Start, FVector2D End, double Thickness, FColor Tint)
{
	const FVector2D D = End-Start;
	const double Length = D.Size();
	if (!FMath::IsFinite(Thickness) || Thickness <= 0. || !FMath::IsFinite(Length) ||
		Length < UE_DOUBLE_SMALL_NUMBER || NextId < 0 || NextId == MAX_int32) return;
	auto& Item = Items.AddDefaulted_GetRef();
	Item.Id = NextId++;
	Item.Shape = EDreamWorldBatchShape::Icon;
	const FVector2D C = (Start+End)*.5;
	Item.LocalTransform = FTransform(FQuat(FVector::ForwardVector, FMath::Atan2(D.Y, D.X)), FVector(0., C.X, C.Y));
	Item.Color = Tint;
	Item.Size = FVector2D(Length, Thickness);
	Item.bStatic = true;
}

void FDreamWorldGuide::Arc(FVector2D Center, double Radius, double StartDegrees, double SweepDegrees,
	double Thickness, FColor Tint, int32 Segments, double Fill)
{
	if (!DreamGuideLocal::Valid(Radius, StartDegrees, SweepDegrees, Segments) ||
		!FMath::IsFinite(Fill) || Fill <= 0.) return;
	const double Step = SweepDegrees / Segments;
	for (int32 I = 0; I < Segments; ++I)
	{
		const double A = StartDegrees+I*Step;
		const double B = A+Step*FMath::Min(1., Fill);
		Stroke(Center+DreamGuideLocal::Radial(A)*Radius, Center+DreamGuideLocal::Radial(B)*Radius, Thickness, Tint);
	}
}

void FDreamWorldGuide::Ticks(FVector2D Center, double Radius, double Length, double StartDegrees, double SweepDegrees,
	double Thickness, FColor Tint, int32 Divisions, int32 MajorStep)
{
	if (!DreamGuideLocal::Valid(Radius, StartDegrees, SweepDegrees, Divisions) ||
		!FMath::IsFinite(Length) || Length <= 0.) return;
	const int32 Count = Divisions + (FMath::IsNearlyEqual(FMath::Abs(SweepDegrees), 360.) ? 0 : 1);
	for (int32 I = 0; I < Count; ++I)
	{
		const auto Dir = DreamGuideLocal::Radial(StartDegrees+SweepDegrees*I/Divisions);
		const double Extent = MajorStep <= 1 || I%MajorStep == 0 ? Length : Length*.42;
		Stroke(Center+Dir*Radius, Center+Dir*(Radius+Extent), Thickness, Tint);
	}
}
