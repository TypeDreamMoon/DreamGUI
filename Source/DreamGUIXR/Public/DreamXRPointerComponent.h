// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Event/DreamWorldSpaceRaycaster.h"
#include "DreamXRPointerComponent.generated.h"

class UDreamUIInputUser;
class UHapticFeedbackEffect_Base;
class USceneComponent;

UENUM(BlueprintType)
enum class EDreamXRPointerMode : uint8
{
	/** An Aim ray. Feed the trigger's two edges from an input action. */
	Controller,
	/** Point from the index finger's distal joint through its tip. Contact drives the trigger. */
	Fingertip,
	/** Look through the HMD's centre. Holding the gaze over one widget presses it once. */
	Gaze
};

UENUM(BlueprintType)
enum class EDreamXRPointerHand : uint8
{
	Left,
	Right
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDreamXRPointerEvent, UDreamPointerEventData*, EventData);

/**
 * One tracked pointer for one local player. Add two to the locally controlled pawn for both hands.
 * Without an override, poses come from UE's XR system. SetPoseComponent can instead supply a controller,
 * a fingertip, an eye tracker or a desktop rig, aiming along the component's world +X.
 * An inherited PointerID of -1 selects 2000/2001 for Aim, 2002/2003 for touch, 2004 for gaze.
 * Supply a unique id >= 1000 for additional pointers. The mouse and touches retain their own raycasters.
 */
UCLASS(ClassGroup = DreamGUI, meta = (BlueprintSpawnableComponent), Blueprintable, BlueprintType)
class DREAMGUIXR_API UDreamXRPointerComponent : public UDreamWorldSpaceRaycaster
{
	GENERATED_BODY()
public:
	UDreamXRPointerComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	EDreamXRPointerMode Mode = EDreamXRPointerMode::Controller;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	EDreamXRPointerHand Hand = EDreamXRPointerHand::Right;

	/** World units in front of the fingertip in which the panel receives hover. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR|Touch", meta = (ClampMin = "0.1"))
	float HoverDistance = 8.0f;

	/** How far the tip must cross the surface to press. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR|Touch", meta = (ClampMin = "0"))
	float PressDepth = 0.15f;

	/** Withdraw this far in front of the surface to release. Separating the two thresholds absorbs jitter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR|Touch", meta = (ClampMin = "0.01"))
	float ReleaseDistance = 0.6f;

	/** How far behind the tip to start the probe, allowing the finger to penetrate the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR|Touch", meta = (ClampMin = "0.1"))
	float ProbeDepth = 5.0f;

	/** Time continuously on one widget. The press releases on the next trace. Look away to rearm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR|Gaze", meta = (ClampMin = "0.05"))
	float DwellSeconds = 0.85f;

	/** Optional vibration on a dispatched widget press, including the second press of a double click. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR|Feedback")
	TObjectPtr<UHapticFeedbackEffect_Base> PressHaptic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR|Feedback", meta = (ClampMin = "0", ClampMax = "1"))
	float HapticScale = 1.0f;

	/** Only events from this pointer, after the target has handled them. Read EventType on EventData. */
	UPROPERTY(BlueprintAssignable, Category = "DreamGUI|XR|Feedback")
	FDreamXRPointerEvent OnPointerEvent;

	/** Override the XR pose. Passing null restores automatic tracking. A destroyed override loses tracking. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void SetPoseComponent(USceneComponent* InComponent);

	/** For an external tracker. False immediately cancels the press, drag and hover. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void SetTrackingValid(bool bValid);

	/** Sample the pose now. Called automatically after controller updates and before DreamGUI input. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	bool RefreshPointer();

	/** Feed Started / Completed from a controller action. Repeating an unchanged value has no effect. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	bool SetTriggerPressed(bool bPressed);

	/** Horizontal and vertical wheel steps. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	bool Scroll(FVector2D Axis);

	/** End a press or drag without clicking or dropping. A tracked pointer may hover again next frame. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void CancelPointer();

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	int32 GetXRPointerID() const;

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	bool IsPointerTracked() const;

	/** Physical hit in world space, plus the resolved widget. A blocking wall has a null widget. */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR|Feedback")
	bool GetPointerHit(UDreamWidget*& OutWidget, FVector& OutLocation, FVector& OutNormal) const;

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR|Feedback")
	float GetDwellProgress() const { return DwellProgress; }

	virtual bool ProvidesDefaultWorldPointer() const override { return false; }
	virtual void ActivateRaycaster() override;
	virtual void DeactivateRaycaster() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual bool GenerateRay(UDreamPointerEventData* InData, FVector& OutOrigin, FVector& OutDirection, FVector& OutEnd, float& OutLength) override;
	virtual void Raycast(UDreamPointerEventData* InData, FVector& OutOrigin, FVector& OutDirection, FVector& OutEnd, TArray<FDreamUIHitResult>& OutHits) override;
	virtual float GetRayLength() const override;
	virtual bool ShouldStartDrag(UDreamPointerEventData* InData) override;
	virtual bool IsWithinDoubleClickDistance(const UDreamPointerEventData* InData) const override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool SamplePose(FVector& OutPosition, FVector& OutDirection);
	bool ReadAutomaticTrigger(const UDreamPointerEventData& Data, const FDreamUIHitResultContainer& Hit);
	void OnInput(UDreamBaseEventData* Data);
	void ResetDwell();
	float GetProbeBacktrack() const;

	TWeakObjectPtr<USceneComponent> PoseComponent;
	TWeakObjectPtr<UDreamUIInputUser> BoundUser;
	TWeakObjectPtr<UDreamPointerEventData> BoundPointer;
	TWeakObjectPtr<UDreamWidget> DwellTarget;
	FDelegateHandle InputHandle;
	EDreamXRPointerMode BoundMode = EDreamXRPointerMode::Controller;
	EDreamXRPointerHand BoundHand = EDreamXRPointerHand::Right;
	FVector PosePosition = FVector::ZeroVector;
	FVector PoseDirection = FVector::ForwardVector;
	// Nested surfaces replace event coordinates with canvas coordinates. The laser and finger
	// still need the physical hit, as does the contact plane captured for the duration of a drag.
	FVector PhysicalPoint = FVector::ZeroVector;
	FVector PhysicalNormal = FVector::ZeroVector;
	FVector ContactPoint = FVector::ZeroVector;
	FVector ContactNormal = FVector::ForwardVector;
	bool bPhysicalHit = false;
	double DwellStart = 0.0;
	float DwellProgress = 0.0f;
	bool bDwellFired = false;
	bool bRayEnabled = false;
	bool bTrackingValid = true;
	bool bTriggerHeld = false;
	bool bCancelling = false;
};
