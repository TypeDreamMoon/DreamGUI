// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "DreamXRSmoke.h"
#include "Engine/World.h"

#if !UE_BUILD_SHIPPING
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamText.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUserWidget.h"
#include "DreamUIBPLibrary.h"
#include "DreamXRPointerComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Interaction/UIEventTrigger.h"
#include "IXRTrackingSystem.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogDreamXRSmoke, Log, All);

namespace DreamXRSmokeLocal
{
	const FColor Ink(16, 24, 41);
	const FColor Paper(240, 247, 255);
	const FColor Muted(167, 191, 221);
	const FColor Accents[] = { FColor(68, 222, 206), FColor(255, 206, 79), FColor(153, 166, 255) };
	const TCHAR* const Names[] = { TEXT("LEFT"), TEXT("GAZE"), TEXT("RIGHT") };

	UDreamWidget* Child(UDreamWidget* Parent, const TCHAR* Name, double X, double Y, double Width, double Height)
	{
		UDreamWidget* Widget = NewObject<UDreamWidget>(Parent, NAME_None, RF_Transient);
		Widget->SetDisplayName(Name);
		Widget->SetSizeDelta(FVector2D(Width, Height));
		Widget->SetParentBeforeRegister(Parent);
		RegisterDreamWidgetHierarchy(Widget);
		Widget->SetAnchoredPosition(FVector2D(X, Y));
		return Widget;
	}

	UDreamRectBlock* MakeSmokeTileRect(UDreamWidget* Widget, FColor Color, float Radius, bool bTarget = false)
	{
		UDreamRectBlock* Block = Widget->CreateNewVisual<UDreamRectBlock>();
		Block->SetRaycastTarget(bTarget);
		Block->SetBodyColor(Color);
		Block->SetCornerRadiusUnitMode(EDreamRectBlockUnitMode::Value);
		Block->SetCornerRadius(FVector4(Radius, Radius, Radius, Radius));
		return Block;
	}

	UDreamText* Label(UDreamWidget* Parent, const TCHAR* Caption, double X, double Y, double Width, float Size, FColor Color)
	{
		UDreamWidget* Widget = Child(Parent, TEXT("XRLabel"), X, Y, Width, Size * 1.45);
		UDreamText* Text = Widget->CreateNewVisual<UDreamText>();
		Text->SetRaycastTarget(false);
		Text->SetFontSize(Size);
		Text->SetText(FText::FromString(Caption));
		Text->SetColor(Color);
		return Text;
	}
}
#endif

bool UDreamXRSmoke::ShouldCreateSubsystem(UObject* Outer) const
{
#if !UE_BUILD_SHIPPING
	const UWorld* World = Cast<UWorld>(Outer);
	if (World && World->IsGameWorld() && !IsRunningDedicatedServer() && !IsRunningCommandlet() && Super::ShouldCreateSubsystem(Outer))
	{
		bool bEnabled = false;
		if (GConfig)
		{
			GConfig->GetBool(TEXT("DreamGUI.XRSmoke"), TEXT("Enabled"), bEnabled, GEngineIni);
		}
		return bEnabled || FParse::Param(FCommandLine::Get(), TEXT("DreamXRSmoke"));
	}
#endif
	return false;
}

TStatId UDreamXRSmoke::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamXRSmoke, STATGROUP_Tickables);
}

#if !UE_BUILD_SHIPPING
bool UDreamXRSmoke::Start(APlayerController* Player)
{
	using namespace DreamXRSmokeLocal;
	UWorld* World = GetWorld();
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Keep a stationary tracking origin well above the default map. The camera component moves
	// with the headset relative to its actor. The board is a different actor and stays in place.
	Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform(FVector(0, 0, 10000)), Spawn);
	Board = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
	if (!Camera.IsValid() || !Board.IsValid())
	{
		return false;
	}
	UCameraComponent* View = Camera->GetCameraComponent();
	View->bLockToHmd = true;
	View->bUsePawnControlRotation = false;
	View->bConstrainAspectRatio = false;
	Player->SetViewTarget(Camera.Get());

	USceneComponent* Anchor = NewObject<USceneComponent>(Board.Get(), TEXT("BoardAnchor"), RF_Transient);
	Board->SetRootComponent(Anchor);
	Anchor->RegisterComponent();
	Anchor->SetWorldScale3D(FVector(0.12));
	Anchor->SetWorldLocation(Camera->GetActorLocation() + FVector(145, 0, 0));

	Panel = UDreamUIBPLibrary::ConstructWidget(World, TEXT("DreamXRSmoke"), nullptr);
	UDreamCanvas* Canvas = Panel ? Panel->AddComponent<UDreamCanvas>() : nullptr;
	if (!Canvas)
	{
		return false;
	}
	Panel->SetSizeDelta(FVector2D(1200, 680));
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace_DreamUI);
	if (!UDreamUIBPLibrary::AttachWidgetToSceneComponent(Panel, Anchor))
	{
		return false;
	}

	MakeSmokeTileRect(Child(Panel, TEXT("Board"), 0, 0, 1200, 680), Ink, 38);
	Label(Panel, TEXT("DreamGUI    /    XR input"), 0, 253, 1110, 56, Paper);
	Label(Panel, TEXT("Look at a tile for one second, or aim and press the trigger."), 0, 173, 1140, 32, Muted);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FProbe& Probe = Probes[Index];
		UDreamWidget* Tile = Child(Panel, Names[Index], (Index - 1) * 368, 0, 340, 236);
		Probe.Tile = MakeSmokeTileRect(Tile, FColor(36, 52, 81), 22, true);
		MakeSmokeTileRect(Child(Tile, TEXT("Tab"), 0, 105, 104, 8), Accents[Index], 4);
		Label(Tile, Names[Index], 0, 59, 320, 32, Accents[Index]);
		Probe.Counter = Label(Tile, TEXT("0"), 0, -34, 316, 78, Paper);
		Tile->AddComponent<UUIEventTrigger>()->GetOnPointerClickEvent().AddUObject(this, &UDreamXRSmoke::Click, Index);

		UDreamXRPointerComponent* Ray = NewObject<UDreamXRPointerComponent>(Camera.Get(), NAME_None, RF_Transient);
		Ray->Mode = Index == 1 ? EDreamXRPointerMode::Gaze : EDreamXRPointerMode::Controller;
		Ray->Hand = Index == 0 ? EDreamXRPointerHand::Left : EDreamXRPointerHand::Right;
		Ray->DwellSeconds = 1.0f;
		Ray->SetDragThreshold(3.0f);
		Camera->AddInstanceComponent(Ray);
		Ray->RegisterComponent();
		Probe.Pointer = Ray;
	}
	MakeSmokeTileRect(Child(Panel, TEXT("DwellTrack"), 0, -160, 1076, 10), FColor(46, 64, 91), 5);
	Progress = Child(Panel, TEXT("DwellFill"), 0, -160, 1, 10);
	MakeSmokeTileRect(Progress.Get(), Accents[1], 5);
	Status = Label(Panel, TEXT("Waiting for tracking"), 0, -231, 1150, 31, Paper);
	Label(Panel, TEXT("Move away and return to repeat"), 0, -283, 1080, 26, Muted);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UDreamWidget* Dot = Child(Panel, TEXT("Cursor"), 0, 0, 24, 24);
		MakeSmokeTileRect(Dot, Ink, 12);
		MakeSmokeTileRect(Child(Dot, TEXT("Centre"), 0, 0, 16, 16), Accents[Index], 8);
		Dot->SetVisibility(EDreamWidgetVisibility::Hidden);
		Probes[Index].Marker = Dot;
	}

	LastReport = FPlatformTime::Seconds();
	UE_LOG(LogDreamXRSmoke, Display, TEXT("XRSmoke ready worldPanel=1 controllers=2 gaze=1"));
	return true;
}

void UDreamXRSmoke::PlaceBoard(APlayerController* Player)
{
	FVector Eye;
	FRotator Look;
	Player->GetPlayerViewPoint(Eye, Look);
	const FRotator Facing(0.0, Look.Yaw, 0.0);
	Board->SetActorLocationAndRotation(Eye + Facing.Vector() * 145.0, Facing);
}

void UDreamXRSmoke::Click(UDreamPointerEventData* Data, int32 TileIndex)
{
	using namespace DreamXRSmokeLocal;
	FProbe& Target = Probes[TileIndex];
	if (!Data || !Target.Counter.IsValid() || !Target.Tile.IsValid())
	{
		return;
	}
	++Target.Count;
	const TCHAR* Source = TEXT("Other");
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FProbe& Probe = Probes[Index];
		if (Probe.Pointer.IsValid() && Data->PointerID == Probe.Pointer->GetXRPointerID())
		{
			++Probe.Clicks;
			Source = Index == 1 && bDesktop ? TEXT("Preview") : Names[Index];
			break;
		}
	}
	Target.Tile->SetBodyColor(Target.Count % 2 ? FColor(40, 91, 101) : FColor(36, 52, 81));
	Target.Counter->SetText(FText::AsNumber(Target.Count));
	UE_LOG(LogDreamXRSmoke, Display, TEXT("XRSmoke click source=%s tile=%s count=%d"), Source, Names[TileIndex], Target.Count);
}

void UDreamXRSmoke::UpdatePointers(APlayerController* Player, float DeltaTime)
{
	using namespace DreamXRSmokeLocal;
	if (bDesktop)
	{
		// A keyboard-only way to aim a development preview without a headset.
		const int32 Axis = int32(Player->IsInputKeyDown(EKeys::Right)) - int32(Player->IsInputKeyDown(EKeys::Left));
		if (Axis)
		{
			FRotator Look = Camera->GetActorRotation();
			Look.Yaw = FMath::Clamp(Look.Yaw + Axis * 28.0 * DeltaTime, -24.0, 24.0);
			Camera->SetActorRotation(Look);
		}
	}

	// A nearer and a farther wire cube give the wearer a stereo parallax reference
	// independent of the UI compositor. The debug lines live for one frame.
	const FVector Origin = Board->GetActorLocation();
	const FVector Side = Board->GetActorRightVector() * 88.0;
	const FVector Depth = Board->GetActorForwardVector() * 15.0;
	const FQuat Rotation = Board->GetActorQuat();
	DrawDebugBox(GetWorld(), Origin - Side - Depth, FVector(5), Rotation, Accents[0], false, 0.0f, 0, 0.22f);
	DrawDebugBox(GetWorld(), Origin + Side + Depth, FVector(5), Rotation, Accents[2], false, 0.0f, 0, 0.22f);

	const FTransform& Surface = Panel->GetWorldTransform();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FProbe& Probe = Probes[Index];
		UDreamXRPointerComponent* Ray = Probe.Pointer.Get();
		UDreamWidget* Marker = Probe.Marker.Get();
		if (!Ray || !Marker)
		{
			continue;
		}
		if (!Ray->IsPointerTracked())
		{
			Probe.bTrigger = false;
			Marker->SetVisibility(EDreamWidgetVisibility::Hidden);
			continue;
		}
		if (Index != 1)
		{
			// Read exposed key states if the game has mapped them. Head dwell remains independent
			// of the host's OpenXR action sets, which are fixed before gameplay begins.
			const FKey& Button = Index == 0 ? EKeys::OculusTouch_Left_Trigger_Click : EKeys::OculusTouch_Right_Trigger_Click;
			const FKey& AxisKey = Index == 0 ? EKeys::OculusTouch_Left_Trigger_Axis : EKeys::OculusTouch_Right_Trigger_Axis;
			const bool bPressed = Player->IsInputKeyDown(Button)
				|| Player->GetInputAnalogKeyState(AxisKey) > (Probe.bTrigger ? 0.35f : 0.7f);
			if (Probe.bTrigger != bPressed && Ray->SetTriggerPressed(bPressed))
			{
				Probe.bTrigger = bPressed;
			}
		}

		UDreamWidget* Widget = nullptr;
		FVector Point, Normal;
		const bool bHit = Ray->GetPointerHit(Widget, Point, Normal);
		const bool bTile = bHit && Widget && Widget->GetRootWidgetInHierarchy() == Panel.Get();
		if (bTile)
		{
			++Probe.HitFrames;
			const FVector Local = Surface.InverseTransformPosition(Point);
			Marker->SetVisibility(EDreamWidgetVisibility::Visible);
			Marker->SetAnchoredPosition(FVector2D(Local.Y, Local.Z));
		}
		else
		{
			Marker->SetVisibility(EDreamWidgetVisibility::Hidden);
		}
		if (Index != 1)
		{
			const FVector StartPoint = Ray->GetRayOrigin();
			const FVector EndPoint = bHit ? Point : StartPoint + Ray->GetRayDirection() * 200.0;
			DrawDebugLine(GetWorld(), StartPoint, EndPoint, Accents[Index], false, 0.0f, 0, 0.22f);
		}
	}
	if (Progress.IsValid() && Probes[1].Pointer.IsValid())
	{
		const float Width = FMath::Max(1.0f, Probes[1].Pointer->GetDwellProgress() * 1076.0f);
		Progress->SetWidth(Width);
		Progress->SetAnchoredPosition(FVector2D((Width - 1076.0) * 0.5, -160));
	}
}
#endif

void UDreamXRSmoke::Tick(float DeltaTime)
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (bFailed || !World || !World->HasBegunPlay() || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	APlayerController* Player = World->GetFirstPlayerController();
	if (!Player || !Player->IsLocalController())
	{
		return;
	}
	if (!Panel)
	{
		bFailed = !Start(Player);
		if (bFailed)
		{
			UE_LOG(LogDreamXRSmoke, Error, TEXT("XRSmoke failed to create the camera or world panel"));
		}
		return;
	}
	if (!IsValid(Panel) || !Camera.IsValid() || !Board.IsValid() || !Probes[1].Pointer.IsValid())
	{
		return;
	}
	if (Player->GetViewTarget() != Camera.Get())
	{
		Player->SetViewTarget(Camera.Get());
	}
	const bool bStereo = GEngine && GEngine->IsStereoscopic3D();
	IXRTrackingSystem* XR = GEngine ? GEngine->XRSystem.Get() : nullptr;
	const bool bHead = XR && XR->IsHeadTrackingAllowedForWorld(*World) && XR->IsTracking(IXRTrackingSystem::HMDDeviceId);
	// Once the HMD has tracked, a lost session must not generate a synthetic desktop gaze.
	const bool bPreview = !bStereo && !bHead && !bAnchoredToHead && !PLATFORM_ANDROID;
	if (bDesktop != bPreview)
	{
		bDesktop = bPreview;
		Probes[1].Pointer->SetPoseComponent(bDesktop ? Camera->GetCameraComponent() : nullptr);
	}
	// Wait for the view target and tracking origin to settle, then anchor once. Head movement
	// must move the reticle across the stationary board. Re-anchor if stereo starts late.
	if (Warmup < 4)
	{
		++Warmup;
	}
	if (Warmup == 3 || (Warmup >= 3 && bHead && (!bAnchoredToHead || bWasStereo != bStereo)))
	{
		PlaceBoard(Player);
		bAnchoredToHead = bHead;
		bWasStereo = bStereo;
	}
	UpdatePointers(Player, DeltaTime);

	++FrameCount;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastReport >= 2.0)
	{
		const double FrameMs = 1000.0 * (Now - LastReport) / FrameCount;
		const bool bLeft = Probes[0].Pointer.IsValid() && Probes[0].Pointer->IsPointerTracked();
		const bool bRight = Probes[2].Pointer.IsValid() && Probes[2].Pointer->IsPointerTracked();
		const bool bGaze = Probes[1].Pointer->IsPointerTracked();
		if (Status.IsValid())
		{
			Status->SetText(FText::FromString(FString::Printf(TEXT("%s    /    L %s    R %s    /    %.1f ms"),
				bDesktop ? TEXT("PREVIEW   <  >") : (bStereo ? TEXT("STEREO") : TEXT("MONO")),
				bLeft ? TEXT("ON") : TEXT("--"), bRight ? TEXT("ON") : TEXT("--"), FrameMs)));
		}
		UE_LOG(LogDreamXRSmoke, Display,
			TEXT("XRSmoke stereo=%d hmdTracked=%d preview=%d aimL=%d aimR=%d gaze=%d frames=%d avgFrameMs=%.2f hitFramesLGR=%d,%d,%d clicksLGR=%d,%d,%d"),
			bStereo, bHead, bDesktop, bLeft, bRight, bGaze, FrameCount, FrameMs,
			Probes[0].HitFrames, Probes[1].HitFrames, Probes[2].HitFrames,
			Probes[0].Clicks, Probes[1].Clicks, Probes[2].Clicks);
		// Opt-in desktop smoke only. Never close an interactive editor or capture a headset view.
		if (bDesktop && !GIsEditor && FParse::Param(FCommandLine::Get(), TEXT("DreamXRSmokeCapture")))
		{
			++PreviewReports;
			if (PreviewReports == 2)
			{
				FScreenshotRequest::RequestScreenshot(TEXT("DreamXRSmoke.png"), false, true);
			}
			if (PreviewReports >= 3 && !FScreenshotRequest::IsScreenshotRequested())
			{
				FPlatformMisc::RequestExit(false);
			}
		}
		FrameCount = 0;
		LastReport = Now;
	}
#endif
}
