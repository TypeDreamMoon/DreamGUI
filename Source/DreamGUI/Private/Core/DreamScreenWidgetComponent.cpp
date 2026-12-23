// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.

#include "Core/DreamScreenWidgetComponent.h"

#include "DreamGUI.h"
#include "Core/DreamScreenUISubsystem.h"
#include "Core/DreamUserWidget.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace DreamScreenWidgetLocal
{
	// Only a hard object input can receive the marker directly. A sibling component
	// such as UCameraComponent is a scene component too, but cannot hold this object.
	const FObjectProperty* FindTargetInput(const UFunction* Function, const USceneComponent* Target)
	{
		if (!Function || Function->NumParms != 1 || Function->GetReturnProperty()
			|| Function->HasAnyFunctionFlags(FUNC_Static | FUNC_Delegate | FUNC_MulticastDelegate))
		{
			return nullptr;
		}
		for (TFieldIterator<FProperty> It(Function, EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Parm)) { continue; }
			const FObjectProperty* Input = CastField<FObjectProperty>(*It);
			if (Input && Input->ArrayDim == 1 && !Input->HasAnyPropertyFlags(CPF_OutParm | CPF_ReferenceParm | CPF_ReturnParm)
				&& Input->PropertyClass && Input->PropertyClass->IsChildOf(USceneComponent::StaticClass())
				&& Target->IsA(Input->PropertyClass))
			{
				return Input;
			}
			return nullptr;
		}
		return nullptr;
	}
}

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

	UDreamScreenUISubsystem* ScreenUI = UDreamScreenUISubsystem::Get(World);
	if (ScreenUI == nullptr)
	{
		return;
	}

	// One player owns both the page and the projection camera, which is what keeps split-screen
	// consistent: PlayerIndex > 0 never puts the page on player 0's root while projecting with
	// another player's camera.
	APlayerController* OwningPlayer = UGameplayStatics::GetPlayerController(this, PlayerIndex);
	UDreamWidget* ScreenRoot = ScreenUI->GetOrCreateScreenRoot(OwningPlayer);
	if (ScreenRoot == nullptr)
	{
		return;
	}

	// CreateDreamWidget's callback runs after Initialize (viewmodels already resolved) but before
	// RegisterDreamWidgetHierarchy (Awake and the first binding evaluation). Binding the target
	// here means a distance readout never reads an unset Target on the very first evaluation.
	UDreamUserWidget* UserWidget = CreateDreamWidget(World, WidgetClass, ScreenRoot,
		[this](UDreamUserWidget* Created) { BindTargetToViewModel(Created); });
	if (UserWidget == nullptr)
	{
		return;
	}
	LoadedWidget = UserWidget;

	// Point the widget at its owning player and attach it to that player's screen root.
	ScreenUI->AddToPlayerScreen(LoadedWidget, OwningPlayer, SortOrder);

	// Hand-placed geometry: a point anchor at the canvas centre matches
	// ProjectWorldToAnchoredPosition's origin (canvas centre), a centred pivot puts the marker's
	// middle on the target, and an explicit size keeps the marker fixed on screen. Each viewport
	// setter marks the page as custom placement, so the screen stack's full-bleed refresh leaves
	// it alone; enable the flag explicitly as well for clarity.
	UserWidget->SetAnchorsInViewport(FVector2D(0.5, 0.5), FVector2D(0.5, 0.5));
	UserWidget->SetAlignmentInViewport(FVector2D(0.5, 0.5));
	UserWidget->SetDesiredSizeInViewport(MarkerSize);
	ScreenUI->SetPageHasCustomPlacement(LoadedWidget, true);

	SetComponentTickEnabled(bFollowTarget);
	RefreshScreenPosition();
}

void UDreamScreenWidgetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// RemoveFromViewport both unregisters the page and destroys the widget tree, so no
	// manual DestroyWidget / ReleaseTree is needed here (unlike the world-space host).
	if (IsValid(LoadedWidget))
	{
		if (UDreamScreenUISubsystem* ScreenUI = UDreamScreenUISubsystem::Get(GetWorld()))
		{
			ScreenUI->RemoveFromViewport(LoadedWidget);
		}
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

void UDreamScreenWidgetComponent::BindTargetToViewModel(UDreamUserWidget* UserWidget)
{
	if (UserWidget == nullptr || ViewModelName == NAME_None || TargetSetterFunctionName == NAME_None)
	{
		return;
	}

	// "= new" viewmodels are created in Initialize/ResolveViewModels before this callback runs.
	UObject* ViewModel = UserWidget->GetViewModel(ViewModelName);
	if (ViewModel == nullptr)
	{
		UE_LOG(DreamGUI, Verbose,
			TEXT("DreamScreenWidgetComponent: viewmodel '%s' not found on widget '%s'; target binding skipped."),
			*ViewModelName.ToString(), *GetNameSafe(WidgetClass));
		return;
	}

	// Reflection keeps this decoupled from any concrete VM blueprint class. Verify the full
	// signature before ProcessEvent so a misconfigured TargetSetterFunctionName cannot corrupt
	// the parameter frame.
	UFunction* Setter = ViewModel->FindFunction(TargetSetterFunctionName);
	const FObjectProperty* Input = DreamScreenWidgetLocal::FindTargetInput(Setter, this);
	if (!Input)
	{
		UE_LOG(DreamGUI, Warning,
			TEXT("DreamScreenWidgetComponent: viewmodel '%s' has no function '%s' taking one SceneComponent parameter; target binding skipped."),
			*ViewModelName.ToString(), *TargetSetterFunctionName.ToString());
		return;
	}

	FStructOnScope Params(Setter);
	Input->SetObjectPropertyValue_InContainer(Params.GetStructMemory(), this);
	ViewModel->ProcessEvent(Setter, Params.GetStructMemory());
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
		// SetPositionInViewport writes the anchored position and keeps custom placement intact;
		// it lives on UDreamUserWidget, which is what WidgetClass always produces.
		if (UDreamUserWidget* UserWidget = Cast<UDreamUserWidget>(LoadedWidget))
		{
			UserWidget->SetPositionInViewport(AnchoredPosition);
		}
		else
		{
			LoadedWidget->SetAnchoredPosition(AnchoredPosition);
		}
		LoadedWidget->SetShown(true);
	}
	else if (bHideWhenProjectionFails)
	{
		LoadedWidget->SetShown(false);
	}
}
