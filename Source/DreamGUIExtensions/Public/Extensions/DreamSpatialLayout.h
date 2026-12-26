// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DreamSpatialLayout.generated.h"

class UDreamSpatialInteractionComponent;
class UDreamSpatialSurfaceSnapshot;
class USplineComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EDreamSpatialLayout : uint8
{
	Grid,
	Radial,
	Cylinder,
	Sphere,
	Helix,
	Spline,
	MeshSurface
};

/** Arrange zones in array order. Distances are in centimetres and angles in degrees. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialLayoutSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layout")
	EDreamSpatialLayout Layout = EDreamSpatialLayout::Grid;

	/** Offset along the target's unscaled axes. On a spline, offset in each sample's frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layout")
	FVector Center = FVector::ZeroVector;

	/** Rotation relative to the target, or an extra local rotation on each spline panel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layout")
	FRotator Rotation = FRotator::ZeroRotator;

	/** Turn each panel around its own up axis. By default a curved wall faces its axis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layout")
	bool bFlipFacing = false;

	/** Zero picks a near-square grid or sphere, or one row on a cylinder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rows", meta = (ClampMin = "0",
		EditCondition = "Layout==EDreamSpatialLayout::Grid||Layout==EDreamSpatialLayout::Cylinder||Layout==EDreamSpatialLayout::Sphere||Layout==EDreamSpatialLayout::MeshSurface", EditConditionHides))
	int32 Columns = 0;

	/** Grid and projection column / row pitch. Y also sets cylinder row and helix step height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rows", meta = (
		EditCondition = "Layout==EDreamSpatialLayout::Grid||Layout==EDreamSpatialLayout::Cylinder||Layout==EDreamSpatialLayout::Helix||Layout==EDreamSpatialLayout::MeshSurface", EditConditionHides))
	FVector2D Spacing = FVector2D(220., 84.);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arc", meta = (ClampMin = "0.001",
		EditCondition = "Layout==EDreamSpatialLayout::Radial||Layout==EDreamSpatialLayout::Cylinder||Layout==EDreamSpatialLayout::Sphere||Layout==EDreamSpatialLayout::Helix", EditConditionHides))
	double Radius = 320.;

	/** Zero points along +Y on a radial menu and +X on a curved wall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arc", meta = (
		EditCondition = "Layout==EDreamSpatialLayout::Radial||Layout==EDreamSpatialLayout::Cylinder||Layout==EDreamSpatialLayout::Sphere||Layout==EDreamSpatialLayout::Helix", EditConditionHides))
	double StartAngle = -60.;

	/** Signed arc. A full circle omits its duplicate endpoint. A helix may span several turns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arc", meta = (
		EditCondition = "Layout==EDreamSpatialLayout::Radial||Layout==EDreamSpatialLayout::Cylinder||Layout==EDreamSpatialLayout::Sphere||Layout==EDreamSpatialLayout::Helix", EditConditionHides))
	double SweepAngle = 120.;

	/** Total vertical angle of the sphere, symmetric about its equator. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Arc", meta = (ClampMin = "0.001", ClampMax = "179.999",
		EditCondition = "Layout==EDreamSpatialLayout::Sphere", EditConditionHides))
	double LatitudeSpan = 75.;

	/** Uses the target or a spline on the owner if omitted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spline", meta = (
		EditCondition = "Layout==EDreamSpatialLayout::Spline", EditConditionHides))
	TObjectPtr<USplineComponent> Spline = nullptr;

	/** LOD 0 of this rigid mesh. Defaults to the target mesh or a mesh on the owner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projection", meta = (
		EditCondition = "Layout==EDreamSpatialLayout::MeshSurface", EditConditionHides))
	TObjectPtr<UStaticMeshComponent> Surface = nullptr;

	/** Supply a reusable snapshot instead of reading LOD 0. Its vertices are local to Surface or, if omitted, the target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projection", meta = (
		EditCondition = "Layout==EDreamSpatialLayout::MeshSurface", EditConditionHides))
	TObjectPtr<UDreamSpatialSurfaceSnapshot> SurfaceSnapshot = nullptr;

	/** Cast along +X from half this distance behind each grid cell to half in front. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projection", meta = (ClampMin = "0.001",
		EditCondition = "Layout==EDreamSpatialLayout::MeshSurface", EditConditionHides))
	double ProjectionRange = 1000.;

	/** Clearance along the hit normal, independent of Flip Facing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projection", meta = (
		EditCondition = "Layout==EDreamSpatialLayout::MeshSurface", EditConditionHides))
	double SurfaceOffset = 1.;
};

UCLASS()
class DREAMGUIEXTENSIONS_API UDreamSpatialLayoutLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Preview world transforms for every existing zone. Failure leaves the previous preview intact. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial|Layout")
	static bool ComputeSpatialLayout(UDreamSpatialInteractionComponent* Component,
		const FDreamSpatialLayoutSettings& Settings, TArray<FTransform>& OutWorldTransforms, FString& OutError);

	/** Replace all anchors together, preserving zone metadata and world scale. An editor caller owns the undo transaction. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial|Layout")
	static bool ApplySpatialLayout(UDreamSpatialInteractionComponent* Component,
		const FDreamSpatialLayoutSettings& Settings, FString& OutError);
};
