// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamXRSurfaceComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWidgetTree.h"
#include "DreamUIBPLibrary.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Extensions/DreamUIRenderTargetGeometrySource.h"
#include "Extensions/DreamUIRenderTargetInteraction.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "StereoRendering.h"

namespace DreamXRSurfaceLocal
{
	bool CanBuild(const FDreamXRSurfaceSettings& Settings)
	{
		const FIntPoint Size = Settings.Resolution;
		if (Size.X < 1 || Size.Y < 1 || Size.X > 4096 || Size.Y > 4096
			|| !FMath::IsFinite(Settings.Width) || Settings.Width <= 0.0f || !FMath::IsFinite(Settings.CylinderArcAngle))
		{
			return false;
		}
		switch (Settings.Mode)
		{
		case EDreamXRSurfaceMode::Plane:
		case EDreamXRSurfaceMode::Cylinder:
		case EDreamXRSurfaceMode::StereoLayer:
			return true;
		case EDreamXRSurfaceMode::StaticMesh:
			return IsValid(Settings.StaticMesh);
		default:
			return false;
		}
	}

	bool CanUseLayer()
	{
		return GEngine != nullptr && GEngine->StereoRenderingDevice.IsValid()
			&& GEngine->StereoRenderingDevice->IsStereoEnabled()
			&& GEngine->StereoRenderingDevice->GetStereoLayers() != nullptr;
	}

	void ConfigureCollision(UPrimitiveComponent* Mesh, ECollisionChannel Channel, bool bInteractive)
	{
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		if (bInteractive)
		{
			Mesh->SetCollisionResponseToChannel(Channel, ECR_Block);
		}
		Mesh->SetCollisionEnabled(bInteractive ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

UDreamXRQuadLayer::UDreamXRQuadLayer(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	StereoLayerType = SLT_WorldLocked;
}

UDreamXRSurfaceComponent::UDreamXRSurfaceComponent()
{
	// After the stereo layer's pre-physics tick, so the plane can switch off in the very frame UE accepts the layer.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UDreamXRSurfaceComponent::SetWidgetClass(TSubclassOf<UDreamUserWidget> InClass)
{
	if (bLoading || (WidgetClass == InClass && LoadedWidget.IsValid()))
	{
		return;
	}
	WidgetClass = InClass;
	if (WidgetClass == nullptr)
	{
		ReleaseTree(EDreamTreeReleaseReason::HostDestroyed);
	}
	else
	{
		RebuildTree();
	}
}

bool UDreamXRSurfaceComponent::SetSurfaceSettings(const FDreamXRSurfaceSettings& InSettings)
{
	if (bLoading || !DreamXRSurfaceLocal::CanBuild(InSettings))
	{
		return false;
	}
	const FDreamXRSurfaceSettings Previous = SurfaceSettings;
	SurfaceSettings = InSettings;
	if (!IsRegistered())
	{
		return true;
	}
	if (!LoadedWidget.IsValid())
	{
		// A presenter initially missing its custom mesh may already have a widget class.
		if (WidgetClass != nullptr && GetWorld() && GetWorld()->IsGameWorld())
		{
			RebuildTree();
			return LoadedWidget.IsValid();
		}
		return true;
	}
	TGuardValue<bool> Guard(bLoading, true);
	if (!BuildSurface())
	{
		SurfaceSettings = Previous;
		return false;
	}
	return true;
}

void UDreamXRSurfaceComponent::OnRegister()
{
	Super::OnRegister();
	// A component reregistration keeps the host's tree and restores only the presentation.
	if (LoadedWidget.IsValid() && !IsValid(SurfaceActor) && !bLoading)
	{
		BuildSurface();
	}
}

void UDreamXRSurfaceComponent::OnUnregister()
{
	ReleaseSurface();
	Super::OnUnregister();
}

void UDreamXRSurfaceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseSurface();
	Super::EndPlay(EndPlayReason);
}

void UDreamXRSurfaceComponent::ReleaseTree(EDreamTreeReleaseReason InReason)
{
	ReleaseSurface();
	Super::ReleaseTree(InReason);
}

void UDreamXRSurfaceComponent::ReleaseSurface(bool bReleaseTarget)
{
	SetComponentTickEnabled(false);
	AActor* OldSurface = SurfaceActor;
	SurfaceActor = nullptr;
	Geometry = nullptr;
	Interaction = nullptr;
	StereoLayer = nullptr;
	if (bReleaseTarget)
	{
		Target = nullptr;
	}
	PendingCopies = 0;
	// Destroying the isolated actor also unregisters the stereo layer and returns its ID to the runtime.
	if (IsValid(OldSurface) && !OldSurface->IsActorBeingDestroyed() && !HasAnyFlags(RF_BeginDestroyed)
		&& IsValid(OldSurface->GetWorld()) && !OldSurface->GetWorld()->bIsTearingDown)
	{
		OldSurface->Destroy();
	}
}

void UDreamXRSurfaceComponent::LoadWidget()
{
	UWorld* World = GetWorld();
	if (bLoading || !IsValid(World) || !World->IsGameWorld() || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	TGuardValue<bool> Guard(bLoading, true);
	ReleaseSurface();
	DestroyLoadedWidget();
	if (!IsValid(WidgetClass) || WidgetClass->HasAnyClassFlags(CLASS_Abstract) || !DreamXRSurfaceLocal::CanBuild(SurfaceSettings))
	{
		return;
	}
	UDreamWidgetTree* Tree = nullptr;
	LoadedWidget = CreateDreamWidgetForHost(*this, WidgetClass, Tree, [this](UDreamUserWidget* Root)
	{
		UDreamCanvas* Canvas = Root->GetComponent<UDreamCanvas>();
		if (Canvas == nullptr)
		{
			Canvas = Root->AddComponent<UDreamCanvas>();
		}
		RootCanvas = Canvas;
		if (Canvas != nullptr)
		{
			// Set the mode before Awake. The tree never enters a world-space or screen-space draw list.
			Canvas->SetRenderMode(EDreamRenderMode::RenderTarget);
		}
	});
	OwnedTree = Tree;
	if (!LoadedWidget.IsValid() || !RootCanvas.IsValid() || !BuildSurface())
	{
		ReleaseSurface();
		DestroyLoadedWidget();
		return;
	}
	ApplyWidgetOverridesToLoadedWidget();
	NotifyWidgetLoaded();
}

bool UDreamXRSurfaceComponent::BuildSurface()
{
	UWorld* World = GetWorld();
	UDreamCanvas* Canvas = RootCanvas.Get();
	UDreamWidget* Root = LoadedWidget.Get();
	if (!IsValid(World) || World->bIsTearingDown || !Canvas || !Root || !IsValid(GetOwner()))
	{
		return false;
	}
	// Nested hits resolve the source by actor. A separate transient actor per presenter prevents a
	// second screen, or the pawn's own collision, from ever routing into the first screen's canvas.
	FActorSpawnParameters Spawn;
	Spawn.Owner = GetOwner();
	Spawn.ObjectFlags |= RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* NewSurface = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
	if (NewSurface == nullptr)
	{
		return false;
	}
	ReleaseSurface(false);
	SurfaceActor = NewSurface;
	const FIntPoint Size = SurfaceSettings.Resolution;
	if (!IsValid(Target) || Target->SizeX != Size.X || Target->SizeY != Size.Y)
	{
		Target = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
		Target->AddressX = TA_Clamp;
		Target->AddressY = TA_Clamp;
		Target->ClearColor = FLinearColor::Transparent;
		Target->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, false);
	}
	FDreamUIAnchorData Anchors = Root->GetAnchorData();
	Anchors.AnchorMin = Anchors.AnchorMax = Anchors.Pivot = FVector2D(0.5, 0.5);
	Anchors.AnchoredPosition = FVector2D::ZeroVector;
	Anchors.SizeDelta = FVector2D(Size);
	Root->SetAnchorData(Anchors);
	Canvas->SetRenderMode(EDreamRenderMode::RenderTarget);
	Canvas->SetRenderTargetClearColor(FColor::Transparent);
	Canvas->SetRenderTargetResolutionScale(1.0f);
	Canvas->SetRenderTargetSizeMode(EDreamCanvasRenderTargetSizeMode::CanvasFitToRenderTarget);
	Canvas->SetRenderTargetUpdateMode(SurfaceSettings.UpdateMode);
	Canvas->SetTraceChannel(SurfaceSettings.TraceChannel);
	Canvas->SetRenderTarget(Target);

	const bool bCustom = SurfaceSettings.Mode == EDreamXRSurfaceMode::StaticMesh;
	const ECollisionChannel Channel = UEngineTypes::ConvertToCollisionChannel(SurfaceSettings.TraceChannel);
	const bool bInput = SurfaceSettings.bInteractive && Channel != ECC_MAX
		&& (!bCustom || UPhysicsSettings::Get()->bSupportUVFromHitResults);
	UStaticMeshComponent* CustomMesh = nullptr;
	if (bCustom)
	{
		CustomMesh = NewObject<UStaticMeshComponent>(SurfaceActor, NAME_None, RF_Transient);
		SurfaceActor->SetRootComponent(CustomMesh);
		SurfaceActor->AddInstanceComponent(CustomMesh);
		CustomMesh->SetMobility(EComponentMobility::Movable);
		CustomMesh->SetStaticMesh(SurfaceSettings.StaticMesh);
		CustomMesh->SetupAttachment(this);
		DreamXRSurfaceLocal::ConfigureCollision(CustomMesh, Channel, bInput);
		CustomMesh->RegisterComponent();
	}

	Geometry = NewObject<UDreamUIRenderTargetGeometrySource>(SurfaceActor, NAME_None, RF_Transient);
	SurfaceActor->AddInstanceComponent(Geometry);
	Geometry->SetMobility(EComponentMobility::Movable);
	if (bCustom)
	{
		Geometry->SetupAttachment(CustomMesh);
		Geometry->SetGeometryMode(EDreamUIRenderTargetGeometryMode::StaticMesh);
	}
	else
	{
		SurfaceActor->SetRootComponent(Geometry);
		Geometry->SetupAttachment(this);
		Geometry->SetRelativeScale3D(FVector(SurfaceSettings.Width / Size.X));
		if (SurfaceSettings.Mode == EDreamXRSurfaceMode::Cylinder)
		{
			Geometry->SetGeometryMode(EDreamUIRenderTargetGeometryMode::Cylinder);
			Geometry->SetCylinderArcAngle(SurfaceSettings.CylinderArcAngle);
		}
	}
	Geometry->SetCanvas(Canvas);
	DreamXRSurfaceLocal::ConfigureCollision(Geometry, Channel, bInput && !bCustom);
	Geometry->RegisterComponent();
	if (CustomMesh && Geometry->GetMaterialInstance())
	{
		// The stock geometry source schedules this for the next game frame. A host without a tween
		// manager (or one built while paused) can display the private mesh immediately too.
		CustomMesh->SetMaterial(0, Geometry->GetMaterialInstance());
	}
	// The canvas mesh belongs to the persistent host. Swapping the display actor must leave it alive.
	if (!UDreamUIBPLibrary::AttachWidgetToSceneComponent(Root, this))
	{
		ReleaseSurface();
		return false;
	}
	if (bInput)
	{
		Interaction = NewObject<UDreamUIRenderTargetInteraction>(SurfaceActor, NAME_None, RF_Transient);
		SurfaceActor->AddInstanceComponent(Interaction);
		Interaction->RegisterComponent();
	}
	SyncPresentation();
	SetComponentTickEnabled(true);
	RequestRedraw();
	return true;
}

void UDreamXRSurfaceComponent::RequestRedraw()
{
	if (UDreamCanvas* Canvas = RootCanvas.Get())
	{
		Canvas->RequestUpdateForRenderTarget();
	}
	// A layer copy can precede this frame's render-target pass. Request one after that pass too.
	if (IsValid(StereoLayer) && !StereoLayer->bLiveTexture)
	{
		PendingCopies = 2;
	}
}

bool UDreamXRSurfaceComponent::IsUsingStereoLayer() const
{
	return IsValid(StereoLayer) && StereoLayer->HasLayer() && StereoLayer->IsVisible();
}

void UDreamXRSurfaceComponent::SyncPresentation()
{
	if (!IsValid(SurfaceActor) || !IsValid(Geometry))
	{
		return;
	}
	const bool bSurfaceVisible = IsVisible() && GetWidgetVisible() && IsValid(GetOwner()) && !GetOwner()->IsHidden();
	if (SurfaceActor->IsHidden() == bSurfaceVisible)
	{
		SurfaceActor->SetActorHiddenInGame(!bSurfaceVisible);
	}
	const bool bEnableInput = bSurfaceVisible && IsValid(Interaction);
	if (SurfaceActor->GetActorEnableCollision() != bEnableInput)
	{
		SurfaceActor->SetActorEnableCollision(bEnableInput);
	}

	const bool bWantLayer = SurfaceSettings.Mode == EDreamXRSurfaceMode::StereoLayer && DreamXRSurfaceLocal::CanUseLayer();
	if (bWantLayer && !IsValid(StereoLayer))
	{
		StereoLayer = NewObject<UDreamXRQuadLayer>(SurfaceActor, NAME_None, RF_Transient);
		SurfaceActor->AddInstanceComponent(StereoLayer);
		// The hit plane is already scaled from pixels to local units. UE applies that same inherited
		// scale to QuadSize, so the compositor quad and the plane remain coincident when the host moves.
		StereoLayer->SetupAttachment(Geometry);
		StereoLayer->SetQuadSize(FVector2D(SurfaceSettings.Resolution));
		StereoLayer->SetTexture(Target);
		StereoLayer->SetPriority(SurfaceSettings.LayerPriority);
		StereoLayer->bSupportsDepth = SurfaceSettings.bSupportsDepth;
		StereoLayer->bLiveTexture = SurfaceSettings.UpdateMode != EDreamCanvasRenderTargetUpdateMode::WhenRequest;
		StereoLayer->SetVisibility(bSurfaceVisible);
		StereoLayer->RegisterComponent();
		PendingCopies = 2;
	}
	else if (!bWantLayer && IsValid(StereoLayer))
	{
		StereoLayer->DestroyComponent();
		StereoLayer = nullptr;
	}

	if (IsValid(StereoLayer))
	{
		StereoLayer->SetVisibility(bSurfaceVisible);
		if (PendingCopies > 0)
		{
			StereoLayer->MarkTextureForUpdate();
			--PendingCopies;
		}
	}
	// Hiding a primitive leaves its query collision active. The same nested interaction works in
	// both modes, and the fallback remains visible if the runtime returns an invalid layer ID.
	Geometry->SetVisibility(!IsUsingStereoLayer(), false);
}

void UDreamXRSurfaceComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SyncPresentation();
}
