// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.

#include "Core/DreamScreenWidgetComponent.h"

#include "DreamUIBPLibrary.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUserWidget.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

UDreamScreenWidgetComponent::UDreamScreenWidgetComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Only tick when actually following; BeginPlay syncs this to bFollowTarget.
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UDreamScreenWidgetComponent::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (World == nullptr || !World->IsGameWorld() || !IsValid(WidgetClass))
	{
		return;
	}

	// AddWidgetOfClassToScreen creates the page under the shared screen root and registers it
	// as a viewport page. The returned widget is the root of the hierarchy; its root canvas
	// is a genuine root canvas, which is what ProjectWorldToAnchoredPosition requires.
	LoadedWidget = UDreamUIBPLibrary::AddWidgetOfClassToScreen(this, WidgetClass, FDreamUIWidgetCreatedCallback(), SortOrder);

	SetComponentTickEnabled(bFollowTarget && LoadedWidget != nullptr);
	RefreshScreenPosition();
}

void UDreamScreenWidgetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// RemoveFromViewport both unregisters the page and destroys the widget tree, so no
	// manual DestroyWidget / ReleaseTree is needed here (unlike the world-space host).
	if (IsValid(LoadedWidget))
	{
		UDreamUIBPLibrary::RemoveFromViewport(this, LoadedWidget);
	}
	LoadedWidget = nullptr;

	Super::EndPlay(EndPlayReason);
}

void UDreamScreenWidgetComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bFollowTarget)
	{
		RefreshScreenPosition();
	}
}

void UDreamScreenWidgetComponent::RefreshScreenPosition()
{
	if (LoadedWidget == nullptr)
	{
		return;
	}

	UDreamCanvas* RootCanvas = LoadedWidget->GetRootCanvas();
	if (RootCanvas == nullptr)
	{
		return;
	}

	APlayerController* Player = UGameplayStatics::GetPlayerController(this, PlayerIndex);
	if (Player == nullptr)
	{
		return;
	}

	FVector2D AnchoredPosition = FVector2D::ZeroVector;
	const bool bProjected = RootCanvas->ProjectWorldToAnchoredPosition(Player, GetComponentLocation(), AnchoredPosition);

	if (bProjected)
	{
		LoadedWidget->SetAnchoredPosition(AnchoredPosition);
		LoadedWidget->SetShown(true);
	}
	else if (bHideWhenProjectionFails)
	{
		LoadedWidget->SetShown(false);
	}
}
