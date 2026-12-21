// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamScreenWidgetComponent.generated.h"

class UDreamUserWidget;
class UDreamWidget;
class UDreamCanvas;
class APlayerController;

/**
 * Screen-space marker presenter: hosts a DreamUI hierarchy on the screen that tracks a world
 * position every frame -- the "marker over a target" / nameplate pattern (showcase video 00:36).
 *
 * Where the sibling UDreamWorldWidgetComponent draws INTO the world (a panel measured in
 * centimetres, drawn by a world renderer, hit by a trace channel), this component draws ON the
 * screen. It creates its hierarchy under the shared screen root with AddWidgetOfClassToScreen,
 * then each frame projects GetComponentLocation() through the root canvas's
 * ProjectWorldToAnchoredPosition and writes the result with SetAnchoredPosition. The widget keeps
 * a fixed screen size and always faces the camera regardless of distance -- exactly what a marker,
 * a nameplate or a waypoint indicator needs.
 *
 * Lifecycle is owned by the screen subsystem: BeginPlay creates the page, EndPlay removes it via
 * RemoveFromViewport. No IDreamWidgetTreeHost / tree-outer bookkeeping is involved, because the
 * tree belongs to the screen root, not to this component.
 *
 * ViewModel binding: the marker's own world position is the natural "target" for any data binding
 * the hierarchy declares (e.g. a distance readout). If WidgetClass declares a viewmodel entry
 * named ViewModelName with a SetTarget(SceneComponent) function -- as the ScreenSpaceIndicator
 * example's VM_IndicatorTarget does -- this component hands itself to it once on BeginPlay. That
 * is what keeps a distance text bound through a viewmodel from ever reading an unset target.
 * The binding is best-effort and reflection-based, so a hierarchy with no such viewmodel or
 * function simply skips it and keeps working as a plain marker.
 */
UCLASS(ClassGroup = (DreamGUI), Blueprintable, meta = (BlueprintSpawnableComponent), DisplayName = "DreamUI Screen Widget")
class DREAMGUI_API UDreamScreenWidgetComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamScreenWidgetComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// --- Hierarchy ---------------------------------------------------------------

	/** The DreamUI hierarchy class to present on the screen. Changing it only takes effect on a rebuild. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen")
	TSubclassOf<UDreamUserWidget> WidgetClass;

	/** Draw order among screen pages; mirrors AddWidgetOfClassToScreen's SortOrder. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen")
	int32 SortOrder = 0;

	// --- Tracking ----------------------------------------------------------------

	/** When true (default) the anchored position is refreshed every frame from the component's world location. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Tracking")
	bool bFollowTarget = true;

	/** Collapse the widget when the target is behind the camera or outside the canvas, instead of leaving a stale marker at the edge. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Tracking")
	bool bHideWhenProjectionFails = true;

	/** Which local player's camera defines the projection (0 = first local player). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Tracking")
	int32 PlayerIndex = 0;

	// --- Data binding ------------------------------------------------------------

	/**
	 * Name of the viewmodel entry on WidgetClass that should receive this component as its target.
	 * The component calls SetTarget(SceneComponent) on it once on BeginPlay, if present. Leave as
	 * "TargetVM" for the ScreenSpaceIndicator example; set to None to disable the binding.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Data Binding")
	FName ViewModelName = TEXT("TargetVM");

	/**
	 * Name of the function called on that viewmodel to hand it this component. Matches the
	 * VM_IndicatorTarget.SetTarget(SceneComponent) helper; set to None to disable the call.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Data Binding")
	FName TargetSetterFunctionName = TEXT("SetTarget");

	// --- Runtime -----------------------------------------------------------------

	/** The created screen page, valid between BeginPlay and EndPlay. */
	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI|Screen|Runtime")
	TObjectPtr<UDreamWidget> LoadedWidget;

	// --- API ---------------------------------------------------------------------

	/** Recompute the anchored position once. Tick calls this; exposed for manual refreshes. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Screen")
	void RefreshScreenPosition();

	/** Convenience accessor for the live page. */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|Screen")
	UDreamWidget* GetLoadedWidget() const { return LoadedWidget.Get(); }

private:
	/**
	 * Best-effort: hand this component to the hierarchy's viewmodel so bindings that read a target
	 * (e.g. a distance readout) never see an unset value. Reflection keeps this decoupled from any
	 * concrete VM class; a missing entry/function is skipped without error.
	 */
	void BindTargetToViewModel();
};
