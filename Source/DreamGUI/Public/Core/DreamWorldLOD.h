// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ConvexVolume.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamWorldLOD.generated.h"

class UDreamWorldWidgetComponent;
class UDreamUserWidget;
class UDreamWidget;

UENUM(BlueprintType)
enum class EDreamWorldLOD : uint8
{
	Full,
	Reduced,
	Sleeping,
};

/** A zero threshold disables that test. Distance is measured to the nearest edge of the root's bounding sphere. */
USTRUCT(BlueprintType)
struct DREAMGUI_API FDreamWorldLODSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD")
	bool bEnabled = false;

	/** Allow sleep outside all local views. Turn off for panels shown only in scene captures. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD")
	bool bSleepOutsideView = true;

	/** Extra space around the root for shadows, overflowing children or tracked head motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", Units = "cm"))
	float BoundsPadding = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", Units = "cm"))
	float ReducedDistance = 1500.0f;

	/** Reduce content below this angular diameter, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", ClampMax = "180"))
	float ReducedBelowDegrees = 3.0f;

	/** Sleeping also removes hit testing. Leave at zero for panels that must be reachable at any distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", Units = "cm"))
	float SleepDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", ClampMax = "180"))
	float SleepBelowDegrees = 0.0f;

	/** Fraction by which a distance or size must recover to promote a panel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", ClampMax = "0.5"))
	float Hysteresis = 0.1f;

	/** Continuous time outside all views or below the sleep thresholds. Waking never waits for this timer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", Units = "s"))
	float SleepDelay = 0.2f;

	/** Seconds between polled binding updates and content callbacks in Reduced. Zero updates every UI tick. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World LOD", meta = (ClampMin = "0", Units = "s"))
	float ReducedRefreshInterval = 0.1f;
};

USTRUCT(BlueprintType)
struct DREAMGUI_API FDreamWorldLODStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 Views = 0;

	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 Full = 0;

	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 Reduced = 0;

	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 Sleeping = 0;

	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 InteractionPriority = 0;

	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 ContentRefreshes = 0;

	/** Actual user widget polls skipped, including nested user widgets. */
	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 SkippedPolls = 0;

	UPROPERTY(BlueprintReadOnly, Category = "World LOD")
	int32 Transitions = 0;
};

/** One local player view or one stereo eye, collected once for all managed panels. */
struct FDreamWorldLODView
{
	FVector Origin = FVector::ZeroVector;
	FConvexVolume Frustum;
};

/** Scheduled by the UI manager immediately before polling. With no managed panels it never queries the camera. */
UCLASS()
class DREAMGUI_API UDreamWorldLODSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "DreamGUI|World")
	FDreamWorldLODStats GetLastFrameStats() const { return Stats; }

	/** Collect a complete family of local perspective views. Empty on incomplete or unavailable data. */
	static void GetLocalViews(UWorld* World, TArray<FDreamWorldLODView, TInlineAllocator<4>>& OutViews);

	void UpdateBeforeBindings(float DeltaSeconds);
	bool HasManagedPanels() const { return !Panels.IsEmpty(); }
	bool ShouldPoll(const UDreamUserWidget* Widget);

#if WITH_DEV_AUTOMATION_TESTS
	void SetViewsForTesting(const TArray<FDreamWorldLODView>& InViews) { TestViews = InViews; }
#endif

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	friend class UDreamWorldWidgetComponent;
	void SetManaged(UDreamWorldWidgetComponent* Panel, bool bManaged);

	TSet<TWeakObjectPtr<UDreamWorldWidgetComponent>> Panels;
	TArray<TWeakObjectPtr<UDreamWorldWidgetComponent>> Snapshot;
	TSet<const UDreamWidget*> InteractionRoots;
	FDreamWorldLODStats Stats;
	bool bUpdating = false;
#if WITH_DEV_AUTOMATION_TESTS
	TOptional<TArray<FDreamWorldLODView>> TestViews;
#endif
};
