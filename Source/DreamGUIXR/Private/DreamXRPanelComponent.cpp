// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamXRPanelComponent.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HeadMountedDisplayTypes.h"
#include "IXRTrackingSystem.h"
#include "MotionControllerComponent.h"

UDreamXRPanelComponent::UDreamXRPanelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	// Update the watch and the tracked hand before DreamGUI dispatches input in PostPhysics.
	PrimaryComponentTick.TickGroup = TG_DuringPhysics;
}

void UDreamXRPanelComponent::BeginPlay()
{
	Super::BeginPlay();
	SetPanelOpen(bStartOpen);
}

void UDreamXRPanelComponent::SetViewSource(USceneComponent* InView)
{
	if (InView == this || (InView && InView->IsAttachedTo(this))) return;
	ViewSource = InView;
	RecenterPanel();
}

void UDreamXRPanelComponent::SetWristSource(USceneComponent* InWrist)
{
	if (InWrist == this || (InWrist && InWrist->IsAttachedTo(this))) return;
	WristSource = InWrist;
	if (Placement == EDreamXRPanelPlacement::Wrist) RecenterPanel();
}

void UDreamXRPanelComponent::SetPanelOpen(bool bInOpen)
{
	bOpen = bInOpen;
	SetComponentTickEnabled(bOpen);
	RecenterPanel();
}

void UDreamXRPanelComponent::RecenterPanel()
{
	bAnchored = bFollowing = false;
	RefreshPanel(0);
}

void UDreamXRPanelComponent::Present(bool bInPresented)
{
	UDreamWidget* Page = GetLoadedWidget();
	const bool bChanged = bPresented != bInPresented;
	if (!bChanged && PresentedRoot.Get() == Page) return;
	bPresented = bInPresented;
	PresentedRoot = Page;
	if (IsValid(Page))
	{
		Page->SetShown(bPresented);
		if (IsValid(Page) && Page == GetLoadedWidget()) Page->SetWidgetActive(bPresented);
	}
	if (bChanged) OnPresentationChanged.Broadcast(bPresented);
}

bool UDreamXRPanelComponent::ReadPose(bool bWrist, FTransform& OutPose)
{
	const TWeakObjectPtr<USceneComponent>& Source = bWrist ? WristSource : ViewSource;
	if (!Source.IsExplicitlyNull())
	{
		USceneComponent* Node = Source.Get();
		if (!Node || Node->GetWorld() != GetWorld()) return false;
		for (const USceneComponent* Parent = Node; Parent; Parent = Parent->GetAttachParent())
		{
			if (const UMotionControllerComponent* Tracked = Cast<UMotionControllerComponent>(Parent))
			{
				if (!Tracked->IsActive() || !Tracked->IsTracked() || Tracked->CurrentTrackingStatus != ETrackingStatus::Tracked) return false;
			}
		}
		OutPose = Node->GetComponentTransform();
		OutPose.SetScale3D(FVector::OneVector);
		return OutPose.IsValid();
	}
	IXRTrackingSystem* XR = GEngine ? GEngine->XRSystem.Get() : nullptr;
	if (!XR || !GetWorld() || !XR->IsHeadTrackingAllowedForWorld(*GetWorld())) return false;
	if (bWrist)
	{
		FXRHandTrackingState State;
		XR->GetHandTrackingState(this, EXRSpaceType::UnrealWorldSpace,
			bRightWrist ? EControllerHand::Right : EControllerHand::Left, State);
		constexpr int32 Joint = static_cast<int32>(EHandKeypoint::Wrist);
		if (!State.bValid || State.TrackingStatus != ETrackingStatus::Tracked ||
			!State.HandKeyLocations.IsValidIndex(Joint) || !State.HandKeyRotations.IsValidIndex(Joint)
			|| !State.HandKeyRotations[Joint].IsNormalized()) return false;
		OutPose = FTransform(State.HandKeyRotations[Joint], State.HandKeyLocations[Joint]);
	}
	else
	{
		FQuat Orientation;
		FVector Position;
		if (!XR->IsTracking(IXRTrackingSystem::HMDDeviceId)
			|| !XR->GetCurrentPose(IXRTrackingSystem::HMDDeviceId, Orientation, Position)
			|| !Orientation.IsNormalized()) return false;
		OutPose = FTransform(Orientation, Position) * XR->GetTrackingToWorldTransform();
	}
	return OutPose.IsValid();
}

void UDreamXRPanelComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	RefreshPanel(DeltaTime);
}

void UDreamXRPanelComponent::RefreshPanel(float DeltaSeconds)
{
	if (!bOpen || !GetWorld()) { Present(false); return; }
	if (PreviousPlacement != Placement)
	{
		PreviousPlacement = Placement;
		bAnchored = bFollowing = false;
	}
	const double Metre = GetWorld()->GetWorldSettings()->WorldToMeters;
	const double DesignWidth = GetDrawSize().X;
	if (WidthMetres > 0 && DesignWidth > UE_SMALL_NUMBER)
	{
		const FVector DesiredScale(WidthMetres * Metre / DesignWidth);
		if (!GetComponentScale().Equals(DesiredScale)) SetWorldScale3D(DesiredScale);
	}

	if (Placement == EDreamXRPanelPlacement::World) { Present(true); return; }
	if (Placement == EDreamXRPanelPlacement::Floating && bAnchored)
	{
		// Restore the world anchor even when the component's owning pawn is moving.
		SetWorldLocationAndRotation(TargetPose.GetLocation(), TargetPose.GetRotation());
		Present(true);
		return;
	}
	FTransform View;
	if (!ReadPose(false, View)) { Present(false); return; }
	const FVector Eye = View.GetLocation();
	const FVector Look = View.GetRotation().GetForwardVector();
	if (Placement == EDreamXRPanelPlacement::Wrist)
	{
		FTransform Wrist;
		if (!ReadPose(true, Wrist) || !WristOffset.IsValid()) { Present(false); return; }
		const FQuat Orientation = Wrist.GetRotation() * WristOffset.GetRotation();
		const FVector Centre = Wrist.TransformPositionNoScale(WristOffset.GetLocation() * Metre);
		const FVector Sight = (Centre - Eye).GetSafeNormal();
		const float Angle = FMath::Clamp(WristConeDegrees + (bPresented ? WristHysteresisDegrees : 0.f), 0.f, 89.f);
		const double Threshold = FMath::Cos(FMath::DegreesToRadians(double(Angle)));
		const bool bFacing = (Look | Sight) >= Threshold && (Orientation.GetForwardVector() | Sight) >= Threshold;
		SetWorldLocationAndRotation(Centre, Orientation);
		Present(!bGateWristByFacing || bFacing);
		return;
	}

	const double Range = FMath::Max(0.05, double(DistanceMetres)) * Metre;
	const FVector Desired = Eye + Look * Range;
	const FVector Relative = TargetPose.GetLocation() - Eye;
	const bool bOutside = (Relative.GetSafeNormal() | Look) < FMath::Cos(FMath::DegreesToRadians(double(FollowConeDegrees)))
		|| Relative.Size() > Range * 1.6 || Relative.Size() < Range * .5;
	if (!bAnchored || (!bHold && !bFollowing && bOutside))
	{
		// Sample once when entering a move. Following every head jitter feels like a HUD.
		TargetPose = FTransform(Look.Rotation(), Desired);
		bFollowing = bAnchored;
		bAnchored = true;
	}

	FVector Centre = TargetPose.GetLocation();
	FQuat Orientation = TargetPose.GetRotation();
	if (bFollowing)
	{
		const double Alpha = bHold ? 0.0 : 1.0 - FMath::Exp(-FMath::Max(0.0, double(DeltaSeconds)) * 4.6 / FMath::Max(.01, double(FollowSeconds)));
		Centre = FMath::Lerp(GetComponentLocation(), Centre, Alpha);
		Orientation = FQuat::Slerp(GetComponentQuat(), Orientation, Alpha);
		if (Centre.Equals(TargetPose.GetLocation(), .001 * Metre) && Orientation.Equals(TargetPose.GetRotation(), .001))
			bFollowing = false;
	}
	SetWorldLocationAndRotation(Centre, Orientation);
	Present(true);
}
