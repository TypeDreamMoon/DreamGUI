// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/EngineBaseTypes.h"
#include "DreamScreenMarkerSubsystem.generated.h"

class UDreamScreenWidgetComponent;
class UDreamWidget;
class APlayerController;

USTRUCT(BlueprintType)
struct DREAMGUI_API FDreamScreenMarkerStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Tracked = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 PlayerViews = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Projected = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Visible = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Clustered = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Created = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Reused = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Waiting = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Markers")
	int32 Pooled = 0;
};

/** Per-game-world scheduler for passive, projected labels. Never ticks an empty registry. */
UCLASS()
class DREAMGUI_API UDreamScreenMarkerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	void Track(UDreamScreenWidgetComponent* Marker);
	void Untrack(UDreamScreenWidgetComponent* Marker);

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Screen|Scheduling")
	FDreamScreenMarkerStats GetMarkerStats() const { return LastFrame; }

	/** A zero creation budget pauses new allocations. Reuse remains available. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Screen|Scheduling")
	void SetMarkerLimits(int32 CreationsPerFrame, int32 RetainedPages);

#if WITH_DEV_AUTOMATION_TESTS
	void SetTestProjection(TFunction<bool(UDreamScreenWidgetComponent*, FVector2D&)> InProjection) { TestProjection = MoveTemp(InProjection); }
	void UpdateForTest() { UpdateMarkers(GetWorld(), LEVELTICK_All, 0.f); }
#endif

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	struct FSpare
	{
		TWeakObjectPtr<UDreamWidget> Page;
		TWeakObjectPtr<APlayerController> Player;
		int32 SortOrder = 0;
	};
	TArray<FSpare> Pool;
	TMap<TWeakObjectPtr<UDreamScreenWidgetComponent>, uint64> Markers;
	uint64 Serial = 0;
	FDelegateHandle TickHandle;
	int32 CreationBudget = 16;
	int32 PoolBudget = 64;
	bool bUpdating = false;
	FDreamScreenMarkerStats LastFrame;
	void UpdateMarkers(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void Retire(UDreamScreenWidgetComponent* Marker, bool bLeaving);
	void TrimPool(int32 Limit);
#if WITH_DEV_AUTOMATION_TESTS
	TFunction<bool(UDreamScreenWidgetComponent*, FVector2D&)> TestProjection;
#endif
};
