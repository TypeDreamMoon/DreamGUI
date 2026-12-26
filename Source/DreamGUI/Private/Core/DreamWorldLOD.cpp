// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/DreamWorldLOD.h"

#include "Core/DreamUIInputServices.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Core/DreamWorldWidgetUserWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "SceneView.h"
#include "StereoRendering.h"

namespace DreamWorldLODLocal
{
	// An incomplete view family cannot prove that a panel is invisible. In particular never replace
	// a missing second eye with the desktop mirror's mono projection.
	static bool GatherViews(UWorld* World, TArray<FDreamWorldLODView, TInlineAllocator<4>>& OutViews)
	{
		const UGameInstance* Game = World->GetGameInstance();
		if (!Game || !GEngine)return false;
		for (const ULocalPlayer* Player : Game->GetLocalPlayers())
		{
			if (!IsValid(Player) || !Player->ViewportClient || !Player->ViewportClient->Viewport)return false;
			FViewport* Viewport = Player->ViewportClient->Viewport;
			const bool bStereo = GEngine->IsStereoscopic3D(Viewport);
			if (bStereo && (!GEngine->StereoRenderingDevice.IsValid() || !GEngine->IsStereoscopic3D()))return false;
			const int32 Count = bStereo ? GEngine->StereoRenderingDevice->GetDesiredNumberOfViews(true) : 1;
			if (bStereo && Count < 2)return false;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FSceneViewProjectionData Projection;
				if (!Player->GetProjectionData(Viewport, Projection, bStereo ? Index : INDEX_NONE)
					|| !Projection.IsValidViewRectangle() || !Projection.IsPerspectiveProjection()
					|| Projection.ViewOrigin.ContainsNaN())return false;
				const FMatrix ViewProjection = Projection.ComputeViewProjectionMatrix();
				if (ViewProjection.ContainsNaN())return false;
				FDreamWorldLODView& View = OutViews.AddDefaulted_GetRef();
				View.Origin = Projection.ViewOrigin;
				GetViewFrustumBounds(View.Frustum, ViewProjection, false, false);
				if (View.Frustum.Planes.Num() < 4)return false;
			}
		}
		return !OutViews.IsEmpty();
	}

	static EDreamWorldLOD Evaluate(const FDreamWorldLODSettings& Settings, EDreamWorldLOD Previous,
		const UDreamWidget* Root, TConstArrayView<FDreamWorldLODView> Views)
	{
		FVector Center;
		double Radius;
		if (Views.IsEmpty() || !Root->GetWorldRectBoundingSphere(Center, Radius) || Center.ContainsNaN()
			|| !FMath::IsFinite(Radius) || Radius <= 0.0)return EDreamWorldLOD::Full;

		Radius += FMath::Max(0.0f, Settings.BoundsPadding);
		// For a shared world surface, the closest eye that can see it also sees the largest angular
		// diameter. A player behind the panel but facing away cannot demote another player's panel.
		double DistanceSquared = TNumericLimits<double>::Max();
		for (const FDreamWorldLODView& View : Views)
		{
			if (!Settings.bSleepOutsideView || View.Frustum.IntersectSphere(Center, static_cast<float>(Radius)))
			{
				DistanceSquared = FMath::Min(DistanceSquared, FVector::DistSquared(Center, View.Origin));
			}
		}
		if (DistanceSquared == TNumericLimits<double>::Max())return EDreamWorldLOD::Sleeping;
		const double Distance = FMath::Sqrt(DistanceSquared);
		if (Distance <= Radius)return EDreamWorldLOD::Full;
		const double Diameter = 2.0 * FMath::RadiansToDegrees(FMath::Asin(Radius / Distance));
		const double Hysteresis = FMath::Clamp(Settings.Hysteresis, 0.0f, 0.5f);
		auto Below = [Distance, Radius, Diameter, Hysteresis](float DistanceLimit, float Degrees, bool bRetain)
		{
			const double Band = bRetain ? Hysteresis : 0.0;
			return (DistanceLimit > 0.0f && Distance - Radius > DistanceLimit * (1.0 - Band))
				|| (Degrees > 0.0f && Diameter < FMath::Min(180.0, Degrees * (1.0 + Band)));
		};
		if (Below(Settings.SleepDistance, Settings.SleepBelowDegrees, Previous == EDreamWorldLOD::Sleeping))
		{
			return EDreamWorldLOD::Sleeping;
		}
		if (Below(Settings.ReducedDistance, Settings.ReducedBelowDegrees, Previous != EDreamWorldLOD::Full))
		{
			return EDreamWorldLOD::Reduced;
		}
		return EDreamWorldLOD::Full;
	}
}

bool UDreamWorldLODSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

void UDreamWorldLODSubsystem::SetManaged(UDreamWorldWidgetComponent* Panel, bool bManaged)
{
	if (bManaged)Panels.Add(Panel);
	else Panels.Remove(Panel);
}

void UDreamWorldLODSubsystem::GetLocalViews(UWorld* World, TArray<FDreamWorldLODView, TInlineAllocator<4>>& OutViews)
{
	OutViews.Reset();
	if (World && !DreamWorldLODLocal::GatherViews(World, OutViews))OutViews.Reset();
}

void UDreamWorldLODSubsystem::UpdateBeforeBindings(float DeltaSeconds)
{
	if (bUpdating)return;
	Stats = {};
	if (Panels.IsEmpty())return;
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_WorldLOD);
	TGuardValue<bool> Updating(bUpdating, true);
	TArray<FDreamWorldLODView, TInlineAllocator<4>> Views;
#if WITH_DEV_AUTOMATION_TESTS
	if (TestViews.IsSet())Views.Append(TestViews.GetValue());
	else
#endif
	GetLocalViews(GetWorld(), Views);
	Stats.Views = Views.Num();
	InteractionRoots.Reset();
	if (const UDreamUIInputServices* Input = UDreamUIInputServices::Get(this))
	{
		Input->GatherInteractionRoots(InteractionRoots);
	}

	// User callbacks may reload a tree or add and remove panels. Visit a snapshot and resolve at use.
	Snapshot.Reset(Panels.Num());
	for (const TWeakObjectPtr<UDreamWorldWidgetComponent>& Panel : Panels)Snapshot.Add(Panel);
	for (const TWeakObjectPtr<UDreamWorldWidgetComponent>& Weak : Snapshot)
	{
		UDreamWorldWidgetComponent* Panel = Weak.Get();
		if (!Panel || !Panel->WorldLODSettings.bEnabled || !Panel->GetLoadedWidget() || Panel->GetWorld() != GetWorld())
		{
			Panels.Remove(Weak);
			continue;
		}
		Panel->UpdateLOD(Views, FMath::Max(0.0f, DeltaSeconds), InteractionRoots.Contains(Panel->GetLoadedWidget()), Stats);
	}
	InteractionRoots.Reset();
}

bool UDreamWorldLODSubsystem::ShouldPoll(const UDreamUserWidget* Widget)
{
	const auto* Panel = Cast<UDreamWorldWidgetComponent>(Widget->GetAttachedRootSceneComponent());
	if (Panel && !Panel->bPollContent && Panel->GetLoadedWidget() == Widget->GetRootWidgetInHierarchy())
	{
		++Stats.SkippedPolls;
		return false;
	}
	return true;
}

void UDreamWorldWidgetComponent::UpdateLODRegistration()
{
	if (UWorld* World = GetWorld())
	{
		if (UDreamWorldLODSubsystem* System = World->GetSubsystem<UDreamWorldLODSubsystem>())
		{
			System->SetManaged(this, WorldLODSettings.bEnabled && LoadedWidget.IsValid());
		}
	}
}

void UDreamWorldWidgetComponent::SetWorldLODSettings(const FDreamWorldLODSettings& InSettings)
{
	WorldLODSettings = InSettings;
	UpdateLODRegistration();
	SleepCandidateTime = ContentElapsed = 0.0f;
	bPollContent = true;
	if (!WorldLODSettings.bEnabled)
	{
		bRefreshRequested = false;
		ApplyLOD(EDreamWorldLOD::Full);
	}
}

void UDreamWorldWidgetComponent::SetWorldInteractionPriority(bool bInPriority)
{
	bInteractionPriority = bInPriority;
	if (bInteractionPriority && WorldLODSettings.bEnabled)
	{
		SleepCandidateTime = 0.0f;
		bPollContent = true;
		ApplyLOD(EDreamWorldLOD::Full);
	}
}

void UDreamWorldWidgetComponent::RequestWorldContentRefresh()
{
	bRefreshRequested = WorldLODSettings.bEnabled;
}

void UDreamWorldWidgetComponent::UpdateLOD(TConstArrayView<FDreamWorldLODView> Views, float DeltaSeconds,
	bool bInteracting, FDreamWorldLODStats& Stats)
{
	UDreamWidget* Root = LoadedWidget.Get();
	const bool bPriority = bInteracting || bInteractionPriority;
	if (bPriority)++Stats.InteractionPriority;
	const bool bForceRefresh = bRefreshRequested;
	bRefreshRequested = false;
	EDreamWorldLOD Target = bPriority || bForceRefresh ? EDreamWorldLOD::Full
		: DreamWorldLODLocal::Evaluate(WorldLODSettings, CurrentLOD, Root, Views);
	if (Target == EDreamWorldLOD::Sleeping && CurrentLOD != EDreamWorldLOD::Sleeping)
	{
		SleepCandidateTime += DeltaSeconds;
		if (SleepCandidateTime < WorldLODSettings.SleepDelay)Target = CurrentLOD;
	}
	else
	{
		SleepCandidateTime = 0.0f;
	}

	const bool bChanged = Target != CurrentLOD;
	if (bChanged)++Stats.Transitions;
	// No catch-up loop or giant elapsed delta on wake. A summary still gets a fresh value on entry.
	ContentElapsed = Target == EDreamWorldLOD::Sleeping ? 0.0f : ContentElapsed + DeltaSeconds;
	bPollContent = Target == EDreamWorldLOD::Full || (Target == EDreamWorldLOD::Reduced
		&& (bChanged || ContentElapsed >= WorldLODSettings.ReducedRefreshInterval));
	ApplyLOD(Target);
	if (!IsValid(this) || LoadedWidget.Get() != Root || !WorldLODSettings.bEnabled)return;
	switch (CurrentLOD)
	{
	case EDreamWorldLOD::Full: ++Stats.Full; break;
	case EDreamWorldLOD::Reduced: ++Stats.Reduced; break;
	case EDreamWorldLOD::Sleeping: ++Stats.Sleeping; break;
	}
	if (bPollContent)
	{
		++Stats.ContentRefreshes;
		const float Elapsed = ContentElapsed;
		ContentElapsed = 0.0f;
		if (OnWorldContentRefresh.IsBound())OnWorldContentRefresh.Broadcast(CurrentLOD, Elapsed);
	}
}

void UDreamWorldWidgetComponent::ApplyLOD(EDreamWorldLOD NewLOD)
{
	if (CurrentLOD == NewLOD)return;
	const EDreamWorldLOD Previous = CurrentLOD;
	CurrentLOD = NewLOD;
	UDreamWidget* Root = LoadedWidget.Get();
	if (!Root)return;
	if (Previous == EDreamWorldLOD::Sleeping || NewLOD == EDreamWorldLOD::Sleeping)
	{
		// The host owns layout suppression on this parentless root. The author's Visibility, active
		// state, sequence overrides and the live transform attachment are independent.
		Root->SetLayoutVisibilitySuppressed(NewLOD == EDreamWorldLOD::Sleeping);
	}
	if (LoadedWidget.Get() != Root || CurrentLOD != NewLOD)return;
	if (auto* Content = Cast<UDreamWorldWidgetUserWidget>(Root))
	{
		Content->ApplyWorldLOD(NewLOD);
	}
	if (LoadedWidget.Get() == Root && CurrentLOD == NewLOD)
	{
		OnWorldLODChanged.Broadcast(Previous, NewLOD);
	}
}

void UDreamWorldWidgetUserWidget::ApplyWorldLOD(EDreamWorldLOD NewLOD)
{
	const bool bDetails = NewLOD == EDreamWorldLOD::Full;
	const bool bSummary = NewLOD == EDreamWorldLOD::Reduced;
	const bool bDetailsChanged = ShowWorldDetails != bDetails;
	const bool bSummaryChanged = ShowWorldSummary != bSummary;
	// Publish a consistent snapshot before the first observer can read the remaining fields.
	WorldLOD = NewLOD;
	ShowWorldDetails = bDetails;
	ShowWorldSummary = bSummary;
	BroadcastFieldValueChanged(FFieldNotificationClassDescriptor::WorldLOD);
	if (bDetailsChanged && IsValid(this))BroadcastFieldValueChanged(FFieldNotificationClassDescriptor::ShowWorldDetails);
	if (bSummaryChanged && IsValid(this))BroadcastFieldValueChanged(FFieldNotificationClassDescriptor::ShowWorldSummary);
}
