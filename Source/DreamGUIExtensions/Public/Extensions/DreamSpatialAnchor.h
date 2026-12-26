// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "Extensions/DreamSurfacePicker.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DreamSpatialAnchor.generated.h"

class AActor;
class USceneComponent;
class UStaticMeshComponent;
class UStaticMesh;

UENUM(BlueprintType)
enum class EDreamSpatialAnchorMode : uint8
{
	/** A component, optionally at one of its sockets or bones. */
	Component,
	/** A distance in centimetres along a spline. */
	Spline,
	/** Three stored component-space positions, suitable for a rigid procedural mesh. */
	Triangle,
	/** A triangle in the requested static render LOD. */
	StaticMeshTriangle,
	/** Re-evaluate three vertices with CPU skin weights in the requested render LOD. */
	SkinnedTriangle
};

/** An attachment description. Supply the target separately so the same description can be reused. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialAnchor
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor")
	EDreamSpatialAnchorMode Mode = EDreamSpatialAnchorMode::Component;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor", meta=(EditCondition="Mode == EDreamSpatialAnchorMode::Component"))
	FName SocketName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor")
	FVector LocalPosition = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor")
	FRotator LocalRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor")
	FVector Scale3D = FVector::OneVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Anchor", meta=(EditCondition="Mode == EDreamSpatialAnchorMode::Spline", ClampMin="0"))
	double SplineDistance = 0.;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface", meta=(ClampMin="0"))
	int32 LODIndex = 0;

	/** Index of the triple in the render index buffer, independent of collision face numbering. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface")
	int32 TriangleIndex = INDEX_NONE;

	/** Weights in A, B, C order. They must be nonnegative and sum to one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface")
	FVector Barycentric = FVector(1., 0., 0.);

	/** Reverse the winding normal. The front of the panel (-X) faces the resulting normal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface")
	bool bFlipNormal = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface", meta=(EditCondition="Mode == EDreamSpatialAnchorMode::Triangle"))
	FVector LocalA = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface", meta=(EditCondition="Mode == EDreamSpatialAnchorMode::Triangle"))
	FVector LocalB = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Surface", meta=(EditCondition="Mode == EDreamSpatialAnchorMode::Triangle"))
	FVector LocalC = FVector::ZeroVector;

	/** Game thread. A failed query leaves OutWorld unchanged. */
	bool Resolve(const USceneComponent* Target, FTransform& OutWorld) const;

	/** Adjust only the local offset, rotation and scale. Preserve the chosen attachment on failure or success. */
	bool SetFromWorld(const USceneComponent* Target, const FTransform& World);
};

USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialHit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	double Distance = 0.;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	FVector WorldPoint = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	FVector WorldNormal = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	FVector LocalPoint = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	FVector Barycentric = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	int32 TriangleIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	int32 Tag = INDEX_NONE;
};

/** A reusable, collision-free picker. Build once per geometry change, trace with the current component pose. */
UCLASS(BlueprintType)
class DREAMGUIEXTENSIONS_API UDreamSpatialSurfaceSnapshot : public UObject
{
	GENERATED_BODY()

public:
	/** Copy local vertices and zero-based triangle triples. Tags may be empty or one per triple. */
	UFUNCTION(BlueprintCallable, Category="DreamGUI|Spatial", meta=(AutoCreateRefTerm="TriangleTags"))
	bool BuildTriangles(const TArray<FVector>& LocalVertices, const TArray<int32>& Indices, const TArray<int32>& TriangleTags);

	/** Copy one resident CPU-readable static mesh LOD. A failed build keeps the previous snapshot. */
	UFUNCTION(BlueprintCallable, Category="DreamGUI|Spatial")
	bool BuildStaticMesh(const UStaticMeshComponent* Target, int32 LODIndex);

	/** Trace a pointer or aim ray in world space. Returns a rigid triangle anchor, front facing the ray origin. */
	UFUNCTION(BlueprintCallable, BlueprintPure=false, Category="DreamGUI|Spatial")
	bool Trace(const USceneComponent* Target, FVector Origin, FVector Direction, double Range,
		FDreamSpatialAnchor& OutAnchor, FDreamSpatialHit& OutHit) const;

private:
	FDreamSurfacePicker Picker;
	TArray<FVector> Positions;
	TArray<uint32> VertexIndices;
	TWeakObjectPtr<UStaticMesh> SourceMesh;
	int32 SourceLOD = INDEX_NONE;
};

UCLASS()
class DREAMGUIEXTENSIONS_API UDreamSpatialAnchorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="DreamGUI|Spatial")
	static bool ResolveAnchor(const FDreamSpatialAnchor& Anchor, const USceneComponent* Target, FTransform& OutWorld);

	UFUNCTION(BlueprintPure, Category="DreamGUI|Spatial")
	static bool ResolveActorAnchor(const FDreamSpatialAnchor& Anchor, const AActor* Actor, FTransform& OutWorld);

	/** Use a blocking physics hit as a component or bone attachment. Does not interpret collision face indices. */
	UFUNCTION(BlueprintCallable, Category="DreamGUI|Spatial")
	static bool AnchorFromHit(const FHitResult& Hit, FDreamSpatialAnchor& OutAnchor);

	/** One-off static surface pick. For continuous input, build a spatial surface snapshot once instead. */
	UFUNCTION(BlueprintCallable, Category="DreamGUI|Spatial")
	static bool TraceStaticMesh(const UStaticMeshComponent* Target, int32 LODIndex, FVector Origin,
		FVector Direction, double Range, FDreamSpatialAnchor& OutAnchor, FDreamSpatialHit& OutHit);
};
