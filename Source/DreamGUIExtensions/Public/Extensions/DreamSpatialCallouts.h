// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Extensions/DreamWorldGuide.h"
#include "DreamSpatialCallouts.generated.h"

/** A target projected into one view. All 2D measurements use the same canvas design units. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialCallout
{
	GENERATED_BODY()

	/** Unique within this solver and stable between frames. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout")
	int32 Id = 0;

	/** Higher priority claims space first. Smaller Id wins ties. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout")
	FVector2D Anchor = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout")
	FVector2D Size = FVector2D(160., 44.);

	/** From the projected point to the preferred centre of the label. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout")
	FVector2D PreferredOffset = FVector2D(108., -46.);

	/** Only targets sharing a non-empty group can join a cluster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout")
	FName Group = NAME_None;

	/** Camera distance in the same units as CompactDistance and MaxDistance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout", meta=(ClampMin="0"))
	float Distance = 0.f;

	/** Supply the result of a visibility query if available. The solver never traces the scene. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Callout")
	bool bOccluded = false;
};

USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialCalloutSettings
{
	GENERATED_BODY()

	/** Label bounds must fit inside this box. Its centre is the origin for off-screen directions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layout")
	FBox2D SafeRect = FBox2D(FVector2D(-960., -540.), FVector2D(960., 540.));

	/** Panels or other areas to keep clear of labels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layout")
	TArray<FBox2D> Reserved;

	/** Minimum gap between labels and other labels or reserved areas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layout", meta=(ClampMin="0"))
	float Padding = 6.f;

	/** In design units. Zero disables clustering. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layout", meta=(ClampMin="0"))
	float ClusterRadius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layout")
	bool bClampOffscreen = true;

	/** Exponential response in inverse seconds for motion and opacity. Zero snaps to the new value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Layout", meta=(ClampMin="0"))
	float Response = 14.f;

	/** Use CompactSize at this distance. Zero keeps full size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visibility", meta=(ClampMin="0"))
	float CompactDistance = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visibility")
	FVector2D CompactSize = FVector2D(40., 28.);

	/** Cull at this distance. Zero disables the limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visibility", meta=(ClampMin="0"))
	float MaxDistance = 0.f;

	/** Width of the fade band ending at MaxDistance. Zero disables the band. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visibility", meta=(ClampMin="0"))
	float FadeDistance = 0.f;

	/** Zero removes occluded targets from layout. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visibility", meta=(ClampMin="0", ClampMax="1"))
	float OccludedOpacity = .35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visibility")
	bool bDashOccluded = true;
};

/** One visible label and its two-segment leader in the input coordinate system. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialPlacement
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	int32 Id = 0;

	/** Includes the representative itself. */
	UPROPERTY(BlueprintReadOnly, Category="Callout")
	int32 Count = 1;

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	FVector2D Center = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	FVector2D Size = FVector2D::ZeroVector;

	/** The projected point, or the intersection with the edge of the safe rectangle. */
	UPROPERTY(BlueprintReadOnly, Category="Callout")
	FVector2D Anchor = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	FVector2D Elbow = FVector2D::ZeroVector;

	/** The connection on the label boundary. */
	UPROPERTY(BlueprintReadOnly, Category="Callout")
	FVector2D Port = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	float Opacity = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	bool bDashed = false;

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	bool bOffscreen = false;

	UPROPERTY(BlueprintReadOnly, Category="Callout")
	bool bCompact = false;

	/** Subtract Origin then optionally invert the vertical axis for a local Y/Z guide. Applies Opacity to Tint. */
	void AppendLeader(FDreamWorldGuide& Guide, double Thickness, FColor Tint,
		FVector2D Origin = FVector2D::ZeroVector, bool bFlipY = false) const;
};

/** Retain one solver per view. It remembers only the placements from its last solve. */
UCLASS(BlueprintType)
class DREAMGUIEXTENSIONS_API UDreamSpatialCalloutSolver : public UObject
{
	GENERATED_BODY()

public:
	/** Returns placed representatives, highest priority first. Hide labels absent from this result. */
	UFUNCTION(BlueprintCallable, Category="DreamGUI|Spatial")
	TArray<FDreamSpatialPlacement> Solve(const TArray<FDreamSpatialCallout>& Inputs,
		const FDreamSpatialCalloutSettings& Settings, float DeltaSeconds);

	/** Forget previous label positions, candidate choices and opacities, for example after a camera cut. */
	UFUNCTION(BlueprintCallable, Category="DreamGUI|Spatial")
	void Reset();

	/** Build solid or dashed lines for Set Items on a dedicated, untextured World Batch. IDs start at zero. */
	UFUNCTION(BlueprintCallable, BlueprintPure=false, Category="DreamGUI|Spatial")
	TArray<FDreamWorldBatchItem> MakeLeaderItems(const TArray<FDreamSpatialPlacement>& Placements,
		double Thickness, FColor Tint, FVector2D Origin, bool bFlipY) const;

	/** Exact rectangle comparisons after the spatial lookup. */
	int64 GetLastOverlapTests() const { return LastOverlapTests; }

private:
	struct FHistory
	{
		FVector2D Center;
		float Opacity;
		int32 Slot;
	};
	TMap<int32, FHistory> Previous;
	int64 LastOverlapTests = 0;
};
