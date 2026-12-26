// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DreamUIClipMask.h"
#include "DreamSpring.h"
#include "DreamMotion.generated.h"

class UDreamWidget;
class UMaterialInstanceDynamic;
class APlayerController;
struct FDreamMotionState;

/**
 * A reusable clock for a page or list. Keep the returned object while pairing captures with plays.
 * Running automatic tracks share one DreamTween update and the clock widget's pause and dilation policy.
 * Layout, stagger and spring share the render offset channel. A new writer replaces the old one.
 */
UCLASS(BlueprintType, Transient)
class DREAMGUI_API UDreamMotion : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion", meta = (DisplayName = "Create Dream Motion"))
	static UDreamMotion* Create(UDreamWidget* ClockWidget, bool bAutoTick = true);

	/** Drive a manual clock, e.g. for scrubbing previews forward without a game world. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	void Advance(float DeltaSeconds);

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Motion")
	bool IsRunning() const;

	/** Cancel a widget's tracks, including a flight that uses it as either endpoint. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	void Cancel(UDreamWidget* Widget);

	/** Release all temporary overrides, stop the clock and discard unused captures. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	void CancelAll();

	/** Move to an absolute render offset. Calling again changes the goal and preserves both component velocities. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	bool SpringOffset(UDreamWidget* Widget, FVector2D Target, const FDreamSpringParams& Spring);

	UFUNCTION(BlueprintPure, Category = "DreamGUI|Motion")
	FVector2D GetSpringVelocity(UDreamWidget* Widget) const;

	/** Snapshot the drawn rects of active direct children by WidgetGuid. Clears the previous capture set. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion|Layout")
	int32 CaptureChildren(UDreamWidget* Panel);

	/** After arranging, play back matching children in their new sibling order. Seconds per stagger step. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion|Layout")
	int32 PlayChildren(UDreamWidget* Panel, float Duration = 0.28f, float Stagger = 0.0f);

	/** For a virtual list use the stable inventory ID, never a pool slot or display index. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion|Layout")
	bool CaptureItem(FName ItemKey, UDreamWidget* Widget);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion|Layout")
	bool PlayItem(FName ItemKey, UDreamWidget* Widget, float Duration = 0.28f, float Delay = 0.0f);

	/** Object identity alternative to CaptureItem. Snapshots do not retain the models or their old rows. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion|Layout")
	bool CaptureModel(UObject* Item, UDreamWidget* Row);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion|Layout")
	bool PlayModel(UObject* Item, UDreamWidget* Row, float Duration = 0.28f, float Delay = 0.0f);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion|Layout")
	void ClearCaptures();

	/** Fade and translate active direct children from a relative offset to their authored poses. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	int32 StaggerIn(UDreamWidget* Panel, FVector2D Offset, float Duration = 0.3f, float Stagger = 0.04f);

	/** Project all four corners. World-space widgets use Player or their owning player. */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|Motion")
	static bool ProjectBounds(UDreamWidget* Widget, FVector2D& MinPixel, FVector2D& MaxPixel, APlayerController* Player = nullptr);

	/**
	 * Fly a separate screen overlay widget between screen or world endpoints. Keep Proxy active but initially
	 * hidden, outside both pages. Their authored visibility, opacity and the proxy pose are restored on exit.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	bool SharedElement(UDreamWidget* From, UDreamWidget* To, UDreamWidget* Proxy, float Duration = 0.35f,
		APlayerController* Player = nullptr);

	/** Reveal the subtree with a temporary procedural mask, preserving the widget's authored clip. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	bool Reveal(UDreamWidget* Widget, EDreamClipMaskPattern Pattern, float Duration = 0.35f, float Softness = 0.03f, float Delay = 0.0f);

	/** Animate a named parameter on the widget's dynamic material. Completion leaves the goal, cancellation restores the start. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	bool MaterialScalar(UDreamWidget* Widget, UMaterialInstanceDynamic* Material, FName Parameter, float Target,
		float Duration = 0.3f, float Delay = 0.0f);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	bool MaterialVector(UDreamWidget* Widget, UMaterialInstanceDynamic* Material, FName Parameter, FLinearColor Target,
		float Duration = 0.3f, float Delay = 0.0f);

	/** Call before reassigning a custom pool slot. Explicit item captures survive and can move to a different slot. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Motion")
	static void Recycle(UDreamWidget* Row);

	/** Called by the widget lifecycle while the tree is still intact. */
	static void UnregisterWidget(UDreamWidget* Widget);

private:
	TSharedPtr<FDreamMotionState> State;
};
