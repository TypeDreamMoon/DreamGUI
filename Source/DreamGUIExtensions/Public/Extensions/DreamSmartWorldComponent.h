// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Extensions/DreamWorldBatch.h"
#include "DreamSmartWorldComponent.generated.h"

class UDreamWorldWidgetComponent;
class UDreamUserWidget;
class UDreamWorldInstancesComponent;
class UDreamWidget;
class UTexture2D;

UENUM(BlueprintType)
enum class EDreamSmartWorldPath : uint8
{
	Hidden,
	Widget,
	Batch,
	Instances,
	Unavailable
};

USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSmartWorldItem
{
	GENERATED_BODY()

	/** Marker.Id is the key across all representations. Its transform is relative to this component. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	FDreamWorldBatchItem Marker;

	/** A project widget replaces the built-in bar or icon. It is never reused across different IDs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	TSubclassOf<UDreamUserWidget> WidgetClass;

	/** Explicitly allow a passive summary of a custom widget outside the full tier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	bool bAllowWidgetSummary = false;

	/** Opt into the opaque default mesh and three fixed colours at range. Otherwise retain batch tint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	bool bAllowInstances = false;

	/** Keep a real hit target at every distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	bool bRequiresInput = false;

	/** The custom widget needs its own clip or mask. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	bool bRequiresClip = false;

	/** The custom widget needs its own shading. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	bool bRequiresMaterial = false;

	/** Require the widget canvas sort order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	bool bRequiresOrder = false;

	/** A nonzero value also forces full rendering. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	int32 SortOrder = 0;

	/** Higher values win the optional full slots. Distance and then ID break ties. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	int32 Priority = 0;

	/** Authored visibility. Active pointer or manual holds take precedence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	bool bVisible = true;
};

USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSmartWorldSettings
{
	GENERATED_BODY()

	/** Centre distance in world units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	float FullDistance = 1000.f;

	/** Prefer hardware beyond this distance when explicitly permitted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	float BatchDistance = 3000.f;

	/** Fraction of the threshold to travel back before promotion. Clamped to [0, 0.5]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	float Hysteresis = 0.1f;

	/** Maximum discretionary full widgets including any slots occupied by mandatory roots. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	int32 FullBudget = 24;

	/** Maximum inactive built-in presenters. Custom widget classes never enter the pool. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	int32 PoolCapacity = 8;
};

/** Last completed evaluation. Created and Reused count presenter acquisitions during that evaluation. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSmartWorldStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Items = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Full = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Batched = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Instanced = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Hidden = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Locked = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 ForcedFull = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 BudgetDemotions = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 InstanceFallbacks = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Failed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Transitions = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Pooled = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Created = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smart World")
	int32 Reused = 0;
};

/**
 * One owner for world-space bars and icons with optional detailed user widgets. Supply or edit marker
 * records on the game thread. An automatic tick or explicit Refresh evaluates and submits the changes.
 */
UCLASS(ClassGroup = DreamGUI, BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class DREAMGUIEXTENSIONS_API UDreamSmartWorldComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamSmartWorldComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smart World")
	FDreamSmartWorldSettings Settings;

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	bool SetItem(const FDreamSmartWorldItem& Item);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	int32 SetItems(const TArray<FDreamSmartWorldItem>& Items);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	bool SetProgress(int32 Id, float Progress);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	bool SetItemTransform(int32 Id, const FTransform& LocalTransform);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	bool SetInteractionLock(int32 Id, bool bLocked);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	bool RemoveItem(int32 Id);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	void ClearItems();

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Smart World")
	bool GetItem(int32 Id, FDreamSmartWorldItem& OutItem) const;

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Smart World")
	EDreamSmartWorldPath GetPath(int32 Id) const;

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Smart World")
	UDreamWidget* GetFullWidget(int32 Id) const;

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Smart World")
	FDreamSmartWorldStats GetLastStats() const { return Stats; }

	/** Set a shared icon atlas and the white texel used by bar geometry. Atlas icons stay on a canvas. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	void SetAtlas(UTexture2D* Texture, FVector2D WhiteUV);

	/** Use every local player and eye. Disable component tick for explicit scheduling. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	void Refresh();

	/** Supply known world-space camera origins. An empty array prefers full detail within budget. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Smart World")
	void RefreshForViews(const TArray<FVector>& Origins);

	const UDreamWorldInstancesComponent* GetInstances() const { return Instances; }
	const UDreamWorldBatch* GetBatch() const { return Batch; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;
	virtual void OnVisibilityChanged() override;
	virtual void OnHiddenInGameChanged() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	UPROPERTY(Transient, DuplicateTransient)
	TMap<int32, FDreamSmartWorldItem> Records;

	UPROPERTY(Transient, DuplicateTransient)
	TMap<int32, TObjectPtr<UDreamWorldWidgetComponent>> Hosts;

	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<UDreamWorldWidgetComponent>> Pool;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UDreamWorldInstancesComponent> Instances;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UDreamWidget> BatchRoot;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UDreamWorldBatch> Batch;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UTexture2D> Atlas;

	FVector2D AtlasWhiteUV = FVector2D(0.5, 0.5);

	struct FState
	{
		EDreamSmartWorldPath Active = EDreamSmartWorldPath::Hidden;
		EDreamSmartWorldPath Desired = EDreamSmartWorldPath::Hidden;
		EDreamSmartWorldPath DistanceTier = EDreamSmartWorldPath::Hidden;
		bool bLocked = false;
		bool bDirty = true;
		bool bCustom = false;
	};
	TMap<int32, FState> States;
	TArray<FDreamWorldBatchItem> PendingInstances;
	FDreamSmartWorldStats Stats;
	bool bBusy = false;
	void ReleaseHost(int32 Id, bool bRecycle);
	void ReleaseRenderers();
	void SuspendPresentation();
	bool ApplyWidget(const FDreamSmartWorldItem& Item, FState& State);
	bool EnsureBatch();
	void EnsureInstances();
};
