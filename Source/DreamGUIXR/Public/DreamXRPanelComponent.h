// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "DreamXRPanelComponent.generated.h"

UENUM(BlueprintType)
enum class EDreamXRPanelPlacement : uint8
{
	/** Authored world transform. */
	World,
	/** Face the user once on open. Stay put until RecenterPanel. */
	Floating,
	/** Re-anchor only after the user turns past the viewing cone or walks away. */
	SoftFollow,
	/** Continuous pose from a tracked hand or a supplied scene component. */
	Wrist
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDreamXRPanelVisibility, bool, bPresented);

/** A world-space DreamGUI page. Use on a child component of a local pawn or a dedicated panel actor.
 * Physical sizes follow the project's world-to-metres scale. The panel's reading direction is +X. */
UCLASS(ClassGroup = DreamGUI, Blueprintable, meta = (BlueprintSpawnableComponent), DisplayName = "DreamUI XR Panel")
class DREAMGUIXR_API UDreamXRPanelComponent : public UDreamWorldWidgetComponent
{
	GENERATED_BODY()

public:
	UDreamXRPanelComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	EDreamXRPanelPlacement Placement = EDreamXRPanelPlacement::Floating;

	/** Use the tracked head by default. A camera or test rig is also a valid view source. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void SetViewSource(USceneComponent* InView);

	/** Leave unset to read the selected wrist directly from the XR hand tracker. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void SetWristSource(USceneComponent* InWrist);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	bool bRightWrist = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	bool bStartOpen = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "0.05"))
	float DistanceMetres = 1.2f;

	/** Zero preserves the authored scale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "0"))
	float WidthMetres = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "1", ClampMax = "179"))
	float FollowConeDegrees = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "0.01"))
	float FollowSeconds = .25f;

	/** Wrist-local pose adjustment. The translation is in metres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	FTransform WristOffset = FTransform::Identity;

	/** Only present the watch when it is in front of the user with the face turned towards them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR")
	bool bGateWristByFacing = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "0", ClampMax = "89"))
	float WristConeDegrees = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|XR", meta = (ClampMin = "0", ClampMax = "45"))
	float WristHysteresisDegrees = 10.f;

	UPROPERTY(BlueprintAssignable, Category = "DreamGUI|XR")
	FDreamXRPanelVisibility OnPresentationChanged;

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void SetPanelOpen(bool bInOpen);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void RecenterPanel();

	UFUNCTION(BlueprintPure, Category = "DreamGUI|XR")
	bool IsPanelPresented() const { return bPresented; }

	/** Freeze soft-follow during a captured drag. Tracking a wrist is always live. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void HoldPanelPose(bool bInHold) { bHold = bInHold; }

	/** Also usable for deterministic simulation and tracked-component rigs. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|XR")
	void RefreshPanel(float DeltaSeconds);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Present(bool bInPresented);
	bool ReadPose(bool bWrist, FTransform& OutPose);

	TWeakObjectPtr<USceneComponent> ViewSource;
	TWeakObjectPtr<USceneComponent> WristSource;
	TWeakObjectPtr<UDreamWidget> PresentedRoot;
	bool bOpen = false;
	bool bPresented = false;
	bool bAnchored = false;
	bool bHold = false;
	bool bFollowing = false;
	EDreamXRPanelPlacement PreviousPlacement = EDreamXRPanelPlacement::World;
	FTransform TargetPose = FTransform::Identity;
};
