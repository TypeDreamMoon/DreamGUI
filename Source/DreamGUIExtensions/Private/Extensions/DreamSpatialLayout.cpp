// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamSpatialLayout.h"

#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineDefines.h"
#include "Extensions/DreamSpatialAnchor.h"
#include "Extensions/DreamSpatialAnchorQuery.h"
#include "Extensions/DreamSpatialInteractionComponent.h"
#include "GameFramework/Actor.h"
#include "Math/RotationMatrix.h"

namespace DreamSpatialLayout
{
	using ELayout = EDreamSpatialLayout;

	// Include both ends of open arcs and curves. Never duplicate the seam on a closed one.
	static double Fraction(int32 Index, int32 Count, bool bClosed)
	{
		if (bClosed) return double(Index) / Count;
		return Count == 1 ? .5 : double(Index) / (Count - 1);
	}

	template<class T>
	static T* FindSource(T* Explicit, USceneComponent* Target, AActor* Owner)
	{
		if (Explicit) return Explicit;
		if (T* Source = Cast<T>(Target)) return Source;
		return IsValid(Owner) ? Owner->FindComponentByClass<T>() : nullptr;
	}

	static bool ValidDistance(double Value)
	{
		return FMath::IsFinite(Value) && Value > 0. && Value <= WORLD_MAX;
	}

	static bool Project(const FDreamSpatialLayoutSettings& S, const FDreamSpatialAnchorQuery& LocalQuery,
		const USceneComponent* Surface, const USceneComponent* Target, FDreamSpatialAnchor& Anchor,
		FVector& Point, FQuat& Facing)
	{
		const FVector Ray = Facing.GetAxisX();
		const FVector Origin = Point - Ray * (.5 * S.ProjectionRange);
		FDreamSpatialHit Hit;
		const bool bHit = S.SurfaceSnapshot
			? S.SurfaceSnapshot->Trace(Surface, Origin, Ray, S.ProjectionRange, Anchor, Hit)
			: LocalQuery.Trace(Surface, Origin, Ray, S.ProjectionRange, Anchor, Hit);
		if (!bHit) return false;
		Point = Hit.WorldPoint + S.SurfaceOffset * Hit.WorldNormal;
		Facing = FMath::Abs(Hit.WorldNormal.Dot(Facing.GetAxisZ())) < .999
			? FRotationMatrix::MakeFromXZ(-Hit.WorldNormal, Facing.GetAxisZ()).ToQuat()
			: FRotationMatrix::MakeFromXY(-Hit.WorldNormal, Facing.GetAxisY()).ToQuat();
		// Triangle coordinates only have meaning relative to their own source component.
		if (Surface != Target) Anchor = FDreamSpatialAnchor();
		return true;
	}

	static bool Prepare(UDreamSpatialInteractionComponent* Component, const FDreamSpatialLayoutSettings& S,
		TArray<FDreamSpatialAnchor>& Anchors, TArray<FTransform>& Transforms, FString& Error)
	{
		auto Fail = [&Error](const TCHAR* Message)
		{
			Error = Message;
			return false;
		};
		if (!IsInGameThread() || !IsValid(Component)) return Fail(TEXT("A spatial component on the game thread is required."));
		const int32 Count = Component->Zones.Num();
		if (Count < 1 || Count > 4096) return Fail(TEXT("Layout requires between 1 and 4096 zones."));
		USceneComponent* Target = Component->ResolveTarget();
		if (!IsValid(Target) || !Target->GetComponentTransform().IsValid() ||
			Target->GetComponentScale().GetAbsMin() <= UE_DOUBLE_SMALL_NUMBER)
			return Fail(TEXT("The layout target is missing or has an invalid transform."));
		if (S.Center.ContainsNaN() || S.Center.GetAbsMax() > WORLD_MAX || S.Rotation.ContainsNaN())
			return Fail(TEXT("Use a finite Rotation and a Center within world bounds."));

		const bool bProjection = S.Layout == ELayout::MeshSurface;
		const bool bGrid = S.Layout == ELayout::Grid || bProjection;
		const bool bRows = bGrid || S.Layout == ELayout::Cylinder || S.Layout == ELayout::Sphere;
		if (bRows && S.Columns < 0) return Fail(TEXT("Columns must be zero (automatic) or positive."));
		const int32 AutoColumns = S.Layout == ELayout::Cylinder ? Count : FMath::CeilToInt(FMath::Sqrt(double(Count)));
		const int32 Columns = !bRows ? Count : (S.Columns == 0 ? AutoColumns : FMath::Min(S.Columns, Count));
		const int32 Rows = FMath::DivideAndRoundUp(Count, Columns);
		const bool bUsesHeight = ((bGrid || S.Layout == ELayout::Cylinder) && Rows > 1) ||
			(S.Layout == ELayout::Helix && Count > 1);
		if ((bGrid && Columns > 1 && !ValidDistance(S.Spacing.X)) ||
			(bUsesHeight && !ValidDistance(S.Spacing.Y)))
			return Fail(TEXT("The spacing between adjacent cells must be positive and within world bounds."));

		USplineComponent* Spline = nullptr;
		double Length = 0.;
		FDreamSpatialAnchorQuery LocalQuery;
		USceneComponent* Surface = nullptr;
		switch (S.Layout)
		{
		case ELayout::Grid:
			break;
		case ELayout::Radial:
		case ELayout::Cylinder:
		case ELayout::Sphere:
		case ELayout::Helix:
			if (!ValidDistance(S.Radius) || !FMath::IsFinite(S.StartAngle) ||
				!FMath::IsFinite(S.SweepAngle) || FMath::IsNearlyZero(S.SweepAngle) ||
				FMath::Abs(S.SweepAngle) > (S.Layout == ELayout::Helix ? 360. * 4096. : 360.))
				return Fail(TEXT("Use a positive radius, a finite start and a nonzero sweep of at most 360 degrees (4096 turns for a helix)."));
			if (S.Layout == ELayout::Sphere && Rows > 1 &&
				(!FMath::IsFinite(S.LatitudeSpan) || S.LatitudeSpan <= 0. || S.LatitudeSpan >= 180.))
				return Fail(TEXT("Sphere rows require a latitude span greater than 0 and less than 180 degrees."));
			break;
		case ELayout::Spline:
			Spline = FindSource(S.Spline.Get(), Target, Component->GetOwner());
			if (!IsValid(Spline) || Spline->GetNumberOfSplinePoints() < 2 || !Spline->GetComponentTransform().IsValid() ||
				Spline->GetComponentScale().GetAbsMin() <= UE_DOUBLE_SMALL_NUMBER)
				return Fail(TEXT("Provide a spline with a valid transform and at least two points."));
			Length = Spline->GetSplineLength();
			if (!FMath::IsFinite(Length) || Length <= UE_DOUBLE_SMALL_NUMBER)
				return Fail(TEXT("The spline has no usable length."));
			break;
		case ELayout::MeshSurface:
			if (!ValidDistance(S.ProjectionRange) || !FMath::IsFinite(S.SurfaceOffset) || FMath::Abs(S.SurfaceOffset) > WORLD_MAX)
				return Fail(TEXT("Use a positive finite projection range and a finite surface offset."));
			if (S.SurfaceSnapshot)
			{
				Surface = S.Surface.Get();
				if (!Surface) Surface = Target;
				if (!IsValid(S.SurfaceSnapshot.Get()) || !IsValid(Surface))
					return Fail(TEXT("The surface snapshot or its component is invalid."));
			}
			else
			{
				UStaticMeshComponent* Mesh = FindSource(S.Surface.Get(), Target, Component->GetOwner());
				if (!IsValid(Mesh)) return Fail(TEXT("Provide a static mesh component or a triangle snapshot."));
				Surface = Mesh;
				if (!LocalQuery.BuildStaticMesh(Mesh, 0))
					return Fail(TEXT("Mesh LOD 0 is unavailable. Enable CPU access or provide a triangle snapshot."));
			}
			break;
		default:
			return Fail(TEXT("Unknown spatial layout."));
		}

		const FQuat Orientation = S.Rotation.Quaternion();
		const FQuat Frame = Target->GetComponentQuat() * Orientation;
		const FVector Origin = Target->GetComponentLocation() + Target->GetComponentQuat().RotateVector(S.Center);
		Anchors.Reserve(Count);
		Transforms.Reserve(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			auto FailAt = [&Error, I](const TCHAR* Reason)
			{
				Error = FString::Printf(TEXT("Zone [%d] %s"), I, Reason);
				return false;
			};
			FTransform Previous;
			if (!Component->Zones[I].Anchor.Resolve(Target, Previous))
				return FailAt(TEXT("has an invalid anchor. Correct it before arranging the zones."));

			FDreamSpatialAnchor Anchor;
			const int32 Row = I / Columns;
			const int32 Column = I % Columns;
			const int32 Width = FMath::Min(Columns, Count - Row * Columns);
			FVector Point = Origin;
			FQuat Facing = Frame;
			if (bGrid)
			{
				const double Y = Width > 1 ? (Column - .5 * (Width - 1)) * S.Spacing.X : 0.;
				const double Z = Rows > 1 ? (.5 * (Rows - 1) - Row) * S.Spacing.Y : 0.;
				Point += Frame.RotateVector(FVector(0., Y, Z));
				if (bProjection && !Project(S, LocalQuery, Surface, Target, Anchor, Point, Facing))
					return FailAt(TEXT("missed the mesh. Check grid spacing, rotation, projection range and snapshot."));
			}
			else if (Spline)
			{
				const float Distance = float(Length * Fraction(I, Count, Spline->IsClosedLoop()));
				const FTransform Sample = Spline->GetTransformAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World, false);
				// The spline API still includes component scale when per-point scale is disabled.
				Point = Sample.TransformPositionNoScale(S.Center);
				// A panel's right (+Y) follows the spline tangent (+X).
				Facing = Sample.GetRotation() * FRotator(0., -90., 0.).Quaternion() * Orientation;
				if (Spline == Target)
				{
					Anchor.Mode = EDreamSpatialAnchorMode::Spline;
					Anchor.SplineDistance = Distance;
				}
			}
			else
			{
				const bool bClosed = S.Layout != ELayout::Helix && FMath::IsNearlyEqual(FMath::Abs(S.SweepAngle), 360.);
				const double Angle = FRotator::NormalizeAxis(S.StartAngle) + S.SweepAngle * Fraction(Column, Width, bClosed);
				if (S.Layout == ELayout::Radial)
				{
					const double Radians = FMath::DegreesToRadians(Angle);
					Point += Frame.RotateVector(FVector(0., FMath::Cos(Radians), FMath::Sin(Radians)) * S.Radius);
				}
				else
				{
					const double Pitch = S.Layout == ELayout::Sphere && Rows > 1
						? (.5 - Fraction(Row, Rows, false)) * S.LatitudeSpan : 0.;
					Facing = Frame * FRotator(Pitch, Angle, 0.).Quaternion();
					Point += Facing.GetAxisX() * S.Radius;
					if (S.Layout == ELayout::Cylinder && Rows > 1)
						Point += Frame.GetAxisZ() * ((.5 * (Rows - 1) - Row) * S.Spacing.Y);
					if (S.Layout == ELayout::Helix && Count > 1)
						Point += Frame.GetAxisZ() * ((I - .5 * (Count - 1)) * S.Spacing.Y);
				}
			}
			if (S.bFlipFacing) Facing = Facing * FQuat(FVector::UpVector, UE_DOUBLE_PI);
			if (Point.ContainsNaN() || Point.GetAbsMax() > HALF_WORLD_MAX || !Facing.IsNormalized())
				return FailAt(TEXT("produced an invalid position or orientation."));
			const FTransform World(Facing, Point, Previous.GetScale3D());
			if (!Anchor.SetFromWorld(Target, World))
				return FailAt(TEXT("could not be attached to the target."));
			Anchors.Add(Anchor);
			Transforms.Add(World);
		}
		Error.Reset();
		return true;
	}
}

bool UDreamSpatialLayoutLibrary::ComputeSpatialLayout(UDreamSpatialInteractionComponent* Component,
	const FDreamSpatialLayoutSettings& Settings, TArray<FTransform>& OutWorldTransforms, FString& OutError)
{
	TArray<FDreamSpatialAnchor> Anchors;
	TArray<FTransform> Preview;
	if (!DreamSpatialLayout::Prepare(Component, Settings, Anchors, Preview, OutError)) return false;
	OutWorldTransforms = MoveTemp(Preview);
	return true;
}

bool UDreamSpatialLayoutLibrary::ApplySpatialLayout(UDreamSpatialInteractionComponent* Component,
	const FDreamSpatialLayoutSettings& Settings, FString& OutError)
{
	TArray<FDreamSpatialAnchor> Anchors;
	TArray<FTransform> Preview;
	if (!DreamSpatialLayout::Prepare(Component, Settings, Anchors, Preview, OutError)) return false;
	for (int32 I = 0; I < Anchors.Num(); ++I) Component->Zones[I].Anchor = Anchors[I];
	Component->RefreshZones();
	return true;
}
