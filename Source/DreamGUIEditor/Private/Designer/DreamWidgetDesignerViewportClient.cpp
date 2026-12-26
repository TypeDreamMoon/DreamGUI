// Copyright 2019-Present LexLiu. All Rights Reserved.
// Modified by TypeDreamMoon.

#include "DreamWidgetDesignerViewportClient.h"
#include "Core/DreamUIClipData.h"
#include "Core/DreamUIClipMask.h"
#include "DreamWidgetDesignerEdMode.h"
#include "Designer/DreamUITextAuthoringGate.h"
#include "Designer/DreamWidgetPreviewHost.h"
#include "Settings/LevelEditorViewportSettings.h"
#include "Core/DreamGUISettings.h"
#include "DreamUIDesignScreenSizes.h"
#include "DreamUIDesignerRuler.h"
#include "SDreamWidgetDesignerViewport.h"
#include "Components/DirectionalLightComponent.h"
#include "Animation/AnimationAsset.h"
#include "GameFramework/Actor.h"
#include "Math/Vector.h"
#include "AssetEditorModeManager.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/Selection.h"
#include "SceneView.h"
#include "Editor/UnrealEdEngine.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Editor.h"
#include "DreamWidgetBlueprintEditor.h"
#include "DreamWidgetBlueprint.h"//UDreamWidgetBlueprint::Status (cancelled-drag dirty rollback)
#include "UObject/Package.h"//UPackage::SetDirtyFlag (cancelled-drag dirty rollback)
#include "DreamUIWidgetPicking.h"
#include "MouseDeltaTracker.h"
#include "Misc/ITransaction.h"
#include "UnrealEdGlobals.h"
#include "UnrealWidget.h"
#include "Elements/Framework/TypedElementRegistry.h"
#include "Elements/Framework/EngineElementsLibrary.h"
#include "Elements/Framework/TypedElementViewportInteraction.h"
#include "InputState.h"
#if __has_include("ViewportSelectionUtilities.h")
#include "ViewportSelectionUtilities.h"
#else
#include "LevelViewportClickHandlers.h"	// HLevelSocketProxy, before 5.7
#endif
#include "HModel.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamWidgetDesignerClickHandlers.h"
#include "Core/DreamUIManager.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/DreamCanvasViewFit.h"
#include "Core/Components/DreamLayout.h"
#include "Core/Components/DreamWidget.h"
#include "Animation/DreamWidgetAnimation.h"
#include "Animation/SDreamWidgetAnimationEditor.h"
#include "ISequencer.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Core/Components/DreamPanelLayouts.h"
#include "Text/DreamUIValueFormat.h"
#include "KeyPropertyParams.h"
#include "PropertyPath.h"
#include "Preview/DreamWidgetDesignerScene.h"
#include "Utils/DreamUIUtils.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Framework/Application/SlateApplication.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "DreamWidgetDesignerViewportClient"

//declared in DreamWidgetAnimationEditorWidget.cpp; the comment there says why it is a bare prototype
DREAMGUIEDITOR_API bool DreamWidgetAnimation_CanBindWidgetToSequencer(const UDreamWidget* InWidget);

// HLevelSocketProxy is declared by the engine, but only 5.8 exports its hit-proxy type (DECLARE_HIT_PROXY(UNREALED_API));
// implementing it here as well would be a duplicate there (C4273). Before 5.8 the engine keeps the implementation to
// itself, so a module that draws or tests for the proxy implements it again.
#if !DREAMGUI_ENGINE_AT_LEAST(5, 8)
IMPLEMENT_HIT_PROXY(HLevelSocketProxy, HHitProxy);
#endif


FDreamWidgetDesignerViewportClient::FDreamWidgetDesignerViewportClient(TWeakPtr<FDreamWidgetBlueprintEditor> InDesignerPtr
	, const TSharedRef<SDreamWidgetDesignerViewport>& InEditorViewportPtr)
	// UE5.8: pass nullptr (NOT &GLevelEditorModeTools()) so the base creates a PRIVATE
	// FAssetEditorModeManager for this viewport. Sharing the global level-editor mode tools
	// routes InputKey/ProcessClick through the 5.8 Interactive Tools Framework's global
	// InputRouter, which is not valid in a custom asset-editor viewport -> null-deref crash
	// in FEditorViewportClient::InputKey (EditorInteractiveToolsFramework). Same root cause
	// and fix as the DreamGUI3 Anchor Tool issue.
	: FEditorViewportClient(nullptr, nullptr, StaticCastSharedRef<SEditorViewport>(InEditorViewportPtr))
	, TrackingTransaction()
	, CachedElementsToManipulate(UTypedElementRegistry::GetInstance()->CreateElementList())
{
	DesignerPtr = InDesignerPtr;
	EditorViewportPtr = InEditorViewportPtr;
	ModeTools->SetWidgetMode(UE::Widget::WM_Translate);
	Widget->SetUsesEditorModeTools(ModeTools.Get());
	// Without an active mode that says ShouldDrawWidget, FWidget::Render draws nothing: the stock
	// answer is "only when actors or components are selected", and a prefab holds neither.
	ModeTools->SetDefaultMode(UDreamWidgetDesignerEdMode::EM_DreamWidgetDesigner);
	ModeTools->ActivateDefaultMode();
	// The classic widget, not the Interactive Tools one. Whether FWidget draws itself or defers to
	// the ITF gizmo comes from AreEditorGizmosAllowed(ModeTools), which is on by default and follows
	// an editor-wide setting; the ITF has no valid context in a custom asset-editor viewport (see the
	// note on the base constructor call), so deferring to it would draw no gizmo at all.
#if DREAMGUI_ENGINE_AT_LEAST(5, 8)
	ModeTools->SetSupportsViewportITF(false);
#endif

	// GEditorModeTools serves as our draw helper
	bUsesDrawHelper = true;

	// DrawHelper set up

	DrawHelper.PerspectiveGridSize = static_cast<float>(HALF_WORLD_MAX1);
	DrawHelper.AxesLineThickness = 1.0f;
	DrawHelper.bDrawGrid = true;

	EngineShowFlags.Game = 0;
	EngineShowFlags.ScreenSpaceReflections = 1;
	EngineShowFlags.AmbientOcclusion = 1;
	EngineShowFlags.SetSnap(false);

	// The designer's preference (UDreamUIDesignerSettings::bRealtimeViewport). Off, Tick keeps a slow
	// redraw going so nothing waits on the next gesture to appear.
	SetRealtime(GetDefault<UDreamUIDesignerSettings>()->bRealtimeViewport);

	EngineShowFlags.DisableAdvancedFeatures();
	EngineShowFlags.SetSeparateTranslucency(true);
	EngineShowFlags.SetCompositeEditorPrimitives(true);
	EngineShowFlags.SetParticles(true);
	EngineShowFlags.SetSelection(true);
	EngineShowFlags.SetSelectionOutline(true);

	FVector InitialViewLocation;
	FRotator InitialViewRotation;
	FVector InitialViewOrbitLocation;
	ELevelViewportType InitialViewportType;
	InDesignerPtr.Pin()->GetInitialViewSetting(InitialViewLocation, InitialViewRotation, InitialViewOrbitLocation, InitialViewportType);
	SetViewLocation(InitialViewLocation);
	this->ViewportType = InitialViewportType;
	SetViewRotation(InitialViewRotation);
	SetLookAtLocation(InitialViewOrbitLocation);
	if (FDreamWidgetDesignerScene* Scene = DesignerPtr.Pin()->GetPreviewScene())
	{
		Scene->SetSkyCubeVisibility(IsPerspective());
	}
	// Assigning ViewportType above deliberately bypasses SetViewportType, so its side effects have
	// to be repeated here or they never fire on opening a prefab.
	DrawHelper.bDrawGrid = !ShouldUseCanvasView();

}

FDreamWidgetDesignerViewportClient::~FDreamWidgetDesignerViewportClient()
{
	if (DesignerPtr.IsValid() && OnSelectionChangedDelegateHandle.IsValid())
	{
		DesignerPtr.Pin()->OnSelectionChanged.Remove(OnSelectionChangedDelegateHandle);
	}
	// The focus timer's lambda captures this by reference, so a pending one outliving the client
	// writes into freed memory the moment it fires. FLevelEditorViewportClient's destructor clears
	// it for the same reason; this one never did.
	if (GEditor != nullptr && FocusTimerHandle.IsValid())
	{
		GEditor->GetTimerManager()->ClearTimer(FocusTimerHandle);
	}
	// A designer closed with an arrow still held would leave the nudge's transaction open behind it.
	EndNudgeTransaction();
}

void FDreamWidgetDesignerViewportClient::FlushTemplateChangesNow()
{
	if (const TSharedPtr<FDreamWidgetBlueprintEditor> Designer = DesignerPtr.Pin())
	{
		if (const TSharedPtr<FDreamWidgetPreviewHost> Host = Designer->GetPreviewHost())
		{
			Host->FlushTemplateChanges();
		}
	}
}

void FDreamWidgetDesignerViewportClient::EndNudgeTransaction()
{
	NudgeKeysHeld.Reset();
	if (!bNudgeTransactionOpen)
	{
		return;
	}
	bNudgeTransactionOpen = false;
	// Inside the transaction: the asset's change and the .dui's are one undo step (see FinishDesignerDrag).
	FlushTemplateChangesNow();
	if (GEditor != nullptr)
	{
		GEditor->EndTransaction();
	}
}

bool FDreamWidgetDesignerViewportClient::IsAuthoredPreviewWidget(const UDreamWidget* InWidget) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Designer = DesignerPtr.Pin();
	const TSharedPtr<FDreamWidgetPreviewHost> Host = Designer.IsValid() ? Designer->GetPreviewHost() : nullptr;
	return InWidget != nullptr && Host.IsValid() && Host->FindTemplateForPreview(InWidget) != nullptr;
}

void FDreamWidgetDesignerViewportClient::KeepTopmostWidgets(TArray<UDreamWidget*>& InOutWidgets, bool bInByLayoutAxes)
{
	if (InOutWidgets.Num() < 2)
	{
		return;
	}
	TSet<const UDreamWidget*> Selected;
	Selected.Reserve(InOutWidgets.Num());
	for (const UDreamWidget* Member : InOutWidgets)
	{
		Selected.Add(Member);
	}
	InOutWidgets.RemoveAll([&Selected, bInByLayoutAxes](const UDreamWidget* Member)
	{
		for (const UDreamWidget* Parent = Member != nullptr ? Member->GetParent() : nullptr; Parent != nullptr; Parent = Parent->GetParent())
		{
			if (!Selected.Contains(Parent))
			{
				continue;
			}
			if (!bInByLayoutAxes)
			{
				return true;
			}
			// On every axis the member would move by itself, the carrier moves too: its layout leaves it free there. A
			// parent held in place on both axes -- in a vertical box -- carries nothing, and its free child moves alone.
			const FDreamLayoutControlAnchorData Own = GetEffectiveLayoutControl(Member);
			const FDreamLayoutControlAnchorData Carrier = GetEffectiveLayoutControl(Parent);
			if ((Own.bCanControlHorizontalPosition || !Carrier.bCanControlHorizontalPosition)
				&& (Own.bCanControlVerticalPosition || !Carrier.bCanControlVerticalPosition))
			{
				return true;
			}
		}
		return false;
	});
}

void FDreamWidgetDesignerViewportClient::ReduceMarqueeCatch(TArray<UDreamWidget*>& InOutCaught, const TSet<const UDreamWidget*>& InWhole)
{
	if (InOutCaught.Num() < 2)
	{
		return;
	}
	TSet<const UDreamWidget*> Caught;
	Caught.Reserve(InOutCaught.Num());
	// Every widget with something caught inside it.
	TSet<const UDreamWidget*> HoldsACatch;
	for (const UDreamWidget* Member : InOutCaught)
	{
		Caught.Add(Member);
		for (const UDreamWidget* Parent = Member != nullptr ? Member->GetParent() : nullptr; Parent != nullptr; Parent = Parent->GetParent())
		{
			HoldsACatch.Add(Parent);
		}
	}
	InOutCaught.RemoveAll([&Caught, &HoldsACatch, &InWhole](const UDreamWidget* Member)
	{
		// Inside a widget the box went all the way round: it goes along with that one.
		for (const UDreamWidget* Parent = Member != nullptr ? Member->GetParent() : nullptr; Parent != nullptr; Parent = Parent->GetParent())
		{
			if (Caught.Contains(Parent) && InWhole.Contains(Parent))
			{
				return true;
			}
		}
		// Only cut across, around something caught inside it: what the box was drawn around is that.
		return !InWhole.Contains(Member) && HoldsACatch.Contains(Member);
	});
}


/**
 * Renders a view frustum specified by the provided frustum parameters
 *
 * @param	PDI					PrimitiveDrawInterface to use to draw the view frustum
 * @param	FrustumColor		Color to draw the view frustum in
 * @param	FrustumAngle		Angle of the frustum
 * @param	FrustumAspectRatio	Aspect ratio of the frustum
 * @param	FrustumStartDist	Start distance of the frustum
 * @param	FrustumEndDist		End distance of the frustum
 * @param	InViewMatrix		View matrix to use to draw the frustum
 */
static void RenderViewFrustum(FPrimitiveDrawInterface* PDI,
	const FLinearColor& FrustumColor,
	float FrustumAngle,
	float FrustumAspectRatio,
	float FrustumStartDist,
	float FrustumEndDist,
	const FMatrix& InViewMatrix)
{
	FVector Direction(0, 0, 1);
	FVector LeftVector(1, 0, 0);
	FVector UpVector(0, 1, 0);

	FVector Verts[8];

	// FOVAngle controls the horizontal angle.
	float HozHalfAngle = (FrustumAngle) * ((float)PI / 360.f);
	float HozLength = FrustumStartDist * FMath::Tan(HozHalfAngle);
	float VertLength = HozLength / FrustumAspectRatio;

	// near plane verts
	Verts[0] = (Direction * FrustumStartDist) + (UpVector * VertLength) + (LeftVector * HozLength);
	Verts[1] = (Direction * FrustumStartDist) + (UpVector * VertLength) - (LeftVector * HozLength);
	Verts[2] = (Direction * FrustumStartDist) - (UpVector * VertLength) - (LeftVector * HozLength);
	Verts[3] = (Direction * FrustumStartDist) - (UpVector * VertLength) + (LeftVector * HozLength);

	HozLength = FrustumEndDist * FMath::Tan(HozHalfAngle);
	VertLength = HozLength / FrustumAspectRatio;

	// far plane verts
	Verts[4] = (Direction * FrustumEndDist) + (UpVector * VertLength) + (LeftVector * HozLength);
	Verts[5] = (Direction * FrustumEndDist) + (UpVector * VertLength) - (LeftVector * HozLength);
	Verts[6] = (Direction * FrustumEndDist) - (UpVector * VertLength) - (LeftVector * HozLength);
	Verts[7] = (Direction * FrustumEndDist) - (UpVector * VertLength) + (LeftVector * HozLength);

	for (int32 x = 0; x < 8; ++x)
	{
		Verts[x] = InViewMatrix.InverseFast().TransformPosition(Verts[x]);
	}

	const uint8 PrimitiveDPG = SDPG_Foreground;
	PDI->DrawLine(Verts[0], Verts[1], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[1], Verts[2], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[2], Verts[3], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[3], Verts[0], FrustumColor, PrimitiveDPG);

	PDI->DrawLine(Verts[4], Verts[5], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[5], Verts[6], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[6], Verts[7], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[7], Verts[4], FrustumColor, PrimitiveDPG);

	PDI->DrawLine(Verts[0], Verts[4], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[1], Verts[5], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[2], Verts[6], FrustumColor, PrimitiveDPG);
	PDI->DrawLine(Verts[3], Verts[7], FrustumColor, PrimitiveDPG);
}
// Frustum parameters for the perspective view.
static float GPerspFrustumAngle=90.f;
static float GPerspFrustumAspectRatio=1.77777f;
static float GPerspFrustumStartDist=GNearClippingPlane;
static float GPerspFrustumEndDist=UE_FLOAT_HUGE_DISTANCE;
static FMatrix GPerspViewMatrix;
void FDreamWidgetDesignerViewportClient::Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI)
{
	FMemMark Mark(FMemStack::Get());

	//Draw grid
	{
#if 0
		auto ScreenColorRenderTargetTexture = View->Family->RenderTarget->GetRenderTargetTexture();
		if (ScreenColorRenderTargetTexture != nullptr)
		{
			static UTexture2D* GridTexture = Cast<UTexture2D>(FAppStyle::GetBrush("Checkerboard")->GetResourceObject());
			if (GridTexture == nullptr)
			{
				GridTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineMaterials/DefaultWhiteGrid.DefaultWhiteGrid"), nullptr, LOAD_None, nullptr);
			}
			const bool bAlphaBlend = false;
			Canvas.DrawTile(
				0,
				0,
				InViewport.GetSizeXY().X,
				InViewport.GetSizeXY().Y,
				0.0f,
				0.0f,
				4.0f,
				4.0f,
				FLinearColor(0.15f, 0.15f, 0.15f),
				GridTexture->GetResource(),
				bAlphaBlend);
		}
#endif
	}

	FEditorViewportClient::Draw(View, PDI);

	//AGroupActor::DrawBracketsForGroups(PDI, Viewport);

	// A frustum should be drawn if the viewport is ortho and level streaming volume previs is enabled in some viewport
	if (IsOrtho())
	{
		for (FLevelEditorViewportClient* CurViewportClient : GEditor->GetLevelViewportClients())
		{
			if (CurViewportClient && IsPerspective() && GetDefault<ULevelEditorViewportSettings>()->bLevelStreamingVolumePrevis)
			{
				// Draw the view frustum of the level streaming volume previs viewport.
				RenderViewFrustum(PDI, FLinearColor(1.0, 0.0, 1.0, 1.0),
					GPerspFrustumAngle,
					GPerspFrustumAspectRatio,
					GPerspFrustumStartDist,
					GPerspFrustumEndDist,
					GPerspViewMatrix);

				break;
			}
		}
	}

	if (GEditor->bEnableSocketSnapping)
	{
		const bool bGameViewMode = View->Family->EngineShowFlags.Game && !GEditor->bDrawSocketsInGMode;

		for (FActorIterator It(GetWorld()); It; ++It)
		{
			AActor* Actor = *It;

			if (bGameViewMode || Actor->IsHiddenEd())
			{
				// Don't display sockets on hidden actors...
				continue;
			}

			for (UActorComponent* Component : Actor->GetComponents())
			{
				USceneComponent* SceneComponent = Cast<USceneComponent>(Component);
				if (SceneComponent && SceneComponent->HasAnySockets())
				{
					TArray<FComponentSocketDescription> Sockets;
					SceneComponent->QuerySupportedSockets(Sockets);

					for (int32 SocketIndex = 0; SocketIndex < Sockets.Num(); ++SocketIndex)
					{
						FComponentSocketDescription& Socket = Sockets[SocketIndex];

						if (Socket.Type == EComponentSocketType::Socket)
						{
							const FTransform SocketTransform = SceneComponent->GetSocketTransform(Socket.Name);

							const float DiamondSize = 2.0f;
							const FColor DiamondColor(255, 128, 128);

							PDI->SetHitProxy(new HLevelSocketProxy(*It, SceneComponent, Socket.Name));
							DrawWireDiamond(PDI, SocketTransform.ToMatrixWithScale(), DiamondSize, DiamondColor, SDPG_Foreground);
							PDI->SetHitProxy(NULL);
						}
					}
				}
			}
		}
	}

	//if (this == GCurrentLevelEditingViewportClient)
	//{
	//	FSnappingUtils::DrawSnappingHelpers(View, PDI);
	//}

	if (GUnrealEd != NULL && !IsInGameView())
	{
		GUnrealEd->DrawComponentVisualizers(View, PDI);
	}

	if (GEditor->bDrawParticleHelpers == true)
	{
		if (View->Family->EngineShowFlags.Game)
		{
			extern ENGINE_API void DrawParticleSystemHelpers(const FSceneView * View, FPrimitiveDrawInterface * PDI);
			DrawParticleSystemHelpers(View, PDI);
		}
	}

	Mark.Pop();
}
void FDreamWidgetDesignerViewportClient::DrawCanvas(FViewport& InViewport, FSceneView& View, FCanvas& Canvas)
{	
	if (GUnrealEd != nullptr && !IsInGameView())
	{
		GUnrealEd->DrawComponentVisualizersHUD(&InViewport, &View, &Canvas);
	}

	FEditorViewportClient::DrawCanvas(InViewport, View, Canvas);
	DrawDesignerOverlay(InViewport, View, Canvas);
	// AFTER the overlay rather than inside it: the overlay gives up as soon as there is no selection
	// geometry to draw, and a ruler is not a thing about the selection -- put inside, it drew only
	// while something was selected, which on an empty canvas is never.
	//
	// Drawn late also means the strips sit OVER the outlines and handles that reach the viewport
	// edge; a ruler with a resize handle through it is worse than no ruler.
	if (IsOrtho() && DesignerPtr.IsValid() && DesignerPtr.Pin()->GetShowDesignerRulers())
	{
		DrawDesignerRulers(InViewport, View, Canvas);
	}
	// The chip last of all: it is the loudest thing on the screen on purpose.
	DrawAnimationModeIndicator(InViewport, Canvas);
}

void FDreamWidgetDesignerViewportClient::DrawAnimationModeIndicator(FViewport& InViewport, FCanvas& Canvas) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	UDreamWidgetAnimation* Animation = Editor.IsValid() ? Editor->GetAnimationBeingEdited() : nullptr;
	if (Animation == nullptr)
	{
		AnimationChipCloseRect = FBox2D(ForceInit);
		return;
	}

	// While an animation is selected Sequencer drives the widgets, so the viewport is showing the
	// animated pose rather than the prefab's design values. Frame it so the two can't be confused.
	const float DpiScale = Canvas.GetDPIScale();
	const FVector2D ViewSize = FVector2D(InViewport.GetSizeXY()) / DpiScale;
	const FLinearColor AccentColor(1.0f, 0.62f, 0.1f);

	const float Inset = 1.0f;
	const FVector2D Corners[4] = {
		FVector2D(Inset, Inset),
		FVector2D(ViewSize.X - Inset, Inset),
		FVector2D(ViewSize.X - Inset, ViewSize.Y - Inset),
		FVector2D(Inset, ViewSize.Y - Inset),
	};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FCanvasLineItem Line(Corners[Index], Corners[(Index + 1) % 4]);
		Line.SetColor(AccentColor);
		Line.LineThickness = 2.0f;
		Canvas.DrawItem(Line);
	}

	UFont* Font = GEngine->GetSmallFont();
	if (Font == nullptr)
	{
		return;
	}
	const FString Label = FString::Printf(TEXT("ANIMATION MODE   %s"), *Animation->GetDisplayNameString());
	const FVector2D Padding(8.0f, 4.0f);
	const FVector2D ChipSize = FVector2D(Font->GetStringSize(*Label), Font->GetMaxCharHeight()) + Padding * 2.0f;
	// Below the horizontal ruler when there is one, rather than through it.
	const float ChipTop = 6.0f + (Editor->GetShowDesignerRulers() ? DreamUIRulerHorizontalThickness : 0.0f);
	const FVector2D ChipPos((ViewSize.X - ChipSize.X) * 0.5f, ChipTop);

	FCanvasTileItem Chip(ChipPos, ChipSize, FLinearColor(0.0f, 0.0f, 0.0f, 0.65f));
	Chip.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Chip);

	FCanvasTextItem Text(ChipPos + Padding, FText::FromString(Label), Font, AccentColor);
	Canvas.DrawItem(Text);

	// A small [X] beside the chip: the one visible way out of animation mode from the viewport.
	// The rect is remembered in raw viewport pixels so the click test needs no DPI conversion.
	const FVector2D CloseSize(ChipSize.Y, ChipSize.Y);
	const FVector2D ClosePos(ChipPos.X + ChipSize.X + 4.0f, ChipPos.Y);
	FCanvasTileItem CloseChip(ClosePos, CloseSize, FLinearColor(0.0f, 0.0f, 0.0f, 0.65f));
	CloseChip.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(CloseChip);
	const FString CloseGlyph(TEXT("X"));
	const FVector2D GlyphSize(Font->GetStringSize(*CloseGlyph), Font->GetMaxCharHeight());
	FCanvasTextItem CloseText(ClosePos + (CloseSize - GlyphSize) * 0.5f, FText::FromString(CloseGlyph), Font, AccentColor);
	Canvas.DrawItem(CloseText);
	AnimationChipCloseRect = FBox2D(ClosePos * DpiScale, (ClosePos + CloseSize) * DpiScale);
}

void FDreamWidgetDesignerViewportClient::AutoKeyAnimatedTransform(const TArray<UDreamWidget*>& InWidgets, bool bLocation, bool bRotation, bool bScale) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	if (!Editor.IsValid() || !Editor->IsInAnimationEditMode())
	{
		return;
	}
	const TSharedPtr<SDreamWidgetAnimationEditor> SequencerEditor = Editor->GetSequencerEditor();
	const TSharedPtr<ISequencer> Sequencer = SequencerEditor.IsValid() ? SequencerEditor->GetSequencer() : nullptr;
	if (!Sequencer.IsValid())
	{
		return;
	}

	// Key the way the level editor does: only when auto-key is switched on, and only for channels
	// whose value actually changed. ManualKeyForced here turned every nudge of a widget into three
	// tracks regardless of the toolbar's auto-key toggle, which made "select an animation, then
	// adjust a design value" impossible.
	if (Sequencer->GetAutoChangeMode() == EAutoChangeMode::None)
	{
		return;
	}

	TArray<UObject*> ObjectsToKey;
	for (UDreamWidget* KeyedWidget : InWidgets)
	{
		// A sub-prefab widget's binding does not survive a save; keying one would author a track
		// that silently binds nothing on the next load.
		if (IsValid(KeyedWidget) && DreamWidgetAnimation_CanBindWidgetToSequencer(KeyedWidget))
		{
			ObjectsToKey.Add(KeyedWidget);
		}
	}
	if (ObjectsToKey.IsEmpty())
	{
		return;
	}

	// A widget placed by its parent's layout panel gets its RelativeLocation rewritten every arrange
	// pass, so a position key plays back as a one-frame flicker at best. Drop those and say so.
	TArray<UObject*> LocationObjects;
	bool bDroppedLayoutDriven = false;
	for (UObject* Object : ObjectsToKey)
	{
		const UDreamWidget* KeyedTarget = CastChecked<UDreamWidget>(Object);
		const UDreamWidget* Parent = KeyedTarget->GetParent();
		const bool bLayoutDriven = !KeyedTarget->GetIgnoreLayout()
			&& Parent != nullptr && IsValid(Cast<UDreamPanelLayoutBase>(Parent->GetLayoutContainer()));
		if (bLayoutDriven)
		{
			bDroppedLayoutDriven = true;
		}
		else
		{
			LocationObjects.Add(Object);
		}
	}

	auto KeyPropertyNamed = [&Sequencer](const TArray<UObject*>& InObjects, const TCHAR* InPropertyName)
	{
		if (InObjects.IsEmpty())
		{
			return;
		}
		if (FProperty* Property = UDreamWidget::StaticClass()->FindPropertyByName(InPropertyName))
		{
			FPropertyPath PropertyPath;
			PropertyPath.AddProperty(FPropertyInfo(Property));
			Sequencer->KeyProperty(FKeyPropertyParams(InObjects, PropertyPath, ESequencerKeyMode::AutoKey));
		}
	};

	if (bLocation)KeyPropertyNamed(LocationObjects, TEXT("RelativeLocation"));
	// Rotation is keyed through the euler mirror; Sequencer has no track for the FQuat itself.
	if (bRotation)KeyPropertyNamed(ObjectsToKey, TEXT("RelativeRotationEuler"));
	if (bScale)KeyPropertyNamed(ObjectsToKey, TEXT("RelativeScale"));

	if (bDroppedLayoutDriven)
	{
		FNotificationInfo Info(LOCTEXT("AutoKeyLayoutDriven",
			"Position not keyed: the widget is placed by its parent's layout panel. Animate Render Translation instead."));
		Info.ExpireDuration = 4.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}
}

namespace
{
	/**
	 * WorldToPixel, but refusing points at or behind the eye instead of mirroring them.
	 * FSceneView::ScreenToPixel flips a negative W on purpose -- so a manipulator stays grabbable
	 * when the camera is right on top of it -- and returns true. Under the orthographic view W was
	 * always positive, so every "if (!WorldToPixel) return" in this file was unreachable. Once the
	 * 2D view projects through the canvas it is reachable, and without this an outline behind the
	 * canvas eye folds inside out and its handles stay clickable at pixels nothing occupies.
	 */
	bool DreamWorldToPixelInFront(const FSceneView& InView, const FVector& InWorldPoint, FVector2D& OutPixel)
	{
		const FVector4 Screen = InView.WorldToScreen(InWorldPoint);
		if (Screen.W <= UE_KINDA_SMALL_NUMBER)return false;
		return InView.ScreenToPixel(Screen, OutPixel);
	}

	/** A widget's four rect corners in pixels, bottom-left first, or false if any is behind the eye. */
	bool DreamProjectWidgetCorners(const FSceneView& InView, const UDreamWidget* InWidget, TArray<FVector2D>& OutCorners)
	{
		OutCorners.Reset();
		if (!IsValid(InWidget))return false;
		const float Left = -InWidget->GetPivot().X * InWidget->GetWidth();
		const float Right = (1.0f - InWidget->GetPivot().X) * InWidget->GetWidth();
		const float Bottom = -InWidget->GetPivot().Y * InWidget->GetHeight();
		const float Top = (1.0f - InWidget->GetPivot().Y) * InWidget->GetHeight();
		const FTransform& Transform = InWidget->GetWorldTransform();
		for (const FVector& Local : { FVector(0, Left, Bottom), FVector(0, Right, Bottom), FVector(0, Right, Top), FVector(0, Left, Top) })
		{
			FVector2D Pixel;
			if (!DreamWorldToPixelInFront(InView, Transform.TransformPosition(Local), Pixel))return false;
			OutCorners.Add(Pixel);
		}
		return true;
	}

	/**
	 * How close to a quarter gridline the cursor has to be for an anchor to land on it, as a fraction
	 * of the anchor space rather than in pixels, so the gesture behaves the same at every zoom. It is
	 * well under half the 0.25 gap, so two gridlines can never both claim the cursor.
	 */
	constexpr double DreamAnchorSnapTolerance = 0.02;

	/**
	 * How far the rotate handle stands off the middle of the selection's top edge, in viewport pixels, along the widget's
	 * own up. More than twice the nine-pixel pick radius every handle has, so its pick never reaches the top edge's resize
	 * handle or the corners beside it, however small the widget is drawn.
	 */
	constexpr float DreamRotateHandleStandOff = 24.0f;
	/** The step a turn lands on while Shift is held, in degrees: the step design tools commonly use. */
	constexpr double DreamRotateSnapStep = 15.0;

	/**
	 * The frame a turn of InWidget's roll is a plain rotation in: its own place and rotation in its parent, without its own
	 * scale. A roll is applied to the widget after its scale and before its parent, so in this frame -- and only in it --
	 * turning the roll by an angle turns everything the widget draws by that angle about the origin, which is the pivot.
	 * The parent's scale, a mirror included, stays in, so a pointer measured here turns the widget the way it went round on
	 * screen. A widget with no parent widget falls back to its own world rotation and place.
	 */
	FTransform DreamRollFrame(const UDreamWidget* InWidget)
	{
		const FTransform PlacedInParent(InWidget->GetRelativeRotation(), InWidget->GetRelativeLocation());
		if (const UDreamWidget* ParentWidget = InWidget->GetParent())
		{
			return PlacedInParent * ParentWidget->GetWorldTransform();
		}
		const FTransform& World = InWidget->GetWorldTransform();
		return FTransform(World.GetRotation(), World.GetLocation());
	}
}

bool FDreamWidgetDesignerViewportClient::UpdateDesignerScreenGeometry(FSceneView& View)
{
	DesignerScreenCorners.Reset();
	DesignerHandlePositions.Reset();
	DesignerAnchorSpaceCorners.Reset();
	DesignerAnchorHandlePositions.Reset();
	DesignerScreenBounds = FBox2D(EForceInit::ForceInit);
	bDesignerMoveAvailable = false;
	if (!DesignerPtr.IsValid())return false;
	// Everything below projects through the view and drags against the widget's own plane, so it
	// is as true in the perspective view as in the designer's. What differs is who owns which
	// gesture there: the engine's gizmo moves the selection, so the rectangle is not a Move handle
	// and stays click-through; and the pivot and anchor markers stay out, because on a centred
	// widget all of them land exactly where the gizmo's axes start.
	const bool bResizeHandlesOnly = !IsOrtho();
	TArray<UDreamWidget*> Selected;
	for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerPtr.Pin()->GetSelectedWidgets())
	{
		if (UDreamWidget* SelectedWidget = WeakWidget.Get())
		{
			if (!DesignerPtr.Pin()->IsWidgetLockedForInteraction(SelectedWidget) && !DesignerPtr.Pin()->IsWidgetHiddenInDesigner(SelectedWidget))Selected.Add(SelectedWidget);
		}
	}
	if (Selected.IsEmpty())return false;
	bDesignerMoveAvailable = !bResizeHandlesOnly && CanMoveSelection(Selected);

	auto ProjectWidgetCorners = [&View](UDreamWidget* InWidget, TArray<FVector2D>& OutCorners) -> bool
	{
		const float Left = -InWidget->GetPivot().X * InWidget->GetWidth();
		const float Right = (1.0f - InWidget->GetPivot().X) * InWidget->GetWidth();
		const float Bottom = -InWidget->GetPivot().Y * InWidget->GetHeight();
		const float Top = (1.0f - InWidget->GetPivot().Y) * InWidget->GetHeight();
		const FTransform& Transform = InWidget->GetWorldTransform();
		for (const FVector& Local : { FVector(0, Left, Bottom), FVector(0, Right, Bottom), FVector(0, Right, Top), FVector(0, Left, Top) })
		{
			FVector2D Pixel;
			if (!DreamWorldToPixelInFront(View, Transform.TransformPosition(Local), Pixel))return false;
			OutCorners.Add(Pixel);
		}
		return true;
	};

	TArray<FVector2D> SingleCorners;
	for (UDreamWidget* SelectedWidget : Selected)
	{
		TArray<FVector2D> Corners;
		if (!ProjectWidgetCorners(SelectedWidget, Corners))continue;
		for (const FVector2D& Corner : Corners)DesignerScreenBounds += Corner;
		if (Selected.Num() == 1)SingleCorners = MoveTemp(Corners);
	}
	if (!DesignerScreenBounds.bIsValid)return false;

	if (Selected.Num() == 1 && SingleCorners.Num() == 4)
	{
		DesignerScreenCorners = SingleCorners;
		UDreamWidget* SelectedWidget = Selected[0];
		// "The parent has a layout container" is not the same as "the parent owns this child's
		// size". A CanvasPanel arranges its children and writes their size only when the slot says
		// Auto Size, so suppressing every handle for every child of every panel took the handles
		// away from the one panel whose children you resize by hand. Ask per axis instead; UMG's
		// rule is the same shape (STransformHandle::CanResize is a per-slot question).
		const FDreamLayoutControlAnchorData Control = GetEffectiveLayoutControl(SelectedWidget);
		const bool bWidthFree = !Control.bCanControlHorizontalSize;
		const bool bHeightFree = !Control.bCanControlVerticalSize;
		if (bWidthFree && bHeightFree)
		{
			DesignerHandlePositions.Add(EDesignerHandle::BottomLeft, SingleCorners[0]);
			DesignerHandlePositions.Add(EDesignerHandle::BottomRight, SingleCorners[1]);
			DesignerHandlePositions.Add(EDesignerHandle::TopRight, SingleCorners[2]);
			DesignerHandlePositions.Add(EDesignerHandle::TopLeft, SingleCorners[3]);
		}
		if (bHeightFree)
		{
			DesignerHandlePositions.Add(EDesignerHandle::Bottom, (SingleCorners[0] + SingleCorners[1]) * 0.5f);
			DesignerHandlePositions.Add(EDesignerHandle::Top, (SingleCorners[2] + SingleCorners[3]) * 0.5f);
		}
		if (bWidthFree)
		{
			DesignerHandlePositions.Add(EDesignerHandle::Right, (SingleCorners[1] + SingleCorners[2]) * 0.5f);
			DesignerHandlePositions.Add(EDesignerHandle::Left, (SingleCorners[3] + SingleCorners[0]) * 0.5f);
		}
		if (!bResizeHandlesOnly)
		{
			FVector2D PivotPixel;
			if (DreamWorldToPixelInFront(View, SelectedWidget->GetWorldTransform().GetLocation(), PivotPixel))DesignerHandlePositions.Add(EDesignerHandle::Pivot, PivotPixel);
			// Above the top edge as the WIDGET has it, not as the screen does: the up is read off the projected rect, so a
			// turned widget's handle turns with it and a quarter turn clockwise puts it on the right. Offered whatever the
			// parent arranges, because no layout writes a rotation -- the same reason the commit mirrors a laid-out
			// widget's rotation (CommitWidgetGeometryToTemplate). Not in the 3D view: the gizmo turns the selection there.
			const FVector2D TopMiddle = (SingleCorners[2] + SingleCorners[3]) * 0.5f;
			FVector2D Up = (TopMiddle - (SingleCorners[0] + SingleCorners[1]) * 0.5f).GetSafeNormal();
			if (Up.IsNearlyZero())
			{
				// A rect with no height has no up of its own; a quarter turn back from its right is the one it would have.
				const FVector2D Right = (SingleCorners[1] - SingleCorners[0]).GetSafeNormal();
				Up = Right.IsNearlyZero() ? FVector2D(0.0, -1.0) : FVector2D(Right.Y, -Right.X);
			}
			DesignerHandlePositions.Add(EDesignerHandle::Rotate, TopMiddle + Up * DreamRotateHandleStandOff);
			UpdateAnchorScreenGeometry(View, SelectedWidget);
		}
	}
	else
	{
		DesignerScreenCorners = {
			FVector2D(DesignerScreenBounds.Min.X, DesignerScreenBounds.Max.Y),
			DesignerScreenBounds.Max,
			FVector2D(DesignerScreenBounds.Max.X, DesignerScreenBounds.Min.Y),
			DesignerScreenBounds.Min
		};
	}
	return DesignerScreenCorners.Num() == 4;
}

bool FDreamWidgetDesignerViewportClient::IsAnchorHandle(EDesignerHandle InHandle)
{
	return InHandle == EDesignerHandle::AnchorBottomLeft || InHandle == EDesignerHandle::AnchorBottomRight
		|| InHandle == EDesignerHandle::AnchorTopRight || InHandle == EDesignerHandle::AnchorTopLeft;
}

void FDreamWidgetDesignerViewportClient::UpdateAnchorScreenGeometry(FSceneView& View, UDreamWidget* InWidget)
{
	bool bHorizontal = false, bVertical = false;
	GetAnchorEditableAxes(InWidget, bHorizontal, bVertical);
	if (!bHorizontal && !bVertical)return;
	UDreamWidget* ParentWidget = InWidget->GetParent();
	const float ParentWidth = ParentWidget->GetWidth();
	const float ParentHeight = ParentWidget->GetHeight();
	if (ParentWidth <= UE_KINDA_SMALL_NUMBER || ParentHeight <= UE_KINDA_SMALL_NUMBER)return;
	if (!DreamProjectWidgetCorners(View, ParentWidget, DesignerAnchorSpaceCorners))
	{
		DesignerAnchorSpaceCorners.Reset();
		return;
	}

	// Unstretched anchors put all four corners on one point, which is the common case, so each marker
	// is pushed out along its own diagonal to stay separately grabbable. The diagonals come from the
	// projected parent rather than from screen axes so they still point outwards under a rotated or
	// mirrored parent; the drag reads travel from the press pixel, so the offset costs it nothing.
	const FVector2D RightDir = (DesignerAnchorSpaceCorners[1] - DesignerAnchorSpaceCorners[0]).GetSafeNormal();
	const FVector2D UpDir = (DesignerAnchorSpaceCorners[3] - DesignerAnchorSpaceCorners[0]).GetSafeNormal();
	const FTransform& ParentTransform = ParentWidget->GetWorldTransform();
	const float ParentLeft = ParentWidget->GetLocalSpaceLeft();
	const float ParentBottom = ParentWidget->GetLocalSpaceBottom();
	const FVector2D AnchorMin = InWidget->GetAnchorMin();
	const FVector2D AnchorMax = InWidget->GetAnchorMax();
	constexpr float MarkerOffset = 11.0f;
	auto PlaceMarker = [&](EDesignerHandle InHandle, double InFractionX, double InFractionY, float InSignX, float InSignY)
	{
		const FVector Local(0, ParentLeft + ParentWidth * InFractionX, ParentBottom + ParentHeight * InFractionY);
		FVector2D Pixel;
		if (!DreamWorldToPixelInFront(View, ParentTransform.TransformPosition(Local), Pixel))return;
		DesignerAnchorHandlePositions.Add(InHandle, Pixel + (RightDir * InSignX + UpDir * InSignY) * MarkerOffset);
	};
	PlaceMarker(EDesignerHandle::AnchorBottomLeft, AnchorMin.X, AnchorMin.Y, -1.0f, -1.0f);
	PlaceMarker(EDesignerHandle::AnchorBottomRight, AnchorMax.X, AnchorMin.Y, 1.0f, -1.0f);
	PlaceMarker(EDesignerHandle::AnchorTopRight, AnchorMax.X, AnchorMax.Y, 1.0f, 1.0f);
	PlaceMarker(EDesignerHandle::AnchorTopLeft, AnchorMin.X, AnchorMax.Y, -1.0f, 1.0f);
}

FDreamWidgetDesignerViewportClient::EDesignerHandle FDreamWidgetDesignerViewportClient::HitTestDesignerHandle(const FVector2D& PixelPosition) const
{
	constexpr float HandleRadius = 9.0f;
	if (const FVector2D* Pivot = DesignerHandlePositions.Find(EDesignerHandle::Pivot))
	{
		if (FVector2D::Distance(*Pivot, PixelPosition) <= HandleRadius)return EDesignerHandle::Pivot;
	}
	for (const auto& Pair : DesignerHandlePositions)
	{
		if (Pair.Key != EDesignerHandle::Pivot && FVector2D::Distance(Pair.Value, PixelPosition) <= HandleRadius)return Pair.Key;
	}
	// After the selection's own handles -- the rotate handle is one of them: an anchor marker sitting on top of a resize
	// or rotate handle would be stealing the more common gesture, and it is the one that can be reached from the details
	// panel.
	for (const auto& Pair : DesignerAnchorHandlePositions)
	{
		if (FVector2D::Distance(Pair.Value, PixelPosition) <= HandleRadius)return Pair.Key;
	}
	// The rectangle is only a Move handle while a move can land. With every position axis arranged,
	// answering Move here would swallow the press and hand back a discarded write; answering None
	// lets it fall through to the click that selects whatever is inside the panel instead.
	if (bDesignerMoveAvailable
		&& DesignerScreenBounds.bIsValid
		&& PixelPosition.X >= DesignerScreenBounds.Min.X && PixelPosition.X <= DesignerScreenBounds.Max.X
		&& PixelPosition.Y >= DesignerScreenBounds.Min.Y && PixelPosition.Y <= DesignerScreenBounds.Max.Y)
	{
		return EDesignerHandle::Move;
	}
	return EDesignerHandle::None;
}

bool FDreamWidgetDesignerViewportClient::IntersectDesignerPlane(const FVector2D& PixelPosition, const FTransform& PlaneTransform, FVector& OutPoint) const
{
	if (!Viewport)return false;
	FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(Viewport, GetScene(), EngineShowFlags));
	FSceneView* View = const_cast<FDreamWidgetDesignerViewportClient*>(this)->CalcSceneView(&ViewFamily);
	if (!View)return false;
	FVector RayOrigin, RayDirection;
	FSceneView::DeprojectScreenToWorld(PixelPosition, View->UnscaledViewRect,
		DreamGUICompat::ClipToWorld(View->ViewMatrices), RayOrigin, RayDirection);
	OutPoint = FMath::LinePlaneIntersection(RayOrigin, RayOrigin + RayDirection * 100000000.0f,
		PlaneTransform.GetLocation(), PlaneTransform.GetUnitAxis(EAxis::X));
	return true;
}

double FDreamWidgetDesignerViewportClient::MeasureUnitsPerPixel(const FVector2D& InPixel, const FTransform& InPlaneTransform) const
{
	FVector Here, Right, Down;
	if (!IntersectDesignerPlane(InPixel, InPlaneTransform, Here)
		|| !IntersectDesignerPlane(InPixel + FVector2D(1.0, 0.0), InPlaneTransform, Right)
		|| !IntersectDesignerPlane(InPixel + FVector2D(0.0, 1.0), InPlaneTransform, Down))
	{
		return 0.0;
	}
	// In the plane's own units, which is the frame a position in it is written in: its parent's scale is in here.
	const FVector LocalHere = InPlaneTransform.InverseTransformPosition(Here);
	return FMath::Max(
		FVector::Dist(InPlaneTransform.InverseTransformPosition(Right), LocalHere),
		FVector::Dist(InPlaneTransform.InverseTransformPosition(Down), LocalHere));
}

void FDreamWidgetDesignerViewportClient::DrawWidgetScreenOutline(UDreamWidget* InWidget, FSceneView& View, FCanvas& Canvas,
	const FLinearColor& Color, float Thickness) const
{
	if (!InWidget)return;
	const float Left = -InWidget->GetPivot().X * InWidget->GetWidth();
	const float Right = (1.0f - InWidget->GetPivot().X) * InWidget->GetWidth();
	const float Bottom = -InWidget->GetPivot().Y * InWidget->GetHeight();
	const float Top = (1.0f - InWidget->GetPivot().Y) * InWidget->GetHeight();
	const FTransform& Transform = InWidget->GetWorldTransform();
	TArray<FVector2D> Corners;
	for (const FVector& Local : { FVector(0, Left, Bottom), FVector(0, Right, Bottom), FVector(0, Right, Top), FVector(0, Left, Top) })
	{
		FVector2D Pixel;
		if (!DreamWorldToPixelInFront(View, Transform.TransformPosition(Local), Pixel))return;
		Corners.Add(Pixel / Canvas.GetDPIScale());
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FCanvasLineItem Line(Corners[Index], Corners[(Index + 1) % 4]);
		Line.SetColor(Color);
		Line.LineThickness = Thickness;
		Canvas.DrawItem(Line);
	}
}

void FDreamWidgetDesignerViewportClient::DrawClipMaskOutline(UDreamWidget* InWidget, FSceneView& View, FCanvas& Canvas) const
{
	if (!IsValid(InWidget))return;
	TSharedPtr<FDreamUIClipData> Clip = InWidget->GetClipData().Pin();
	if (!Clip.IsValid() || Clip->GetWidget() != InWidget)return;
	TArray<FDreamUIClipData::FLevel, TInlineAllocator<16>> Levels;
	Clip->CollectLevels(Levels);
	for (const FDreamUIClipData::FLevel& Level : Levels)
	{
		// The widget's own levels only, its mask and the layer below it: the clips around are their widgets' to show.
		if (Level.Node->GetWidget() != InWidget || !Level.IsMasked())continue;
		const bool bBelow = Level.Node->GetKind() == FDreamUIClipData::EKind::Below;
		const int32 Shape = (Level.Mask != nullptr && !bBelow) ? static_cast<int32>(Level.Mask->Shape) : static_cast<int32>(EDreamClipMaskShape::Rect);
		float ParamA = 0.0f, ParamB = 0.0f;
		if (Level.Mask != nullptr && !bBelow)
		{
			FVector4f Packed[DreamUIClipLayout::MaskTexels];
			if (FDreamUIClipMaskMath::PackMask(*Level.Mask, Level.HalfSize, INDEX_NONE, Packed))
			{
				ParamA = Packed[0].Y;
				ParamB = Packed[0].Z;
			}
		}
		const FVector4f Radius(Level.CornerRadius.Y, Level.CornerRadius.X, Level.CornerRadius.W, Level.CornerRadius.Z);
		auto Distance = [&](FVector2f P)
		{
			return Shape == static_cast<int32>(EDreamClipMaskShape::Rect)
				? FDreamUIClipMaskMath::SdRoundRect(P, Level.HalfSize, Radius)
				: FDreamUIClipMaskMath::ShapeDistance(Shape, P, Level.HalfSize, ParamA, ParamB);
		};
		// The outline where the distance crosses zero, found along rays from the centre; a ring's hole is the second
		// crossing, drawn as an outline of its own.
		const float Reach = Level.HalfSize.Size() * 1.5f + 1.0f;
		auto DrawCrossing = [&](bool bInner)
		{
			constexpr int32 Steps = 96;
			TArray<FVector2D, TInlineAllocator<Steps>> Points;
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const float Angle = UE_TWO_PI * Step / Steps;
				const FVector2f Direction(FMath::Sin(Angle), FMath::Cos(Angle));
				float Low = 0.0f, High = Reach;
				if (bInner)
				{
					// Inside the hole the distance is positive: the hole's edge is the first crossing to negative.
					if (Distance(FVector2f::ZeroVector) <= 0.0f)return;
				}
				for (int32 Iteration = 0; Iteration < 24; ++Iteration)
				{
					const float Mid = (Low + High) * 0.5f;
					const float D = Distance(Direction * Mid);
					const bool bPast = bInner ? D <= 0.0f : D > 0.0f;
					(bPast ? High : Low) = Mid;
				}
				const FVector Local(0.0, Direction.X * High, Direction.Y * High);
				FVector2D Pixel;
				if (!DreamWorldToPixelInFront(View, Level.CentreToWorld.TransformPosition(Local), Pixel))return;
				Points.Add(Pixel / Canvas.GetDPIScale());
			}
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				FCanvasLineItem Line(Points[Index], Points[(Index + 1) % Points.Num()]);
				Line.SetColor(bBelow ? FLinearColor(0.35f, 1.0f, 0.55f, 0.9f) : FLinearColor(1.0f, 0.85f, 0.2f, 0.9f));
				Line.LineThickness = 1.0f;
				Canvas.DrawItem(Line);
			}
		};
		DrawCrossing(false);
		if (Shape == static_cast<int32>(EDreamClipMaskShape::Ring))
		{
			DrawCrossing(true);
		}
	}
}

void FDreamWidgetDesignerViewportClient::DrawDesignerCanvasBoundary(FViewport& InViewport, FSceneView& View, FCanvas& Canvas) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	UDreamWidget* RootAgent = Editor.IsValid() ? Editor->GetRootAgentWidget() : nullptr;
	if (!IsValid(RootAgent) || RootAgent->GetWidth() <= 0.0f || RootAgent->GetHeight() <= 0.0f)
	{
		return;
	}

	const float Left = -RootAgent->GetPivot().X * RootAgent->GetWidth();
	const float Right = (1.0f - RootAgent->GetPivot().X) * RootAgent->GetWidth();
	const float Bottom = -RootAgent->GetPivot().Y * RootAgent->GetHeight();
	const float Top = (1.0f - RootAgent->GetPivot().Y) * RootAgent->GetHeight();
	const FTransform& Transform = RootAgent->GetWorldTransform();
	const float DpiScale = Canvas.GetDPIScale();

	TArray<FVector2D> Corners;
	FBox2D Bounds(EForceInit::ForceInit);
	for (const FVector& Local : { FVector(0, Left, Bottom), FVector(0, Right, Bottom), FVector(0, Right, Top), FVector(0, Left, Top) })
	{
		FVector2D Pixel;
		if (!DreamWorldToPixelInFront(View, Transform.TransformPosition(Local), Pixel))
		{
			return;
		}
		Pixel /= DpiScale;
		Corners.Add(Pixel);
		Bounds += Pixel;
	}

	const FVector2D ViewSize = FVector2D(InViewport.GetSizeXY()) / DpiScale;
	const bool bIntersectsViewport = Bounds.Max.X > 0.0f && Bounds.Max.Y > 0.0f
		&& Bounds.Min.X < ViewSize.X && Bounds.Min.Y < ViewSize.Y;
	if (bIntersectsViewport)
	{
		const float MinX = FMath::Clamp(Bounds.Min.X, 0.0f, ViewSize.X);
		const float MaxX = FMath::Clamp(Bounds.Max.X, 0.0f, ViewSize.X);
		const float MinY = FMath::Clamp(Bounds.Min.Y, 0.0f, ViewSize.Y);
		const float MaxY = FMath::Clamp(Bounds.Max.Y, 0.0f, ViewSize.Y);
		const FLinearColor OutsideColor(0.0f, 0.0f, 0.0f, 0.32f);

		auto DrawOutsideTile = [&Canvas, &OutsideColor](const FVector2D& Position, const FVector2D& Size)
		{
			if (Size.X <= 0.0f || Size.Y <= 0.0f)
			{
				return;
			}
			FCanvasTileItem Tile(Position, Size, OutsideColor);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas.DrawItem(Tile);
		};

		DrawOutsideTile(FVector2D::ZeroVector, FVector2D(ViewSize.X, MinY));
		DrawOutsideTile(FVector2D(0.0f, MaxY), FVector2D(ViewSize.X, ViewSize.Y - MaxY));
		DrawOutsideTile(FVector2D(0.0f, MinY), FVector2D(MinX, MaxY - MinY));
		DrawOutsideTile(FVector2D(MaxX, MinY), FVector2D(ViewSize.X - MaxX, MaxY - MinY));
	}

	for (int32 Index = 0; Index < Corners.Num(); ++Index)
	{
		const FVector2D& Start = Corners[Index];
		const FVector2D& End = Corners[(Index + 1) % Corners.Num()];

		FCanvasLineItem Shadow(Start, End);
		Shadow.SetColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
		Shadow.LineThickness = 4.0f;
		Canvas.DrawItem(Shadow);

		FCanvasLineItem Border(Start, End);
		Border.SetColor(FLinearColor(0.72f, 0.82f, 0.9f, 1.0f));
		Border.LineThickness = 2.0f;
		Canvas.DrawItem(Border);
	}
}

void FDreamWidgetDesignerViewportClient::DrawResolutionGuides(FViewport& InViewport, FSceneView& View, FCanvas& Canvas) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	UDreamWidget* RootAgent = Editor.IsValid() ? Editor->GetRootAgentWidget() : nullptr;
	if (!IsValid(RootAgent))
	{
		return;
	}
	// Anchor every resolution rect at the design canvas's top-left corner, mirroring how UMG's
	// designer stacks its device-size overlay.
	const float Left = -RootAgent->GetPivot().X * RootAgent->GetWidth();
	const float Top = (1.0f - RootAgent->GetPivot().Y) * RootAgent->GetHeight();
	const FTransform& Transform = RootAgent->GetWorldTransform();
	const float DpiScale = Canvas.GetDPIScale();
	UFont* Font = GEngine->GetSmallFont();
	// Draw the canvas rect each device resolution actually produces, not the raw resolution: with a
	// scale rule in play those are different rectangles, and the raw one is a shape this prefab will
	// never be laid out at. Resolutions sharing an aspect collapse onto one canvas rect, so dedupe
	// instead of stacking identical outlines and labels on top of each other.
	TArray<FIntPoint> GuideSizes;
	for (const FDreamUIDesignScreenSize& ScreenSize : GetDreamUIDesignScreenSizes())
	{
		FIntPoint GuideSize = ScreenSize.Size;
		float GuideScale = 1.0f;
		Editor->CalculateDesignerCanvasFor(ScreenSize.Size, GuideSize, GuideScale);
		GuideSizes.AddUnique(GuideSize);
	}
	for (int32 Index = 0; Index < GuideSizes.Num(); Index++)
	{
		const FIntPoint Size = GuideSizes[Index];
		const FVector LocalCorners[4] = {
			FVector(0, Left, Top),
			FVector(0, Left + Size.X, Top),
			FVector(0, Left + Size.X, Top - Size.Y),
			FVector(0, Left, Top - Size.Y),
		};
		FVector2D Pixels[4];
		FBox2D Bounds(EForceInit::ForceInit);
		bool bProjected = true;
		for (int32 Corner = 0; Corner < 4; Corner++)
		{
			if (!DreamWorldToPixelInFront(View, Transform.TransformPosition(LocalCorners[Corner]), Pixels[Corner]))
			{
				bProjected = false;
				break;
			}
			Pixels[Corner] /= DpiScale;
			Bounds += Pixels[Corner];
		}
		if (!bProjected)
		{
			continue;
		}
		const float Fade = GuideSizes.Num() > 1 ? (float)Index / (GuideSizes.Num() - 1) : 0.0f;
		const FLinearColor GuideColor = FMath::Lerp(
			FLinearColor(0.05f, 0.45f, 0.95f, 0.85f), FLinearColor(0.65f, 0.85f, 1.0f, 0.85f), Fade);
		for (int32 Corner = 0; Corner < 4; Corner++)
		{
			FCanvasLineItem Line(Pixels[Corner], Pixels[(Corner + 1) % 4]);
			Line.SetColor(GuideColor);
			Line.LineThickness = 1.0f;
			Canvas.DrawItem(Line);
		}
		const FString Label = FString::Printf(TEXT("%d x %d"), Size.X, Size.Y);
		const float LabelWidth = Font ? (float)Font->GetStringSize(*Label) : 60.0f;
		FCanvasTextItem Text(FVector2D(Bounds.Max.X - LabelWidth - 4.0f, Bounds.Max.Y - 16.0f),
			FText::FromString(Label), Font, GuideColor);
		Text.EnableShadow(FLinearColor::Black);
		Canvas.DrawItem(Text);
	}
}

void FDreamWidgetDesignerViewportClient::DrawSafeZoneGuide(FSceneView& View, FCanvas& Canvas) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	UDreamWidget* RootAgent = Editor.IsValid() ? Editor->GetRootAgentWidget() : nullptr;
	if (!IsValid(RootAgent) || RootAgent->GetWidth() <= 0.0f || RootAgent->GetHeight() <= 0.0f)return;
	if (!FSlateApplication::IsInitialized())return;

	// Whatever the platform declares, so a desktop that declares no safe area draws nothing rather
	// than an invented inset. r.DebugSafeZone.TitleRatio is what makes one appear here, and it is the
	// same knob UMG's designer reads.
	FMargin SafeZonePadding;
	FSlateApplication::Get().GetSafeZoneSize(SafeZonePadding, FVector2f(RootAgent->GetWidth(), RootAgent->GetHeight()));
	if (SafeZonePadding.Left <= 0.0f && SafeZonePadding.Right <= 0.0f && SafeZonePadding.Top <= 0.0f && SafeZonePadding.Bottom <= 0.0f)return;

	const FBox2D SafeRect = GetSafeZoneLocalRect(
		FVector2D(RootAgent->GetWidth(), RootAgent->GetHeight()), RootAgent->GetPivot(),
		FVector4(SafeZonePadding.Left, SafeZonePadding.Top, SafeZonePadding.Right, SafeZonePadding.Bottom));
	if (!SafeRect.bIsValid)return;

	const FTransform& Transform = RootAgent->GetWorldTransform();
	const float DpiScale = Canvas.GetDPIScale();
	const FVector LocalCorners[4] = {
		FVector(0, SafeRect.Min.X, SafeRect.Min.Y),
		FVector(0, SafeRect.Max.X, SafeRect.Min.Y),
		FVector(0, SafeRect.Max.X, SafeRect.Max.Y),
		FVector(0, SafeRect.Min.X, SafeRect.Max.Y),
	};
	FVector2D Pixels[4];
	for (int32 Corner = 0; Corner < 4; Corner++)
	{
		if (!DreamWorldToPixelInFront(View, Transform.TransformPosition(LocalCorners[Corner]), Pixels[Corner]))return;
		Pixels[Corner] /= DpiScale;
	}
	const FLinearColor SafeColor(1.0f, 0.78f, 0.2f, 0.85f);
	for (int32 Corner = 0; Corner < 4; Corner++)
	{
		FCanvasLineItem Line(Pixels[Corner], Pixels[(Corner + 1) % 4]);
		Line.SetColor(SafeColor);
		Line.LineThickness = 1.0f;
		Canvas.DrawItem(Line);
	}
	if (UFont* Font = GEngine->GetSmallFont())
	{
		FCanvasTextItem Label(Pixels[3] + FVector2D(4.0f, 2.0f), LOCTEXT("SafeZoneGuide", "safe area"), Font, SafeColor);
		Label.EnableShadow(FLinearColor::Black);
		Canvas.DrawItem(Label);
	}
}

void FDreamWidgetDesignerViewportClient::DrawDesignerRulers(FViewport& InViewport, FSceneView& View, FCanvas& Canvas) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	UDreamWidget* RootAgent = Editor.IsValid() ? Editor->GetRootAgentWidget() : nullptr;
	UFont* Font = GEngine->GetSmallFont();
	if (!IsValid(RootAgent) || Font == nullptr)return;

	// The canvas plane's own axes, projected: Y is right and Z is up in this space, and the pixel
	// scale along each is whatever the camera makes of one unit. Reading it off the projection rather
	// than off the ortho zoom means the ruler cannot disagree with the outlines drawn beside it.
	const FTransform& Transform = RootAgent->GetWorldTransform();
	FVector2D OriginPixel, RightPixel, UpPixel;
	if (!DreamWorldToPixelInFront(View, Transform.TransformPosition(FVector::ZeroVector), OriginPixel)
		|| !DreamWorldToPixelInFront(View, Transform.TransformPosition(FVector(0, 1, 0)), RightPixel)
		|| !DreamWorldToPixelInFront(View, Transform.TransformPosition(FVector(0, 0, 1)), UpPixel))
	{
		return;
	}
	const float DpiScale = Canvas.GetDPIScale();
	OriginPixel /= DpiScale;
	RightPixel /= DpiScale;
	UpPixel /= DpiScale;
	// Signed on purpose: the vertical ruler's units go up while its pixels go down.
	const float ScaleX = RightPixel.X - OriginPixel.X;
	const float ScaleY = UpPixel.Y - OriginPixel.Y;
	if (FMath::Abs(ScaleX) <= UE_SMALL_NUMBER || FMath::Abs(ScaleY) <= UE_SMALL_NUMBER)return;

	const FVector2D ViewSize = FVector2D(InViewport.GetSizeXY()) / DpiScale;
	constexpr float HorizontalThickness = DreamUIRulerHorizontalThickness;
	constexpr float VerticalThickness = DreamUIRulerVerticalThickness;
	constexpr float MinPixelsPerStep = 72.0f;
	constexpr int32 MinorPerMajor = 5;
	if (ViewSize.X <= VerticalThickness || ViewSize.Y <= HorizontalThickness)return;

	const FLinearColor StripColor(0.02f, 0.02f, 0.03f, 0.78f);
	const FLinearColor TickColor(0.55f, 0.60f, 0.68f);
	const FLinearColor LabelColor(0.78f, 0.83f, 0.90f);
	const FLinearColor CursorColor(1.0f, 0.72f, 0.12f);

	auto DrawStrip = [&Canvas, &StripColor](const FVector2D& Position, const FVector2D& Size)
	{
		FCanvasTileItem Tile(Position, Size, StripColor);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas.DrawItem(Tile);
	};
	DrawStrip(FVector2D::ZeroVector, FVector2D(ViewSize.X, HorizontalThickness));
	DrawStrip(FVector2D(0.0f, HorizontalThickness), FVector2D(VerticalThickness, ViewSize.Y - HorizontalThickness));

	auto DrawTick = [&Canvas, &TickColor](const FVector2D& Start, const FVector2D& End)
	{
		FCanvasLineItem Line(Start, End);
		Line.SetColor(TickColor);
		Canvas.DrawItem(Line);
	};
	auto DrawLabel = [&Canvas, Font, &LabelColor](const FVector2D& Position, float Unit)
	{
		// FromInt, not AsNumber: a ruler labelled "1,080" is a number with a comma in it, and the
		// grouping separator is whatever the editor's locale says, which is not a coordinate.
		FCanvasTextItem Text(Position, FText::FromString(FString::FromInt(FMath::RoundToInt(Unit))), Font, LabelColor);
		Text.EnableShadow(FLinearColor::Black);
		Canvas.DrawItem(Text);
	};

	TArray<FDreamUIRulerTick> Ticks;
	// Horizontal: the canvas's X, along the top edge, over the part of it the vertical ruler leaves.
	{
		const float StartUnit = (VerticalThickness - OriginPixel.X) / ScaleX;
		const float EndUnit = (ViewSize.X - OriginPixel.X) / ScaleX;
		const float Step = ChooseDreamUIRulerStep(FMath::Abs(ScaleX), MinPixelsPerStep);
		BuildDreamUIRulerTicks(FMath::Min(StartUnit, EndUnit), FMath::Max(StartUnit, EndUnit), Step, MinorPerMajor,
			[&OriginPixel, ScaleX](float Unit) { return OriginPixel.X + Unit * ScaleX; }, Ticks);
		for (const FDreamUIRulerTick& Tick : Ticks)
		{
			const float Length = Tick.bMajor ? HorizontalThickness : HorizontalThickness * 0.4f;
			DrawTick(FVector2D(Tick.Pixel, HorizontalThickness - Length), FVector2D(Tick.Pixel, HorizontalThickness));
			if (Tick.bMajor)DrawLabel(FVector2D(Tick.Pixel + 3.0f, 1.0f), Tick.Unit);
		}
	}
	// Vertical: the canvas's Y, down the left edge, below the horizontal ruler.
	{
		const float StartUnit = (HorizontalThickness - OriginPixel.Y) / ScaleY;
		const float EndUnit = (ViewSize.Y - OriginPixel.Y) / ScaleY;
		const float Step = ChooseDreamUIRulerStep(FMath::Abs(ScaleY), MinPixelsPerStep);
		BuildDreamUIRulerTicks(FMath::Min(StartUnit, EndUnit), FMath::Max(StartUnit, EndUnit), Step, MinorPerMajor,
			[&OriginPixel, ScaleY](float Unit) { return OriginPixel.Y + Unit * ScaleY; }, Ticks);
		for (const FDreamUIRulerTick& Tick : Ticks)
		{
			if (Tick.Pixel < HorizontalThickness)continue;
			const float Length = Tick.bMajor ? VerticalThickness : VerticalThickness * 0.25f;
			DrawTick(FVector2D(VerticalThickness - Length, Tick.Pixel), FVector2D(VerticalThickness, Tick.Pixel));
			if (Tick.bMajor)DrawLabel(FVector2D(2.0f, Tick.Pixel + 1.0f), Tick.Unit);
		}
	}
	// Where the cursor is on each ruler. The readout in the corner says the same thing in numbers;
	// this is the half of it that answers "and where is that on the canvas" without reading them.
	if (bCursorInViewport)
	{
		const FVector2D Cursor = FVector2D(HoverPixel) / DpiScale;
		FCanvasLineItem Horizontal(FVector2D(Cursor.X, 0.0f), FVector2D(Cursor.X, HorizontalThickness));
		Horizontal.SetColor(CursorColor);
		Canvas.DrawItem(Horizontal);
		FCanvasLineItem Vertical(FVector2D(0.0f, Cursor.Y), FVector2D(VerticalThickness, Cursor.Y));
		Vertical.SetColor(CursorColor);
		Canvas.DrawItem(Vertical);
	}
}

void FDreamWidgetDesignerViewportClient::DrawCursorReadout(FViewport& InViewport, FSceneView& View, FCanvas& Canvas) const
{
	if (!bCursorInViewport)return;
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	UDreamWidget* RootAgent = Editor.IsValid() ? Editor->GetRootAgentWidget() : nullptr;
	UFont* Font = GEngine->GetSmallFont();
	if (!IsValid(RootAgent) || Font == nullptr)return;

	const FTransform& Transform = RootAgent->GetWorldTransform();
	FVector RayOrigin, RayDirection;
	FSceneView::DeprojectScreenToWorld(FVector2D(HoverPixel.X, HoverPixel.Y), View.UnscaledViewRect,
		DreamGUICompat::ClipToWorld(View.ViewMatrices), RayOrigin, RayDirection);
	const FVector OnPlane = FMath::LinePlaneIntersection(RayOrigin, RayOrigin + RayDirection * 100000000.0,
		Transform.GetLocation(), Transform.GetUnitAxis(EAxis::X));
	// The canvas's own rect space -- X right, Y up, measured from its pivot -- which is the space the
	// details panel's numbers are written in. Reporting screen-style top-left units instead would
	// read as a position nothing in this editor can be set to.
	const FVector Local = Transform.InverseTransformPosition(OnPlane);

	const float DpiScale = Canvas.GetDPIScale();
	const FVector2D ViewSize = FVector2D(InViewport.GetSizeXY()) / DpiScale;
	// Clear of the vertical ruler, which occupies this corner when it is on.
	const float ReadoutLeft = 8.0f + (Editor->GetShowDesignerRulers() ? DreamUIRulerVerticalThickness : 0.0f);
	FCanvasTextItem Readout(FVector2D(ReadoutLeft, ViewSize.Y - 18.0f),
		FText::FromString(FString::Printf(TEXT("%.0f, %.0f"), Local.Y, Local.Z)), Font, FLinearColor(0.72f, 0.78f, 0.85f));
	Readout.EnableShadow(FLinearColor::Black);
	Canvas.DrawItem(Readout);
}

void FDreamWidgetDesignerViewportClient::DrawShippedImageOutline(UDreamWidget* InWidget, FSceneView& View, FCanvas& Canvas) const
{
	// Where the widget actually draws, marked on a surface whose handles deliberately stay where it
	// is LAID OUT.
	//
	// The 2D view now projects through the canvas, so a widget inside a Perspective scope is drawn
	// away from its layout rect. The selection outline and its eight handles could have followed it
	// there, and were not, on purpose: the drag path deprojects onto the layout plane, and the drawn
	// surface sits at a different depth, so a handle drawn on one and dragged against the other
	// stops tracking the cursor by the ratio of those depths. Handles that do not stick to the
	// cursor are the worst thing that can happen to a design surface, and the layout rect is also
	// what the numbers in the panel mean. So the blue outline says where it is laid out, and this
	// one says where it lands.
	//
	// Still computed by folding onto the canvas plane rather than by projecting the drawn corners
	// directly, because both paths have to work: under the canvas view the two agree exactly, and
	// under the orthographic fallback -- a world-space canvas, or a canvas that cannot see its own
	// plane -- folding is the only thing that makes the foreshortening visible at all.
	if (!IsValid(InWidget))return;
	UDreamCanvas* RootCanvas = GetPreviewRootCanvas();
	if (RootCanvas == nullptr
		|| RootCanvas->IsRenderToWorldSpace()
		|| RootCanvas->GetProjectionType() != ECameraProjectionMode::Perspective)
	{
		return;//no virtual camera to ship through, so the shipped image IS the layout
	}

	const float Left = -InWidget->GetPivot().X * InWidget->GetWidth();
	const float Right = (1.0f - InWidget->GetPivot().X) * InWidget->GetWidth();
	const float Bottom = -InWidget->GetPivot().Y * InWidget->GetHeight();
	const float Top = (1.0f - InWidget->GetPivot().Y) * InWidget->GetHeight();
	const FTransform& LayoutTransform = InWidget->GetWorldTransform();
	const float DpiScale = Canvas.GetDPIScale();

	TArray<FVector2D> Shipped;
	double MaxDeviation = 0.0;
	for (const FVector& Local : { FVector(0, Left, Bottom), FVector(0, Right, Bottom), FVector(0, Right, Top), FVector(0, Left, Top) })
	{
		FVector OnPlane;
		if (!RootCanvas->ProjectWorldPointOntoCanvasPlane(FVector(InWidget->GetWorldMatrix().TransformPosition(Local)), OnPlane))return;
		FVector2D Pixel, LayoutPixel;
		if (!DreamWorldToPixelInFront(View, OnPlane, Pixel))return;
		if (!DreamWorldToPixelInFront(View, LayoutTransform.TransformPosition(Local), LayoutPixel))return;
		MaxDeviation = FMath::Max(MaxDeviation, FVector2D::Distance(Pixel, LayoutPixel));
		Shipped.Add(Pixel / DpiScale);
	}
	// Silent when the two coincide. Flat content ships where it is laid out, so drawing this
	// unconditionally would put a second outline on every selection forever and train authors to
	// ignore it -- costing exactly the cases it exists to show.
	if (MaxDeviation <= 1.0)return;

	const FLinearColor ShippedColor(1.0f, 0.35f, 0.75f);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FCanvasLineItem Line(Shipped[Index], Shipped[(Index + 1) % 4]);
		Line.SetColor(ShippedColor);
		Line.LineThickness = 1.5f;
		Canvas.DrawItem(Line);
	}
	FBox2D ShippedBounds(EForceInit::ForceInit);
	for (const FVector2D& Corner : Shipped)ShippedBounds += Corner;
	FCanvasTextItem Label(FVector2D(ShippedBounds.Min.X, ShippedBounds.Max.Y + 2.0f),
		NSLOCTEXT("DreamWidgetDesigner", "ShippedImageOutline", "shipped"),
		GEngine->GetSmallFont(), ShippedColor);
	Label.EnableShadow(FLinearColor::Black);
	Canvas.DrawItem(Label);
}

void FDreamWidgetDesignerViewportClient::DrawDesignerOverlay(FViewport& InViewport, FSceneView& View, FCanvas& Canvas)
{
	// Drop feedback, hover and the marquee answer "what is this gesture about to do", so they are
	// not what the chrome switch is for -- turning them off mid-drag would leave a gesture running
	// with nothing on screen saying so. They also project through whatever camera is in use, so
	// unlike the plane-bound chrome below they do not belong behind the ortho gate either.
	if (PaletteDropPreviewWidget.IsValid())
	{
		DrawWidgetScreenOutline(PaletteDropPreviewWidget.Get(), View, Canvas, FLinearColor(1.0f, 0.55f, 0.05f), 2.0f);
	}
	DrawHoverOutline(View, Canvas);
	DrawDesignerMarquee(Canvas);
	// What remains is the editor talking about the prefab rather than the prefab itself, so one
	// switch turns the lot off and leaves the art on its own. Only the drawing goes: the handles
	// stay where they were and stay grabbable, because hiding a gesture is not taking it away.
	if (DesignerPtr.IsValid() && !DesignerPtr.Pin()->GetShowDesignerChrome())return;
	// The canvas boundary, the guides, the readout and the shipped outline all talk about the
	// canvas plane, which only the designer view looks at square-on.
	if (IsOrtho())
	{
		DrawDesignerCanvasBoundary(InViewport, View, Canvas);
		if (DesignerPtr.IsValid() && DesignerPtr.Pin()->GetShowResolutionGuides())
		{
			DrawResolutionGuides(InViewport, View, Canvas);
		}
		// Its own switch. The safe area used to be drawn only inside the branch above, so an author
		// who wanted to know whether a TV would crop their HUD had to put six device rectangles over
		// the screen they were designing to find out.
		if (DesignerPtr.IsValid() && DesignerPtr.Pin()->GetShowSafeZone())
		{
			DrawSafeZoneGuide(View, Canvas);
		}
		DrawLayoutDebugOverlay(InViewport, Canvas);
		DrawCursorReadout(InViewport, View, Canvas);
		if (DesignerPtr.IsValid())
		{
			for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerPtr.Pin()->GetSelectedWidgets())
			{
				DrawShippedImageOutline(WeakWidget.Get(), View, Canvas);
			}
		}
	}
	if (DesignerPtr.IsValid() && DesignerPtr.Pin()->GetShowClipMasks())
	{
		for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerPtr.Pin()->GetSelectedWidgets())
		{
			DrawClipMaskOutline(WeakWidget.Get(), View, Canvas);
		}
	}
	DrawDesignerHandles(View, Canvas);
	// The selection outline and its handles follow the widget wherever the camera is.
	if (!UpdateDesignerScreenGeometry(View))return;
	const float DpiScale = Canvas.GetDPIScale();
	const FLinearColor OutlineColor(0.1f, 0.65f, 1.0f);
	for (int32 Index = 0; Index < DesignerScreenCorners.Num(); ++Index)
	{
		FCanvasLineItem Line(DesignerScreenCorners[Index] / DpiScale, DesignerScreenCorners[(Index + 1) % DesignerScreenCorners.Num()] / DpiScale);
		Line.SetColor(OutlineColor);
		Line.LineThickness = 1.5f;
		Canvas.DrawItem(Line);
	}
	// Before the square handles, so the top edge's handle sits over the foot of the rotate handle's stem.
	DrawRotateHandle(Canvas);
	for (const auto& Pair : DesignerHandlePositions)
	{
		if (Pair.Key == EDesignerHandle::Rotate)continue;
		const bool bPivot = Pair.Key == EDesignerHandle::Pivot;
		const float Size = bPivot ? 7.0f : 8.0f;
		FCanvasTileItem Tile(Pair.Value / DpiScale - FVector2D(Size * 0.5f), FVector2D(Size),
			bPivot ? FLinearColor(1.0f, 0.7f, 0.05f) : FLinearColor(0.05f, 0.45f, 0.9f));
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas.DrawItem(Tile);
	}
	DrawAnchorMedallion(Canvas);
	if (DesignerPtr.IsValid() && DesignerPtr.Pin()->GetSelectedWidgets().Num() == 1)
	{
		if (UDreamWidget* SelectedWidget = DesignerPtr.Pin()->GetSelectedWidgets()[0].Get())
		{
			FCanvasTextItem SizeText(DesignerScreenBounds.Min / DpiScale + FVector2D(0, -16),
				FText::FromString(FString::Printf(TEXT("%.0f x %.0f"), SelectedWidget->GetWidth(), SelectedWidget->GetHeight())),
				GEngine->GetSmallFont(), FLinearColor::White);
			SizeText.EnableShadow(FLinearColor::Black);
			Canvas.DrawItem(SizeText);
		}
	}
	if (bDesignerDragging && DesignerPtr.IsValid() && DesignerPtr.Pin()->GetShowDesignerGuides())
	{
		const FVector2D ViewSize = FVector2D(InViewport.GetSizeXY()) / DpiScale;
		if (DesignerGuideX.IsSet())
		{
			const float X = DesignerGuideX.GetValue() / DpiScale;
			FCanvasLineItem Guide(FVector2D(X, 0), FVector2D(X, ViewSize.Y));
			Guide.SetColor(FLinearColor(1.0f, 0.25f, 0.65f, 0.9f));
			Canvas.DrawItem(Guide);
		}
		if (DesignerGuideY.IsSet())
		{
			const float Y = DesignerGuideY.GetValue() / DpiScale;
			FCanvasLineItem Guide(FVector2D(0, Y), FVector2D(ViewSize.X, Y));
			Guide.SetColor(FLinearColor(1.0f, 0.25f, 0.65f, 0.9f));
			Canvas.DrawItem(Guide);
		}
	}
}

void FDreamWidgetDesignerViewportClient::DrawRotateHandle(FCanvas& Canvas) const
{
	const FVector2D* Handle = DesignerHandlePositions.Find(EDesignerHandle::Rotate);
	if (Handle == nullptr || DesignerScreenCorners.Num() != 4)return;
	const float DpiScale = Canvas.GetDPIScale();
	const FLinearColor OutlineColor(0.1f, 0.65f, 1.0f);
	// A disc on a short stem from the middle of the top edge, the shape design tools give the handle that turns a shape,
	// so it reads as something other than one more resize square.
	FCanvasLineItem Stem((DesignerScreenCorners[2] + DesignerScreenCorners[3]) * 0.5f / DpiScale, *Handle / DpiScale);
	Stem.SetColor(OutlineColor);
	Stem.LineThickness = 1.5f;
	Canvas.DrawItem(Stem);
	FCanvasNGonItem Rim(*Handle / DpiScale, FVector2D(5.0f), 16, OutlineColor);
	Rim.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Rim);
	FCanvasNGonItem Face(*Handle / DpiScale, FVector2D(3.0f), 16, FLinearColor(0.9f, 0.95f, 1.0f));
	Face.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Face);
	// While it is held, the angle it has reached: with Shift taking it in fifteen-degree steps, the number is how an
	// author knows which step it is on.
	if (!bDesignerDragging || ActiveDesignerHandle != EDesignerHandle::Rotate || DesignerSnapshots.IsEmpty())return;
	const UDreamWidget* Turned = DesignerSnapshots[0].Widget.Get();
	UFont* Font = GEngine != nullptr ? GEngine->GetSmallFont() : nullptr;
	if (Turned == nullptr || Font == nullptr)return;
	FCanvasTextItem AngleText(*Handle / DpiScale + FVector2D(10.0f, -6.0f),
		FText::FromString(FString::Printf(TEXT("%.1f\u00B0"), Turned->GetRelativeRotationEuler().Roll)), Font, FLinearColor::White);
	AngleText.EnableShadow(FLinearColor::Black);
	Canvas.DrawItem(AngleText);
}

void FDreamWidgetDesignerViewportClient::DrawAnchorMedallion(FCanvas& Canvas) const
{
	if (DesignerAnchorSpaceCorners.Num() != 4 || DesignerAnchorHandlePositions.IsEmpty())return;
	const float DpiScale = Canvas.GetDPIScale();
	// The parent's rect is the anchor space, and the whole point of drawing it is that a fraction
	// means nothing without the thing it is a fraction of.
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FCanvasLineItem Line(DesignerAnchorSpaceCorners[Index] / DpiScale, DesignerAnchorSpaceCorners[(Index + 1) % 4] / DpiScale);
		Line.SetColor(FLinearColor(0.08f, 0.4f, 0.22f));
		Canvas.DrawItem(Line);
	}
	for (const auto& Pair : DesignerAnchorHandlePositions)
	{
		constexpr float Size = 8.0f;
		FCanvasTileItem Tile(Pair.Value / DpiScale - FVector2D(Size * 0.5f), FVector2D(Size), FLinearColor(0.15f, 0.9f, 0.5f));
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas.DrawItem(Tile);
	}
}

FBox2D FDreamWidgetDesignerViewportClient::GetDesignerMarqueeBox() const
{
	FBox2D Box(EForceInit::ForceInit);
	Box += DesignerMarqueePressPixel;
	Box += DesignerMarqueeCurrentPixel;
	return Box;
}

void FDreamWidgetDesignerViewportClient::DrawDesignerMarquee(FCanvas& Canvas) const
{
	if (!bDesignerMarqueeActive)return;
	const float DpiScale = Canvas.GetDPIScale();
	const FBox2D Box = GetDesignerMarqueeBox();
	FCanvasTileItem Fill(Box.Min / DpiScale, Box.GetSize() / DpiScale, FLinearColor(0.1f, 0.65f, 1.0f, 0.12f));
	Fill.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Fill);
	const FVector2D Corners[4] = { Box.Min, FVector2D(Box.Max.X, Box.Min.Y), Box.Max, FVector2D(Box.Min.X, Box.Max.Y) };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FCanvasLineItem Line(Corners[Index] / DpiScale, Corners[(Index + 1) % 4] / DpiScale);
		Line.SetColor(FLinearColor(0.1f, 0.65f, 1.0f));
		Canvas.DrawItem(Line);
	}
}

void FDreamWidgetDesignerViewportClient::DrawLayoutDebugOverlay(FViewport& InViewport, FCanvas& Canvas) const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	if (!Editor.IsValid() || !Editor->GetShowLayoutDebug() || Editor->GetSelectedWidgets().Num() != 1)
	{
		return;
	}

	UDreamWidget* SelectedWidget = Editor->GetSelectedWidgets()[0].Get();
	if (!IsValid(SelectedWidget))
	{
		return;
	}
	UDreamLayoutContainer* Layout = nullptr;
	if (UDreamWidget* Parent = SelectedWidget->GetParent(); IsValid(Parent))
	{
		Layout = Parent->GetLayoutContainer();
	}
	if (!IsValid(Layout))
	{
		Layout = SelectedWidget->GetLayoutContainer();
	}
	FDreamLayoutDebugInfo Info;
	if (!IsValid(Layout) || !Layout->GetLayoutDebugInfo(SelectedWidget, Info))
	{
		return;
	}

	auto SizeLine = [](const TCHAR* Label, const FVector2D& Value)
	{
		return FString::Printf(TEXT("%s %.1f x %.1f"), Label, Value.X, Value.Y);
	};
	auto Compact = [](const FString& Value)
	{
		return Value.Len() > 76 ? Value.Left(73) + TEXT("...") : Value;
	};
	const TArray<FString> Lines = {
		Compact(Info.Algorithm),
		SizeLine(TEXT("Desired"), Info.DesiredSize),
		FString::Printf(TEXT("Arranged %.1f x %.1f at %.1f, %.1f"), Info.ArrangedSize.X, Info.ArrangedSize.Y,
			Info.ArrangedPosition.X, Info.ArrangedPosition.Y),
		SizeLine(TEXT("Authored"), Info.AuthoredSize) + TEXT("   ") + SizeLine(TEXT("Bounds"), Info.ContentBounds),
		Compact(FString(TEXT("Slot: ")) + Info.SlotRule),
		Compact(FString(TEXT("Position: ")) + Info.PositionOwner),
		Compact(FString(TEXT("Size: ")) + Info.SizeOwner),
		Compact(FString(TEXT("Clipping: ")) + Info.Clipping),
	};

	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!Font)
	{
		return;
	}
	const float DpiScale = Canvas.GetDPIScale();
	const FVector2D ViewSize = FVector2D(InViewport.GetSizeXY()) / DpiScale;
	const float LineHeight = Font->GetMaxCharHeight() + 3.0f;
	const FVector2D Padding(10.0f, 8.0f);
	float TextWidth = 0.0f;
	for (const FString& Line : Lines)
	{
		TextWidth = FMath::Max(TextWidth, static_cast<float>(Font->GetStringSize(*Line)));
	}
	const float MaxPanelWidth = FMath::Max(240.0f, ViewSize.X - 24.0f);
	const FVector2D PanelSize(FMath::Min(TextWidth + Padding.X * 2.0f, MaxPanelWidth),
		Lines.Num() * LineHeight + Padding.Y * 2.0f);
	const FVector2D PanelPosition(FMath::Max(12.0f, ViewSize.X - PanelSize.X - 12.0f), 42.0f);
	FCanvasTileItem Background(PanelPosition, PanelSize, FLinearColor(0.015f, 0.02f, 0.025f, 0.9f));
	Background.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Background);

	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		FCanvasTextItem Text(PanelPosition + Padding + FVector2D(0.0f, Index * LineHeight),
			FText::FromString(Lines[Index]), Font,
			Index == 0 ? FLinearColor(0.2f, 0.75f, 1.0f) : FLinearColor::White);
		Text.EnableShadow(FLinearColor::Black);
		Canvas.DrawItem(Text);
	}
}

void FDreamWidgetDesignerViewportClient::ReceivedFocus(FViewport* InViewport)
{
	if (!bReceivedFocusRecently)
	{ 
		bReceivedFocusRecently = true;

		// A few frames can pass between receiving focus and processing a click, so we use a timer to track whether we have recently received focus.
		FTimerDelegate ResetFocusReceivedTimer;
		ResetFocusReceivedTimer.BindLambda([&]()
			{
				bReceivedFocusRecently = false;
				FocusTimerHandle.Invalidate(); // The timer will only execute once, so we can invalidate now.
			});
		GEditor->GetTimerManager()->SetTimer(FocusTimerHandle, ResetFocusReceivedTimer, 0.1f, false);
	}

	FEditorViewportClient::ReceivedFocus(InViewport);
}

void FDreamWidgetDesignerViewportClient::LostFocus(FViewport* InViewport)
{
	if (bDesignerDragging)FinishDesignerDrag(true);
	if (IsDraggingDesignerHandle())FinishDesignerHandleDrag(true);
	// An arrow held while the focus went never sends its release here.
	EndNudgeTransaction();
	bDesignerMarqueePending = false;
	bDesignerMarqueeActive = false;
	bRightMouseButtonDown = false;
	bRightMouseMoved = false;
	RightMouseDownPosition = FIntPoint::ZeroValue;
	FEditorViewportClient::LostFocus(InViewport);

	GEditor->SetPreviewMeshMode(false);
}

void FDreamWidgetDesignerViewportClient::Tick(float DeltaSeconds)
{
	FEditorViewportClient::Tick(DeltaSeconds);

	TickWorld(DeltaSeconds);

	SyncViewFOVToCanvas();

	if (bDesignerDragPending)TryPromoteDesignerDrag();
	if (bDesignerDragging)UpdateDesignerDrag();
	if (IsDraggingDesignerHandle())UpdateDesignerHandleDrag();
	if (bDesignerMarqueePending)TryPromoteDesignerMarquee();
	UpdateHoveredWidget();

	// With realtime off the world still ticks every frame -- tweens and animations go on advancing -- but
	// the scene is only drawn when asked. This is the asking for everything nothing else announces: a
	// value edited in a panel, a tween, a canvas that rebuilt its geometry. Four times a second is often
	// enough that none of those looks lost, and a small fraction of drawing the scene every frame.
	if (!IsRealtime())
	{
		constexpr double IdleRedrawIntervalSeconds = 0.25;
		const double Now = FPlatformTime::Seconds();
		if (Now - LastIdleRedrawSeconds >= IdleRedrawIntervalSeconds)
		{
			LastIdleRedrawSeconds = Now;
			Invalidate(false, false);
		}
	}
}


bool FDreamWidgetDesignerViewportClient::HandleDesignerInputKey(const FInputKeyEventArgs& EventArgs)
{
	if (!DesignerPtr.IsValid())return false;
	if (IsDraggingDesignerHandle() && EventArgs.Event == IE_Pressed && EventArgs.Key == EKeys::Escape)
	{
		FinishDesignerHandleDrag(true);
		return true;
	}
	if (IsDraggingDesignerHandle() && EventArgs.Event == IE_Released && EventArgs.Key == EKeys::LeftMouseButton)
	{
		FinishDesignerHandleDrag(false);
		return true;
	}
	if (bSwallowNextLeftRelease && EventArgs.Key == EKeys::LeftMouseButton && EventArgs.Event == IE_Released)
	{
		bSwallowNextLeftRelease = false;
		return true;
	}
	// A double click is offered to the handles' providers first: on a gradient's line it adds a stop.
	if (EventArgs.Key == EKeys::LeftMouseButton && EventArgs.Event == IE_DoubleClick && EventArgs.Viewport != nullptr
		&& !bDesignerDragging && !bDesignerDragPending && !IsDraggingDesignerHandle()
		&& HandleDesignerDoubleClick(FVector2D(EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY())))
	{
		bDesignerMarqueePending = false;
		bDesignerMarqueeActive = false;
		bSwallowNextLeftRelease = true;
		return true;
	}
	// Tab: the selection's next kind of handles, or none -- the selection box alone -- after the last.
	if (EventArgs.Key == EKeys::Tab && EventArgs.Event == IE_Pressed && !IsCtrlPressed() && !IsAltPressed() && !IsShiftPressed()
		&& !bDesignerDragging && !bDesignerDragPending && CycleDesignerHandles())
	{
		return true;
	}
	if (EventArgs.Key == EKeys::Escape && EventArgs.Event == IE_Pressed && (bDesignerDragging || bDesignerDragPending || bDesignerMarqueePending))
	{
		bDesignerDragPending = false;
		PendingDesignerHandle = EDesignerHandle::None;
		bDesignerMarqueePending = false;
		bDesignerMarqueeActive = false;
		if (bDesignerDragging)FinishDesignerDrag(true);
		return true;
	}
	if (EventArgs.Key != EKeys::LeftMouseButton)return false;
	// The animation-mode chip's close button beats every designer gesture.
	if (EventArgs.Event == IE_Pressed && AnimationChipCloseRect.bIsValid && EventArgs.Viewport != nullptr)
	{
		FIntPoint MousePos;
		EventArgs.Viewport->GetMousePos(MousePos);
		if (AnimationChipCloseRect.IsInside(FVector2D(MousePos)))
		{
			if (const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin())
			{
				if (const TSharedPtr<SDreamWidgetAnimationEditor> SequencerEditor = DesignerEditor->GetSequencerEditor())
				{
					SequencerEditor->ClearAnimationSelection();
				}
			}
			return true;
		}
	}
	if (EventArgs.Event == IE_Released)
	{
		if (bDesignerDragging)
		{
			FinishDesignerDrag(false);
			return true;
		}
		if (bDesignerDragPending)
		{
			// The press never travelled, so it was a click. The Move "handle" is the whole selection
			// rectangle, and a click inside it has to be able to select the child sitting there --
			// otherwise nothing inside a selected panel is ever reachable with the mouse. The edge,
			// corner and pivot handles keep swallowing it: there is nothing under them to select.
			// Anchor markers land in the middle of a centre-anchored widget, so swallowing their
			// click would put four dead discs over exactly the place you click to reach a child.
			const bool bWasMove = PendingDesignerHandle == EDesignerHandle::Move || IsAnchorHandle(PendingDesignerHandle);
			bDesignerDragPending = false;
			PendingDesignerHandle = EDesignerHandle::None;
			if (bWasMove && EventArgs.Viewport)
			{
				SelectWidgetAtPixel(FVector2D(EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY()), IsCtrlPressed());
			}
			return true;
		}
		// A marquee is never consumed on release. One that never travelled has to reach the backdrop
		// click that clears the selection; one that did is already past the engine's own click
		// threshold, so ProcessClick will not fire behind it and undo what the marquee just selected.
		if (bDesignerMarqueePending)FinishDesignerMarquee();
		return false;
	}
	if (EventArgs.Event != IE_Pressed || bDesignerDragging || bDesignerDragPending || IsDraggingDesignerHandle() || !Viewport)return false;
	// A provider's handle -- a lattice's point, a path's, a gradient's end or stop -- is smaller than any of the selection's
	// own handles and sits inside the selection, so it is tried first.
	{
		const FVector2D Pixel(EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY());
		FDesignerHandleHit Hit;
		if (HitTestDesignerHandles(Pixel, Hit) && BeginDesignerHandleDrag(Hit, Pixel))
		{
			KeepTickingThroughGesture();
			return true;
		}
	}

	FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(Viewport, GetScene(), EngineShowFlags));
	FSceneView* View = CalcSceneView(&ViewFamily);
	const FVector2D MousePixel(EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY());
	// No selection means no handles, but it is also the state a marquee is most often started from,
	// so a press that finds no geometry has to fall through to the empty-space case, not bail out.
	const EDesignerHandle HitHandle = View && UpdateDesignerScreenGeometry(*View) ? HitTestDesignerHandle(MousePixel) : EDesignerHandle::None;
	if (HitHandle == EDesignerHandle::None)
	{
		// In the perspective view a left drag on empty space is the camera's, and a click is the
		// engine's to resolve against the gizmo and the hit proxies. Only the designer marquees.
		if (!IsOrtho())return false;
		// Any press that missed every handle arms a marquee, and consumes nothing: until it travels
		// it is still the plain click, which goes on selecting or clearing exactly as it did.
		// Asking for nothing under the cursor first would arm nowhere -- the prefab root's own rect
		// covers the canvas, so a pick always answers something.
		bDesignerMarqueePending = true;
		bDesignerMarqueeActive = false;
		DesignerMarqueePressPixel = MousePixel;
		DesignerMarqueeCurrentPixel = MousePixel;
		KeepTickingThroughGesture();
		return false;
	}
	if (!CanBeginDesignerDrag(HitHandle))return false;

	// Consume the press, but stay a click until the mouse actually travels. Opening the transaction
	// here instead would put an empty "Transform Widgets" entry on the undo stack for every click.
	PendingDesignerHandle = HitHandle;
	bDesignerDragPending = true;
	DesignerPressPixel = MousePixel;
	KeepTickingThroughGesture();
	return true;
}

bool FDreamWidgetDesignerViewportClient::CanBeginDesignerDrag(EDesignerHandle InHandle) const
{
	if (!DesignerPtr.IsValid())return false;
	int32 DraggableCount = 0;
	for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerPtr.Pin()->GetSelectedWidgets())
	{
		if (UDreamWidget* SelectedWidget = WeakWidget.Get())
		{
			if (!DesignerPtr.Pin()->IsWidgetLockedForInteraction(SelectedWidget))DraggableCount++;
		}
	}
	if (DraggableCount == 0)return false;
	return InHandle == EDesignerHandle::Move || DraggableCount == 1;
}

void FDreamWidgetDesignerViewportClient::TryPromoteDesignerDrag()
{
	if (!bDesignerDragPending || !Viewport)return;
	const FVector2D MousePixel(Viewport->GetMouseX(), Viewport->GetMouseY());
	const FVector2D Travel = MousePixel - DesignerPressPixel;
	if (FMath::Square(Travel.X) + FMath::Square(Travel.Y) < MOUSE_CLICK_DRAG_DELTA)return;
	const EDesignerHandle Handle = PendingDesignerHandle;
	bDesignerDragPending = false;
	PendingDesignerHandle = EDesignerHandle::None;
	BeginDesignerDrag(Handle, DesignerPressPixel);
}

void FDreamWidgetDesignerViewportClient::TryPromoteDesignerMarquee()
{
	if (!bDesignerMarqueePending || !Viewport)return;
	DesignerMarqueeCurrentPixel = FVector2D(Viewport->GetMouseX(), Viewport->GetMouseY());
	if (!bDesignerMarqueeActive)
	{
		const FVector2D Travel = DesignerMarqueeCurrentPixel - DesignerMarqueePressPixel;
		if (FMath::Square(Travel.X) + FMath::Square(Travel.Y) < MOUSE_CLICK_DRAG_DELTA)return;
		bDesignerMarqueeActive = true;
	}
	Invalidate();
}

void FDreamWidgetDesignerViewportClient::FinishDesignerMarquee()
{
	const bool bWasActive = bDesignerMarqueeActive;
	const FBox2D Box = GetDesignerMarqueeBox();
	bDesignerMarqueePending = false;
	bDesignerMarqueeActive = false;
	if (!bWasActive || !DesignerPtr.IsValid() || !Viewport)return;
	FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(Viewport, GetScene(), EngineShowFlags));
	FSceneView* View = CalcSceneView(&ViewFamily);
	if (!View)return;

	TArray<UDreamWidget*> Widgets;
	DreamUIWidgetPicking::CollectPickableWidgets(GetWorld(), Widgets);
	// The asset's own widgets only: the canvas agent and the preview wrapper hold every other widget, so a marquee caught
	// them every time, and a selection holding them is one every command acts on nothing in.
	Widgets.RemoveAll([this](const UDreamWidget* Candidate) { return !IsAuthoredPreviewWidget(Candidate); });
	TArray<UDreamWidget*> Caught;
	TSet<const UDreamWidget*> Whole;
	TArray<FVector2D> Corners;
	for (UDreamWidget* Candidate : Widgets)
	{
		// The gates picking applies, for the same reasons: the render-visible flag already folds in
		// hidden-in-designer, and a locked widget is not selectable by any gesture.
		if (!IsValid(Candidate) || !Candidate->GetRenderVisibleInHierarchy())continue;
		if (DesignerPtr.Pin()->IsWidgetLockedForInteraction(Candidate))continue;
		if (!DreamProjectWidgetCorners(*View, Candidate, Corners))continue;
		// What the box was drawn ON holds all of it -- the root, a panel the drag started inside -- and is not caught.
		if (!DoesMarqueeMeetQuad(Box, Corners) || DoesQuadHoldMarquee(Box, Corners))continue;
		Caught.Add(Candidate);
		if (DoesMarqueeHoldQuad(Box, Corners))Whole.Add(Candidate);
	}

	TArray<UDreamWidget*> Current;
	for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerPtr.Pin()->GetSelectedWidgets())
	{
		if (UDreamWidget* SelectedWidget = WeakWidget.Get())Current.Add(SelectedWidget);
	}
	const EMarqueeMode Mode = IsCtrlPressed() ? EMarqueeMode::Add : (IsAltPressed() ? EMarqueeMode::Remove : EMarqueeMode::Replace);
	// Selecting: what the box was drawn around (ReduceMarqueeCatch). Removing: everything it met, children included.
	if (Mode != EMarqueeMode::Remove)ReduceMarqueeCatch(Caught, Whole);
	TSet<UDreamWidget*> NewSelection;
	CombineMarqueeSelection(Mode, Current, Caught, NewSelection);
	// SelectWidgets' append mode toggles rather than adds, so the finished set is handed over whole
	// instead: add and remove then mean what they say whatever happened to be selected already.
	DesignerPtr.Pin()->SelectWidgets(NewSelection, false);
	Invalidate();
}

void FDreamWidgetDesignerViewportClient::SelectWidgetAtPixel(const FVector2D& InPixel, bool bIsControlDown)
{
	if (!DesignerPtr.IsValid())return;
	const FIntPoint ClickPixel(FMath::RoundToInt(InPixel.X), FMath::RoundToInt(InPixel.Y));
	FVector LineStart, LineEnd;
	if (!ComputePickRay(ClickPixel.X, ClickPixel.Y, LineStart, LineEnd))return;
	TArray<UDreamWidget*> Widgets;
	DreamUIWidgetPicking::CollectPickableWidgets(GetWorld(), Widgets);
	// See FinishDesignerMarquee: the asset's own widgets only.
	Widgets.RemoveAll([this](const UDreamWidget* Candidate) { return !IsAuthoredPreviewWidget(Candidate); });
	// This path and ProcessClick share the one cycle index, so they have to share the rule that
	// resets it -- a click here after a cycle there would otherwise resume that stack's depth.
	IndexOfClickSelectUI = ResolveClickCycleIndex(LastClickPixel, ClickPixel, IndexOfClickSelectUI);
	LastClickPixel = ClickPixel;
	UDreamWidget* Hit = DreamUIWidgetPicking::PickTopmostWidget(GetWorld(), Widgets, LineStart, LineEnd, IndexOfClickSelectUI);
	if (Hit != nullptr && DesignerPtr.Pin()->IsWidgetLockedForInteraction(Hit))Hit = nullptr;
	if (Hit != nullptr)DesignerPtr.Pin()->SelectWidgets({Hit}, bIsControlDown);
}

void FDreamWidgetDesignerViewportClient::BeginDesignerDrag(EDesignerHandle InHandle, const FVector2D& InPressPixel)
{
	if (!DesignerPtr.IsValid())return;
	const EDesignerHandle HitHandle = InHandle;
	const FVector2D MousePixel = InPressPixel;

	TArray<UDreamWidget*> Widgets;
	for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerPtr.Pin()->GetSelectedWidgets())
	{
		if (UDreamWidget* SelectedWidget = WeakWidget.Get())
		{
			if (!DesignerPtr.Pin()->IsWidgetLockedForInteraction(SelectedWidget))Widgets.Add(SelectedWidget);
		}
	}
	// A child selected with its parent moves with the parent, once: moved by its own delta too, it went twice as far. Unless
	// the parent's layout holds it in place: then the child moves by itself.
	KeepTopmostWidgets(Widgets, /*bInByLayoutAxes*/ true);
	if (Widgets.IsEmpty())return;
	if (HitHandle != EDesignerHandle::Move && Widgets.Num() != 1)return;

	DesignerSnapshots.Reset();
	// Before the transaction, because the commit inside it is what dirties the asset. See
	// bBlueprintPackageWasDirtyBeforeDrag.
	bBlueprintPackageWasDirtyBeforeDrag = false;
	BlueprintStatusBeforeDrag = BS_Dirty;
	if (UDreamWidgetBlueprint* DraggedBlueprint = DesignerPtr.Pin()->GetWidgetBlueprint())
	{
		bBlueprintPackageWasDirtyBeforeDrag = DraggedBlueprint->GetOutermost()->IsDirty();
		BlueprintStatusBeforeDrag = (uint8)DraggedBlueprint->Status;
	}
	DesignerTransaction = MakeUnique<FScopedTransaction>(HitHandle == EDesignerHandle::Rotate
		? LOCTEXT("DesignerRotateWidget", "Rotate Widget")
		: LOCTEXT("DesignerTransformWidgets", "Transform Widgets"));
	// Inside the transaction and BEFORE the first mouse move, which is what makes the drag undoable:
	// CopyPreviewValuesToTemplate Modify()s each template before writing, so what the entry carries
	// is the geometry as it stood when the handle was grabbed. The widgets below are the PREVIEW's
	// and are deliberately not recorded -- they are thrown away and rebuilt from the template, and
	// the snapshots taken here are what a cancelled drag rolls them back with.
	DesignerPtr.Pin()->CommitSelectedWidgetGeometryToTemplate();
	for (UDreamWidget* SelectedWidget : Widgets)
	{
		FDesignerWidgetSnapshot& Snapshot = DesignerSnapshots.AddDefaulted_GetRef();
		Snapshot.Widget = SelectedWidget;
		Snapshot.AnchoredPosition = SelectedWidget->GetAnchoredPosition();
		Snapshot.AnchorMin = SelectedWidget->GetAnchorMin();
		Snapshot.AnchorMax = SelectedWidget->GetAnchorMax();
		Snapshot.SizeDelta = SelectedWidget->GetSizeDelta();
		Snapshot.Pivot = SelectedWidget->GetPivot();
		Snapshot.Width = SelectedWidget->GetWidth();
		Snapshot.Height = SelectedWidget->GetHeight();
		Snapshot.RelativeRotation = SelectedWidget->GetRelativeRotation();
		Snapshot.RelativeRotationEuler = SelectedWidget->GetRelativeRotationEuler();
		Snapshot.WorldTransform = SelectedWidget->GetWorldTransform();
		// An anchor lives in the parent's rect, so an anchor drag reads the parent's plane just as a
		// move does; a turn is read in the frame its roll turns in (DreamRollFrame); everything else is
		// measured in the widget's own.
		if (HitHandle == EDesignerHandle::Rotate)
		{
			Snapshot.PlaneTransform = DreamRollFrame(SelectedWidget);
		}
		else
		{
			Snapshot.PlaneTransform = (HitHandle == EDesignerHandle::Move || IsAnchorHandle(HitHandle)) && SelectedWidget->GetParent()
				? SelectedWidget->GetParent()->GetWorldTransform() : SelectedWidget->GetWorldTransform();
		}
		const FDreamLayoutControlAnchorData Control = GetEffectiveLayoutControl(SelectedWidget);
		Snapshot.bHorizontalPositionFree = !Control.bCanControlHorizontalPosition;
		Snapshot.bVerticalPositionFree = !Control.bCanControlVerticalPosition;
		IntersectDesignerPlane(MousePixel, Snapshot.PlaneTransform, Snapshot.StartPlanePoint);
	}
	ActiveDesignerHandle = HitHandle;
	DesignerDragStartPixel = MousePixel;
	bDesignerDragging = true;
	bDesignerChanged = false;
	DesignerRotateTurn = 0.0;
	DesignerGuideX.Reset();
	DesignerGuideY.Reset();
}

void FDreamWidgetDesignerViewportClient::UpdateDesignerDrag()
{
	if (!bDesignerDragging || !Viewport || DesignerSnapshots.IsEmpty() || !DesignerPtr.IsValid())return;
	const FVector2D MousePixel(Viewport->GetMouseX(), Viewport->GetMouseY());
	DesignerGuideX.Reset();
	DesignerGuideY.Reset();
	// A guide line is only worth drawing where the grid actually took over, and it belongs on the
	// value the grid caught: the anchored position for a move -- which is where the pivot sits --
	// the dragged edge for a resize, and the anchor line for an anchor. A pivot drag is clamped
	// rather than snapped, so there is nothing for it to show and it draws none.
	bool bGuideSnappedHorizontal = false, bGuideSnappedVertical = false;
	FVector GuideWorldPoint = FVector::ZeroVector;

	if (ActiveDesignerHandle == EDesignerHandle::Move)
	{
		TArray<UDreamWidget*> Moving;
		TArray<FMoveDragTarget> Targets;
		for (const FDesignerWidgetSnapshot& Snapshot : DesignerSnapshots)
		{
			UDreamWidget* SelectedWidget = Snapshot.Widget.Get();
			if (!SelectedWidget)continue;
			// Nothing to write on either axis, so skip the widget entirely: SetAnchoredPosition
			// re-dirties the parent whether or not the value changed, and the arrange that follows
			// puts it straight back.
			if (!Snapshot.bHorizontalPositionFree && !Snapshot.bVerticalPositionFree)continue;
			FMoveDragTarget Target;
			if (!IntersectDesignerPlane(MousePixel, Snapshot.PlaneTransform, Target.CurrentPlanePoint))continue;
			Target.PlaneTransform = Snapshot.PlaneTransform;
			Target.StartPlanePoint = Snapshot.StartPlanePoint;
			Target.StartPosition = Snapshot.AnchoredPosition;
			Target.Size = FVector2D(SelectedWidget->GetWidth(), SelectedWidget->GetHeight());
			Target.Pivot = Snapshot.Pivot;
			Target.bHorizontalFree = Snapshot.bHorizontalPositionFree;
			Target.bVerticalFree = Snapshot.bVerticalPositionFree;
			Target.UnitsPerPixel = MeasureUnitsPerPixel(MousePixel, Snapshot.PlaneTransform);
			Moving.Add(SelectedWidget);
			Targets.Add(Target);
		}
		if (IsShiftPressed())
		{
			ConstrainMoveDragToDominantAxis(Targets);
		}
		const float GridSize = DesignerPtr.Pin()->IsDesignerGridSnapEnabled() ? DesignerPtr.Pin()->GetDesignerGridSize() : 0.0f;
		FSiblingSnapLines SnapLines;
		GatherSiblingSnapLines(Moving, SnapLines);
		TArray<FMoveDragResult> Results;
		ResolveMoveDrag(Targets, GridSize, Results, SnapLines);
		for (int32 Index = 0; Index < Moving.Num(); ++Index)
		{
			Moving[Index]->SetAnchoredPosition(Results[Index].Position);
		}
		if (!Results.IsEmpty())
		{
			bGuideSnappedHorizontal = Results[0].bSnappedHorizontal;
			bGuideSnappedVertical = Results[0].bSnappedVertical;
			GuideWorldPoint = Moving[0]->GetWorldTransform().GetLocation();
		}
		UpdateDesignerReparentTarget(MousePixel);
	}
	else if (IsAnchorHandle(ActiveDesignerHandle))
	{
		FDesignerWidgetSnapshot& Snapshot = DesignerSnapshots[0];
		UDreamWidget* SelectedWidget = Snapshot.Widget.Get();
		UDreamWidget* ParentWidget = SelectedWidget ? SelectedWidget->GetParent() : nullptr;
		if (!ParentWidget)return;
		const float ParentWidth = ParentWidget->GetWidth();
		const float ParentHeight = ParentWidget->GetHeight();
		if (ParentWidth <= UE_KINDA_SMALL_NUMBER || ParentHeight <= UE_KINDA_SMALL_NUMBER)return;
		FVector CurrentPoint;
		if (!IntersectDesignerPlane(MousePixel, Snapshot.PlaneTransform, CurrentPoint))return;
		// Travel from the press, not the cursor's absolute place in the parent: the markers are drawn
		// a few pixels off their own anchor points so four coincident ones stay separately grabbable,
		// and reading the cursor absolutely would snap the anchor onto the marker the instant it was
		// grabbed -- which is exactly the teleport the rest of this branch exists to avoid.
		const FVector StartLocal = Snapshot.PlaneTransform.InverseTransformPosition(Snapshot.StartPlanePoint);
		const FVector CurrentLocal = Snapshot.PlaneTransform.InverseTransformPosition(CurrentPoint);
		const FVector2D FractionDelta((CurrentLocal.Y - StartLocal.Y) / ParentWidth, (CurrentLocal.Z - StartLocal.Z) / ParentHeight);
		bool bHorizontal = false, bVertical = false;
		GetAnchorEditableAxes(SelectedWidget, bHorizontal, bVertical);
		const bool bMovesMinX = ActiveDesignerHandle == EDesignerHandle::AnchorBottomLeft || ActiveDesignerHandle == EDesignerHandle::AnchorTopLeft;
		const bool bMovesMinY = ActiveDesignerHandle == EDesignerHandle::AnchorBottomLeft || ActiveDesignerHandle == EDesignerHandle::AnchorBottomRight;
		FVector2D NewMin = Snapshot.AnchorMin;
		FVector2D NewMax = Snapshot.AnchorMax;
		if (bHorizontal)
		{
			const double Raw = FMath::Clamp((bMovesMinX ? Snapshot.AnchorMin.X : Snapshot.AnchorMax.X) + FractionDelta.X, 0.0, 1.0);
			const double Moved = SnapAnchorFraction(Raw, DreamAnchorSnapTolerance);
			bGuideSnappedHorizontal = !FMath::IsNearlyEqual(Moved, Raw);
			// The min line may not cross the max line, or the pair describes a rect turned inside out.
			if (bMovesMinX)NewMin.X = FMath::Min(Moved, NewMax.X);
			else NewMax.X = FMath::Max(Moved, NewMin.X);
		}
		if (bVertical)
		{
			const double Raw = FMath::Clamp((bMovesMinY ? Snapshot.AnchorMin.Y : Snapshot.AnchorMax.Y) + FractionDelta.Y, 0.0, 1.0);
			const double Moved = SnapAnchorFraction(Raw, DreamAnchorSnapTolerance);
			bGuideSnappedVertical = !FMath::IsNearlyEqual(Moved, Raw);
			if (bMovesMinY)NewMin.Y = FMath::Min(Moved, NewMax.Y);
			else NewMax.Y = FMath::Max(Moved, NewMin.Y);
		}
		SetAnchorsPreservingRect(SelectedWidget, NewMin, NewMax);
		// The anchor line the gridline caught, in the parent's rect: an anchor fraction is measured
		// from the parent's own left/bottom edge, which sits at -Pivot of its size.
		const FVector2D ParentPivot = ParentWidget->GetPivot();
		GuideWorldPoint = Snapshot.PlaneTransform.TransformPosition(FVector(0,
			((bMovesMinX ? NewMin.X : NewMax.X) - ParentPivot.X) * ParentWidth,
			((bMovesMinY ? NewMin.Y : NewMax.Y) - ParentPivot.Y) * ParentHeight));
	}
	else if (ActiveDesignerHandle == EDesignerHandle::Rotate)
	{
		FDesignerWidgetSnapshot& Snapshot = DesignerSnapshots[0];
		UDreamWidget* SelectedWidget = Snapshot.Widget.Get();
		if (!SelectedWidget)return;
		FVector CurrentPoint;
		if (!IntersectDesignerPlane(MousePixel, Snapshot.PlaneTransform, CurrentPoint))return;
		// The angle the pointer has gone round the pivot since the press, rather than the pointer's own direction: the
		// handle is grabbed a few pixels off its centre, and reading the direction absolutely would turn the widget by
		// that much the instant it was grabbed.
		const FVector GrabbedLocal = Snapshot.PlaneTransform.InverseTransformPosition(Snapshot.StartPlanePoint);
		const FVector CurrentLocal = Snapshot.PlaneTransform.InverseTransformPosition(CurrentPoint);
		DesignerRotateTurn = ResolveRotateTurn(FVector2D(GrabbedLocal.Y, GrabbedLocal.Z), FVector2D(CurrentLocal.Y, CurrentLocal.Z), DesignerRotateTurn);
		// The roll and nothing else, through the euler, which is the face of the rotation the .dui spells and the
		// details panel shows: a widget at 350 dragged on to 370 reads 370, not 10. Turning about the pivot moves
		// nothing, because the pivot is where the widget's place in its parent is measured to. Shift takes the angle --
		// not the turn -- to the nearest step; the grid is about places and leaves angles alone.
		const FRotator& Start = Snapshot.RelativeRotationEuler;
		double Roll = Start.Roll + DesignerRotateTurn;
		if (IsShiftPressed())Roll = SnapRotationDegrees(Roll, DreamRotateSnapStep);
		SelectedWidget->SetRelativeRotationEuler(FRotator(Start.Pitch, Start.Yaw, Roll));
	}
	else
	{
		FDesignerWidgetSnapshot& Snapshot = DesignerSnapshots[0];
		UDreamWidget* SelectedWidget = Snapshot.Widget.Get();
		if (!SelectedWidget)return;
		FVector CurrentPoint;
		if (!IntersectDesignerPlane(MousePixel, Snapshot.WorldTransform, CurrentPoint))return;
		const FVector LocalPoint = Snapshot.WorldTransform.InverseTransformPosition(CurrentPoint);
		const float OriginalLeft = -Snapshot.Pivot.X * Snapshot.Width;
		const float OriginalRight = (1.0f - Snapshot.Pivot.X) * Snapshot.Width;
		const float OriginalBottom = -Snapshot.Pivot.Y * Snapshot.Height;
		const float OriginalTop = (1.0f - Snapshot.Pivot.Y) * Snapshot.Height;

		if (ActiveDesignerHandle == EDesignerHandle::Pivot)
		{
			const FVector2D NewPivot(
				FMath::Clamp((LocalPoint.Y - OriginalLeft) / FMath::Max(1.0f, Snapshot.Width), 0.0f, 1.0f),
				FMath::Clamp((LocalPoint.Z - OriginalBottom) / FMath::Max(1.0f, Snapshot.Height), 0.0f, 1.0f));
			const FVector NewOriginLocal(0, OriginalLeft + NewPivot.X * Snapshot.Width, OriginalBottom + NewPivot.Y * Snapshot.Height);
			SelectedWidget->SetPivot(NewPivot);
			SelectedWidget->SetWorldLocation(Snapshot.WorldTransform.TransformPosition(NewOriginLocal));
		}
		else
		{
			const bool bChangeLeft = ActiveDesignerHandle == EDesignerHandle::Left || ActiveDesignerHandle == EDesignerHandle::TopLeft || ActiveDesignerHandle == EDesignerHandle::BottomLeft;
			const bool bChangeRight = ActiveDesignerHandle == EDesignerHandle::Right || ActiveDesignerHandle == EDesignerHandle::TopRight || ActiveDesignerHandle == EDesignerHandle::BottomRight;
			const bool bChangeTop = ActiveDesignerHandle == EDesignerHandle::Top || ActiveDesignerHandle == EDesignerHandle::TopLeft || ActiveDesignerHandle == EDesignerHandle::TopRight;
			const bool bChangeBottom = ActiveDesignerHandle == EDesignerHandle::Bottom || ActiveDesignerHandle == EDesignerHandle::BottomLeft || ActiveDesignerHandle == EDesignerHandle::BottomRight;
			float Left = OriginalLeft;
			float Right = OriginalRight;
			float Bottom = OriginalBottom;
			float Top = OriginalTop;
			const float SnappedY = DesignerPtr.Pin()->SnapDesignerValue(LocalPoint.Y);
			const float SnappedZ = DesignerPtr.Pin()->SnapDesignerValue(LocalPoint.Z);
			if (bChangeLeft)Left = FMath::Min(SnappedY, Right - 1.0f);
			if (bChangeRight)Right = FMath::Max(SnappedY, Left + 1.0f);
			if (bChangeBottom)Bottom = FMath::Min(SnappedZ, Top - 1.0f);
			if (bChangeTop)Top = FMath::Max(SnappedZ, Bottom + 1.0f);
			// The two modifiers every layout tool gives a resize handle (Figma's, Unity's rect tool): Alt
			// resizes about the centre, the opposite edge moving by as much the other way; Shift keeps the
			// proportions the widget had when the handle was grabbed.
			ApplyResizeModifiers(IsAltPressed(), IsShiftPressed(), bChangeLeft, bChangeRight, bChangeBottom, bChangeTop,
				OriginalLeft, OriginalRight, OriginalBottom, OriginalTop, Left, Right, Bottom, Top);
			const float NewWidth = Right - Left;
			const float NewHeight = Top - Bottom;
			const FVector NewOriginLocal(0, Left + Snapshot.Pivot.X * NewWidth, Bottom + Snapshot.Pivot.Y * NewHeight);
			SelectedWidget->SetWidth(NewWidth);
			SelectedWidget->SetHeight(NewHeight);
			SelectedWidget->SetWorldLocation(Snapshot.WorldTransform.TransformPosition(NewOriginLocal));
			// The guide belongs on the edge the grid caught, not on the widget's pivot.
			bGuideSnappedHorizontal = (bChangeLeft || bChangeRight) && !FMath::IsNearlyEqual(SnappedY, (float)LocalPoint.Y);
			bGuideSnappedVertical = (bChangeBottom || bChangeTop) && !FMath::IsNearlyEqual(SnappedZ, (float)LocalPoint.Z);
			GuideWorldPoint = Snapshot.WorldTransform.TransformPosition(
				FVector(0, bChangeLeft ? Left : (bChangeRight ? Right : LocalPoint.Y), bChangeBottom ? Bottom : (bChangeTop ? Top : LocalPoint.Z)));
		}
	}
	bDesignerChanged = false;
	for (const FDesignerWidgetSnapshot& Snapshot : DesignerSnapshots)
	{
		if (const UDreamWidget* SelectedWidget = Snapshot.Widget.Get())
		{
			bDesignerChanged = !SelectedWidget->GetAnchoredPosition().Equals(Snapshot.AnchoredPosition)
				|| !SelectedWidget->GetAnchorMin().Equals(Snapshot.AnchorMin)
				|| !SelectedWidget->GetAnchorMax().Equals(Snapshot.AnchorMax)
				|| !SelectedWidget->GetPivot().Equals(Snapshot.Pivot)
				|| !FMath::IsNearlyEqual(SelectedWidget->GetWidth(), Snapshot.Width)
				|| !FMath::IsNearlyEqual(SelectedWidget->GetHeight(), Snapshot.Height)
				|| !SelectedWidget->GetWorldTransform().Equals(Snapshot.WorldTransform)
				// A turn's angle compared as written rather than as a rotation: a whole turn ends where it began on screen
				// and is still an edit, because 360 is not what the file said. Only for the rotate handle: the other
				// handles place the widget through its world transform, which re-derives the euler from the quaternion,
				// and a resize that came back to where it started is not an edit for having tidied 370 into 10.
				|| (ActiveDesignerHandle == EDesignerHandle::Rotate
					&& !SelectedWidget->GetRelativeRotationEuler().Euler().Equals(Snapshot.RelativeRotationEuler.Euler()));
			if (bDesignerChanged)break;
		}
	}

	if (bGuideSnappedHorizontal || bGuideSnappedVertical)
	{
		FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(Viewport, GetScene(), EngineShowFlags));
		FVector2D GuidePixel;
		if (FSceneView* View = CalcSceneView(&ViewFamily); View && DreamWorldToPixelInFront(*View, GuideWorldPoint, GuidePixel))
		{
			if (bGuideSnappedHorizontal)DesignerGuideX = GuidePixel.X;
			if (bGuideSnappedVertical)DesignerGuideY = GuidePixel.Y;
		}
	}
	Invalidate();
}

void FDreamWidgetDesignerViewportClient::GetDraggedWidgets(TArray<UDreamWidget*>& OutWidgets) const
{
	OutWidgets.Reset();
	for (const FDesignerWidgetSnapshot& Snapshot : DesignerSnapshots)
	{
		if (UDreamWidget* DraggedWidget = Snapshot.Widget.Get())OutWidgets.Add(DraggedWidget);
	}
}

void FDreamWidgetDesignerViewportClient::UpdateDesignerReparentTarget(const FVector2D& InPixel)
{
	UDreamWidget* Previous = PendingReparentTarget.Get();
	PendingReparentTarget.Reset();
	// The whole selection, not only the widgets whose position the move could write: a reparent is
	// asked about the same set the drop will move, or the hover promises something else than lands.
	TArray<UDreamWidget*> Dragged;
	GetDraggedWidgets(Dragged);
	UDreamWidget* Container = nullptr;
	FVector LineStart, LineEnd;
	if (!Dragged.IsEmpty() && ComputePickRay(FMath::RoundToInt(InPixel.X), FMath::RoundToInt(InPixel.Y), LineStart, LineEnd))
	{
		TArray<UDreamWidget*> Widgets;
		DreamUIWidgetPicking::CollectPickableWidgets(GetWorld(), Widgets);
		// What is being dragged sits under the cursor for the whole gesture, so a pick that can see
		// it answers "the thing in your hand" every frame and never the container you are holding it
		// over. Its descendants go with it: they travel with the widget and are equally in the way.
		Widgets.RemoveAll([&Dragged](UDreamWidget* Candidate)
		{
			if (!IsValid(Candidate))return true;
			for (const UDreamWidget* DraggedWidget : Dragged)
			{
				if (Candidate == DraggedWidget || Candidate->IsChildOf(DraggedWidget))return true;
			}
			return false;
		});
		// Through whatever in front holds nothing: see PickDropTarget for the layer over the page that would answer otherwise.
		UDreamWidget* Hit = DreamUIWidgetPicking::PickDropTarget(GetWorld(), Widgets, LineStart, LineEnd);
		TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin();
		Container = ResolveDragDropContainer(Hit, DesignerEditor.IsValid() ? DesignerEditor->GetPreviewRootWidget() : nullptr, Dragged,
			[&DesignerEditor](const UDreamWidget* InWidget){ return DesignerEditor.IsValid() && DesignerEditor->IsWidgetLockedForInteraction(InWidget); });
	}
	PendingReparentTarget = Container;
	// The palette's drop outline already says "this is where it would land", and a drag can only be
	// one of the two, so a second colour for the same answer would only invite reading a difference.
	if (Container != Previous)
	{
		if (Container != nullptr)SetPaletteDropPreview(Container);
		else ClearPaletteDropPreview();
	}
}

UDreamWidget* FDreamWidgetDesignerViewportClient::ResolveDragDropContainer(UDreamWidget* InHit, UDreamWidget* InRoot, TConstArrayView<UDreamWidget*> InDragged, TFunctionRef<bool(const UDreamWidget*)> InIsLocked)
{
	// A lock refuses the drop where it is rather than sending the selection somewhere else, so the
	// walk stops here instead of falling through to the root: dropping a widget out of its parent
	// and onto the page because the panel under the cursor was locked is not what the lock asked for.
	if (InHit != nullptr && InIsLocked(InHit))return nullptr;
	// Bounded by the authored root: see ResolveDropContainer for what an unbounded walk reaches.
	UDreamWidget* Container = DreamUIWidgetPicking::ResolveDropContainer(InHit, InRoot);
	// The container answers for itself, not only for the pixel: the resolve walks up to the nearest
	// ancestor holding one, and that ancestor is what receives the children.
	if (Container != nullptr && InIsLocked(Container))return nullptr;
	// Nothing above the cursor holds a container at all -- the container-less prefab -- whose answer
	// is its own root, the same answer a palette drop on this pixel already gives.
	if (Container == nullptr && InRoot != nullptr && !InIsLocked(InRoot))Container = InRoot;
	return CanReparentSelectionUnder(InDragged, Container) ? Container : nullptr;
}

bool FDreamWidgetDesignerViewportClient::CanReparentSelectionUnder(TConstArrayView<UDreamWidget*> InWidgets, const UDreamWidget* InNewParent)
{
	if (!IsValid(InNewParent) || InWidgets.IsEmpty())return false;
	TArray<UDreamWidget*> Candidates;
	Candidates.Reserve(InWidgets.Num());
	for (UDreamWidget* Widget : InWidgets)
	{
		if (!IsValid(Widget))return false;
		// Already there, so there is nothing to reparent and the gesture stays the move it was.
		if (Widget->GetParent() == InNewParent)return false;
		Candidates.Add(Widget);
	}
	// CanAcceptChildren carries the cycle refusals as well as the capacity one: a widget onto itself,
	// and a parent that is one of the dragged widgets' own descendants.
	return InNewParent->CanAcceptChildren(Candidates);
}

bool FDreamWidgetDesignerViewportClient::ApplyPendingReparent()
{
	UDreamWidget* NewParent = PendingReparentTarget.Get();
	if (!IsValid(NewParent))return false;
	TArray<UDreamWidget*> Dragged;
	GetDraggedWidgets(Dragged);
	// Asked again at the drop rather than trusted from the hover: a pointer stays down for as long
	// as the author holds it, and anything else in the editor may have moved the hierarchy meanwhile.
	if (!CanReparentSelectionUnder(Dragged, NewParent))return false;
	// And asked of the AUTHORING tree before the preview is touched. The preview half below cannot be
	// taken back, and a parent the asset does not contain is one ReparentTemplatesFrom will refuse --
	// after which the preview shows a hierarchy the asset never had, until the next rebuild. The
	// same question ReparentTemplatesFrom asks, so a placed control's hole -- no template of its own,
	// standing for the control's -- is accepted here exactly when it will be accepted there.
	UDreamWidget* ParentTemplate = nullptr;
	FName SlotName = NAME_None;
	if (!DesignerPtr.IsValid() || !DesignerPtr.Pin()->ResolveTemplateParentFor(NewParent, ParentTemplate, SlotName))return false;
	// No Modify on either parent, and no RF_Transactional put on them: both are PREVIEW widgets, and
	// recording them here is what used to let an undo restore a hierarchy of objects the next
	// rebuild had already destroyed. ReparentTemplatesFrom below performs the same move on the
	// authoring tree, and DreamWidgetTreeEditing::ReparentWidget records the Blueprint, the tree and
	// both parents there -- inside this same transaction, because the caller opened it.
	bool bReparented = false;
	for (UDreamWidget* DraggedWidget : Dragged)
	{
		// Keeping the world transform is what leaves the widget where it was dropped. It does not
		// carry the rect a stretch-anchored widget resolves from its anchors, though: those are
		// fractions of a parent that is now a different size, so the extent is put back by hand.
		const float Width = DraggedWidget->GetWidth();
		const float Height = DraggedWidget->GetHeight();
		if (!DraggedWidget->TrySetParent(NewParent, true))continue;
		DraggedWidget->SetWidth(Width);
		DraggedWidget->SetHeight(Height);
		bReparented = true;
	}
	if (bReparented && DesignerPtr.IsValid())
	{
		// The move so far is on the PREVIEW, which the next rebuild throws away. This is the half
		// that makes it an edit: the same reparent, on the authoring tree.
		DesignerPtr.Pin()->ReparentTemplatesFrom(Dragged, NewParent);
		DesignerPtr.Pin()->RefreshOutliner();
	}
	return bReparented;
}

void FDreamWidgetDesignerViewportClient::FinishDesignerDrag(bool bCancel)
{
	if (!bDesignerDragging)return;
	if (bCancel)
	{
		for (const FDesignerWidgetSnapshot& Snapshot : DesignerSnapshots)
		{
			if (UDreamWidget* SelectedWidget = Snapshot.Widget.Get())
			{
				if (ActiveDesignerHandle == EDesignerHandle::Rotate)
				{
					// A turn wrote the rotation and nothing else, so the rotation is all that goes back, both faces of it
					// exactly. The euler first: that restores the euler and derives a quaternion from it. Then the
					// quaternion: nothing when the derived one already is it, and otherwise it restores the quaternion and
					// derives the euler again -- the one that was there, since that is where it had come from. Restoring
					// through the world transform, as below, would derive the euler regardless and could tidy 370 into 10.
					SelectedWidget->SetRelativeRotationEuler(Snapshot.RelativeRotationEuler);
					SelectedWidget->SetRelativeRotation(Snapshot.RelativeRotation);
					continue;
				}
				// One write, because the anchors and the offsets only mean anything together: putting
				// the size back before the anchors it was measured against would restore a different
				// rect than the one that was snapshotted.
				FDreamUIAnchorData Restored;
				Restored.Pivot = Snapshot.Pivot;
				Restored.AnchorMin = Snapshot.AnchorMin;
				Restored.AnchorMax = Snapshot.AnchorMax;
				Restored.AnchoredPosition = Snapshot.AnchoredPosition;
				Restored.SizeDelta = Snapshot.SizeDelta;
				SelectedWidget->SetAnchorData(Restored);
				SelectedWidget->SetWorldTransform(Snapshot.WorldTransform);
			}
		}
	}
	else
	{
		// The drop into a new container is part of the gesture that positioned the widget, so it goes
		// into the transaction that gesture already opened: one drag, one undo step.
		if (ApplyPendingReparent())bDesignerChanged = true;
		if (bDesignerChanged && DesignerPtr.IsValid())
		{
			DesignerPtr.Pin()->CommitSelectedWidgetGeometryToTemplate();
			// Dragging in the designer moves the widget by its anchored position, which the widget
			// resolves into RelativeLocation; that is the property the animation keys. A turn moves
			// nothing and keys the rotation instead.
			TArray<UDreamWidget*> DraggedWidgets;
			GetDraggedWidgets(DraggedWidgets);
			const bool bTurned = ActiveDesignerHandle == EDesignerHandle::Rotate;
			AutoKeyAnimatedTransform(DraggedWidgets, !bTurned, bTurned, false);
		}
	}
	const bool bRolledBack = DesignerTransaction.IsValid() && (bCancel || !bDesignerChanged);
	if (bRolledBack)DesignerTransaction->Cancel();
	else if (DesignerTransaction.IsValid())
	{
		// The .dui the gesture changes, written while its transaction is still open: the asset's change and the file's
		// are one undo step. Written after it closed, they were two, and one Ctrl+Z took the file back while the asset
		// and the designer kept the move.
		FlushTemplateChangesNow();
	}
	DesignerTransaction.Reset();
	if (bRolledBack && !bBlueprintPackageWasDirtyBeforeDrag && DesignerPtr.IsValid())
	{
		// Cancel() put the properties back; it cannot put back the dirty flag or the compile status,
		// which BeginDesignerDrag's opening commit set through MarkBlueprintAsModified. Only when the
		// asset was clean to begin with -- a drag must never CLEAR somebody else's unsaved work.
		if (UDreamWidgetBlueprint* DraggedBlueprint = DesignerPtr.Pin()->GetWidgetBlueprint())
		{
			DraggedBlueprint->Status = (EBlueprintStatus)BlueprintStatusBeforeDrag;
			DraggedBlueprint->GetOutermost()->SetDirtyFlag(false);
		}
	}
	// The gesture is over, so this is the point at which its accumulated edits become worth
	// writing down. After the transaction closes, exactly where TrackingStopped puts it.
	if (DesignerPtr.IsValid())
	{
		if (TSharedPtr<FDreamWidgetPreviewHost> Host = DesignerPtr.Pin()->GetPreviewHost())
		{
			Host->FlushTemplateChanges();
		}
	}
	DesignerSnapshots.Reset();
	PendingReparentTarget.Reset();
	ClearPaletteDropPreview();
	ActiveDesignerHandle = EDesignerHandle::None;
	bDesignerDragging = false;
	bDesignerChanged = false;
	DesignerRotateTurn = 0.0;
	DesignerGuideX.Reset();
	DesignerGuideY.Reset();
	Invalidate();
}

bool FDreamWidgetDesignerViewportClient::InputKey(const FInputKeyEventArgs& EventArgs)
{
	bool bSummonContextMenu = false;
	if (EventArgs.Key == EKeys::RightMouseButton)
	{
		if (EventArgs.Event == IE_Pressed)
		{
			RightMouseDownPosition = FIntPoint(EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY());
			bRightMouseButtonDown = true;
			bRightMouseMoved = false;
		}
		else if (EventArgs.Event == IE_Released)
		{
			TrackRightMouseMovement(EventArgs.Viewport->GetMouseX(), EventArgs.Viewport->GetMouseY());
			bSummonContextMenu = bRightMouseButtonDown && !bRightMouseMoved;
		}
	}

	// The resize handles are live in both views; what else the designer owns is decided inside.
	bool bHandled = HandleDesignerInputKey(EventArgs);
	if (!bHandled)
	{
		bHandled = GUnrealEd->ComponentVisManager.HandleInputKey(this, EventArgs.Viewport, EventArgs.Key, EventArgs.Event);
	}
	if (!bHandled)
	{
		bHandled = FEditorViewportClient::InputKey(EventArgs);

		if (!bHandled && EventArgs.Key == EKeys::F)
		{
			if (EventArgs.Event == IE_Pressed)
			{
				bHandled = FocusViewportToTargets();
			}
		}
	}

	if (EventArgs.Key == EKeys::RightMouseButton && EventArgs.Event == IE_Released)
	{
		bRightMouseButtonDown = false;
		bRightMouseMoved = false;
		RightMouseDownPosition = FIntPoint::ZeroValue;
		if (bSummonContextMenu)
		{
			bHandled |= SummonDesignerContextMenu();
		}
	}

	return bHandled;
}

bool FDreamWidgetDesignerViewportClient::SummonDesignerContextMenu()
{
	if (const TSharedPtr<SDreamWidgetDesignerViewport> EditorViewport = EditorViewportPtr.Pin())
	{
		return EditorViewport->SummonContextMenu();
	}
	return false;
}

void FDreamWidgetDesignerViewportClient::ProcessClick(FSceneView& View, HHitProxy* HitProxy, FKey Key, EInputEvent Event, uint32 HitX, uint32 HitY)
{
	const FViewportClick Click(&View, this, Key, Event, HitX, HitY);

	FVector RayOrigin, RayDirection;
	View.DeprojectScreenToWorld(FVector2D(HitX, HitY), View.UnscaledViewRect, DreamGUICompat::ClipToWorld(View.ViewMatrices), RayOrigin, RayDirection);
	const FVector LineStart = RayOrigin;
	const FVector LineEnd = RayOrigin + RayDirection * 100000000.0f;
	TArray<UDreamWidget*> AllWidgetArray;
	DreamUIWidgetPicking::CollectPickableWidgets(this->GetWorld(), AllWidgetArray);
	// See FinishDesignerMarquee: the asset's own widgets only, which is also what click-cycling steps through.
	AllWidgetArray.RemoveAll([this](const UDreamWidget* Candidate) { return !IsAuthoredPreviewWidget(Candidate); });
	const FIntPoint ClickPixel((int32)HitX, (int32)HitY);
	IndexOfClickSelectUI = ResolveClickCycleIndex(LastClickPixel, ClickPixel, IndexOfClickSelectUI);
	LastClickPixel = ClickPixel;
	UDreamWidget* ClickHitWidget = DreamUIWidgetPicking::PickTopmostWidget(this->GetWorld(), AllWidgetArray, LineStart, LineEnd, IndexOfClickSelectUI);
	if (ClickHitWidget != nullptr && DesignerPtr.IsValid() && DesignerPtr.Pin()->IsWidgetLockedForInteraction(ClickHitWidget))
	{
		ClickHitWidget = nullptr;
	}
	if (ClickHitWidget != nullptr && DesignerPtr.IsValid()
		&& (Click.GetKey() == EKeys::LeftMouseButton || Click.GetKey() == EKeys::RightMouseButton))
	{
		if (Click.GetKey() == EKeys::RightMouseButton && !Click.IsControlDown())
		{
			// The engine's rule, which this used to have backwards: a right-click on something that is
			// ALREADY selected summons the menu for the whole selection rather than collapsing it to
			// the one widget under the cursor (FLevelEditorViewportClient's element click says so in
			// as many words). Collapsing it is why right-clicking a multi-selection made Align and
			// Distribute -- entries that need two or more -- disappear from the menu at the instant it
			// opened, leaving the hierarchy panel as the only way to reach them.
			const TArray<TWeakObjectPtr<UDreamWidget>>& AlreadySelected = DesignerPtr.Pin()->GetSelectedWidgets();
			if (AlreadySelected.ContainsByPredicate([ClickHitWidget](const TWeakObjectPtr<UDreamWidget>& Selected)
				{ return Selected.Get() == ClickHitWidget; }))
			{
				return;
			}
		}
		DesignerPtr.Pin()->SelectWidgets({ClickHitWidget}, Click.IsControlDown());
		return;
	}

	// We may have started gizmo manipulation if hot-keys were pressed when we started this click
	// If so, we need to end that now before we potentially update the selection below, 
	// otherwise the usual call in TrackingStopped would include the newly selected element
	if (bHasBegunGizmoManipulation)
	{
		FTypedElementListConstRef ElementsToManipulate = GetElementsToManipulate();
		ViewportInteraction->EndGizmoManipulation(ElementsToManipulate, GetWidgetMode(), ETypedElementViewportInteractionGizmoManipulationType::Click);
		bHasBegunGizmoManipulation = false;
	}

	if (Click.GetKey() == EKeys::MiddleMouseButton && !Click.IsAltDown() && !Click.IsShiftDown())
	{
		DreamWidgetDesignerClickHandlers::ClickViewport(this, Click);
		return;
	}
	if (!ModeTools->HandleClick(this, HitProxy, Click))
	{
		if (HitProxy == NULL)
		{
			DreamWidgetDesignerClickHandlers::ClickBackdrop(this, Click);
		}
		else if (HitProxy->IsA(HWidgetAxis::StaticGetType()))
		{
			// The user clicked on an axis translation/rotation hit proxy.  However, we want
			// to find out what's underneath the axis widget.  To do this, we'll need to render
			// the viewport's hit proxies again, this time *without* the axis widgets!

			// OK, we need to be a bit evil right here.  Basically we want to hijack the ShowFlags
			// for the scene so we can re-render the hit proxies without any axis widgets.  We'll
			// store the original ShowFlags and modify them appropriately
			const bool bOldModeWidgets1 = EngineShowFlags.ModeWidgets;
			const bool bOldModeWidgets2 = View.Family->EngineShowFlags.ModeWidgets;

			EngineShowFlags.SetModeWidgets(false);
			FSceneViewFamily* SceneViewFamily = const_cast<FSceneViewFamily*>(View.Family);
			SceneViewFamily->EngineShowFlags.SetModeWidgets(false);
			bool bWasWidgetDragging = Widget->IsDragging();
			Widget->SetDragging(false);

			// Invalidate the hit proxy map so it will be rendered out again when GetHitProxy
			// is called
			Viewport->InvalidateHitProxy();

			// This will actually re-render the viewport's hit proxies!
			HHitProxy* HitProxyWithoutAxisWidgets = Viewport->GetHitProxy(HitX, HitY);
			if (HitProxyWithoutAxisWidgets != NULL && !HitProxyWithoutAxisWidgets->IsA(HWidgetAxis::StaticGetType()))
			{
				// Try this again, but without the widget this time!
				ProcessClick(View, HitProxyWithoutAxisWidgets, Key, Event, HitX, HitY);
			}

			// Undo the evil
			EngineShowFlags.SetModeWidgets(bOldModeWidgets1);
			SceneViewFamily->EngineShowFlags.SetModeWidgets(bOldModeWidgets2);

			Widget->SetDragging(bWasWidgetDragging);

			// Invalidate the hit proxy map again so that it'll be refreshed with the original
			// scene contents if we need it again later.
			Viewport->InvalidateHitProxy();
		}
		else if (GUnrealEd->ComponentVisManager.HandleClick(this, HitProxy, Click))
		{
			// Component vis manager handled the click
		}
		// No typed-element branch here any more. DreamWidgetDesignerClickHandlers::ClickElement read
		// the LEVEL EDITOR's selection set, which a designer viewport has no way to reach, so the
		// call returned false on its first line every single time -- and the widget selection this
		// viewport does perform already happened at the top of this function.
		else if (HitProxy->IsA(HActor::StaticGetType()))
		{
			HActor* ActorHitProxy = (HActor*)HitProxy;
			AActor* ConsideredActor = ActorHitProxy->Actor;
			if (ConsideredActor) // It is possible to be clicking something during level transition if you spam click, and it might not be valid by this point
			{
				while (ConsideredActor->IsChildActor())
				{
					ConsideredActor = ConsideredActor->GetParentActor();
				}

				// We want to process the click on the component only if:
				// 1. The actor clicked is already selected
				// 2. The actor selected is the only actor selected
				// 3. The actor selected is blueprintable
				// 4. No components are already selected and the click was a double click
				// 5. OR, a component is already selected and the click was NOT a double click
				const bool bActorAlreadySelectedExclusively = GEditor->GetSelectedActors()->IsSelected(ConsideredActor) && (GEditor->GetSelectedActorCount() == 1);
				const bool bActorIsBlueprintable = FKismetEditorUtilities::CanCreateBlueprintOfClass(ConsideredActor->GetClass());
				const bool bComponentAlreadySelected = GEditor->GetSelectedComponentCount() > 0;
				const bool bWasDoubleClick = (Click.GetEvent() == IE_DoubleClick);

				const bool bSelectComponent = bActorAlreadySelectedExclusively && bActorIsBlueprintable && (bComponentAlreadySelected != bWasDoubleClick);
				bool bComponentSelected = false;

				if (bSelectComponent)
				{
					bComponentSelected = DreamWidgetDesignerClickHandlers::ClickComponent(this, ActorHitProxy, Click);
				}

				if (!bComponentSelected)
				{
					DreamWidgetDesignerClickHandlers::ClickActor(this, ConsideredActor, Click, true);
				}

				// We clicked an actor, allow the pivot to reposition itself.
				// GUnrealEd->SetPivotMovedIndependently(false);
			}
		}
		else if (HitProxy->IsA(HInstancedStaticMeshInstance::StaticGetType()))
		{
			DreamWidgetDesignerClickHandlers::ClickActor(this, ((HInstancedStaticMeshInstance*)HitProxy)->Component->GetOwner(), Click, true);
		}
		//else if (HitProxy->IsA(HBSPBrushVert::StaticGetType()) && ((HBSPBrushVert*)HitProxy)->Brush.IsValid())
		//{
		//	FVector Vertex = FVector(*((HBSPBrushVert*)HitProxy)->Vertex);
		//	DreamGUIPrefabViewportClickHandlers::ClickBrushVertex(this, ((HBSPBrushVert*)HitProxy)->Brush.Get(), &Vertex, Click);
		//}
		else if (HitProxy->IsA(HStaticMeshVert::StaticGetType()))
		{
			DreamWidgetDesignerClickHandlers::ClickStaticMeshVertex(this, ((HStaticMeshVert*)HitProxy)->Actor, ((HStaticMeshVert*)HitProxy)->Vertex, Click);
		}
		//else if (BrushSubsystem && BrushSubsystem->ProcessClickOnBrushGeometry(this, HitProxy, Click))
		//{
		//	// Handled by the brush subsystem
		//}
		else if (HitProxy->IsA(HModel::StaticGetType()))
		{
			HModel* ModelHit = (HModel*)HitProxy;

			// Compute the viewport's current view family.
			FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(Viewport, GetScene(), EngineShowFlags));
			FSceneView* SceneView = CalcSceneView(&ViewFamily);

			uint32 SurfaceIndex = INDEX_NONE;
			if (ModelHit->ResolveSurface(SceneView, HitX, HitY, SurfaceIndex))
			{
				DreamWidgetDesignerClickHandlers::ClickSurface(this, ModelHit->GetModel(), SurfaceIndex, Click);
			}
		}
		else if (HitProxy->IsA(HLevelSocketProxy::StaticGetType()))
		{
			DreamWidgetDesignerClickHandlers::ClickLevelSocket(this, HitProxy, Click);
		}
	}
}

void FDreamWidgetDesignerViewportClient::GetGizmoWidgets(TArray<UDreamWidget*>& OutWidgets) const
{
	OutWidgets.Reset();
	if (!DesignerPtr.IsValid())return;
	auto DesignerEditor = DesignerPtr.Pin();
	for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerEditor->GetSelectedWidgets())
	{
		UDreamWidget* SelectedWidget = WeakWidget.Get();
		if (!SelectedWidget)continue;
		if (DesignerEditor->IsWidgetLockedForInteraction(SelectedWidget))continue;
		if (DesignerEditor->IsWidgetHiddenInDesigner(SelectedWidget))continue;
		OutWidgets.Add(SelectedWidget);
	}
}

void FDreamWidgetDesignerViewportClient::ApplyDeltaToSelectedWidgets(const FVector& Drag, const FRotator& Rot, const FVector& Scale)
{
	const bool bHasDrag = !Drag.IsNearlyZero();
	const bool bHasRot = !Rot.IsNearlyZero();
	const bool bHasScale = !Scale.IsNearlyZero();
	if (!bHasDrag && !bHasRot && !bHasScale)return;
	TArray<UDreamWidget*> Widgets;
	GetGizmoWidgets(Widgets);
	// A child selected with its parent is carried by the parent's move; see BeginDesignerDrag. A translation is put back
	// by the layout that places the parent, so it carries only where the parent is free; a turn or a scale, always.
	KeepTopmostWidgets(Widgets, /*bInByLayoutAxes*/ bHasDrag && !bHasRot && !bHasScale);
	if (Widgets.IsEmpty())return;

	// Rotation and scale pivot on the gizmo, which sits at the selection's centre; with one widget
	// selected that centre is its own origin, so both cases fall out of the same code.
	const FVector Pivot = GetWidgetLocation();
	const FQuat DeltaRotation = Rot.Quaternion();
	// The gizmo writes onto the PREVIEW and nothing here records it: TrackingStopped mirrors the
	// result onto the template before ending the tracking transaction, and it is the template's
	// Modify in there that the entry is built from.
	for (UDreamWidget* TargetWidget : Widgets)
	{
		const FTransform WorldTransform = TargetWidget->GetWorldTransform();
		FVector NewLocation = WorldTransform.GetLocation();
		FQuat NewRotation = WorldTransform.GetRotation();
		if (bHasDrag)
		{
			NewLocation += Drag;
		}
		if (bHasRot)
		{
			NewRotation = DeltaRotation * NewRotation;
			NewLocation = Pivot + DeltaRotation.RotateVector(NewLocation - Pivot);
		}
		if (bHasScale)
		{
			// The widget's delta is additive on the relative scale, which is what the level editor does.
			const FVector NewScale = TargetWidget->GetRelativeScale() + Scale;
			FDreamUIUtils::ChangePropertyWithNotify(TargetWidget, UDreamWidget::GetPropertyName_RelativeScale(), [=]
			{
				TargetWidget->SetRelativeScale(NewScale);
			});
		}
		if (bHasRot)
		{
			FDreamUIUtils::ChangePropertyWithNotify(TargetWidget, UDreamWidget::GetPropertyName_RelativeRotation(), [=]
			{
				FDreamUIUtils::ChangePropertyWithNotify(TargetWidget, UDreamWidget::GetPropertyName_RelativeLocation(), [=]
				{
					TargetWidget->SetWorldLocationAndRotation(NewLocation, NewRotation);
				});
			});
		}
		else if (bHasDrag)
		{
			FDreamUIUtils::ChangePropertyWithNotify(TargetWidget, UDreamWidget::GetPropertyName_RelativeLocation(), [=]
			{
				TargetWidget->SetWorldLocation(NewLocation);
			});
		}
	}
}

bool FDreamWidgetDesignerViewportClient::InputWidgetDelta(FViewport* InViewport, EAxisList::Type InCurrentAxis, FVector& Drag, FRotator& Rot, FVector& Scale)
{
	if (GUnrealEd->ComponentVisManager.IsActive() && GUnrealEd->ComponentVisManager.HandleInputDelta(this, InViewport, Drag, Rot, Scale))
	{
		return true;
	}

	// A prefab's contents are DreamWidgets, not actors, so the engine's widget hands its delta here
	// instead of to ApplyDeltaToActors. Everything else about the gizmo -- drawing, axis picking,
	// snapping, the coordinate space, the W/E/R modes -- stays the engine's.
	if (InCurrentAxis != EAxisList::None)
	{
		TArray<UDreamWidget*> Widgets;
		GetGizmoWidgets(Widgets);
		if (!Widgets.IsEmpty())
		{
			ApplyDeltaToSelectedWidgets(Drag, Rot, Scale);
			return true;
		}
	}

	bool bHandled = false;

	// Give the current editor mode a chance to use the input first.  If it does, don't apply it to anything else.
	if (FEditorViewportClient::InputWidgetDelta(InViewport, InCurrentAxis, Drag, Rot, Scale))
	{
		bHandled = true;
	}
	else
	{
		if (InCurrentAxis != EAxisList::None)
		{
			// Skip actors transformation routine in case if any of the selected actors locked
			// but still pretend that we have handled the input -- asked as the level editor's viewport asks it, through
			// a query the engine marks experimental
			PRAGMA_DISABLE_EXPERIMENTAL_WARNINGS
			const bool bAnyLocked = DreamGUICompat::HasSelectedMovementLockedItems(GEditor);
			PRAGMA_ENABLE_EXPERIMENTAL_WARNINGS
			if (!bAnyLocked)
			{
				const bool LeftMouseButtonDown = InViewport->KeyState(EKeys::LeftMouseButton);
				const bool RightMouseButtonDown = InViewport->KeyState(EKeys::RightMouseButton);
				const bool MiddleMouseButtonDown = InViewport->KeyState(EKeys::MiddleMouseButton);

				// We do not want actors updated if we are holding down the middle mouse button.
				if (!MiddleMouseButtonDown)
				{
					ApplyDeltaToActors(Drag, Rot, Scale);
					ApplyDeltaToRotateWidget(Rot);
				}

				ModeTools->PivotLocation += Drag;
				ModeTools->SnappedLocation += Drag;

				if (IsShiftPressed())
				{
					FVector CameraDelta(Drag);
					MoveViewportCamera(CameraDelta, FRotator::ZeroRotator);
				}

				// zachma todo
				//TArray<FEdMode*> ActiveModes;
				//ModeTools->GetActiveModes(ActiveModes);

				//for (int32 ModeIndex = 0; ModeIndex < ActiveModes.Num(); ++ModeIndex)
				//{
				//	ActiveModes[ModeIndex]->UpdateInternalData();
				//}
			}

			bHandled = true;
		}

	}

	return bHandled;
}
UE::Widget::EWidgetMode FDreamWidgetDesignerViewportClient::GetWidgetMode() const
{
	if (GUnrealEd->ComponentVisManager.IsActive() && GUnrealEd->ComponentVisManager.IsVisualizingArchetype())
	{
		return UE::Widget::WM_None;
	}
	// The designer view has its own rect handles; the gizmo belongs to the perspective view.
	if (!IsPerspective())
	{
		return UE::Widget::WM_None;
	}
	// Nothing to act on, nothing to draw. This is the one place that decides whether a gizmo appears:
	// UDreamWidgetDesignerEdMode answers ShouldDrawWidget unconditionally.
	TArray<UDreamWidget*> Widgets;
	GetGizmoWidgets(Widgets);
	if (Widgets.IsEmpty())
	{
		return UE::Widget::WM_None;
	}

	const UE::Widget::EWidgetMode Mode = FEditorViewportClient::GetWidgetMode();
	// A text-authored hierarchy gets every gizmo. It did not always: rotate and scale were withheld
	// while the language had no spelling for them, because a handle whose result cannot be written
	// down is a handle whose edit dies at the next compile. FRotator and FVector have short forms now
	// and the write-back prints RelativeRotationEuler and RelativeScale, so the reason is gone --
	// this comment remains only so the withhold does not come back the next time someone notices
	// CommitWidgetGeometryToTemplate mirroring properties the writable set does not name. It names
	// them; the set is DreamUITextAuthoringGate's IsWritableWidgetPropertyRoot.
	return Mode;
}
FVector FDreamWidgetDesignerViewportClient::GetWidgetLocation() const
{
	FVector ComponentVisWidgetLocation;
	if (GUnrealEd->ComponentVisManager.GetWidgetLocation(this, ComponentVisWidgetLocation))
	{
		return ComponentVisWidgetLocation;
	}

	TArray<UDreamWidget*> Widgets;
	GetGizmoWidgets(Widgets);
	if (!Widgets.IsEmpty())
	{
		FVector Centre = FVector::ZeroVector;
		for (const UDreamWidget* SelectedWidget : Widgets)
		{
			Centre += SelectedWidget->GetWorldTransform().GetLocation();
		}
		return Centre / (double)Widgets.Num();
	}

	return FEditorViewportClient::GetWidgetLocation();
}
FMatrix FDreamWidgetDesignerViewportClient::GetWidgetCoordSystem() const
{
	FMatrix ComponentVisWidgetCoordSystem;
	if (GUnrealEd->ComponentVisManager.GetCustomInputCoordinateSystem(this, ComponentVisWidgetCoordSystem))
	{
		return ComponentVisWidgetCoordSystem;
	}

	if (GetWidgetCoordSystemSpace() == COORD_Local)
	{
		TArray<UDreamWidget*> Widgets;
		GetGizmoWidgets(Widgets);
		if (!Widgets.IsEmpty())
		{
			// The first of the selection, the same one whose rotation the old gizmo took.
			return FRotationMatrix::Make(Widgets[0]->GetWorldTransform().GetRotation());
		}
	}

	return FEditorViewportClient::GetWidgetCoordSystem();
}

UDreamCanvas* FDreamWidgetDesignerViewportClient::GetPreviewRootCanvas()const
{
	if (!DesignerPtr.IsValid())return nullptr;
	UDreamWidget* RootAgent = DesignerPtr.Pin()->GetRootAgentWidget();
	if (!IsValid(RootAgent))return nullptr;
	UDreamCanvas* Canvas = RootAgent->GetComponent<UDreamCanvas>();
	// GetViewLocation and GetProjectionMatrix dereference GetWidget() with no null check of their
	// own. The runtime only ever called them mid-frame with everything alive; this runs on editor
	// ticks and across prefab close and world teardown, so the guard belongs here.
	if (!IsValid(Canvas) || !IsValid(Canvas->GetWidget()))return nullptr;
	return Canvas;
}

void FDreamWidgetDesignerViewportClient::SyncViewFOVToCanvas()
{
	// The editor camera ships with a 90 degree lens; the canvas's is FieldOfView, 60 by default.
	// A Perspective scope bakes its geometry for the canvas's eye, so looking at that geometry
	// through a different lens shows a foreshortening that is nobody's -- not the authored intent
	// and not what ships. Matching the lens is half of making the 3D view honest. The other half is
	// standing in the right place, which is FrameFromCanvasEye; this half is unconditional because
	// there is no reading of this viewport for which a mismatched lens is the right answer.
	if (!IsPerspective())return;//an ortho view has no field of view to match
	UDreamCanvas* RootCanvas = GetPreviewRootCanvas();
	if (RootCanvas == nullptr || RootCanvas->GetProjectionType() != ECameraProjectionMode::Perspective)return;
	const float CanvasFOV = RootCanvas->GetFieldOfView();
	if (CanvasFOV > 0.0f && !FMath::IsNearlyEqual(ViewFOV, CanvasFOV))
	{
		ViewFOV = CanvasFOV;
		Invalidate();
	}
}

bool FDreamWidgetDesignerViewportClient::CanFrameFromCanvasEye()const
{
	UDreamCanvas* RootCanvas = GetPreviewRootCanvas();
	// A world-space canvas does not project through its own camera, and an orthographic one has its
	// eye at infinity. In both cases there is no eye to stand at, and Perspective is inert anyway.
	return RootCanvas != nullptr
		&& !RootCanvas->IsRenderToWorldSpace()
		&& RootCanvas->GetProjectionType() == ECameraProjectionMode::Perspective;
}

void FDreamWidgetDesignerViewportClient::FrameFromCanvasEye()
{
	UDreamCanvas* RootCanvas = GetPreviewRootCanvas();
	if (RootCanvas == nullptr)return;
	if (!IsPerspective())
	{
		SetViewportType(LVT_Perspective);
	}
	SetViewLocation(RootCanvas->GetViewLocation());
	SetViewRotation(RootCanvas->GetViewRotator());
	SyncViewFOVToCanvas();
	Invalidate();
}

bool FDreamWidgetDesignerViewportClient::ShouldUseCanvasView()const
{
	// Only the 2D view. The 3D view has a camera the author is actually steering, and Canvas Eye is
	// how they align it with the canvas there.
	if (GetViewportType() != LVT_OrthoYZ)return false;
	if (!CanFrameFromCanvasEye())return false;
	UDreamCanvas* RootCanvas = GetPreviewRootCanvas();
	UDreamWidget* RootAgent = RootCanvas ? RootCanvas->GetWidget() : nullptr;
	if (!IsValid(RootAgent))return false;
	// Measured rather than recomputed from Width and FieldOfView: GetViewLocation honours
	// bOverrideViewLocation, and the near and far planes apply to where the eye actually is.
	const FTransform& RootTransform = RootAgent->GetWorldTransform();
	const FVector Normal = RootTransform.TransformVector(FVector::XAxisVector).GetSafeNormal();
	const double EyeToPlane = FVector::DotProduct(RootTransform.GetLocation() - RootCanvas->GetViewLocation(), Normal);
	return DreamCanvasViewFit::IsCanvasViewUsable(EyeToPlane, RootCanvas->GetNearClipPlane(), RootCanvas->GetFarClipPlane());
}

FSceneView* FDreamWidgetDesignerViewportClient::CalcSceneView(FSceneViewFamily* ViewFamily, const int32 StereoViewIndex)
{
	FSceneView* View = FEditorViewportClient::CalcSceneView(ViewFamily, StereoViewIndex);
	if (View == nullptr || !ShouldUseCanvasView())return View;
	UDreamCanvas* RootCanvas = GetPreviewRootCanvas();
	UDreamWidget* RootAgent = RootCanvas ? RootCanvas->GetWidget() : nullptr;
	if (!IsValid(RootAgent) || RootAgent->GetWidth() <= 0.0f || RootAgent->GetHeight() <= 0.0f)return View;

	// Captured BEFORE anything is replaced: this is the framing the orthographic view was about to
	// produce, and it is what zoom and pan currently mean. The correction below reproduces it for
	// everything in the canvas plane, so switching the projection does not move the design surface.
	// Read from the matrices rather than from SceneViewInitOptions.ViewOrigin, which for an ortho
	// view has been pushed roughly two million units backwards by FSceneViewInitOptions::
	// UpdateOrthoPlanes -- and only in some view modes, so trusting it would work in Lit and fail
	// in Unlit.
	const FMatrix ReferenceWorldToClip = DreamGUICompat::WorldToClip(View->ViewMatrices);
	const FTransform& RootTransform = RootAgent->GetWorldTransform();
	FMatrix Correction;
	if (!DreamCanvasViewFit::BuildClipCorrection(
		RootCanvas->GetViewProjectionMatrix(),
		ReferenceWorldToClip,
		RootTransform.GetLocation(),
		RootTransform.TransformVector(FVector::YAxisVector),
		RootTransform.TransformVector(FVector::ZAxisVector),
		RootAgent->GetWidth() * 0.5f,
		Correction))
	{
		return View;//no correction of that shape exists; keep the orthographic view rather than ship a wrong one
	}

	View->SceneViewInitOptions.ViewOrigin = RootCanvas->GetViewLocation();
	View->SceneViewInitOptions.ViewRotationMatrix = FInverseRotationMatrix(RootCanvas->GetViewRotator())
		* FMatrix(
			FPlane(0, 0, 1, 0),
			FPlane(1, 0, 0, 0),
			FPlane(0, 1, 0, 0),
			FPlane(0, 0, 0, 1));
	// UpdateProjectionMatrix, not a direct assignment to ViewMatrices: it rebuilds the whole
	// FViewMatrices from the init options just edited, and refreshes the unadjusted projection, the
	// device-Z transform and the frustum with it. The correction goes on the RIGHT because UE
	// composes row vectors, so it must act on clip coordinates rather than on view space.
	View->UpdateProjectionMatrix(RootCanvas->GetProjectionMatrix() * Correction);

	// ViewLocation and ViewRotation are set by the base from the editor transform and are what any
	// later UpdateViewMatrix would re-derive everything from, so they have to agree.
	View->ViewLocation = RootCanvas->GetViewLocation();
	View->ViewRotation = RootCanvas->GetViewRotator();
	// FSceneView zeroes these in its orthographic branch at construction and UpdateProjectionMatrix
	// does not revisit them, so without this the view renders perspective while reporting no field
	// of view at all.
	const float CanvasFOV = RootCanvas->GetFieldOfView();
	View->FOV = CanvasFOV;
	View->DesiredFOV = CanvasFOV;
	View->bUseFieldOfViewForLOD = true;
	return View;
}

void FDreamWidgetDesignerViewportClient::SetViewportType(ELevelViewportType InViewportType)
{
	FEditorViewportClient::SetViewportType(InViewportType);
	if (const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin())
	{
		if (FDreamWidgetDesignerScene* Scene = DesignerEditor->GetPreviewScene())
		{
			Scene->SetSkyCubeVisibility(IsPerspective());
		}
	}
	// The editor's grid branches on the PROJECTION MATRIX, not on the viewport type, so once the 2D
	// view projects through the canvas it would swap the flat design grid for the world-space
	// perspective one -- seen edge-on from the canvas eye, i.e. a single stray horizontal line.
	DrawHelper.bDrawGrid = !ShouldUseCanvasView();
}

/**
 * Returns the horizontal axis for this viewport.
 */

EAxisList::Type FDreamWidgetDesignerViewportClient::GetHorizAxis() const
{
	switch (GetViewportType())
	{
	case LVT_OrthoXY:
	case LVT_OrthoNegativeXY:
		return EAxisList::X;
	case LVT_OrthoXZ:
	case LVT_OrthoNegativeXZ:
		return EAxisList::X;
	case LVT_OrthoYZ:
	case LVT_OrthoNegativeYZ:
		return EAxisList::Y;
	case LVT_OrthoFreelook:
	case LVT_Perspective:
		break;
	}

	return EAxisList::X;
}

/**
 * Returns the vertical axis for this viewport.
 */

EAxisList::Type FDreamWidgetDesignerViewportClient::GetVertAxis() const
{
	switch (GetViewportType())
	{
	case LVT_OrthoXY:
	case LVT_OrthoNegativeXY:
		return EAxisList::Y;
	case LVT_OrthoXZ:
	case LVT_OrthoNegativeXZ:
		return EAxisList::Z;
	case LVT_OrthoYZ:
	case LVT_OrthoNegativeYZ:
		return EAxisList::Z;
	case LVT_OrthoFreelook:
	case LVT_Perspective:
		break;
	}

	return EAxisList::Y;
}
void FDreamWidgetDesignerViewportClient::NudgeSelectedObjects(const struct FInputEventState& InputState)
{
	if (!DesignerPtr.IsValid())return;
	FViewport* InViewport = InputState.GetViewport();
	EInputEvent Event = InputState.GetInputEvent();
	FKey Key = InputState.GetKey();

	FVector2D KeyDelta(0, 0);
	if (Key == EKeys::Left) KeyDelta.X = -1;
	else if (Key == EKeys::Right) KeyDelta.X = 1;
	else if (Key == EKeys::Up) KeyDelta.Y = 1;
	else if (Key == EKeys::Down) KeyDelta.Y = -1;

	// The release closes whatever the press opened, so it cannot stand behind a predicate that may
	// answer differently than it did at the press. Between the two an arranger can claim the axes --
	// a layout container added by another panel, an aspect-ratio layout-self switched on, the widget
	// reparented -- and the transaction would then stay open for every later edit to join. What it
	// may not do is end a transaction it never opened: the stack is the editor's, and the one
	// underneath is as likely to be the designer drag's, which would lose the ability to cancel.
	if (Event == IE_Released)
	{
		// The gesture ends with the release of the last arrow held, and writes what the repeats mirrored onto the
		// template inside its own transaction (EndNudgeTransaction).
		NudgeKeysHeld.Remove(Key);
		if (NudgeKeysHeld.IsEmpty())
		{
			EndNudgeTransaction();
		}
		RedrawAllViewportsIntoThisScene();
		return;
	}

	TArray<UDreamWidget*> Movable;
	for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : DesignerPtr.Pin()->GetSelectedWidgets())
	{
		if (UDreamWidget* SelectedWidget = WeakWidget.Get())
		{
			// An axis someone else arranges is dropped rather than the widget: nudging a widget whose
			// X is decided and whose Y is free still has to move it in Y.
			if (DesignerPtr.Pin()->IsWidgetLockedForInteraction(SelectedWidget))continue;
			if (FilterMoveDelta(KeyDelta, GetEffectiveLayoutControl(SelectedWidget)).IsZero())continue;
			Movable.Add(SelectedWidget);
		}
	}
	// See BeginDesignerDrag: a child is carried by a selected parent only where the parent's layout lets it move.
	KeepTopmostWidgets(Movable, /*bInByLayoutAxes*/ true);
	// Before the transaction, not after: an opened-and-closed transaction is an undo step, and the
	// prefab is dirtied by opening it, for a nudge whose every write the next arrange discards.
	if (Movable.IsEmpty())return;

	const int32 MouseX = InViewport->GetMouseX();
	const int32 MouseY = InViewport->GetMouseY();

	if (Event == IE_Pressed)
	{
		// The transaction only. The widgets in Movable are the PREVIEW's and are not recorded --
		// the CommitWidgetGeometryToTemplate below runs on this same press, before the template has
		// been written, so its Modify is what snapshots the pre-nudge geometry into this entry.
		// One for the gesture, however many arrows it holds at once.
		NudgeKeysHeld.Add(Key);
		if (!bNudgeTransactionOpen)
		{
			GEditor->BeginTransaction(LOCTEXT("MoveWidget", "Move Widget"));
			bNudgeTransactionOpen = true;
		}
	}

	if (Event == IE_Pressed || Event == IE_Repeat)
	{
		FVector2D MouseDelta = KeyDelta;
		if (DesignerPtr.Pin()->IsDesignerGridSnapEnabled())
		{
			MouseDelta *= DesignerPtr.Pin()->GetDesignerGridSize();
		}

		for (UDreamWidget* DreamWidget : Movable)
		{
			DreamWidget->SetAnchoredPosition(DreamWidget->GetAnchoredPosition() + FilterMoveDelta(MouseDelta, GetEffectiveLayoutControl(DreamWidget)));
		}
		// AFTER the move, not before it. Run at the key press, this wrote the position the widget was
		// LEAVING onto the template and never came back for the one it arrived at, so a nudge moved
		// the preview and left the asset exactly as it was -- and the next rebuild put it back.
		DesignerPtr.Pin()->CommitWidgetGeometryToTemplate(Movable);
	}

	RedrawAllViewportsIntoThisScene();
}

void FDreamWidgetDesignerViewportClient::ApplyDeltaToActors(const FVector& InDrag, const FRotator& InRot, const FVector& InScale)
{
	ApplyDeltaToSelectedElements(FTransform(InRot, InDrag, InScale));
}

void FDreamWidgetDesignerViewportClient::ApplyDeltaToActor(AActor* InActor, const FVector& InDeltaDrag, const FRotator& InDeltaRot, const FVector& InDeltaScale)
{
	if (FTypedElementHandle ActorElementHandle = UEngineElementsLibrary::AcquireEditorActorElementHandle(InActor))
	{
		ApplyDeltaToElement(ActorElementHandle, FTransform(InDeltaRot, InDeltaDrag, InDeltaScale));
	}
}

void FDreamWidgetDesignerViewportClient::ApplyDeltaToComponent(USceneComponent* InComponent, const FVector& InDeltaDrag, const FRotator& InDeltaRot, const FVector& InDeltaScale)
{
	if (FTypedElementHandle ComponentElementHandle = UEngineElementsLibrary::AcquireEditorComponentElementHandle(InComponent))
	{
		ApplyDeltaToElement(ComponentElementHandle, FTransform(InDeltaRot, InDeltaDrag, InDeltaScale));
	}
}

void FDreamWidgetDesignerViewportClient::ApplyDeltaToSelectedElements(const FTransform& InDeltaTransform)
{
	if (InDeltaTransform.GetTranslation().IsZero() && InDeltaTransform.Rotator().IsZero() && InDeltaTransform.GetScale3D().IsZero())
	{
		return;
	}

	FTransform ModifiedDeltaTransform = InDeltaTransform;

	{
		FVector AdjustedScale = ModifiedDeltaTransform.GetScale3D();

		// If we are scaling, we need to change the scaling factor a bit to properly align to grid
		if (GEditor->UsePercentageBasedScaling() && !AdjustedScale.IsNearlyZero())
		{
			AdjustedScale *= ((GEditor->GetScaleGridSize() / 100.0f) / GEditor->GetGridSize());
		}

		ModifiedDeltaTransform.SetScale3D(AdjustedScale);
	}

	FInputDeviceState InputState;
	InputState.SetModifierKeyStates(IsShiftPressed(), IsAltPressed(), IsCtrlPressed(), IsCmdPressed());

	FTypedElementListConstRef ElementsToManipulate = GetElementsToManipulate(true);
	ViewportInteraction->UpdateGizmoManipulation(ElementsToManipulate, GetWidgetMode(), Widget ? Widget->GetCurrentAxis() : EAxisList::None, InputState, ModifiedDeltaTransform);
}

void FDreamWidgetDesignerViewportClient::ApplyDeltaToElement(const FTypedElementHandle& InElementHandle, const FTransform& InDeltaTransform)
{
	FInputDeviceState InputState;
	InputState.SetModifierKeyStates(IsShiftPressed(), IsAltPressed(), IsCtrlPressed(), IsCmdPressed());

	ViewportInteraction->ApplyDeltaToElement(InElementHandle, GetWidgetMode(), Widget ? Widget->GetCurrentAxis() : EAxisList::None, InputState, InDeltaTransform);
}

FTypedElementListConstRef FDreamWidgetDesignerViewportClient::GetElementsToManipulate(const bool bForceRefresh)
{
	CacheElementsToManipulate(bForceRefresh);
	return CachedElementsToManipulate;
}

void FDreamWidgetDesignerViewportClient::CacheElementsToManipulate(const bool bForceRefresh)
{
	if (bForceRefresh)
	{
		ResetElementsToManipulate();
	}

	if (!bHasCachedElementsToManipulate)
	{
		const FTypedElementSelectionNormalizationOptions NormalizationOptions = FTypedElementSelectionNormalizationOptions()
			.SetExpandGroups(true)
			.SetFollowAttachment(true);

		const UTypedElementSelectionSet* SelectionSet = GetSelectionSet();
		SelectionSet->GetNormalizedSelection(NormalizationOptions, CachedElementsToManipulate);

		// Remove any elements that cannot be moved
		CachedElementsToManipulate->RemoveAll<ITypedElementWorldInterface>([this](const TTypedElement<ITypedElementWorldInterface>& InWorldElement)
			{
				if (!InWorldElement.CanMoveElement(bIsSimulateInEditorViewport ? ETypedElementWorldType::Game : ETypedElementWorldType::Editor))
				{
					return true;
				}

				// This element must belong to the current viewport world
				if (GEditor->PlayWorld)
				{
					const UWorld* CurrentWorld = InWorldElement.GetOwnerWorld();
					const UWorld* RequiredWorld = bIsSimulateInEditorViewport ? GEditor->PlayWorld : GEditor->EditorWorld;
					if (CurrentWorld != RequiredWorld)
					{
						return true;
					}
				}

				return false;
			});

		bHasCachedElementsToManipulate = true;
	}
}
void FDreamWidgetDesignerViewportClient::ResetElementsToManipulate(const bool bClearList)
{
	if (bClearList)
	{
		CachedElementsToManipulate->Reset();
	}
	bHasCachedElementsToManipulate = false;
}

void FDreamWidgetDesignerViewportClient::ResetElementsToManipulateFromSelectionChange(const UTypedElementSelectionSet* InSelectionSet)
{
	check(InSelectionSet == GetSelectionSet());

	// Don't clear the list immediately, as the selection may change from a construction script running (while we're still iterating the list!)
	// We'll process the clear on the next cache request, or when the typed element registry actually processes its pending deletion
	ResetElementsToManipulate(/*bClearList*/false);
}

void FDreamWidgetDesignerViewportClient::ResetElementsToManipulateFromProcessingDeferredElementsToDestroy()
{
	if (!bHasCachedElementsToManipulate)
	{
		// If we have no cache, make sure the cached list is definitely empty now to ensure it doesn't contain any lingering references to things that are about to be deleted
		CachedElementsToManipulate->Reset();
	}
}

const UTypedElementSelectionSet* FDreamWidgetDesignerViewportClient::GetSelectionSet() const
{
	return GEditor->GetSelectedActors()->GetElementSelectionSet();
}

UTypedElementSelectionSet* FDreamWidgetDesignerViewportClient::GetMutableSelectionSet() const
{
	return GEditor->GetSelectedActors()->GetElementSelectionSet();
}


void FDreamWidgetDesignerViewportClient::TickWorld(float DeltaSeconds)
{
	if (UWorld* World = GetWorld())
	{
		World->Tick(LEVELTICK_All, DeltaSeconds);
	}
}

bool FDreamWidgetDesignerViewportClient::FocusViewportToTargets()
{
	if (!DesignerPtr.IsValid())
	{
		return false;
	}

	FBoxSphereBounds Bounds = FBoxSphereBounds(EForceInit::ForceInitToZero);
	if (!DesignerPtr.Pin()->GetSelectedObjectsBounds(Bounds))
	{
		Bounds = DesignerPtr.Pin()->GetAllObjectsBounds();
	}
	FrameBox(Bounds.GetBox());

	// Handled. The camera has moved, so reporting otherwise sent F on down the chain to whatever
	// else was listening -- and the caller in InputKey feeds this straight into bHandled.
	return true;
}

void FDreamWidgetDesignerViewportClient::FrameBox(const FBox& InBox)
{
	// Where the camera goes, and in the 3D view how far back it stands: the editor's own framing.
	FocusViewportOnBox(InBox);
	// Ctrl held frames without zooming, as FocusViewportOnBox itself does.
	if (!IsOrtho() || Viewport == nullptr || !DesignerPtr.IsValid()
		|| Viewport->KeyState(EKeys::LeftControl) || Viewport->KeyState(EKeys::RightControl))
	{
		return;
	}
	// How far the flat view zooms in is UMG's fit (SDesignSurface::ZoomToFit): the box, inside the view less a hundred
	// pixels each way (its ZoomToFitPadding), as large as the view holds it -- continuously here, where UMG picks the
	// nearest of its zoom levels below. FocusViewportOnBox works its ortho zoom out without the factor
	// GetOrthoUnitsPerPixel applies under r.Editor.AlignedOrthoZoom, the default, so the box's sphere came out five
	// hundred pixels across whatever the view's size: a fitted canvas in a 1280-wide view took a third of it.
	const FIntPoint ViewSize = Viewport->GetSizeXY();
	const FVector Extent = InBox.GetExtent();
	// The UI's plane is YZ, seen along X: the view's width is world Y, its height world Z.
	const double BoxWidth = FMath::Max(2.0 * Extent.Y, 1.0);
	const double BoxHeight = FMath::Max(2.0 * Extent.Z, 1.0);
	constexpr double FitPaddingPixels = 100.0;
	const double RoomX = FMath::Max(ViewSize.X - FitPaddingPixels, 1.0);
	const double RoomY = FMath::Max(ViewSize.Y - FitPaddingPixels, 1.0);
	DesignerPtr.Pin()->SetDesignerPixelsPerUnit(static_cast<float>(FMath::Min(RoomX / BoxWidth, RoomY / BoxHeight)));
}

FDreamLayoutControlAnchorData FDreamWidgetDesignerViewportClient::GetEffectiveLayoutControl(const UDreamWidget* InWidget)
{
	FDreamLayoutControlAnchorData Control;
	if (!IsValid(InWidget))return Control;
	if (UDreamWidget* ParentWidget = InWidget->GetParent(); IsValid(ParentWidget))
	{
		if (UDreamLayoutContainer* ParentLayout = ParentWidget->GetLayoutContainer(); IsValid(ParentLayout))
		{
			Control.Or(ParentLayout->GetLayoutControlAnchor(InWidget));
		}
	}
	// A layout-self can claim an axis its parent left alone -- an aspect-ratio widget owns its own
	// size whether or not anything is arranging it.
	if (UDreamLayoutSelf* SelfLayout = InWidget->GetLayoutSelf(); IsValid(SelfLayout))
	{
		Control.Or(SelfLayout->GetLayoutControlAnchor(InWidget));
	}
	return Control;
}

void FDreamWidgetDesignerViewportClient::GetAnchorEditableAxes(const UDreamWidget* InWidget, bool& bOutHorizontal, bool& bOutVertical)
{
	bOutHorizontal = false;
	bOutVertical = false;
	// No parent, no anchor space: an anchor is a fraction of the rect a widget is placed inside.
	if (!IsValid(InWidget) || !IsValid(InWidget->GetParent()))return;
	const FDreamLayoutControlAnchorData Control = GetEffectiveLayoutControl(InWidget);
	bOutHorizontal = !Control.bCanControlHorizontalPosition && !Control.bCanControlHorizontalSize;
	bOutVertical = !Control.bCanControlVerticalPosition && !Control.bCanControlVerticalSize;
}

bool FDreamWidgetDesignerViewportClient::CanMoveSelection(TConstArrayView<UDreamWidget*> InWidgets)
{
	for (const UDreamWidget* Widget : InWidgets)
	{
		if (!IsValid(Widget))continue;
		const FDreamLayoutControlAnchorData Control = GetEffectiveLayoutControl(Widget);
		if (!Control.bCanControlHorizontalPosition || !Control.bCanControlVerticalPosition)return true;
	}
	return false;
}

FVector2D FDreamWidgetDesignerViewportClient::FilterMoveDelta(const FVector2D& InDelta, const FDreamLayoutControlAnchorData& InControl)
{
	return FVector2D(InControl.bCanControlHorizontalPosition ? 0.0 : InDelta.X, InControl.bCanControlVerticalPosition ? 0.0 : InDelta.Y);
}

void FDreamWidgetDesignerViewportClient::GatherSiblingSnapLines(TConstArrayView<UDreamWidget*> InMovingWidgets,
	FSiblingSnapLines& OutLines) const
{
	OutLines.Horizontal.Reset();
	OutLines.Vertical.Reset();
	OutLines.Tolerance = 0.0;
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	// The same switch that draws the guide lines decides whether there is anything to draw one for.
	if (!Editor.IsValid() || !Editor->GetShowDesignerGuides() || InMovingWidgets.IsEmpty())
	{
		return;
	}
	UDreamWidget* Leader = InMovingWidgets[0];
	UDreamWidget* Parent = IsValid(Leader) ? Leader->GetParent() : nullptr;
	if (!IsValid(Parent))
	{
		return;
	}
	TSet<const UDreamWidget*> Moving;
	Moving.Reserve(InMovingWidgets.Num());
	for (UDreamWidget* MovingWidget : InMovingWidgets)
	{
		Moving.Add(MovingWidget);
	}
	// Every line is measured in the parent's own space and then moved into the frame the drag measures
	// the leader in, its anchored position -- which is relative to the leader's OWN anchors. Lines read
	// straight off the siblings' anchored positions were each relative to that sibling's anchors, so they
	// only agreed with the leader when everyone shared its anchors: with a sibling anchored top-left and
	// the leader centred, the guide caught a place nothing was standing at.
	//
	// The anchor reference is where an anchored position of zero puts the pivot, the same sum
	// UDreamWidget::CalculateTransformFromAnchor makes.
	const FDreamUIAnchorData& LeaderAnchors = Leader->GetAnchorData();
	const FVector2D LeaderFrame(
		Parent->GetLocalSpaceLeft() + Parent->GetWidth() * FMath::Lerp(LeaderAnchors.AnchorMin.X, LeaderAnchors.AnchorMax.X, LeaderAnchors.Pivot.X),
		Parent->GetLocalSpaceBottom() + Parent->GetHeight() * FMath::Lerp(LeaderAnchors.AnchorMin.Y, LeaderAnchors.AnchorMax.Y, LeaderAnchors.Pivot.Y));
	auto AddRect = [&OutLines, &LeaderFrame](double InLeft, double InRight, double InBottom, double InTop)
	{
		OutLines.Horizontal.Add(InLeft - LeaderFrame.X);
		OutLines.Horizontal.Add((InLeft + InRight) * 0.5 - LeaderFrame.X);
		OutLines.Horizontal.Add(InRight - LeaderFrame.X);
		OutLines.Vertical.Add(InBottom - LeaderFrame.Y);
		OutLines.Vertical.Add((InBottom + InTop) * 0.5 - LeaderFrame.Y);
		OutLines.Vertical.Add(InTop - LeaderFrame.Y);
	};
	for (UDreamWidget* Sibling : Parent->GetChildren())
	{
		if (!IsValid(Sibling) || Moving.Contains(Sibling))
		{
			continue;
		}
		// The sibling's bounds in the parent's space: its local rect through its own transform, so a scaled
		// or turned sibling offers the edges it is drawn with.
		const FTransform LocalTM = Sibling->GetLocalTransform();
		const FVector Corners[4] =
		{
			LocalTM.TransformPosition(FVector(0, Sibling->GetLocalSpaceLeft(), Sibling->GetLocalSpaceBottom())),
			LocalTM.TransformPosition(FVector(0, Sibling->GetLocalSpaceRight(), Sibling->GetLocalSpaceBottom())),
			LocalTM.TransformPosition(FVector(0, Sibling->GetLocalSpaceLeft(), Sibling->GetLocalSpaceTop())),
			LocalTM.TransformPosition(FVector(0, Sibling->GetLocalSpaceRight(), Sibling->GetLocalSpaceTop())),
		};
		double Left = Corners[0].Y, Right = Corners[0].Y, Bottom = Corners[0].Z, Top = Corners[0].Z;
		for (const FVector& Corner : Corners)
		{
			Left = FMath::Min(Left, Corner.Y);
			Right = FMath::Max(Right, Corner.Y);
			Bottom = FMath::Min(Bottom, Corner.Z);
			Top = FMath::Max(Top, Corner.Z);
		}
		AddRect(Left, Right, Bottom, Top);
	}
	// The parent's own edges and centre, which is what "centre it in its panel" is aimed at.
	AddRect(Parent->GetLocalSpaceLeft(), Parent->GetLocalSpaceRight(), Parent->GetLocalSpaceBottom(), Parent->GetLocalSpaceTop());
	// In design units, and read off the view rather than fixed: a tolerance that is right at 100%
	// zoom is a rect-width at 10% and unreachable at 800%. Roughly six screen pixels either way,
	// which is the distance UMG's designer forgives.
	constexpr double SnapPixels = 6.0;
	const float PixelsPerUnit = Editor->GetDesignerPixelsPerUnit();
	OutLines.Tolerance = PixelsPerUnit > UE_SMALL_NUMBER ? SnapPixels / PixelsPerUnit : SnapPixels;
}

FDreamWidgetDesignerViewportClient::FEdgeSnapResult FDreamWidgetDesignerViewportClient::SolveEdgeSnap(
	double InMin, double InMax, TConstArrayView<double> InLines, double InTolerance)
{
	FEdgeSnapResult Result;
	if (InLines.IsEmpty() || InTolerance <= 0.0)
	{
		return Result;
	}
	// Low edge, centre, high edge -- in that order, because that is the tie-break.
	const double Candidates[3] = { InMin, (InMin + InMax) * 0.5, InMax };
	double BestDistance = InTolerance;
	for (const double Candidate : Candidates)
	{
		for (const double Line : InLines)
		{
			const double Distance = FMath::Abs(Line - Candidate);
			// Strictly nearer, so an equally good later candidate never displaces an earlier one and
			// the answer does not depend on the order the lines were gathered in.
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Result.bSnapped = true;
				Result.Delta = Line - Candidate;
				Result.Line = Line;
			}
		}
	}
	return Result;
}

void FDreamWidgetDesignerViewportClient::ApplyResizeModifiers(bool bFromCentre, bool bKeepAspect,
	bool bChangeLeft, bool bChangeRight, bool bChangeBottom, bool bChangeTop,
	float InLeft, float InRight, float InBottom, float InTop,
	float& InOutLeft, float& InOutRight, float& InOutBottom, float& InOutTop)
{
	if (bFromCentre)
	{
		if (bChangeLeft)InOutRight = InRight - (InOutLeft - InLeft);
		if (bChangeRight)InOutLeft = InLeft - (InOutRight - InRight);
		if (bChangeBottom)InOutTop = InTop - (InOutBottom - InBottom);
		if (bChangeTop)InOutBottom = InBottom - (InOutTop - InTop);
	}
	const float OriginalWidth = InRight - InLeft;
	const float OriginalHeight = InTop - InBottom;
	const bool bHorizontal = bChangeLeft || bChangeRight;
	const bool bVertical = bChangeBottom || bChangeTop;
	if (bKeepAspect && OriginalWidth > UE_KINDA_SMALL_NUMBER && OriginalHeight > UE_KINDA_SMALL_NUMBER && (bHorizontal || bVertical))
	{
		const float Aspect = OriginalWidth / OriginalHeight;
		float Width = InOutRight - InOutLeft;
		float Height = InOutTop - InOutBottom;
		if (bHorizontal && bVertical)
		{
			if (Width / OriginalWidth >= Height / OriginalHeight)
			{
				Height = Width / Aspect;
			}
			else
			{
				Width = Height * Aspect;
			}
		}
		else if (bHorizontal)
		{
			Height = Width / Aspect;
		}
		else
		{
			Width = Height * Aspect;
		}
		// Each axis is held where it would have been held without the modifier: at the edge opposite the
		// dragged one, or at the centre when the drag is from the centre or did not touch that axis at all.
		auto Place = [bFromCentre](bool bMinDragged, bool bMaxDragged, float InMin, float InMax, float InSize, float& OutMin, float& OutMax)
		{
			if (bFromCentre || (!bMinDragged && !bMaxDragged))
			{
				const float Centre = (InMin + InMax) * 0.5f;
				OutMin = Centre - InSize * 0.5f;
				OutMax = Centre + InSize * 0.5f;
			}
			else if (bMinDragged)
			{
				OutMax = InMax;
				OutMin = InMax - InSize;
			}
			else
			{
				OutMin = InMin;
				OutMax = InMin + InSize;
			}
		};
		Place(bChangeLeft, bChangeRight, InLeft, InRight, Width, InOutLeft, InOutRight);
		Place(bChangeBottom, bChangeTop, InBottom, InTop, Height, InOutBottom, InOutTop);
	}
	// The floor the plain drag has, kept under the modifiers: a rect turned inside out by an Alt drag
	// past the centre would otherwise come back with a negative size.
	if (InOutRight - InOutLeft < 1.0f)
	{
		const float Centre = (InOutLeft + InOutRight) * 0.5f;
		InOutLeft = Centre - 0.5f;
		InOutRight = Centre + 0.5f;
	}
	if (InOutTop - InOutBottom < 1.0f)
	{
		const float Centre = (InOutBottom + InOutTop) * 0.5f;
		InOutBottom = Centre - 0.5f;
		InOutTop = Centre + 0.5f;
	}
}

void FDreamWidgetDesignerViewportClient::ConstrainMoveDragToDominantAxis(TArrayView<FMoveDragTarget> InOutTargets)
{
	if (InOutTargets.IsEmpty())
	{
		return;
	}
	const FMoveDragTarget& First = InOutTargets[0];
	const FVector FirstTravel = First.PlaneTransform.InverseTransformPosition(First.CurrentPlanePoint)
		- First.PlaneTransform.InverseTransformPosition(First.StartPlanePoint);
	// The plane's horizontal axis is local Y and its vertical axis local Z, as everywhere in this file.
	const bool bKeepHorizontal = FMath::Abs(FirstTravel.Y) >= FMath::Abs(FirstTravel.Z);
	for (FMoveDragTarget& Target : InOutTargets)
	{
		const FVector StartLocal = Target.PlaneTransform.InverseTransformPosition(Target.StartPlanePoint);
		FVector CurrentLocal = Target.PlaneTransform.InverseTransformPosition(Target.CurrentPlanePoint);
		if (bKeepHorizontal)
		{
			CurrentLocal.Z = StartLocal.Z;
		}
		else
		{
			CurrentLocal.Y = StartLocal.Y;
		}
		Target.CurrentPlanePoint = Target.PlaneTransform.TransformPosition(CurrentLocal);
	}
}

void FDreamWidgetDesignerViewportClient::ResolveMoveDrag(TConstArrayView<FMoveDragTarget> InTargets, float InGridSize,
	TArray<FMoveDragResult>& OutResults, const FSiblingSnapLines& InSnapLines)
{
	OutResults.Reset();
	OutResults.Reserve(InTargets.Num());
	auto TravelOf = [](const FMoveDragTarget& InTarget)
	{
		const FVector StartLocal = InTarget.PlaneTransform.InverseTransformPosition(InTarget.StartPlanePoint);
		const FVector CurrentLocal = InTarget.PlaneTransform.InverseTransformPosition(InTarget.CurrentPlanePoint);
		return FVector2D(CurrentLocal.Y - StartLocal.Y, CurrentLocal.Z - StartLocal.Z);
	};
	auto RawPositionOf = [&TravelOf](const FMoveDragTarget& InTarget)
	{
		return InTarget.StartPosition + TravelOf(InTarget);
	};
	// Whether the pointer moved the target along an axis at all: by half a pixel or more, the least it can move.
	auto Travels = [&TravelOf](const FMoveDragTarget& InTarget, bool bHorizontal)
	{
		const FVector2D Travel = TravelOf(InTarget);
		return FMath::Abs(bHorizontal ? Travel.X : Travel.Y) > FMath::Max(InTarget.UnitsPerPixel * 0.5, UE_DOUBLE_SMALL_NUMBER);
	};
	// Snapping every target onto its own nearest gridline collapses the gaps between widgets that
	// started at different sub-grid offsets: the selection deforms as it is dragged and two of them
	// can land on top of each other. So the grid is consulted once and everyone rides the same
	// correction.
	//
	// That correction has to travel through WORLD space, not as a bare pair of numbers. Each target
	// is measured in its own parent's frame, so parents at different scales or rotations give the
	// same on-screen distance different local values -- adding one parent's number to another
	// parent's position is the very deformation this is here to prevent.
	//
	// Per axis, too, and off the first target free on that axis: a target whose X an arranger owns
	// is never given the X measured for it, so a correction read from that X bends everyone else
	// towards a gridline nothing was going to sit on.
	FVector CorrectionWorld = FVector::ZeroVector;
	bool bSnappedX = false;
	bool bSnappedY = false;
	// The leader for an axis: the first target anything may be written to on it. Shared by both
	// passes below, so the sibling edge and the gridline are read off the same widget.
	auto LeaderFor = [&InTargets, &Travels](bool bHorizontal) -> const FMoveDragTarget*
	{
		const FMoveDragTarget* Leader = InTargets.FindByPredicate([bHorizontal](const FMoveDragTarget& InTarget)
		{
			return bHorizontal ? InTarget.bHorizontalFree : InTarget.bVerticalFree;
		});
		// No leader on an axis the pointer did not travel along: nothing is snapped there, so nothing is moved there.
		return Leader != nullptr && Travels(*Leader, bHorizontal) ? Leader : nullptr;
	};
	// Local Y is the horizontal axis of a widget's plane and local Z the vertical one, which is the
	// same mapping RawPositionOf reads back out.
	auto AddCorrection = [&CorrectionWorld](const FMoveDragTarget& InLeader, bool bHorizontal, double InDelta)
	{
		CorrectionWorld += InLeader.PlaneTransform.TransformVector(
			bHorizontal ? FVector(0.0, InDelta, 0.0) : FVector(0.0, 0.0, InDelta));
	};

	// Siblings first, and they win the axis outright. An author dragging a button to line up with the
	// one above it can SEE the edge they are aiming at; a gridline four units to the left of it is the
	// grid getting in the way of that.
	auto SnapToSiblings = [&](bool bHorizontal)
	{
		const TArray<double>& Lines = bHorizontal ? InSnapLines.Horizontal : InSnapLines.Vertical;
		if (Lines.IsEmpty() || InSnapLines.Tolerance <= 0.0)return false;
		const FMoveDragTarget* Leader = LeaderFor(bHorizontal);
		if (Leader == nullptr)return false;
		const FVector2D Raw = RawPositionOf(*Leader);
		const double Axis = bHorizontal ? Raw.X : Raw.Y;
		const double Size = bHorizontal ? Leader->Size.X : Leader->Size.Y;
		const double Pivot = bHorizontal ? Leader->Pivot.X : Leader->Pivot.Y;
		// An anchored position names the PIVOT, so the rect it stands for runs from one share of the
		// size below it to the rest above.
		const double Min = Axis - Pivot * Size;
		const FEdgeSnapResult Snap = SolveEdgeSnap(Min, Min + Size, Lines, InSnapLines.Tolerance);
		if (!Snap.bSnapped || FMath::IsNearlyZero(Snap.Delta))return Snap.bSnapped;
		AddCorrection(*Leader, bHorizontal, Snap.Delta);
		return true;
	};
	bSnappedX = SnapToSiblings(true);
	bSnappedY = SnapToSiblings(false);

	if (InGridSize > 0.0f)
	{
		auto AccumulateAxis = [&](bool bHorizontal)
		{
			const FMoveDragTarget* Leader = LeaderFor(bHorizontal);
			if (Leader == nullptr)return false;
			const FVector2D Raw = RawPositionOf(*Leader);
			const double Axis = bHorizontal ? Raw.X : Raw.Y;
			const double Delta = FMath::GridSnap(Axis, (double)InGridSize) - Axis;
			if (FMath::IsNearlyZero(Delta))return false;
			AddCorrection(*Leader, bHorizontal, Delta);
			return true;
		};
		// Only the axes a sibling did not already claim.
		if (!bSnappedX)bSnappedX = AccumulateAxis(true);
		if (!bSnappedY)bSnappedY = AccumulateAxis(false);
	}
	for (const FMoveDragTarget& Target : InTargets)
	{
		const FVector Local = Target.PlaneTransform.InverseTransformVector(CorrectionWorld);
		const FVector2D Travel = TravelOf(Target);
		const bool bTravelsX = Travels(Target, true);
		const bool bTravelsY = Travels(Target, false);
		// A snapped axis lands on its line exactly. An unsnapped one carries the travel to the pointer's precision --
		// the same for every target in one parent, so the selection keeps its shape -- because a ray met a plane to
		// measure it, and sixty pixels came back 59.9999999.
		auto Carry = [&Target](double InTravel, double InCorrection, bool bInSnapped)
		{
			if (bInSnapped)
			{
				return InTravel + InCorrection;
			}
			double Tidy = InTravel;
			DreamUIValueFormat::PrintWithin(InTravel, Target.UnitsPerPixel * 0.5, 0, &Tidy);
			return Tidy;
		};
		const FVector2D Delta(
			bTravelsX ? Carry(Travel.X, Local.Y, bSnappedX) : 0.0,
			bTravelsY ? Carry(Travel.Y, Local.Z, bSnappedY) : 0.0);
		FDreamLayoutControlAnchorData Control;
		Control.bCanControlHorizontalPosition = !Target.bHorizontalFree;
		Control.bCanControlVerticalPosition = !Target.bVerticalFree;
		FMoveDragResult& Result = OutResults.AddDefaulted_GetRef();
		Result.Position = Target.StartPosition + FilterMoveDelta(Delta, Control);
		Result.bSnappedHorizontal = Target.bHorizontalFree && bTravelsX && bSnappedX;
		Result.bSnappedVertical = Target.bVerticalFree && bTravelsY && bSnappedY;
	}
}

int32 FDreamWidgetDesignerViewportClient::ResolveClickCycleIndex(const FIntPoint& InLastClickPixel, const FIntPoint& InClickPixel, int32 InCurrentIndex)
{
	return InClickPixel == InLastClickPixel ? InCurrentIndex : INDEX_NONE;
}

FBox2D FDreamWidgetDesignerViewportClient::GetSafeZoneLocalRect(const FVector2D& InCanvasSize, const FVector2D& InCanvasPivot, const FVector4& InSafeZonePadding)
{
	const double Left = -InCanvasPivot.X * InCanvasSize.X;
	const double Bottom = -InCanvasPivot.Y * InCanvasSize.Y;
	const FVector2D Min(Left + InSafeZonePadding.X, Bottom + InSafeZonePadding.W);
	const FVector2D Max(Left + InCanvasSize.X - InSafeZonePadding.Z, Bottom + InCanvasSize.Y - InSafeZonePadding.Y);
	// Padding wider than the canvas leaves no safe area at all. Answering with the turned-inside-out
	// rect would draw a shape an author could read as one.
	if (Min.X >= Max.X || Min.Y >= Max.Y)return FBox2D(EForceInit::ForceInit);
	return FBox2D(Min, Max);
}

double FDreamWidgetDesignerViewportClient::SnapAnchorFraction(double InFraction, double InTolerance)
{
	// The five stops the details panel's preset grid offers, so the surface gesture can land on a
	// value that grid will recognise instead of on 0.2487.
	for (const double Gridline : { 0.0, 0.25, 0.5, 0.75, 1.0 })
	{
		if (FMath::Abs(InFraction - Gridline) <= InTolerance)return Gridline;
	}
	return InFraction;
}

double FDreamWidgetDesignerViewportClient::ResolveRotateTurn(const FVector2D& InGrabbed, const FVector2D& InCurrent, double InPreviousTurn)
{
	if (InGrabbed.IsNearlyZero() || InCurrent.IsNearlyZero())return InPreviousTurn;
	// Atan2 counts anticlockwise with right and up as the axes; a positive roll turns a widget clockwise as it faces the
	// viewer (FRotationMatrix carries its right edge down), so the sense flips.
	const double Raw = -FMath::RadiansToDegrees(FMath::Atan2(InCurrent.Y, InCurrent.X) - FMath::Atan2(InGrabbed.Y, InGrabbed.X));
	// Raw is only known up to a whole turn; the answer is the version of it nearest the last one, which a pointer that
	// moves less than half a turn between two updates always leaves unambiguous.
	return Raw + 360.0 * FMath::RoundToDouble((InPreviousTurn - Raw) / 360.0);
}

double FDreamWidgetDesignerViewportClient::SnapRotationDegrees(double InDegrees, double InStep)
{
	return InStep > 0.0 ? FMath::GridSnap(InDegrees, InStep) : InDegrees;
}

void FDreamWidgetDesignerViewportClient::SetAnchorsPreservingRect(UDreamWidget* InWidget, const FVector2D& InAnchorMin, const FVector2D& InAnchorMax)
{
	if (!IsValid(InWidget))return;
	UDreamWidget* ParentWidget = InWidget->GetParent();
	if (!IsValid(ParentWidget))return;
	const FVector2D ParentSize(ParentWidget->GetWidth(), ParentWidget->GetHeight());
	const FVector2D Size(InWidget->GetWidth(), InWidget->GetHeight());
	// The offsets are measured from the anchor lines, so a line that travels by D leaves the rect
	// sitting D further from it than it was. Hand the offsets that D back and nothing has moved.
	const FVector2D OffsetMin(InWidget->GetAnchorOffsetLeft(), InWidget->GetAnchorOffsetBottom());
	const FVector2D NewOffsetMin = OffsetMin + ParentSize * (InWidget->GetAnchorMin() - InAnchorMin);
	FDreamUIAnchorData NewData = InWidget->GetAnchorData();
	NewData.AnchorMin = InAnchorMin;
	NewData.AnchorMax = InAnchorMax;
	// The stretched span is parent-driven, so SizeDelta is what is left of the size after it.
	NewData.SizeDelta = Size - ParentSize * (InAnchorMax - InAnchorMin);
	NewData.AnchoredPosition = NewOffsetMin + NewData.SizeDelta * NewData.Pivot;
	InWidget->SetAnchorData(NewData);
}

bool FDreamWidgetDesignerViewportClient::DoesMarqueeMeetQuad(const FBox2D& InMarquee, TConstArrayView<FVector2D> InQuad)
{
	if (!InMarquee.bIsValid || InQuad.Num() != 4)return false;
	const FVector2D BoxCorners[4] = { InMarquee.Min, FVector2D(InMarquee.Max.X, InMarquee.Min.Y), InMarquee.Max, FVector2D(InMarquee.Min.X, InMarquee.Max.Y) };
	// Separating axes: the box's own two, plus the quad's edge normals. A projected widget rect is
	// only axis-aligned while the widget is unrotated, and judging a rotated one by its bounding box
	// would hand it to a marquee that passed through a corner it does not occupy.
	TArray<FVector2D, TInlineAllocator<6>> Axes;
	Axes.Add(FVector2D(1.0, 0.0));
	Axes.Add(FVector2D(0.0, 1.0));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector2D Edge = InQuad[(Index + 1) % 4] - InQuad[Index];
		if (Edge.IsNearlyZero())continue;
		Axes.Add(FVector2D(-Edge.Y, Edge.X));
	}
	for (const FVector2D& Axis : Axes)
	{
		double BoxMin = TNumericLimits<double>::Max(), BoxMax = TNumericLimits<double>::Lowest();
		for (const FVector2D& Corner : BoxCorners)
		{
			const double Projected = FVector2D::DotProduct(Corner, Axis);
			BoxMin = FMath::Min(BoxMin, Projected);
			BoxMax = FMath::Max(BoxMax, Projected);
		}
		double QuadMin = TNumericLimits<double>::Max(), QuadMax = TNumericLimits<double>::Lowest();
		for (const FVector2D& Corner : InQuad)
		{
			const double Projected = FVector2D::DotProduct(Corner, Axis);
			QuadMin = FMath::Min(QuadMin, Projected);
			QuadMax = FMath::Max(QuadMax, Projected);
		}
		if (BoxMax < QuadMin || QuadMax < BoxMin)return false;
	}
	return true;
}

bool FDreamWidgetDesignerViewportClient::DoesMarqueeHoldQuad(const FBox2D& InMarquee, TConstArrayView<FVector2D> InQuad)
{
	if (!InMarquee.bIsValid || InQuad.Num() != 4)return false;
	for (const FVector2D& Corner : InQuad)
	{
		if (!InMarquee.IsInsideOrOn(Corner))return false;
	}
	return true;
}

bool FDreamWidgetDesignerViewportClient::DoesQuadHoldMarquee(const FBox2D& InMarquee, TConstArrayView<FVector2D> InQuad)
{
	if (!InMarquee.bIsValid || InQuad.Num() != 4)return false;
	const FVector2D BoxCorners[4] = { InMarquee.Min, FVector2D(InMarquee.Max.X, InMarquee.Min.Y), InMarquee.Max, FVector2D(InMarquee.Min.X, InMarquee.Max.Y) };
	// Every corner of the box on the same side of every edge of the quad: inside it, whichever way round the ring runs.
	for (const FVector2D& Point : BoxCorners)
	{
		bool bAnyLeft = false;
		bool bAnyRight = false;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector2D& From = InQuad[Index];
			const double Side = FVector2D::CrossProduct(InQuad[(Index + 1) % 4] - From, Point - From);
			bAnyLeft |= Side > UE_KINDA_SMALL_NUMBER;
			bAnyRight |= Side < -UE_KINDA_SMALL_NUMBER;
		}
		if (bAnyLeft == bAnyRight)return false;
	}
	return true;
}

void FDreamWidgetDesignerViewportClient::CombineMarqueeSelection(EMarqueeMode InMode, TConstArrayView<UDreamWidget*> InCurrent, TConstArrayView<UDreamWidget*> InCaught, TSet<UDreamWidget*>& OutSelection)
{
	OutSelection.Reset();
	if (InMode != EMarqueeMode::Replace)
	{
		for (UDreamWidget* Widget : InCurrent)OutSelection.Add(Widget);
	}
	for (UDreamWidget* Widget : InCaught)
	{
		if (InMode == EMarqueeMode::Remove)OutSelection.Remove(Widget);
		else OutSelection.Add(Widget);
	}
}

bool FDreamWidgetDesignerViewportClient::ComputePickRay(int32 PixelX, int32 PixelY, FVector& OutLineStart, FVector& OutLineEnd)
{
	if (!Viewport || !GetWorld())return false;
	FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(Viewport, GetScene(), EngineShowFlags));
	FSceneView* View = CalcSceneView(&ViewFamily);
	if (!View)return false;
	FVector RayOrigin, RayDirection;
	FSceneView::DeprojectScreenToWorld(FVector2D(PixelX, PixelY), View->UnscaledViewRect,
		DreamGUICompat::ClipToWorld(View->ViewMatrices), RayOrigin, RayDirection);
	OutLineStart = RayOrigin;
	OutLineEnd = RayOrigin + RayDirection * 100000000.0f;
	return true;
}

UDreamWidget* FDreamWidgetDesignerViewportClient::GetWidgetUnderCursor(int32 PixelX, int32 PixelY, bool bRespectDesignerLock)
{
	FVector LineStart, LineEnd;
	if (!ComputePickRay(PixelX, PixelY, LineStart, LineEnd))return nullptr;
	TArray<UDreamWidget*> Widgets;
	DreamUIWidgetPicking::CollectPickableWidgets(GetWorld(), Widgets);
	int32 CycleIndex = INDEX_NONE;
	UDreamWidget* Result = DreamUIWidgetPicking::PickTopmostWidget(GetWorld(), Widgets, LineStart, LineEnd, CycleIndex);
	if (Result == nullptr)return nullptr;
	if (bRespectDesignerLock && DesignerPtr.IsValid() && DesignerPtr.Pin()->IsWidgetLockedForInteraction(Result))return nullptr;
	return Result;
}

UDreamWidget* FDreamWidgetDesignerViewportClient::GetDropContainerUnderCursor(int32 PixelX, int32 PixelY)
{
	// The widget under the cursor is rarely the widget a drop belongs in: point at a Text and you
	// mean the box holding it. Resolve up to the nearest container that will actually arrange the
	// new child, and fall back to the prefab root, which is the container-less prefab's answer.
	// Resolved from the front-most rect that can hold anything (PickDropTarget), not the front-most
	// rect: an effect layer over the whole page holds nothing and would send every drop to its parent.
	UDreamWidget* Hit = nullptr;
	FVector LineStart, LineEnd;
	if (ComputePickRay(PixelX, PixelY, LineStart, LineEnd))
	{
		TArray<UDreamWidget*> Widgets;
		DreamUIWidgetPicking::CollectPickableWidgets(GetWorld(), Widgets);
		Hit = DreamUIWidgetPicking::PickDropTarget(GetWorld(), Widgets, LineStart, LineEnd);
		// A locked widget refuses being dropped on, as before: the drop falls to the root below.
		if (Hit != nullptr && DesignerPtr.IsValid() && DesignerPtr.Pin()->IsWidgetLockedForInteraction(Hit))
		{
			Hit = nullptr;
		}
	}
	UDreamWidget* Root = DesignerPtr.IsValid() ? DesignerPtr.Pin()->GetPreviewRootWidget() : nullptr;
	// Bounded by the authored root, so a root with no container answers "the root" below rather than
	// the designer's own wrapper above it.
	if (UDreamWidget* Container = DreamUIWidgetPicking::ResolveDropContainer(Hit, Root))return Container;
	if (Root != nullptr)
	{
		return Root->CanAcceptAdditionalChildren() ? Root : nullptr;
	}
	return nullptr;
}

bool FDreamWidgetDesignerViewportClient::GetDropAnchoredPosition(int32 PixelX, int32 PixelY, const UDreamWidget* InPreviewParent,
	const FDreamUIAnchorData& InAnchors, FVector2D& OutAnchoredPosition) const
{
	if (!IsValid(InPreviewParent))return false;
	const FVector2D Pixel(PixelX, PixelY);
	const FTransform& ParentTransform = InPreviewParent->GetWorldTransform();
	FVector Intersection;
	if (!IntersectDesignerPlane(Pixel, ParentTransform, Intersection))return false;
	const FVector Local = ParentTransform.InverseTransformPosition(Intersection);
	// The point the anchors measure from in the parent's rect, as UDreamWidget::CalculateTransformFromAnchor reads it:
	// the anchor box's own pivot point. The pivot stands the anchored position away from it.
	const double Width = InPreviewParent->GetWidth();
	const double Height = InPreviewParent->GetHeight();
	const FVector2D Reference(
		InPreviewParent->GetLocalSpaceLeft() + Width * (InAnchors.AnchorMin.X + (InAnchors.AnchorMax.X - InAnchors.AnchorMin.X) * InAnchors.Pivot.X),
		InPreviewParent->GetLocalSpaceBottom() + Height * (InAnchors.AnchorMin.Y + (InAnchors.AnchorMax.Y - InAnchors.AnchorMin.Y) * InAnchors.Pivot.Y));
	OutAnchoredPosition = FVector2D(Local.Y - Reference.X, Local.Z - Reference.Y);
	// The number the file will hold lands on the grid, as a dragged widget's does; with no grid it is spelled to the pointer.
	const TSharedPtr<FDreamWidgetBlueprintEditor> Designer = DesignerPtr.Pin();
	if (Designer.IsValid() && Designer->IsDesignerGridSnapEnabled() && Designer->GetDesignerGridSize() > 0.0f)
	{
		OutAnchoredPosition.X = FMath::GridSnap(OutAnchoredPosition.X, static_cast<double>(Designer->GetDesignerGridSize()));
		OutAnchoredPosition.Y = FMath::GridSnap(OutAnchoredPosition.Y, static_cast<double>(Designer->GetDesignerGridSize()));
	}
	else
	{
		const double HalfPixel = MeasureUnitsPerPixel(Pixel, ParentTransform) * 0.5;
		DreamUIValueFormat::PrintWithin(OutAnchoredPosition.X, HalfPixel, 0, &OutAnchoredPosition.X);
		DreamUIValueFormat::PrintWithin(OutAnchoredPosition.Y, HalfPixel, 0, &OutAnchoredPosition.Y);
	}
	return true;
}

void FDreamWidgetDesignerViewportClient::SetPaletteDropPreview(UDreamWidget* InWidget)
{
	PaletteDropPreviewWidget = InWidget;
	Invalidate();
}

void FDreamWidgetDesignerViewportClient::ClearPaletteDropPreview()
{
	PaletteDropPreviewWidget.Reset();
	Invalidate();
}


// Begin override because PreviewScene is nullptr
// These implementation are copied from FEditorViewportClient
UWorld* FDreamWidgetDesignerViewportClient::GetWorld()const
{
	// The engine polls every registered viewport client each tick (UEditorEngine::Tick's
	// GetScene sweep) and on every GC (AddReferencedObjects below). A closing tab releases the
	// toolkit before Slate lets go of the viewport widget holding this client, so for a frame or
	// two these get called with the editor already gone -- answer null instead of asserting.
	const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin();
	return DesignerEditor.IsValid() ? DesignerEditor->GetWorld() : nullptr;
}
void FDreamWidgetDesignerViewportClient::AddReferencedObjects(FReferenceCollector& Collector)
{
	FEditorViewportClient::AddReferencedObjects(Collector);
	const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin();
	if (DesignerEditor.IsValid())
	{
		// The scene goes with the preview host, which OnClose resets while this client is still
		// registered for collection -- so a valid toolkit is not on its own a promise of a scene.
		if (FDreamWidgetDesignerScene* DesignerScene = DesignerEditor->GetPreviewScene())
		{
			DesignerScene->AddReferencedObjects(Collector);
		}
	}
}
namespace PreviewLightConstants
{
	const float MovingPreviewLightTimerDuration = 1.0f;

	const float MinMouseRadius = 100.0f;
	const float MinArrowLength = 10.0f;
	const float ArrowLengthToSizeRatio = 0.1f;
	const float MouseLengthToArrowLenghtRatio = 0.2f;

	const float ArrowLengthToThicknessRatio = 0.05f;
	const float MinArrowThickness = 2.0f;

	// Note: MinMouseRadius must be greater than MinArrowLength
}
void FDreamWidgetDesignerViewportClient::DrawPreviewLightVisualization(const FSceneView* View, FPrimitiveDrawInterface* PDI)
{
	// Draw the indicator of the current light direction if it was recently moved
	const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin();
	auto DesignerScene = DesignerEditor.IsValid() ? DesignerEditor->GetPreviewScene() : nullptr;
	if ((DesignerScene != nullptr) && (DesignerScene->DirectionalLight != nullptr) && (MovingPreviewLightTimer > 0.0f))
	{
		const float A = MovingPreviewLightTimer / PreviewLightConstants::MovingPreviewLightTimerDuration;

		ULightComponent* Light = DesignerScene->DirectionalLight;

		const FLinearColor ArrowColor = Light->LightColor;

		// Figure out where the light is (ignoring position for directional lights)
		const FTransform LightLocalToWorldRaw = Light->GetComponentToWorld();
		FTransform LightLocalToWorld = LightLocalToWorldRaw;
		if (Light->IsA(UDirectionalLightComponent::StaticClass()))
		{
			LightLocalToWorld.SetTranslation(FVector::ZeroVector);
		}
		LightLocalToWorld.SetScale3D(FVector(1.0f));

		// Project the last mouse position during the click into world space
		FVector LastMouseWorldPos;
		FVector LastMouseWorldDir;
		View->DeprojectFVector2D(MovingPreviewLightSavedScreenPos, /*out*/ LastMouseWorldPos, /*out*/ LastMouseWorldDir);

		// The world pos may be nuts due to a super distant near plane for orthographic cameras, so find the closest
		// point to the origin along the ray
		LastMouseWorldPos = FMath::ClosestPointOnLine(LastMouseWorldPos, LastMouseWorldPos + LastMouseWorldDir * WORLD_MAX, FVector::ZeroVector);

		// Figure out the radius to draw the light preview ray at
		const FVector LightToMousePos = LastMouseWorldPos - LightLocalToWorld.GetTranslation();
		const float LightToMouseRadius = FMath::Max<FVector::FReal>(LightToMousePos.Size(), PreviewLightConstants::MinMouseRadius);

		const float ArrowLength = FMath::Max(PreviewLightConstants::MinArrowLength, LightToMouseRadius * PreviewLightConstants::MouseLengthToArrowLenghtRatio);
		const float ArrowSize = PreviewLightConstants::ArrowLengthToSizeRatio * ArrowLength;
		const float ArrowThickness = FMath::Max(PreviewLightConstants::ArrowLengthToThicknessRatio * ArrowLength, PreviewLightConstants::MinArrowThickness);

		const FVector ArrowOrigin = LightLocalToWorld.TransformPosition(FVector(-LightToMouseRadius - 0.5f * ArrowLength, 0.0f, 0.0f));
		const FVector ArrowDirection = LightLocalToWorld.TransformVector(FVector(-1.0f, 0.0f, 0.0f));

		const FQuatRotationTranslationMatrix ArrowToWorld(LightLocalToWorld.GetRotation(), ArrowOrigin);

		DrawDirectionalArrow(PDI, ArrowToWorld, ArrowColor, ArrowLength, ArrowSize, SDPG_World, ArrowThickness);
	}
}
FLinearColor FDreamWidgetDesignerViewportClient::GetBackgroundColor() const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin();
	auto DesignerScene = DesignerEditor.IsValid() ? DesignerEditor->GetPreviewScene() : nullptr;
	return DesignerScene ? DesignerScene->GetBackgroundColor() : FColor(55, 55, 55);
}
namespace EditorViewportClient
{
	static const float GridSize = 2048.0f;
	static const int8 CellSize = 16;
	static const float LightRotSpeed = 0.22f;
}
class FCachedJoystickState
{
public:
	uint32 JoystickType;
	TMap <FKey, float> AxisDeltaValues;
	TMap <FKey, EInputEvent> KeyEventValues;
};
bool FDreamWidgetDesignerViewportClient::Internal_InputAxis(FViewport* InViewport, FInputDeviceId DeviceID, FKey Key, float Delta, float DeltaTime, int32 NumSamples, bool bGamepad)
{
	if (bDisableInput)
	{
		return true;
	}

	const FPlatformUserId UserId = IPlatformInputDeviceMapper::Get().GetUserForInputDevice(DeviceID);

	// Let the current mode have a look at the input before reacting to it.
	if (ModeTools->InputAxis(this, Viewport, FGenericPlatformMisc::GetUserIndexForPlatformUser(UserId), Key, Delta, DeltaTime))
	{
		return true;
	}

	const bool bMouseButtonDown = InViewport->KeyState(EKeys::LeftMouseButton) || InViewport->KeyState(EKeys::MiddleMouseButton) || InViewport->KeyState(EKeys::RightMouseButton);
	const bool bLightMoveDown = InViewport->KeyState(EKeys::L);

	// Look at which axis is being dragged and by how much
	const float DragX = (Key == EKeys::MouseX) ? Delta : 0.f;
	const float DragY = (Key == EKeys::MouseY) ? Delta : 0.f;

	const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin();
	auto DesignerScene = DesignerEditor.IsValid() ? DesignerEditor->GetPreviewScene() : nullptr;
	if (bLightMoveDown && bMouseButtonDown && DesignerScene)
	{
		// Adjust the preview light direction
		FRotator LightDir = DesignerScene->GetLightDirection();

		LightDir.Yaw += -DragX * EditorViewportClient::LightRotSpeed;
		LightDir.Pitch += -DragY * EditorViewportClient::LightRotSpeed;

		DesignerScene->SetLightDirection(LightDir);

		// Remember that we adjusted it for the visualization
		MovingPreviewLightTimer = PreviewLightConstants::MovingPreviewLightTimerDuration;
		MovingPreviewLightSavedScreenPos = FVector2D(LastMouseX, LastMouseY);

		Invalidate();
	}
	else
	{
		/**Save off axis commands for future camera work*/
		FCachedJoystickState* JoystickState = GetJoystickState(DeviceID.GetId());
		if (JoystickState)
		{
			JoystickState->AxisDeltaValues.Add(Key, Delta);
		}

		if (bIsTracking)
		{
			// Accumulate and snap the mouse movement since the last mouse button click.
			MouseDeltaTracker->AddDelta(this, Key, Delta, 0);
		}
	}

	// The engine applies accumulated gizmo deltas in UpdateMouseDelta on the next tick.
	// A throttled editor skips that tick unless the viewport has requested a redraw.
	if (MouseDeltaTracker->UsingDragTool() || (bIsTracking && GetCurrentWidgetAxis() != EAxisList::None))
	{
		Invalidate(false, false);
	}

	return true;
}
// End override because PreviewScene is nullptr


UDreamWidgetBlueprint* FDreamWidgetDesignerViewportClient::GetWidgetBlueprint()const
{
	const TSharedPtr<FDreamWidgetBlueprintEditor> DesignerEditor = DesignerPtr.Pin();
	return DesignerEditor.IsValid() ? DesignerEditor->GetWidgetBlueprint() : nullptr;
}

namespace LevelEditorViewportClientHelper
{
	FProperty* GetEditTransformProperty(UE::Widget::EWidgetMode WidgetMode)
	{
		FProperty* ValueProperty = nullptr;
		switch (WidgetMode)
		{
		case UE::Widget::WM_Translate:
			ValueProperty = FindFProperty<FProperty>(USceneComponent::StaticClass(), USceneComponent::GetRelativeLocationPropertyName());
			break;
		case UE::Widget::WM_Rotate:
			ValueProperty = FindFProperty<FProperty>(USceneComponent::StaticClass(), USceneComponent::GetRelativeRotationPropertyName());
			break;
		case UE::Widget::WM_Scale:
			ValueProperty = FindFProperty<FProperty>(USceneComponent::StaticClass(), USceneComponent::GetRelativeScale3DPropertyName());
			break;
		case UE::Widget::WM_TranslateRotateZ:
			ValueProperty = FindFProperty<FProperty>(USceneComponent::StaticClass(), USceneComponent::GetRelativeLocationPropertyName());
			break;
		case UE::Widget::WM_2D:
			ValueProperty = FindFProperty<FProperty>(USceneComponent::StaticClass(), USceneComponent::GetRelativeLocationPropertyName());
			break;
		default:
			break;
		}
		return ValueProperty;
	}
}

void FDreamWidgetDesignerViewportClient::GetSelectedActorsAndComponentsForMove(TArray<AActor*>& OutActorsToMove, TArray<USceneComponent*>& OutComponentsToMove) const
{
	OutActorsToMove.Reset();
	OutComponentsToMove.Reset();

	// Get the list of parent-most component(s) that are selected
	if (GEditor->GetSelectedComponentCount() > 0)
	{
		// Otherwise, if both a parent and child are selected and the delta is applied to both, the child will actually move 2x delta
		for (FSelectedEditableComponentIterator EditableComponentIt(GEditor->GetSelectedEditableComponentIterator()); EditableComponentIt; ++EditableComponentIt)
		{
			USceneComponent* SceneComponent = Cast<USceneComponent>(*EditableComponentIt);
			if (!SceneComponent)
			{
				continue;
			}

			// Check to see if any parent is selected
			bool bParentAlsoSelected = false;
			USceneComponent* Parent = SceneComponent->GetAttachParent();
			while (Parent != nullptr)
			{
				if (Parent->IsSelected())
				{
					bParentAlsoSelected = true;
					break;
				}

				Parent = Parent->GetAttachParent();
			}

			AActor* ComponentOwner = SceneComponent->GetOwner();
			if (!CanMoveActorInViewport(ComponentOwner))
			{
				continue;
			}

			const bool bIsRootComponent = (ComponentOwner && (ComponentOwner->GetRootComponent() == SceneComponent));
			if (bIsRootComponent)
			{
				// If it is a root component, use the parent actor instead
				OutActorsToMove.Add(ComponentOwner);
			}
			else if (!bParentAlsoSelected)
			{
				// If no parent of this component is also in the selection set, move it
				OutComponentsToMove.Add(SceneComponent);
			}
		}
	}

	// Skip gathering selected actors if we had a valid component selection
	if (OutComponentsToMove.Num() || OutActorsToMove.Num())
	{
		return;
	}

	for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
	{
		AActor* Actor = CastChecked<AActor>(*It);

		// If the root component was selected, this actor is already accounted for
		USceneComponent* RootComponent = Actor->GetRootComponent();
		if (RootComponent && RootComponent->IsSelected())
		{
			continue;
		}

		if (!CanMoveActorInViewport(Actor))
		{
			continue;
		}

		OutActorsToMove.Add(Actor);
	}
}

bool FDreamWidgetDesignerViewportClient::CanMoveActorInViewport(const AActor* InActor) const
{
	if (!GEditor || !InActor)
	{
		return false;
	}

	// The actor cannot be location locked
	if (InActor->IsLockLocation())
	{
		return false;
	}

	// The actor needs to be in the current viewport world
	if (GEditor->PlayWorld)
	{
		if (bIsSimulateInEditorViewport)
		{
			// If the Actor's outer (level) outer (world) is not the PlayWorld then it cannot be moved in this viewport.
			if (!(GEditor->PlayWorld == InActor->GetOuter()->GetOuter()))
			{
				return false;
			}
		}
		else if (!(GEditor->EditorWorld == InActor->GetOuter()->GetOuter()))
		{
			return false;
		}
	}

	return true;
}

#include "UnrealWidget.h"
#include "DreamGUIEngineCompat.h"

void FDreamWidgetDesignerViewportClient::TrackRightMouseMovement(int32 MouseX, int32 MouseY)
{
	if (!bRightMouseButtonDown || bRightMouseMoved)
	{
		return;
	}

	const int32 DeltaX = MouseX - RightMouseDownPosition.X;
	const int32 DeltaY = MouseY - RightMouseDownPosition.Y;
	bRightMouseMoved = FMath::Square(DeltaX) + FMath::Square(DeltaY) >= MOUSE_CLICK_DRAG_DELTA;
}

void FDreamWidgetDesignerViewportClient::CapturedMouseMove(FViewport* InViewport, int32 InMouseX, int32 InMouseY)
{
	TrackRightMouseMovement(InMouseX, InMouseY);

	// Commit to any pending transactions now
	TrackingTransaction.PromotePendingToActive();

	FEditorViewportClient::CapturedMouseMove(InViewport, InMouseX, InMouseY);
	
	if (InMouseX != PrevMouseX || InMouseY != PrevMouseY)
	{
		IndexOfClickSelectUI = INDEX_NONE;
	}
	PrevMouseX = InMouseX;
	PrevMouseY = InMouseY;
	// The only move events delivered once the viewport has captured the mouse arrive here, which is
	// the whole of every designer drag -- exactly when the coordinate readout is worth reading. The
	// dirty flag is deliberately left alone: hover is not resolved while something is being dragged.
	HoverPixel = FIntPoint(InMouseX, InMouseY);
	KeepTickingThroughGesture();
}

EMouseCursor::Type FDreamWidgetDesignerViewportClient::GetCursor(FViewport* InViewport, int32 X, int32 Y)
{
	// The engine is asked first, always: asking is also how an editor viewport learns which gizmo axis is under the
	// pointer (it looks at the hit proxy there and checks again on its next tick), and the 3D view's gizmo needs that.
	const EMouseCursor::Type EngineCursor = FEditorViewportClient::GetCursor(InViewport, X, Y);
	// The engine has no cursor that says "turn", so the hand stands in for it: open over the handle, closed while it is
	// held, the way a grabbed thing reads everywhere else in the editor.
	if ((bDesignerDragging && ActiveDesignerHandle == EDesignerHandle::Rotate)
		|| (bDesignerDragPending && PendingDesignerHandle == EDesignerHandle::Rotate))
	{
		return EMouseCursor::GrabHandClosed;
	}
	// A provider's handle (a lattice's point, a gradient's end or stop) under the pointer, or held.
	if (IsDraggingDesignerHandle())
	{
		return EMouseCursor::Crosshairs;
	}
	if (bDesignerDragging || bDesignerDragPending || bDesignerMarqueeActive)return EngineCursor;
	{
		FDesignerHandleHit Hit;
		if (HitTestDesignerHandles(FVector2D(X, Y), Hit))
		{
			return EMouseCursor::Crosshairs;
		}
	}
	if (!IsOrtho())return EngineCursor;
	// Read against the handles as they were last drawn, which in a realtime viewport is this frame's: the cursor talks
	// about what is on screen, so with the chrome switched off -- the handle still grabbable but not drawn, and its
	// place not refreshed -- it says nothing.
	if (DesignerPtr.IsValid() && !DesignerPtr.Pin()->GetShowDesignerChrome())return EngineCursor;
	return HitTestDesignerHandle(FVector2D(X, Y)) == EDesignerHandle::Rotate ? EMouseCursor::GrabHand : EngineCursor;
}

void FDreamWidgetDesignerViewportClient::MouseEnter(FViewport* InViewport, int32 x, int32 y)
{
	bCursorInViewport = true;
	HoverPixel = FIntPoint(x, y);
	FEditorViewportClient::MouseEnter(InViewport, x, y);
}
void FDreamWidgetDesignerViewportClient::MouseMove(FViewport* InViewport, int32 x, int32 y)
{
	TrackRightMouseMovement(x, y);
	// Click-through only makes sense while the ray stays put. CapturedMouseMove resets this too,
	// but that one fires only while the mouse is captured -- an uncaptured move between two clicks
	// used to carry the previous stack's depth over to an unrelated pixel.
	if (x != PrevMouseX || y != PrevMouseY)
	{
		IndexOfClickSelectUI = INDEX_NONE;
		PrevMouseX = x;
		PrevMouseY = y;
	}
	// Record the pixel and resolve it in Tick. Several move events can arrive per frame and each
	// resolve builds a scene view, so answering here would pay for hover several times a frame.
	HoverPixel = FIntPoint(x, y);
	bHoverPixelDirty = true;
	bCursorInViewport = true;
	FEditorViewportClient::MouseMove(InViewport, x, y);
	KeepTickingThroughGesture();
}

void FDreamWidgetDesignerViewportClient::KeepTickingThroughGesture()
{
	// A held press, a drag and a marquee are all applied in Tick, from wherever the pointer is by then. While Slate holds
	// back expensive work -- a notification fading in at a low frame rate does, the editor's Undo toast among them
	// (SNotificationList) -- the editor ticks only the viewports that asked to be redrawn (UEditorEngine::Tick), so a
	// drag begun then stood still under the pointer until the toast was in, and one let go meanwhile had never begun.
	// The engine's transform gizmo requests its redraw where InputAxis queues the delta.
	if (bDesignerDragPending || bDesignerDragging || bDesignerMarqueePending)
	{
		Invalidate(false, false);
	}
}

void FDreamWidgetDesignerViewportClient::UpdateHoveredWidget()
{
	if (!bHoverPixelDirty)return;
	bHoverPixelDirty = false;
	// Nothing is "under the cursor" while the cursor is dragging something; the drag owns it.
	if (bDesignerDragging || bDesignerDragPending)
	{
		HoveredWidget.Reset();
		return;
	}
	UDreamWidget* const Previous = HoveredWidget.Get();
	HoveredWidget = GetWidgetUnderCursor(HoverPixel.X, HoverPixel.Y);
	// The outline is drawn with the scene, so a viewport that is not drawing every frame has to be told.
	if (HoveredWidget.Get() != Previous)
	{
		Invalidate(false, false);
	}
}

void FDreamWidgetDesignerViewportClient::SetExternalHoverWidget(UDreamWidget* InWidget)
{
	if (ExternalHoverWidget.Get() == InWidget)return;
	ExternalHoverWidget = InWidget;
	// The viewport is not the panel the mouse is moving in, so nothing else asks it to repaint.
	Invalidate();
}

void FDreamWidgetDesignerViewportClient::ClearExternalHoverWidget(UDreamWidget* InOnlyIfThisOne)
{
	if (ExternalHoverWidget.Get() != InOnlyIfThisOne)return;
	ExternalHoverWidget = nullptr;
	Invalidate();
}

void FDreamWidgetDesignerViewportClient::DrawHoverOutline(FSceneView& View, FCanvas& Canvas) const
{
	UDreamWidget* HoverTarget = HoveredWidget.Get();
	if (!IsValid(HoverTarget))HoverTarget = ExternalHoverWidget.Get();
	if (!IsValid(HoverTarget))return;
	const TSharedPtr<FDreamWidgetBlueprintEditor> Editor = DesignerPtr.Pin();
	if (!Editor.IsValid())return;
	// A selected widget already has an outline; a second one over it would only say "still here".
	for (const TWeakObjectPtr<UDreamWidget>& WeakWidget : Editor->GetSelectedWidgets())
	{
		if (WeakWidget.Get() == HoverTarget)return;
	}

	const FLinearColor HoverColor(0.35f, 0.75f, 1.0f, 0.9f);
	DrawWidgetScreenOutline(HoverTarget, View, Canvas, HoverColor, 1.0f);

	// The name matters more here than anywhere else in this editor: every widget is a UDreamWidget,
	// so the tree cannot tell you what you are pointing at and neither can the drawing.
	const float Left = -HoverTarget->GetPivot().X * HoverTarget->GetWidth();
	const float Top = (1.0f - HoverTarget->GetPivot().Y) * HoverTarget->GetHeight();
	FVector2D LabelPixel;
	if (!DreamWorldToPixelInFront(View, HoverTarget->GetWorldTransform().TransformPosition(FVector(0, Left, Top)), LabelPixel))return;
	LabelPixel /= Canvas.GetDPIScale();
	FCanvasTextItem Label(FVector2D(LabelPixel.X, LabelPixel.Y - 14.0f),
		FText::FromString(HoverTarget->GetDisplayName()), GEngine->GetSmallFont(), HoverColor);
	Label.EnableShadow(FLinearColor::Black);
	Canvas.DrawItem(Label);
}
void FDreamWidgetDesignerViewportClient::MouseLeave(FViewport* InViewport)
{
	HoveredWidget.Reset();
	bHoverPixelDirty = false;
	bCursorInViewport = false;
	FEditorViewportClient::MouseLeave(InViewport);
}

void FDreamWidgetDesignerViewportClient::TrackingStarted(const struct FInputEventState& InInputState, bool bIsDraggingWidget, bool bNudge)
{
	// What Esc puts back. The transaction cannot: the gizmo moves the PREVIEW's widgets, which record nothing, and the
	// engine's abort only applies the transaction before cancelling it.
	bGizmoTrackingAborted = false;
	GizmoTrackingSnapshots.Reset();
	if (bIsDraggingWidget)
	{
		TArray<UDreamWidget*> Dragged;
		GetGizmoWidgets(Dragged);
		for (UDreamWidget* DraggedWidget : Dragged)
		{
			FGizmoTrackingSnapshot& Snapshot = GizmoTrackingSnapshots.AddDefaulted_GetRef();
			Snapshot.Widget = DraggedWidget;
			Snapshot.RelativeLocation = DraggedWidget->GetRelativeLocation();
			Snapshot.RelativeRotation = DraggedWidget->GetRelativeRotation();
			Snapshot.RelativeScale = DraggedWidget->GetRelativeScale();
		}
	}

	// Begin transacting.  Give the current editor mode an opportunity to do the transacting.
	const bool bTrackingHandledExternally = ModeTools->StartTracking(this, Viewport);

	TrackingTransaction.End();

	const bool bIsDraggingComponents = GEditor->GetSelectedComponentCount() > 0;

	// Create edit property event
	FEditPropertyChain PropertyChain;
	FProperty* TransformProperty = LevelEditorViewportClientHelper::GetEditTransformProperty(GetWidgetMode());
	if (TransformProperty)
	{
		PropertyChain.AddHead(TransformProperty);
	}

	if (bIsDraggingComponents)
	{
		if (bIsDraggingWidget)
		{
			Widget->SetSnapEnabled(true);

			for (FSelectedEditableComponentIterator It(GEditor->GetSelectedEditableComponentIterator()); It; ++It)
			{
				USceneComponent* SceneComponent = Cast<USceneComponent>(*It);
				if (SceneComponent)
				{
					// Notify that this component is beginning to move
					GEditor->BroadcastBeginObjectMovement(*SceneComponent);

					// Broadcast Pre Edit change notification, we can't call PreEditChange directly on Actor or ActorComponent from here since it will unregister the components until PostEditChange
					if (TransformProperty)
					{
						FCoreUObjectDelegates::OnPreObjectPropertyChanged.Broadcast(SceneComponent, PropertyChain);
					}
				}
			}
		}
	}
	else
	{
		for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It && !bIsTrackingBrushModification; ++It)
		{
			AActor* Actor = CastChecked<AActor>(*It);

			if (bIsDraggingWidget)
			{
				// Notify that this actor is beginning to move
				GEditor->BroadcastBeginObjectMovement(*Actor);

				// Broadcast Pre Edit change notification, we can't call PreEditChange directly on Actor or ActorComponent from here since it will unregister the components until PostEditChange
				if (TransformProperty)
				{
					FCoreUObjectDelegates::OnPreObjectPropertyChanged.Broadcast(Actor, PropertyChain);
				}
			}

			Widget->SetSnapEnabled(true);
		}
	}

	// Start a transformation transaction if required
	if (!bTrackingHandledExternally)
	{
		if (bIsDraggingWidget)
		{
			TrackingTransaction.TransCount++;

			FText TrackingDescription;
			switch (GetWidgetMode())
			{
			case UE::Widget::WM_Translate:
				TrackingDescription = LOCTEXT("MoveTransaction", "Move Elements");
				break;
			case UE::Widget::WM_Rotate:
				TrackingDescription = LOCTEXT("RotateTransaction", "Rotate Elements");
				break;
			case UE::Widget::WM_Scale:
				TrackingDescription = LOCTEXT("ScaleTransaction", "Scale Elements");
				break;
			case UE::Widget::WM_TranslateRotateZ:
				TrackingDescription = LOCTEXT("TranslateRotateZTransaction", "Translate/RotateZ Elements");
				break;
			case UE::Widget::WM_2D:
				TrackingDescription = LOCTEXT("TranslateRotate2D", "Translate/Rotate2D Elements");
				break;
			default:
				if (bNudge)
				{
					TrackingDescription = LOCTEXT("NudgeTransaction", "Nudge Elements");
				}
			}

			if (!TrackingDescription.IsEmpty())
			{
				if (bNudge)
				{
					TrackingTransaction.Begin(TrackingDescription);
				}
				else
				{
					// If this hasn't begun due to a nudge, start it as a pending transaction so that it only really begins when the mouse is moved
					TrackingTransaction.BeginPending(TrackingDescription);
				}
			}
		}

		if (TrackingTransaction.IsActive() || TrackingTransaction.IsPending())
		{
			// Suspend actor/component modification during each delta step to avoid recording unnecessary overhead into the transaction buffer
			GEditor->DisableDeltaModification(true);
		}
	}
}
void FDreamWidgetDesignerViewportClient::TrackingStopped()
{
	const bool AltDown = IsAltPressed();
	const bool ShiftDown = IsShiftPressed();
	const bool ControlDown = IsCtrlPressed();
	const bool LeftMouseButtonDown = Viewport->KeyState(EKeys::LeftMouseButton);
	const bool RightMouseButtonDown = Viewport->KeyState(EKeys::RightMouseButton);
	const bool MiddleMouseButtonDown = Viewport->KeyState(EKeys::MiddleMouseButton);

	// here we check to see if anything of worth actually changed when ending our MouseMovement
	// If the TransCount > 0 (we changed something of value) so we need to call PostEditMove() on stuff
	// if we didn't change anything then don't call PostEditMove()
	bool bDidAnythingActuallyChange = false;

	// Stop transacting.  Give the current editor mode an opportunity to do the transacting.
	const bool bTransactingHandledByEditorMode = ModeTools->EndTracking(this, Viewport);
	if (!bTransactingHandledByEditorMode)
	{
		if (TrackingTransaction.TransCount > 0)
		{
			bDidAnythingActuallyChange = true;
			TrackingTransaction.TransCount--;
		}
	}

	// Notify the selected actors that they have been moved.
	// Don't do this if AddDelta was never called.
	if (bDidAnythingActuallyChange && MouseDeltaTracker->HasReceivedDelta())
	{
		// Create post edit property change event
		FProperty* TransformProperty = LevelEditorViewportClientHelper::GetEditTransformProperty(GetWidgetMode());
		FPropertyChangedEvent PropertyChangedEvent(TransformProperty, EPropertyChangeType::ValueSet);

		// Move components and actors
		{
			TArray<USceneComponent*> ComponentsToMove;
			TArray<AActor*> ActorsToMove;
			GetSelectedActorsAndComponentsForMove(ActorsToMove, ComponentsToMove);

			for (USceneComponent* Component : ComponentsToMove)
			{
				// Broadcast Post Edit change notification, we can't call PostEditChangeProperty directly on Actor or ActorComponent from here since it wasn't pair with a proper PreEditChange
				FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(Component, PropertyChangedEvent);
				
				Component->PostEditComponentMove(true);
				GEditor->BroadcastEndObjectMovement(*Component);
			}

			for (AActor* Actor : ActorsToMove)
			{
				// Broadcast Post Edit change notification, we can't call PostEditChangeProperty directly on Actor or ActorComponent from here since it wasn't pair with a proper PreEditChange
				FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(Actor, PropertyChangedEvent);
				Actor->PostEditMove(true);
				GEditor->BroadcastEndObjectMovement(*Actor);
			}

			GEditor->BroadcastActorsMoved(ActorsToMove);
		}
	}

	// The gizmo wrote onto the PREVIEW -- ApplyDeltaToSelectedWidgets sets world location, rotation
	// and scale, and nothing else did. Without this the move is thrown away by the next rebuild,
	// exactly like the designer handles' drag would be without FinishDesignerDrag's own commit.
	// Before the transaction ends, because the template's Modify has to land inside it.
	//
	// Gated the same way the move notification above is: TransCount only rises when the gizmo itself
	// was grabbed (TrackingStarted's bIsDraggingWidget), so a camera orbit with a widget selected
	// does not mirror -- and therefore does not dirty the asset for having looked at it.
	if (bDidAnythingActuallyChange && MouseDeltaTracker->HasReceivedDelta() && DesignerPtr.IsValid() && !bGizmoTrackingAborted)
	{
		TArray<UDreamWidget*> MovedWidgets;
		GetGizmoWidgets(MovedWidgets);
		if (!MovedWidgets.IsEmpty())
		{
			DesignerPtr.Pin()->CommitWidgetGeometryToTemplate(MovedWidgets);
		}
	}

	// End the transaction here if one was started in StartTransaction()
	if (TrackingTransaction.IsActive() || TrackingTransaction.IsPending())
	{
		if (!HaveSelectedObjectsBeenChanged() || bGizmoTrackingAborted)
		{
			TrackingTransaction.Cancel();
		}
		else
		{
			// See FinishDesignerDrag: the .dui written inside the gesture's own undo step.
			FlushTemplateChangesNow();
			TrackingTransaction.End();
		}

		// Restore actor/component delta modification
		GEditor->DisableDeltaModification(false);
	}

	ModeTools->ActorMoveNotify();

	// The gizmo writes location, rotation and scale, so key all three -- unless Esc took the drag back.
	if (MouseDeltaTracker->HasReceivedDelta() && !bGizmoTrackingAborted)
	{
		TArray<UDreamWidget*> MovedWidgets;
		GetGizmoWidgets(MovedWidgets);
		if (!MovedWidgets.IsEmpty())
		{
			AutoKeyAnimatedTransform(MovedWidgets, true, true, true);
		}
	}

	if (bDidAnythingActuallyChange)
	{
		FScopedLevelDirtied LevelDirtyCallback;
		LevelDirtyCallback.Request();

		RedrawAllViewportsIntoThisScene();
	}

	// The gesture is over, so this is where a drag's accumulated edits become worth writing down.
	// CommitWidgetGeometryToTemplate ran on every mouse move on purpose -- it cannot rebuild
	// mid-gesture without pulling the widget out from under the handle -- so the flush has to be
	// here rather than next to the mirroring.
	if (DesignerPtr.IsValid())
	{
		if (TSharedPtr<FDreamWidgetPreviewHost> Host = DesignerPtr.Pin()->GetPreviewHost())
		{
			Host->FlushTemplateChanges();
		}
	}
	bGizmoTrackingAborted = false;
	GizmoTrackingSnapshots.Reset();
}

void FDreamWidgetDesignerViewportClient::AbortTracking()
{
	EndNudgeTransaction();
	if (TrackingTransaction.IsActive())
	{
		// The drag's widgets as they were when it began (TrackingStarted), and nothing of it committed by the
		// TrackingStopped that StopTracking below runs: Esc in the level editor takes a gizmo drag back.
		for (const FGizmoTrackingSnapshot& Snapshot : GizmoTrackingSnapshots)
		{
			if (UDreamWidget* DraggedWidget = Snapshot.Widget.Get())
			{
				DraggedWidget->SetRelativeLocation(Snapshot.RelativeLocation);
				DraggedWidget->SetRelativeRotation(Snapshot.RelativeRotation);
				DraggedWidget->SetRelativeScale(Snapshot.RelativeScale);
			}
		}
		bGizmoTrackingAborted = !GizmoTrackingSnapshots.IsEmpty();
		// Applying the global undo here will reset the drag operation
		if (GUndo)
		{
			GUndo->Apply();
		}
		TrackingTransaction.Cancel();
		StopTracking();
	}
}

bool FDreamWidgetDesignerViewportClient::HaveSelectedObjectsBeenChanged() const
{
	return (TrackingTransaction.TransCount > 0 || TrackingTransaction.IsActive()) && (MouseDeltaTracker->HasReceivedDelta() || MouseDeltaTracker->WasExternalMovement());
}


#undef LOCTEXT_NAMESPACE
