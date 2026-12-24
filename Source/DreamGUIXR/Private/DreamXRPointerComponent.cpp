// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamXRPointerComponent.h"

#include "Components/SceneComponent.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Event/DreamEventSystem.h"
#include "Event/DreamUIInputSubsystem.h"
#include "Event/DreamUIInputUser.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Haptics/HapticFeedbackEffect_Base.h"
#include "HeadMountedDisplayTypes.h"
#include "IXRTrackingSystem.h"
#include "MotionControllerComponent.h"

namespace DreamXRPointerLocal
{
	EControllerHand ToHand(EDreamXRPointerHand Hand)
	{
		return Hand == EDreamXRPointerHand::Left ? EControllerHand::Left : EControllerHand::Right;
	}
}

UDreamXRPointerComponent::UDreamXRPointerComponent()
{
	// Motion controllers update in PrePhysics. DreamGUI consumes the results in PostPhysics.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.TickGroup = TG_DuringPhysics;
	RayLength = 1000.0f;
	SetDragThreshold(1.0f);
}

void UDreamXRPointerComponent::ActivateRaycaster()
{
	Super::ActivateRaycaster();
	bRayEnabled = true;
}

void UDreamXRPointerComponent::DeactivateRaycaster()
{
	bRayEnabled = false;
	CancelPointer();
	Super::DeactivateRaycaster();
}

void UDreamXRPointerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bRayEnabled = false;
	CancelPointer();
	Super::EndPlay(EndPlayReason);
}

void UDreamXRPointerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	RefreshPointer();
}

int32 UDreamXRPointerComponent::GetXRPointerID() const
{
	if (PointerID != INDEX_NONE)
	{
		return PointerID;
	}
	if (Mode == EDreamXRPointerMode::Gaze)
	{
		return 2004;
	}
	const int32 Base = Mode == EDreamXRPointerMode::Fingertip ? 2002 : 2000;
	return Base + (Hand == EDreamXRPointerHand::Right ? 1 : 0);
}

void UDreamXRPointerComponent::SetPoseComponent(USceneComponent* InComponent)
{
	if (PoseComponent.Get() != InComponent || PoseComponent.IsStale())
	{
		CancelPointer();
		PoseComponent = InComponent;
	}
}

void UDreamXRPointerComponent::SetTrackingValid(bool bValid)
{
	bTrackingValid = bValid;
	if (!bValid)
	{
		CancelPointer();
	}
}

bool UDreamXRPointerComponent::SamplePose(FVector& OutPosition, FVector& OutDirection)
{
	if (!PoseComponent.IsExplicitlyNull())
	{
		const USceneComponent* Source = PoseComponent.Get();
		if (!Source || !Source->IsRegistered() || Source->GetWorld() != GetWorld())
		{
			return false;
		}
		// A laser or fingertip offset may be a child of a motion controller. Its world transform
		// remains at the last good pose when the controller loses tracking.
		for (const USceneComponent* Parent = Source; Parent; Parent = Parent->GetAttachParent())
		{
			if (const UMotionControllerComponent* Motion = Cast<UMotionControllerComponent>(Parent))
			{
				if (!Motion->IsActive() || !Motion->IsTracked() || Motion->CurrentTrackingStatus != ETrackingStatus::Tracked)
				{
					return false;
				}
				break;
			}
		}
		OutPosition = Source->GetComponentLocation();
		OutDirection = Source->GetForwardVector();
		return true;
	}

	IXRTrackingSystem* XR = GEngine ? GEngine->XRSystem.Get() : nullptr;
	if (!XR || !XR->IsHeadTrackingAllowedForWorld(*GetWorld()))
	{
		return false;
	}
	const EControllerHand Device = DreamXRPointerLocal::ToHand(Hand);
	if (Mode == EDreamXRPointerMode::Controller)
	{
		FXRMotionControllerState Controller;
		XR->GetMotionControllerState(this, EXRSpaceType::UnrealWorldSpace, Device, EXRControllerPoseType::Aim, Controller);
		if (!Controller.bValid || Controller.TrackingStatus != ETrackingStatus::Tracked || !Controller.ControllerRotation.IsNormalized())
		{
			return false;
		}
		OutPosition = Controller.ControllerLocation;
		OutDirection = Controller.ControllerRotation.GetForwardVector();
		return true;
	}
	if (Mode == EDreamXRPointerMode::Fingertip)
	{
		FXRHandTrackingState State;
		XR->GetHandTrackingState(this, EXRSpaceType::UnrealWorldSpace, Device, State);
		constexpr int32 Tip = static_cast<int32>(EHandKeypoint::IndexTip);
		constexpr int32 Distal = static_cast<int32>(EHandKeypoint::IndexDistal);
		if (!State.bValid || State.TrackingStatus != ETrackingStatus::Tracked
			|| !State.HandKeyLocations.IsValidIndex(Tip) || !State.HandKeyLocations.IsValidIndex(Distal))
		{
			return false;
		}
		OutPosition = State.HandKeyLocations[Tip];
		OutDirection = (OutPosition - State.HandKeyLocations[Distal]).GetSafeNormal();
		return true;
	}

	FQuat Rotation;
	FVector Position;
	if (!XR->IsTracking(IXRTrackingSystem::HMDDeviceId)
		|| !XR->GetCurrentPose(IXRTrackingSystem::HMDDeviceId, Rotation, Position) || !Rotation.IsNormalized())
	{
		return false;
	}
	const FTransform ToWorld = XR->GetTrackingToWorldTransform();
	OutPosition = ToWorld.TransformPosition(Position);
	OutDirection = ToWorld.TransformVectorNoScale(Rotation.GetForwardVector());
	return true;
}

bool UDreamXRPointerComponent::IsPointerTracked() const
{
	const UDreamUIInputUser* User = BoundUser.Get();
	const UDreamPointerEventData* Data = BoundPointer.Get();
	return User && Data && !User->IsShutDown() && User->FindPointerEventData(Data->PointerID) == Data;
}

bool UDreamXRPointerComponent::RefreshPointer()
{
	if (bCancelling)
	{
		return false;
	}
	UWorld* World = GetWorld();
	const APawn* Pawn = Cast<APawn>(GetOwner());
	FVector Position, Direction;
	if (!bRayEnabled || !IsRegistered() || !bTrackingValid || !World || !World->IsGameWorld()
		|| World->GetNetMode() == NM_DedicatedServer || (Pawn && !Pawn->IsLocallyControlled())
		|| (World->IsPaused() && GetAffectByGamePause()) || GetXRPointerID() < DreamUIPointerIds::ScriptBase
		|| !SamplePose(Position, Direction) || Position.ContainsNaN() || Direction.ContainsNaN() || !Direction.Normalize())
	{
		CancelPointer();
		return false;
	}

	UDreamUIInputSubsystem* Input = UDreamUIInputSubsystem::Get(this);
	UDreamUIInputUser* User = Input && Input->HasPlayerAt(UserIndex) ? Input->GetOrCreateUser(UserIndex) : nullptr;
	if (!User || !User->GetConfig().bRayEventEnable)
	{
		CancelPointer();
		return false;
	}
	if (!IsPointerTracked() || User != BoundUser.Get() || BoundPointer->PointerID != GetXRPointerID()
		|| Mode != BoundMode || Hand != BoundHand)
	{
		CancelPointer();
		FDreamUIRayTrigger Trigger;
		if (Mode != EDreamXRPointerMode::Controller)
		{
			Trigger.BindUObject(this, &UDreamXRPointerComponent::ReadAutomaticTrigger);
		}
		UDreamPointerEventData* Data = User->AcquireRayPointer(GetXRPointerID(), this, MoveTemp(Trigger));
		if (!Data)
		{
			return false;
		}
		BoundMode = Mode;
		BoundHand = Hand;
		BoundUser = User;
		BoundPointer = Data;
		InputHandle = User->GetInputEvent().AddUObject(this, &UDreamXRPointerComponent::OnInput);
	}
	PosePosition = Position;
	PoseDirection = Direction;
	return true;
}

bool UDreamXRPointerComponent::SetTriggerPressed(bool bPressed)
{
	if (Mode != EDreamXRPointerMode::Controller || !RefreshPointer())
	{
		return false;
	}
	if (bTriggerHeld != bPressed)
	{
		bTriggerHeld = bPressed;
		BoundUser->QueuePointerButton(BoundPointer->PointerID, BoundPointer->PointerPosition, bPressed, EDreamUIMouseButtonType::Left, false);
	}
	return true;
}

bool UDreamXRPointerComponent::Scroll(FVector2D Axis)
{
	if (Axis.ContainsNaN() || !RefreshPointer())
	{
		return false;
	}
	BoundUser->QueuePointerScroll(BoundPointer->PointerID, Axis);
	return true;
}

void UDreamXRPointerComponent::CancelPointer()
{
	if (bCancelling)
	{
		return;
	}
	TGuardValue<bool> Guard(bCancelling, true);
	if (UDreamUIInputUser* User = BoundUser.Get())
	{
		if (IsPointerTracked())
		{
			User->RetirePointer(BoundPointer->PointerID);
		}
		User->GetInputEvent().Remove(InputHandle);
	}
	InputHandle.Reset();
	BoundUser.Reset();
	BoundPointer.Reset();
	bTriggerHeld = false;
	bPhysicalHit = false;
	ResetDwell();
}

float UDreamXRPointerComponent::GetProbeBacktrack() const
{
	return FMath::Max(ProbeDepth, FMath::Max(0.0f, PressDepth) + 0.1f);
}

float UDreamXRPointerComponent::GetRayLength() const
{
	return Mode == EDreamXRPointerMode::Fingertip
		? GetProbeBacktrack() + FMath::Max(HoverDistance, FMath::Max(0.01f, ReleaseDistance) + 0.1f)
		: RayLength;
}

bool UDreamXRPointerComponent::GenerateRay(UDreamPointerEventData* InData, FVector& OutOrigin, FVector& OutDirection,
	FVector& OutEnd, float& OutLength)
{
	if (!InData || InData != BoundPointer.Get() || !IsPointerTracked())
	{
		return false;
	}
	OutDirection = PoseDirection;
	OutOrigin = PosePosition;
	OutLength = GetRayLength();
	if (!FMath::IsFinite(OutLength) || OutLength <= 0.0f)
	{
		return false;
	}
	if (BoundMode == EDreamXRPointerMode::Fingertip)
	{
		OutOrigin -= OutDirection * GetProbeBacktrack();
	}
	OutEnd = OutOrigin + OutDirection * OutLength;
	return true;
}

void UDreamXRPointerComponent::Raycast(UDreamPointerEventData* InData, FVector& OutOrigin, FVector& OutDirection,
	FVector& OutEnd, TArray<FDreamUIHitResult>& OutHits)
{
	// The inherited wildcard id lets us pick a hand automatically. Reject every other pointer
	// before any work, including the world occlusion trace, even when no canvas is present.
	if (InData && InData == BoundPointer.Get())
	{
		Super::Raycast(InData, OutOrigin, OutDirection, OutEnd, OutHits);
		bPhysicalHit = !OutHits.IsEmpty();
		if (bPhysicalHit)
		{
			PhysicalPoint = OutHits[0].Location;
			PhysicalNormal = OutHits[0].Normal;
		}
	}
}

bool UDreamXRPointerComponent::ShouldStartDrag(UDreamPointerEventData* InData)
{
	if (!InData)
	{
		return false;
	}
	if (bHoldToDrag && UDreamEventSystem::GetPointerClockSeconds(this) - InData->PressTime > HoldToDragTime)
	{
		return true;
	}
	// Pushing a finger straight into a button must not start a drag. Measure motion along its face.
	if (FMath::IsNearlyZero(FVector::DotProduct(InData->GetDragRayDirection(), InData->PressWorldNormal)))
	{
		return false;
	}
	return FVector::DistSquared(InData->GetWorldPointInPlane(), InData->PressWorldPoint) > DragThresholdSquare;
}

bool UDreamXRPointerComponent::IsWithinDoubleClickDistance(const UDreamPointerEventData* InData) const
{
	return !InData || FVector::DistSquared(InData->PressWorldPoint, InData->LastClickPressWorldPoint) <= DragThresholdSquare;
}

void UDreamXRPointerComponent::ResetDwell()
{
	DwellTarget.Reset();
	DwellProgress = 0.0f;
	bDwellFired = false;
}

bool UDreamXRPointerComponent::ReadAutomaticTrigger(const UDreamPointerEventData& Data, const FDreamUIHitResultContainer& Hit)
{
	UDreamWidget* Target = Hit.HitResult.Widget.Get();
	if (BoundMode == EDreamXRPointerMode::Fingertip)
	{
		// The dragged visual is deliberately absent from the hit list. Continue contact against
		// the press plane until the finger withdraws, so a drag can pass through empty space.
		if (Data.bIsDragging)
		{
			return FVector::DotProduct(PosePosition - ContactPoint, ContactNormal) > -FMath::Max(0.01f, ReleaseDistance);
		}
		if (!Target || !bPhysicalHit)
		{
			return false;
		}
		const FVector Normal = FVector::DotProduct(PhysicalNormal, PoseDirection) < 0.0 ? -PhysicalNormal : PhysicalNormal;
		const double Depth = FVector::DotProduct(PosePosition - PhysicalPoint, Normal);
		if (Data.bNowIsTriggerPressed)
		{
			return Depth > -FMath::Max(0.01f, ReleaseDistance);
		}
		if (Depth < FMath::Max(0.0f, PressDepth))
		{
			return false;
		}
		ContactPoint = PhysicalPoint;
		ContactNormal = Normal;
		return true;
	}

	if (!Target)
	{
		ResetDwell();
		return false;
	}
	const double Now = UDreamEventSystem::GetPointerClockSeconds(this);
	if (DwellTarget.Get() != Target)
	{
		ResetDwell();
		DwellTarget = Target;
		DwellStart = Now;
	}
	DwellProgress = FMath::Clamp(static_cast<float>(Now - DwellStart) / FMath::Max(0.05f, DwellSeconds), 0.0f, 1.0f);
	if (DwellProgress >= 1.0f && !bDwellFired)
	{
		bDwellFired = true;
		return true;
	}
	return false;
}

bool UDreamXRPointerComponent::GetPointerHit(UDreamWidget*& OutWidget, FVector& OutLocation, FVector& OutNormal) const
{
	OutWidget = nullptr;
	OutLocation = FVector::ZeroVector;
	OutNormal = FVector::ZeroVector;
	if (!IsPointerTracked() || !bPhysicalHit)
	{
		return false;
	}
	OutWidget = BoundPointer->EnterWidget.Get();
	OutLocation = PhysicalPoint;
	OutNormal = PhysicalNormal;
	return true;
}

void UDreamXRPointerComponent::OnInput(UDreamBaseEventData* Data)
{
	if (Data != BoundPointer.Get())
	{
		return;
	}
	UDreamPointerEventData* Pointer = BoundPointer.Get();
	if (PressHaptic && HapticScale > 0.0f && BoundMode != EDreamXRPointerMode::Gaze && IsValid(Pointer->PressWidget)
		&& (Pointer->EventType == EDreamUIPointerEventType::Down || Pointer->EventType == EDreamUIPointerEventType::DoubleClick))
	{
		if (APlayerController* Controller = BoundUser->GetPlayerController())
		{
			Controller->PlayHapticEffect(PressHaptic, DreamXRPointerLocal::ToHand(BoundHand), FMath::Min(1.0f, HapticScale));
		}
	}
	OnPointerEvent.Broadcast(Pointer);
}
