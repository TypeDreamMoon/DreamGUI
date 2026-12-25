// Copyright 2019-Present LexLiu. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CollisionQueryParams.h"
#include "Core/Components/DreamCanvas.h"
#include "Event/DreamPointerEventData.h"
#include "Engine/HitResult.h"
#include "DreamBaseRaycaster.generated.h"

class UPrimitiveComponent;
class UDreamVisual;

/**
 * Process totals. Sample before and after a workload. A query gathers one root and its
 * child canvases. VisualsTested counts visits to the original candidate predicate.
 * GatherCycles includes index maintenance and sums elapsed cycles across parallel roots.
 */
struct DREAMGUI_API FDreamCanvasRaycastStats
{
	uint64 Queries = 0;
	uint64 Visuals = 0;
	uint64 VisualsTested = 0;
	uint64 Candidates = 0;
	uint64 IndexBuilds = 0;
	uint64 IndexReuses = 0;
	uint64 IndexRefits = 0;
	uint64 FallbackCanvases = 0;
	uint64 GatherCycles = 0;
};

/** 
 * Base interaction component that perform a raycast hit test
 */
UCLASS(Abstract)
class DREAMGUI_API UDreamBaseRaycaster : public UActorComponent
{
	GENERATED_BODY()
	
public:	
	UDreamBaseRaycaster();
	static FDreamCanvasRaycastStats GetCanvasRaycastStats();
protected:
	virtual void BeginPlay()override;
	virtual void Activate(bool bReset = false)override;
	virtual void Deactivate()override;
	virtual void OnUnregister()override;

	friend class FUIBaseRaycasterCustomization;

protected:
	UPROPERTY(EditAnywhere, Category = DreamGUI)
	int UserIndex = 0;
	/**
	 * Link PointerID, limit this raycaster to work on specific pointer. This is useful when multiple pointer interact in same level.
	 * Default is -1, means this raycaster will work on all pointers.
	 */
	UPROPERTY(EditAnywhere, Category = DreamGUI)
		int32 PointerID = INDEX_NONE;
	
	FVector CurrentRayOrigin = FVector::ZeroVector, CurrentRayDirection = FVector(1, 0, 0);
	float CurrentRayLength = 0.0f;
public:
	/** Called by raycaster to get ray */
	virtual bool GenerateRay(UDreamPointerEventData* InPointerEventData, FVector& OutRayOrigin, FVector& OutRayDirection, FVector& OutRayEnd, float& OutRayLength) PURE_VIRTUAL(UDreamGUIBaseRaycaster::GenerateRay, return false;);
	/** Called by InputModule to raycast hit test */
	virtual void Raycast(UDreamPointerEventData* InPointerEventData, FVector& OutRayOrigin, FVector& OutRayDirection, FVector& OutRayEnd, TArray<FDreamUIHitResult>& OutHitResultArray) PURE_VIRTUAL(UDreamGUIBaseRaycaster::Raycast, );
	/** Called by InputModule to decide if current trigger press need to convert to drag */
	virtual bool ShouldStartDrag(UDreamPointerEventData* InPointerEventData) PURE_VIRTUAL(UDreamBaseRaycaster::ShouldStartDrag, return false;);
	/**
	 * Whether this press landed close enough to where the pointer's last click was PRESSED to be the
	 * second press of a double click. Called by the input module at a press that would otherwise
	 * continue a click run (same widget, same button, inside DoubleClickTime).
	 *
	 * Measured the way ShouldStartDrag measures a drag, against the same threshold, and no new knob:
	 * on the desktop the double-click rectangle and the drag threshold are the same few pixels
	 * (Windows' SM_CXDOUBLECLK and SM_CXDRAG both default to 4), and Slate's double click is the
	 * platform's, so a second press that has moved as far as a drag would have is a new press, not a
	 * double click. The default answers yes: a raycaster with no distance of its own to measure adds
	 * no condition, and the double click is decided by the widget, the button and the time alone.
	 */
	virtual bool IsWithinDoubleClickDistance(const UDreamPointerEventData* InPointerEventData) const { return true; }

	UFUNCTION(BlueprintCallable, Category = DreamGUI)virtual void ActivateRaycaster();
	UFUNCTION(BlueprintCallable, Category = DreamGUI)virtual void DeactivateRaycaster();

	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	int GetUserIndex()const{return UserIndex;}

	/**
	 * Which local player this raycaster speaks for -- the same index as that player's event system.
	 *
	 * Authored in the Details panel for a placed raycaster; this setter exists for the ones the screen
	 * subsystem creates, one per local player, which have no author to type it.
	 */
	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	void SetUserIndex(int InUserIndex){ UserIndex = InUserIndex; }

	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	int32 GetPointerID()const { return PointerID; }
	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	virtual bool GetAffectByGamePause()const { return true; }
	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	FVector GetRayOrigin()const { return CurrentRayOrigin; }
	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	FVector GetRayDirection()const { return CurrentRayDirection; }
	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	virtual float GetRayLength()const { return CurrentRayLength; }

	UFUNCTION(BlueprintCallable, Category = DreamGUI)
	void SetPointerID(int32 Value);

	/**
	 * The primitive behind InHit, when InHit is the world hit this raycaster's latest RaycastWorld call
	 * reported; null for any other hit -- a widget's, another raycaster's, or one from an earlier trace.
	 *
	 * A world hit carries no widget, and FDreamUIHitResult has nowhere to say what it struck instead,
	 * so the raycaster that traced it is the one to ask. The input module asks on the frame it traced,
	 * to hand the pointer to the actor behind the hit (see UDreamEventSystem's world-target events).
	 * Recognised by value -- the hit's distance and location, which every copy of it carries unchanged
	 * -- rather than taken on trust, so a hit that merely has no widget (a custom raycaster's, or one
	 * this raycaster has traced over since) is never mistaken for it.
	 */
	UPrimitiveComponent* GetWorldHitComponent(const FDreamUIHitResult& InHit) const;
protected:
	void RaycastUI(UDreamPointerEventData* InPointerEventData, UDreamCanvas* InRootCanvas, FVector& OutRayOrigin, FVector& OutRayDirection, FVector& OutRayEnd, TArray<FDreamUIHitResult>& OutHitResultArray);
	/**
	 * RaycastUI along a ray already made (GenerateRay, and recorded as this raycaster's current one): for a caller that
	 * tests many canvases against one pointer, which would otherwise ask the player's view for the same ray per canvas.
	 */
	void RaycastUIAlongRay(UDreamCanvas* InRootCanvas, const FVector& InRayOrigin, const FVector& InRayEnd, TArray<FDreamUIHitResult>& OutHitResultArray);
	/**
	 * RaycastUIAlongRay's first half: the visuals of InRootCanvas's tree the ray could hit, in the order it walks them, by
	 * the tests that read nothing but a visual and its widget -- raycastable, hit-test visible, a raycast target, and a ray
	 * that reaches the widget's rect. Any thread, one tree per thread, once PrepareRaycastTree has run for each: what it
	 * composes and resolves is the tree's own.
	 */
	static void GatherRaycastCandidates(UDreamCanvas* InRootCanvas, const FVector& InRayOrigin, const FVector& InRayEnd, TArray<UDreamVisual*>& OutCandidates);
	/**
	 * On the game thread, before GatherRaycastCandidates runs for InRootCanvas anywhere else: the canvas's widget, and the
	 * widgets above it that other trees may share, composed and resolved. For a canvas whose widget has no parent -- nothing
	 * above it for another tree to share -- on the thread that then gathers from it, as well.
	 */
	static void PrepareRaycastTree(UDreamCanvas* InRootCanvas);
	/** RaycastUIAlongRay's second half, on the game thread: the candidates' exact tests, and the hits sorted as they are drawn. */
	static void RaycastCandidates(TArrayView<UDreamVisual* const> InCandidates, const FVector& InRayOrigin, const FVector& InRayEnd, TArray<FDreamUIHitResult>& OutHitResultArray);
	/**
	 * Trace the world along this raycaster's ray and report what is in the way.
	 *
	 * At most one result, and it has no Widget -- a world primitive is not one. It is an occluder: the
	 * input module sorts all hits by distance, so a world hit in front of a world-space panel takes the
	 * pointer away from it. And it is a target: the actor behind it is told about the pointer through the
	 * same pointer interfaces a widget's behaviours implement (GetWorldHitComponent says which primitive
	 * it was), which is how a render-target surface receives its pointer. A wall implements none of
	 * them, and for a wall nothing changes. One result, because what blocks a pointer is the nearest
	 * blocking hit; overlap-only volumes are not walls and a multi trace would report them as if they
	 * were.
	 */
	void RaycastWorld(UDreamPointerEventData* InPointerEventData, bool InRequireFaceIndex, ETraceTypeQuery InTraceChannel, FVector& OutRayOrigin, FVector& OutRayDirection, FVector& OutRayEnd, TArray<FDreamUIHitResult>& OutHitResultArray);

	/** Trace an already generated segment. Tracing a second device sample could pick a different pose than the UI ray. */
	void RaycastWorldAlongRay(bool InRequireFaceIndex, ETraceTypeQuery InTraceChannel, const FVector& InRayOrigin, const FVector& InRayEnd, TArray<FDreamUIHitResult>& OutHitResultArray);

	/** The latest RaycastWorld call's hit, kept for GetWorldHitComponent: what it struck, and how to recognise it. */
	TWeakObjectPtr<UPrimitiveComponent> LastWorldHitComponent;
	float LastWorldHitDistance = 0.0f;
	FVector LastWorldHitLocation = FVector::ZeroVector;
};
