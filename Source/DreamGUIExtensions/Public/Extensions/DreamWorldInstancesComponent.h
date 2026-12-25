// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Extensions/DreamWorldBatch.h"
#include "DreamWorldInstancesComponent.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

UENUM(BlueprintType)
enum class EDreamWorldInstancePart : uint8
{
	Track,
	Fill,
	Icon
};

USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamWorldInstanceStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int32 ItemCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int32 TrackInstances = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int32 FillInstances = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int32 IconInstances = 0;

	/** Cumulative added or updated instance records, excluding removals. */
	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int64 InstanceWrites = 0;

	/** Cumulative bulk additions to individual mesh streams. */
	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int64 BulkAdds = 0;
};

/**
 * Non-interactive world markers drawn by UE's instanced static mesh renderer, independent of a canvas.
 * Uses at most three child primitives for any number of items. Use opaque or masked materials.
 * The engine may reorder instances and gives no per-item transparency ordering or DreamGUI clipping.
 *
 * Mesh convention: centred at the origin, 100 units across Y and Z, front facing -X. A 100-unit
 * depth becomes 0.1 local units. The stock cube and three flat colours show progress without assets.
 * To use per-item tint or an icon atlas, supply a material enabled for Instanced Static Meshes.
 * PerInstanceCustomData indices 0..3 are linear RGBA, 4..7 are UVMin.xy and UVMax.xy,
 * 8 is progress on a fill (1 otherwise), 9 is 0 for track, 1 for fill or 2 for icon.
 * Fill geometry is already scaled from its left edge. The atlas texture belongs to the material.
 */
UCLASS(ClassGroup = DreamGUI, BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class DREAMGUIEXTENSIONS_API UDreamWorldInstancesComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamWorldInstancesComponent();

	/** Null restores the default for that asset. Rebuilds the streams, retaining item keys. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Instances")
	void SetAppearance(UStaticMesh* InMesh, UMaterialInterface* InMaterial);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Instances")
	bool SetItem(const FDreamWorldBatchItem& Item);

	/** Upsert in input order. Each changed key is submitted once, with its last valid value. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Instances")
	int32 SetItems(const TArray<FDreamWorldBatchItem>& InItems);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Instances")
	bool SetProgress(int32 Id, float Progress);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Instances")
	bool SetItemTransform(int32 Id, const FTransform& LocalTransform);

	UFUNCTION(BlueprintPure, Category = "DreamGUI|World Instances")
	bool GetItem(int32 Id, FDreamWorldBatchItem& OutItem) const;

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Instances")
	bool RemoveItem(int32 Id);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Instances")
	void ClearItems();

	UFUNCTION(BlueprintPure, Category = "DreamGUI|World Instances")
	FDreamWorldInstanceStats GetInstanceStats() const;

	/** Inspect the current render records. Indices can change after removal. Use item IDs for edits. */
	const UInstancedStaticMeshComponent* GetInstanceStream(EDreamWorldInstancePart Part) const;
	int32 FindInstanceIndex(int32 Id, EDreamWorldInstancePart Part) const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|World Instances")
	TObjectPtr<UStaticMesh> InstanceMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|World Instances")
	TObjectPtr<UMaterialInterface> InstanceMaterial;

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void OnVisibilityChanged() override;
	virtual void OnHiddenInGameChanged() override;

private:
	UPROPERTY()
	TSoftObjectPtr<UStaticMesh> DefaultMesh;

	UPROPERTY()
	TSoftObjectPtr<UMaterialInterface> DefaultMaterial;

	UPROPERTY(Transient, DuplicateTransient, TextExportTransient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Streams;

	struct FRecord
	{
		FDreamWorldBatchItem Value;
		int32 Slots[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
		uint8 Dirty = 0;
	};

	TMap<int32, FRecord> Records;
	TArray<int32> Pending;
	TArray<int32> KeysBySlot[3];
	FDreamWorldInstanceStats Stats;
	void CreateStreams();
	void ReleaseStreams();
	bool QueueItem(const FDreamWorldBatchItem& Item);
	void RemoveSlot(FRecord& Record, int32 Part);
	void Submit();
};
