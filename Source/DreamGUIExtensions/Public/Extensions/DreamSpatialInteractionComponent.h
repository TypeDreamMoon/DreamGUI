// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Extensions/DreamSpatialAnchor.h"
#include "DreamSpatialInteractionComponent.generated.h"

class UDreamPointerEventData;
class UDreamUserWidget;
class UDreamUIFontData_BaseObject;
class UDreamWorldWidgetComponent;

/** One labelled command or colour choice in a surface menu. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialAction
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FLinearColor Color = FLinearColor(0.03f, 0.09f, 0.17f);
};

/** A centred YZ panel. Local -X faces the viewer. */
USTRUCT(BlueprintType)
struct DREAMGUIEXTENSIONS_API FDreamSpatialZone
{
	GENERATED_BODY()

	/** Unique within the component. Empty and repeated IDs are skipped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FDreamSpatialAnchor Anchor;

	/** Width and height before anchor scale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FVector2D Size = FVector2D(200, 64);

	/** Leave unset for a built-in button. A widget Blueprint keeps its own tree and input handlers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	TSubclassOf<UDreamUserWidget> WidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FLinearColor Color = FLinearColor(0.02f, 0.12f, 0.24f);

	/** Primary command, or Id if empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FName Action;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	bool bEnabled = true;

	/** Right click or hold opens this menu. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial", meta = (TitleProperty = "Id"))
	TArray<FDreamSpatialAction> ContextActions;

	/** Open toward negative local Y when space on the right is reserved. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	bool bContextOnLeft = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDreamSpatialZoneEvent, FName, ZoneId, FName, Action, UDreamPointerEventData*, Pointer);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDreamSpatialHoverEvent, FName, ZoneId, bool, bHovered, UDreamPointerEventData*, Pointer);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDreamSpatialContextEvent, FName, ZoneId, const FDreamSpatialAction&, Choice, UDreamPointerEventData*, Pointer);
DECLARE_MULTICAST_DELEGATE_OneParam(FDreamSpatialActivatedNative, FName);
DECLARE_MULTICAST_DELEGATE_TwoParams(FDreamSpatialContextNative, FName, const FDreamSpatialAction&);

/** Owns the runtime world canvases for an actor's interaction zones and one contextual action menu. */
UCLASS(ClassGroup = DreamGUI, BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class DREAMGUIEXTENSIONS_API UDreamSpatialInteractionComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamSpatialInteractionComponent();

	/** Style an empty preview host like a built-in zone, without binding input. */
	static void StyleZonePreview(UDreamWorldWidgetComponent* Panel, const FDreamSpatialZone& Zone,
		UDreamUIFontData_BaseObject* Font = nullptr);

	/** Optional explicit target. Otherwise use the attach parent, owner's root or this component. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	TWeakObjectPtr<USceneComponent> TargetComponent;

	/** Optional font for built-in captions and menu rows, including localized labels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	TObjectPtr<UDreamUIFontData_BaseObject> LabelFont;

	/** Optional text override for projects with their own language switcher. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial")
	FText ContextCloseLabel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial", meta = (TitleProperty = "Id"))
	TArray<FDreamSpatialZone> Zones;

	/** Centimetres per design unit when opening a menu on a collision hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spatial", meta = (ClampMin = "0.001"))
	float SurfaceMenuScale = 0.1f;

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Spatial")
	USceneComponent* ResolveTarget() const;

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Spatial")
	bool GetZoneWorldTransform(int32 ZoneIndex, FTransform& OutWorld) const;

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool SetZoneWorldTransform(int32 ZoneIndex, const FTransform& World);

	/** Reconcile by Id after editing Zones directly. Unchanged widget instances keep their state. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	void RefreshZones();

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool UpsertZone(const FDreamSpatialZone& Zone);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool RemoveZone(FName ZoneId);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool SetZoneAppearance(FName ZoneId, const FText& Label, FLinearColor Color);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool SetZoneEnabled(FName ZoneId, bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	void SetZonesVisible(bool bInVisible);

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Spatial")
	UDreamUserWidget* GetZoneWidget(FName ZoneId) const;

	/** Nearest enabled panel rectangle. Does not trace scene occlusion or child visuals. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool HitTestZones(FVector Origin, FVector Direction, double Range, FName& OutZoneId, FVector& OutPoint) const;

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool ShowZoneContext(FName ZoneId);

	/** Place a menu on a blocking hit. It follows the hit component and bone, and emits an empty ZoneId. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	bool ShowContextAtHit(const FHitResult& Hit, const TArray<FDreamSpatialAction>& Actions);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Spatial")
	void DismissContext();

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Spatial")
	UDreamUserWidget* GetContextWidget() const;

	UPROPERTY(BlueprintAssignable, Category = "DreamGUI|Spatial")
	FDreamSpatialHoverEvent OnZoneHoverChanged;

	UPROPERTY(BlueprintAssignable, Category = "DreamGUI|Spatial")
	FDreamSpatialZoneEvent OnZoneActivated;

	UPROPERTY(BlueprintAssignable, Category = "DreamGUI|Spatial")
	FDreamSpatialZoneEvent OnZoneHeld;

	UPROPERTY(BlueprintAssignable, Category = "DreamGUI|Spatial")
	FDreamSpatialContextEvent OnContextAction;

	FDreamSpatialActivatedNative OnZoneActivatedNative;
	FDreamSpatialContextNative OnContextActionNative;

	virtual void Activate(bool bReset = false) override;
	virtual void Deactivate() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;

private:
	bool CanPresent() const;
	void ReleasePanels();
	void UpdateTransforms();
	int32 FindZone(FName ZoneId) const;
	UDreamWorldWidgetComponent* CreatePanel(const FTransform& World, FVector2D Size, TSubclassOf<UDreamUserWidget> Class);
	void ConfigureZone(const FDreamSpatialZone& Zone, UDreamWorldWidgetComponent* Panel);
	void HandleZoneInput(FName ZoneId, UDreamPointerEventData* Pointer, bool bHeld);
	bool OpenMenu(FName ZoneId, USceneComponent* Follow, FName Socket, const FTransform& World,
		const TArray<FDreamSpatialAction>& Actions);

	UPROPERTY(Transient, DuplicateTransient, NonTransactional)
	TMap<FName, TObjectPtr<UDreamWorldWidgetComponent>> Panels;

	UPROPERTY(Transient, DuplicateTransient, NonTransactional)
	TObjectPtr<UDreamWorldWidgetComponent> Menu;

	TMap<FName, int32> ZoneSlots;
	FName MenuZone;
	TWeakObjectPtr<USceneComponent> MenuTarget;
	bool bZonesVisible = true;
	bool bRefreshing = false;
	bool bRefreshPending = false;
	bool bShuttingDown = false;
};
