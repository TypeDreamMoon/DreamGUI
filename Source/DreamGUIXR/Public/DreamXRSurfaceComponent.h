// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/StereoLayerComponent.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/DreamWidgetPresenterComponentBase.h"
#include "DreamXRSurfaceComponent.generated.h"

class UDreamUIRenderTargetGeometrySource;
class UDreamUIRenderTargetInteraction;
class UDreamUserWidget;
class UStaticMesh;
class UTextureRenderTarget2D;

UENUM(BlueprintType)
enum class EDreamXRSurfaceMode : uint8
{
	Plane,
	Cylinder,
	StaticMesh,
	/** A world-locked quad when the stereo device accepts the layer. Otherwise the plane displays the same texture. */
	StereoLayer
};

USTRUCT(BlueprintType)
struct DREAMGUIXR_API FDreamXRSurfaceSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	EDreamXRSurfaceMode Mode = EDreamXRSurfaceMode::Plane;

	/** The size of the widget and of its shared BGRA8 render target, in pixels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	FIntPoint Resolution = FIntPoint(1024, 512);

	/** Width in local Unreal units, measured along the arc for a cylinder. Static meshes keep their authored size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "0.01"))
	float Width = 100.0f;

	/** Signed angle in degrees. Use Plane for a flat screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "-180", ClampMax = "180"))
	float CylinderArcAngle = 60.0f;

	/** A private component displays the target on slot 0. Input needs collision, UV0 and Support UV From Hit Results. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	TObjectPtr<UStaticMesh> StaticMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	bool bInteractive = true;

	/** Match the pointer's trace channel. The surface ignores all other channels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	TEnumAsByte<ETraceTypeQuery> TraceChannel = TraceTypeQuery1;

	/** WhenRequest draws once and waits for RequestRedraw. Use Automatic or Always for animated UI. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	EDreamCanvasRenderTargetUpdateMode UpdateMode = EDreamCanvasRenderTargetUpdateMode::Automatic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	int32 LayerPriority = 0;

	/** Ask the compositor for scene depth intersections where supported. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	bool bSupportsDepth = false;
};

/** A world-locked stereo layer. UE exposes the position type and the assigned layer ID to subclasses. */
UCLASS(Transient, NotBlueprintable, HideDropdown)
class DREAMGUIXR_API UDreamXRQuadLayer : public UStereoLayerComponent
{
	GENERATED_BODY()

public:
	UDreamXRQuadLayer(const FObjectInitializer& ObjectInitializer);
	bool HasLayer() const { return LayerId != 0; }
};

/**
 * A game-world presenter for a DreamGUI widget on a plane, cylinder, static mesh or compositor layer.
 * The hit surface and the displayed image use the same render-target canvas. Each presenter isolates
 * the nested input source on its own transient actor, so several can share the same pawn.
 */
UCLASS(ClassGroup = DreamGUI, BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class DREAMGUIXR_API UDreamXRSurfaceComponent : public UDreamWidgetPresenterComponentBase
{
	GENERATED_BODY()

public:
	UDreamXRSurfaceComponent();

	/** Null releases the widget, texture, interaction and presentation objects. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void SetWidgetClass(TSubclassOf<UDreamUserWidget> InClass);

	/** Rebuilds the presentation of the current tree. Changing the surface keeps the widget state. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	bool SetSurfaceSettings(const FDreamXRSurfaceSettings& InSettings);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void RequestRedraw();

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	UTextureRenderTarget2D* GetRenderTarget() const { return Target; }

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	UDreamUIRenderTargetGeometrySource* GetGeometry() const { return Geometry; }

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	UDreamUIRenderTargetInteraction* GetInteraction() const { return Interaction; }

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	UStereoLayerComponent* GetStereoLayer() const { return StereoLayer; }

	/** True only once the device has assigned an ID to the visible layer. */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	bool IsUsingStereoLayer() const;

	virtual void ReleaseTree(EDreamTreeReleaseReason InReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|XR")
	TSubclassOf<UDreamUserWidget> WidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|XR")
	FDreamXRSurfaceSettings SurfaceSettings;

	virtual void LoadWidget() override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient, DuplicateTransient, TextExportTransient)
	TObjectPtr<UTextureRenderTarget2D> Target;

	UPROPERTY(Transient, DuplicateTransient, TextExportTransient)
	TObjectPtr<AActor> SurfaceActor;

	UPROPERTY(Transient, DuplicateTransient, TextExportTransient)
	TObjectPtr<UDreamUIRenderTargetGeometrySource> Geometry;

	UPROPERTY(Transient, DuplicateTransient, TextExportTransient)
	TObjectPtr<UDreamUIRenderTargetInteraction> Interaction;

	UPROPERTY(Transient, DuplicateTransient, TextExportTransient)
	TObjectPtr<UDreamXRQuadLayer> StereoLayer;

	bool bLoading = false;
	int32 PendingCopies = 0;
	bool BuildSurface();
	void ReleaseSurface(bool bReleaseTarget = true);
	void SyncPresentation();
};
