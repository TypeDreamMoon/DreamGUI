// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.
// Feature proposal: a screen-space counterpart to UDreamWorldWidgetComponent, so a
// "marker follows its target" (world point projected onto the screen) needs no
// hand-written Actor + Tick projection code.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamScreenWidgetComponent.generated.h"

class UDreamUserWidget;
class UDreamWidget;

/**
 * Screen-space widget presenter: hosts a DreamUI widget that lives on the screen and
 * follows this component's world location every frame (the classic "marker over a
 * target" / nameplate behaviour shown at 00:36 of the DreamGUI showcase video).
 *
 * This is the screen-space sibling of UDreamWorldWidgetComponent. The two differ on
 * purpose, not on API surface:
 *   - UDreamWorldWidgetComponent draws INTO the world (a panel in centimetres, drawn
 *     by a world renderer, reached by a trace channel).
 *   - UDreamScreenWidgetComponent draws ON the screen (a widget added to the screen
 *     root via AddWidgetOfClassToScreen), and each frame projects the component's
 *     world location into that widget's anchored position so it visually tracks the
 *     target while staying screen-sized and camera-facing.
 *
 * Lifecycle is delegated to the screen subsystem: BeginPlay creates the page, EndPlay
 * removes it. No IDreamWidgetTreeHost / tree-outer bookkeeping is involved, because
 * the tree belongs to the screen root, not to this component.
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

	/** The hierarchy class presented on the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen Widget")
	TSubclassOf<UDreamUserWidget> WidgetClass;

	/** Draw order among screen pages; mirrors AddWidgetOfClassToScreen's SortOrder. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen Widget")
	int32 SortOrder = 0;

	/** When true (default) the widget's anchored position is refreshed each frame from the component's world location. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen Widget")
	bool bFollowTarget = true;

	/** When true, a target behind the camera / off the canvas collapses the widget instead of leaving a stale marker. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen Widget")
	bool bHideWhenProjectionFails = true;

	/** Which local player's camera defines the projection (0 = first local player). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen Widget")
	int32 PlayerIndex = 0;

	/** The created screen page, valid between BeginPlay and EndPlay. */
	UPROPERTY(BlueprintReadOnly, Category = "Screen Widget")
	TObjectPtr<UDreamWidget> LoadedWidget;

	/** Recompute the anchored position once. Tick calls this; expose it for manual refreshes. */
	UFUNCTION(BlueprintCallable, Category = "Screen Widget")
	void RefreshScreenPosition();

	/** Convenience accessor for the live page. */
	UFUNCTION(BlueprintPure, Category = "Screen Widget")
	UDreamWidget* GetLoadedWidget() const { return LoadedWidget.Get(); }
};
