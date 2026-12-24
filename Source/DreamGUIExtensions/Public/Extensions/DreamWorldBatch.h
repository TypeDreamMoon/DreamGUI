// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Core/Components/DreamVisualDirectMesh.h"
#include "DreamWorldBatch.generated.h"

UENUM(BlueprintType)
enum class EDreamWorldBatchShape : uint8
{
	Bar,
	Icon
};

/** Runtime data for one marker. All measurements are local to the widget holding the visual. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamWorldBatchItem
{
	GENERATED_BODY()

	/** A stable key chosen by the caller. Updating this key retains its position in the draw order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	int32 Id = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	EDreamWorldBatchShape Shape = EDreamWorldBatchShape::Bar;

	/** The centre of the marker. Width runs along local Y, height along Z and depth along X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	FTransform LocalTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	FVector2D Size = FVector2D(100.0, 8.0);

	/** Fill colour for a bar, or the tint of an icon. Use white for an untinted icon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	FColor Color = FColor(64, 222, 132, 255);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	FColor TrackColor = FColor(22, 30, 42, 255);

	/** Bars fill from left to right. Clamped to [0, 1]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI", meta = (ClampMin = "0", ClampMax = "1"))
	float Progress = 1.0f;

	/** Normalised icon coordinates, measured from the top left of the shared texture. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	FVector2D UVMin = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	FVector2D UVMax = FVector2D(1.0, 1.0);

	/** Pack consecutive rarely edited markers together. Editing one still works. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
	bool bStatic = false;
};

/** Counts on this visual. The write counters are cumulative game-thread submissions, before any RHI-specific work. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamWorldBatchStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int32 ItemCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int32 StaticItemCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int32 SegmentCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int64 RebuiltItems = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int64 FullSectionWrites = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int64 SectionPatches = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int64 SubmittedVertices = 0;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI")
	int64 SubmittedIndices = 0;
};

/**
 * Non-interactive bars and icons on one DreamGUI widget. The canvas shades one shared mesh per 2048 items,
 * in insertion order. All items share its clip and texture. Supply items at runtime on the game thread.
 * Place separate batches on separate widgets when other visuals must draw between the markers.
 */
UCLASS(ClassGroup = (DreamGUI), BlueprintType, Blueprintable)
class DREAMGUIEXTENSIONS_API UDreamWorldBatch : public UDreamVisualDirectMesh
{
	GENERATED_BODY()

public:
	UDreamWorldBatch(const FObjectInitializer& ObjectInitializer);

	/** Add or update an item. Invalid sizes, transforms and non-finite values leave the previous item intact. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Batch")
	bool SetItem(const FDreamWorldBatchItem& Item);

	/** Apply items in order. Returns the number of valid entries, including repeated keys. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Batch")
	int32 SetItems(const TArray<FDreamWorldBatchItem>& InItems);

	UFUNCTION(BlueprintPure, Category = "DreamGUI|World Batch")
	bool GetItem(int32 Id, FDreamWorldBatchItem& OutItem) const;

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Batch")
	bool SetProgress(int32 Id, float Progress);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Batch")
	bool SetItemTransform(int32 Id, const FTransform& LocalTransform);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Batch")
	bool RemoveItem(int32 Id);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Batch")
	void ClearItems();

	/** Null draws solid colours. With an atlas, point WhiteUV at a solid white patch for the bars. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|World Batch")
	void SetAtlas(UTexture2D* InAtlas, FVector2D InWhiteUV);

	UFUNCTION(BlueprintPure, Category = "DreamGUI|World Batch")
	FDreamWorldBatchStats GetBatchStats() const;

	virtual bool HaveValidData() const override { return !Items.IsEmpty(); }
	virtual UMaterialInterface* GetMaterial() const override { return nullptr; }
	virtual int32 GetSegmentCount() const override;
	virtual bool GetSegmentShading(int32 InSegment, FDreamUIDirectMeshShading& OutShading) const override;
	virtual bool WantsFrameRefresh() const override { return true; }
	virtual bool RefreshMeshSegments() override;
	virtual void OnSupplyMeshSegment(TWeakObjectPtr<UDreamUIMeshComponent> InMesh,
		TWeakPtr<FDreamUIRenderSection_DirectMesh> InSection, int32 InSegment) override;
	virtual void OnRenderCanvasChanged(UDreamCanvas* InOldCanvas, UDreamCanvas* InNewCanvas) override;
	virtual bool LineTraceUI(FDreamUIHitResult& OutHit, const FVector& Start, const FVector& End) const override { return false; }

private:
	UPROPERTY(EditAnywhere, Category = "DreamGUI")
	TObjectPtr<UTexture2D> Atlas;

	UPROPERTY(EditAnywhere, Category = "DreamGUI")
	FVector2D WhiteUV = FVector2D(0.5, 0.5);

	// Consecutive items of like update frequency form immutable geometry snapshots. A block boundary
	// preserves alpha order without costing a draw call. Only dirty blocks receive a new snapshot.
	struct FBlock
	{
		int32 First = 0;
		int32 Count = 0;
		bool bDirty = true;
		FBox Bounds = FBox(ForceInit);
		TSharedPtr<FDreamUIGeometry> Current;
		TSharedPtr<FDreamUIGeometry> Spare;
	};

	struct FSegment
	{
		TArray<FBlock> Blocks;
		TArray<TSharedPtr<const FDreamUIGeometry>> Sources;
		bool bLayoutDirty = true;
		bool bDirty = true;
	};

	TArray<FDreamWorldBatchItem> Items;
	TMap<int32, int32> IndexById;
	TArray<int32> BlockByIndex;
	TArray<FSegment> Segments;
	FDreamWorldBatchStats Stats;
	bool bPendingRefresh = false;

	void MarkItemDirty(int32 Index, bool bLayoutChanged);
	void RequestRefresh(bool bRebuild);
	void ResizeSegments(int32 FirstChanged);
	void RebuildLayout(int32 SegmentIndex);
	void WriteBlock(FBlock& Block, const FMatrix& WidgetToCanvas, FColor Tint);
	void WriteSection(FSegment& Segment, FDreamUIRenderSection_DirectMesh& Section, bool bTangents);
};
