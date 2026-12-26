// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Spatial/DreamSpatialVisualizer.h"

#include "CanvasTypes.h"
#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "DynamicMeshBuilder.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "EditorViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LevelEditorViewport.h"
#include "Materials/Material.h"
#include "Math/QuatRotationTranslationMatrix.h"
#include "PrimitiveDrawInterface.h"
#include "SceneView.h"
#include "ScopedTransaction.h"
#include "Selection.h"
#include "UnrealEdGlobals.h"

#define LOCTEXT_NAMESPACE "DreamSpatialVisualizer"

namespace DreamSpatialDesigner
{
	struct HSpatialPanelProxy final : HComponentVisProxy
	{
		DECLARE_HIT_PROXY();

		HSpatialPanelProxy(const UActorComponent* ComponentIn, FZoneKey KeyIn)
			: HComponentVisProxy(ComponentIn), Key(KeyIn) {}
		FZoneKey Key;
	};
	IMPLEMENT_HIT_PROXY(HSpatialPanelProxy, HComponentVisProxy);

	static FPanelFrame WorldWidgetFrame(const UDreamWorldWidgetComponent& Host)
	{
		if (const UDreamWidget* Widget = Host.GetLoadedWidget())
		{
			return { Widget->GetWorldTransform(), Widget->GetSize(), Widget->GetPivot() };
		}
		return { Host.GetComponentTransform(), Host.GetDrawSize(), Host.GetPivot() };
	}

	static bool ZoneFrame(const UDreamSpatialInteractionComponent& Component, int32 Index, FPanelFrame& Frame)
	{
		if (!Component.Zones.IsValidIndex(Index) || !Component.GetZoneWorldTransform(Index, Frame.World))
		{
			return false;
		}
		Frame.Size = Component.Zones[Index].Size;
		return Frame.IsValid();
	}

	static void VisitFrames(const UActorComponent* Component, TFunctionRef<void(const FPanelFrame&, int32, bool)> Draw)
	{
		if (!IsValid(Component) || !Component->GetWorld() || Component->GetWorld()->WorldType != EWorldType::Editor || Component->HasAnyFlags(RF_Transient))
		{
			return;
		}

		if (const auto* Spatial = Cast<UDreamSpatialInteractionComponent>(Component))
		{
			for (int32 Index = 0; Index < Spatial->Zones.Num(); ++Index)
			{
				FPanelFrame Frame;
				if (ZoneFrame(*Spatial, Index, Frame))
				{
					Draw(Frame, Index, Spatial->Zones[Index].bEnabled);
				}
			}
		}
		else if (const auto* Host = Cast<UDreamWorldWidgetComponent>(Component))
		{
			const FPanelFrame Frame = WorldWidgetFrame(*Host);
			if (Frame.IsValid())
			{
				Draw(Frame, INDEX_NONE, Host->GetWidgetVisible());
			}
		}
	}

	static FLinearColor PanelColor(bool bSelected, bool bEnabled)
	{
		if (bSelected)
		{
			return FLinearColor(1.f, 0.62f, 0.08f);
		}
		return bEnabled ? FLinearColor(0.06f, 0.8f, 1.f) : FLinearColor(0.38f, 0.38f, 0.38f);
	}

	static void DrawFrame(FPrimitiveDrawInterface* PDI, const FPanelFrame& Frame, const FLinearColor& Color, uint8 Depth, float Thickness)
	{
		const FVector Corners[] = { Frame.Point(0, 0), Frame.Point(1, 0), Frame.Point(1, 1), Frame.Point(0, 1) };
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			PDI->DrawLine(Corners[Corner], Corners[(Corner + 1) % 4], Color, Depth, Thickness, 0.1f, true);
		}
		const FVector Center = Frame.Point(0.5, 0.5);
		const FVector Front = Center - Frame.World.GetUnitAxis(EAxis::X) * 20;
		PDI->DrawLine(Center, Front, Color, Depth, Thickness, 0.1f, true);
		PDI->DrawPoint(Front, Color, 5, Depth);
		PDI->DrawPoint(Frame.World.GetLocation(), Color, 8, Depth);
	}

	static void DrawPickSurface(FPrimitiveDrawInterface* PDI, const FSceneView* View, const FPanelFrame& Frame,
		uint8 Depth, FHitProxyId Id)
	{
		// Fill the rect in the pick buffer only. Keep vertices local for large-world precision.
		FDynamicMeshBuilder Mesh(View->GetFeatureLevel());
		const FVector2D Min = -Frame.Pivot * Frame.Size;
		const FVector2D Max = Min + Frame.Size;
		auto Vertex = [&Mesh](double Y, double Z)
		{
			Mesh.AddVertex(FDynamicMeshVertex(FVector3f(0, float(Y), float(Z))));
		};
		Vertex(Min.X, Min.Y);
		Vertex(Max.X, Min.Y);
		Vertex(Max.X, Max.Y);
		Vertex(Min.X, Max.Y);
		Mesh.AddTriangle(0, 1, 2);
		Mesh.AddTriangle(0, 2, 3);
		Mesh.Draw(PDI, Frame.World.ToMatrixWithScale(), UMaterial::GetDefaultMaterial(MD_Surface)->GetRenderProxy(),
			Depth, true, false, Id);
	}

	void FSpatialVisualizer::DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI)
	{
		const uint8 Depth = bThroughWalls ? SDPG_Foreground : SDPG_World;
		const auto* Zones = Cast<UDreamSpatialInteractionComponent>(Component);
		const bool bActive = Component == GetEditedComponent();
		const int32 Selected = SelectedIndex();
		VisitFrames(Component, [&](const FPanelFrame& Frame, int32 Index, bool bEnabled)
		{
			const bool bChosen = bActive && Index == Selected;
			if (PDI->IsHitTesting())
			{
				auto* Proxy = new HSpatialPanelProxy(Component, Zones ? FZoneKey::At(Zones->Zones, Index) : FZoneKey{});
				PDI->SetHitProxy(Proxy);
				DrawPickSurface(PDI, View, Frame, Depth, Proxy->Id);
			}
			DrawFrame(PDI, Frame, PanelColor(bChosen, bEnabled), Depth, bChosen ? 3.f : 1.5f);
			if (PDI->IsHitTesting())
			{
				PDI->SetHitProxy(nullptr);
			}
		});
		if (Zones && !PDI->IsHitTesting() && Zones == LayoutTarget.Get() && Zones->Zones.Num() == LayoutPreview.Num())
		{
			for (int32 Index = 0; Index < LayoutPreview.Num(); ++Index)
			{
				const FPanelFrame Frame{ LayoutPreview[Index], Zones->Zones[Index].Size };
				if (Frame.IsValid())
				{
					DrawFrame(PDI, Frame, FLinearColor(0.25f, 1.f, 0.32f), Depth, 2.f);
				}
			}
		}
	}

	void FSpatialVisualizer::DrawVisualizationHUD(const UActorComponent* Component, const FViewport*, const FSceneView* View, FCanvas* Canvas)
	{
		if (!bLabels || !GEngine || !Canvas)
		{
			return;
		}
		const auto* Zones = Cast<UDreamSpatialInteractionComponent>(Component);
		const int32 Selected = SelectedIndex();
		VisitFrames(Component, [&](const FPanelFrame& Frame, int32 Index, bool bEnabled)
		{
			FVector2D Pixel;
			if (!View->WorldToPixel(Frame.Point(0, 1), Pixel))
			{
				return;
			}
			Pixel /= Canvas->GetDPIScale();
			const FVector Scale = Frame.World.GetScale3D().GetAbs();
			const double Distance = FVector::Distance(View->ViewMatrices.GetViewOrigin(), Frame.Point(0.5, 0.5));
			FString Name = Component->GetName();
			if (Zones)
			{
				const FDreamSpatialZone& Zone = Zones->Zones[Index];
				Name = Zone.Id.ToString();
				if (!Zone.Label.IsEmpty() && Zone.Label.ToString() != Name)
				{
					Name += TEXT(" / ") + Zone.Label.ToString();
				}
			}
			const FString Caption = FString::Printf(TEXT("%s   %.1f x %.1f cm   %.2f m"), *Name,
				Frame.Size.X * Scale.Y, Frame.Size.Y * Scale.Z, Distance / 100.);
			Canvas->DrawShadowedString(Pixel.X, Pixel.Y - 16, Caption, GEngine->GetSmallFont(),
				PanelColor(GetEditedComponent() == Component && Index == Selected, bEnabled));
		});
	}

	UActorComponent* FSpatialVisualizer::GetEditedComponent() const
	{
		return Path.GetComponent();
	}

	UDreamSpatialInteractionComponent* FSpatialVisualizer::Spatial() const
	{
		return Cast<UDreamSpatialInteractionComponent>(GetEditedComponent());
	}

	int32 FSpatialVisualizer::SelectedIndex() const
	{
		const auto* Component = Spatial();
		return Component ? Selection.Find(Component->Zones) : INDEX_NONE;
	}

	bool FSpatialVisualizer::SelectedFrame(FPanelFrame& Frame) const
	{
		if (const auto* Component = Spatial())
		{
			return ZoneFrame(*Component, SelectedIndex(), Frame);
		}
		return false;
	}

	void FSpatialVisualizer::ClearPreview()
	{
		LayoutTarget.Reset();
		LayoutPreview.Reset();
	}

	void FSpatialVisualizer::EndEditing()
	{
		Path.Reset();
		Selection = {};
		bDragging = false;
		Status = FText::GetEmpty();
		ClearPreview();
	}

	void FSpatialVisualizer::Select(USceneComponent* Component, FZoneKey Key)
	{
		if (Component != GetEditedComponent())
		{
			EndEditing();
			Path = FComponentPropertyPath(Component);
		}
		Selection = Key;
		Status = FText::GetEmpty();
		GEditor->RedrawLevelEditingViewports();
	}

	void FSpatialVisualizer::Activate(USceneComponent* Component, FZoneKey Key)
	{
		if (!GUnrealEd || !IsValid(Component) || !CanEdit(Component->GetOwner()))
		{
			return;
		}
		// Selecting the component also keeps its visualizer visible when another component was selected.
		TArray<UActorComponent*> Previous;
		GEditor->GetSelectedComponents()->GetSelectedObjects(Previous);
		for (UActorComponent* Other : Previous)
		{
			if (Other != Component)
			{
				GEditor->SelectComponent(Other, false, false);
			}
		}
		GEditor->SelectComponent(Component, true, true);
		Select(Component, Key);
		TSharedPtr<FComponentVisualizer> Self = AsShared();
		GUnrealEd->ComponentVisManager.SetActiveComponentVis(GCurrentLevelEditingViewportClient, Self);
	}

	// The component visualizer manager also forwards input from asset editor viewports.
	// A selection in the level must never borrow an asset designer's camera or drag.
	bool FSpatialVisualizer::VisProxyHandleClick(FEditorViewportClient* Client, HComponentVisProxy* Proxy, const FViewportClick& Click)
	{
		if (Client && !Client->IsLevelEditorClient()) return false;
		if (!Proxy) return false;
		if (!Proxy->IsA(HSpatialPanelProxy::StaticGetType()) || Click.GetKey() != EKeys::LeftMouseButton)
		{
			return false;
		}
		FComponentPropertyPath Clicked(Proxy->Component.Get());
		auto* Component = Cast<USceneComponent>(Clicked.GetComponent());
		if (!Component || !CanEdit(Component->GetOwner()))
		{
			return false;
		}
		Select(Component, static_cast<HSpatialPanelProxy*>(Proxy)->Key);
		return true;
	}

	bool FSpatialVisualizer::GetWidgetLocation(const FEditorViewportClient* Client, FVector& OutLocation) const
	{
		if (Client && !Client->IsLevelEditorClient()) return false;
		FPanelFrame Frame;
		if (!SelectedFrame(Frame))
		{
			return false;
		}
		OutLocation = Frame.World.GetLocation();
		return true;
	}

	bool FSpatialVisualizer::GetCustomInputCoordinateSystem(const FEditorViewportClient* Client, FMatrix& OutMatrix) const
	{
		if (Client && !Client->IsLevelEditorClient()) return false;
		FPanelFrame Frame;
		if (!SelectedFrame(Frame))
		{
			return false;
		}
		OutMatrix = FQuatRotationMatrix(Frame.World.GetRotation());
		return true;
	}

	bool FSpatialVisualizer::HasFocusOnSelectionBoundingBox(FBox& OutBounds)
	{
		FPanelFrame Frame;
		if (const auto* Host = Cast<UDreamWorldWidgetComponent>(GetEditedComponent()))
		{
			Frame = WorldWidgetFrame(*Host);
		}
		else if (!SelectedFrame(Frame))
		{
			return false;
		}
		if (!Frame.IsValid())
		{
			return false;
		}
		OutBounds = Frame.Bounds().ExpandBy(1.);
		return true;
	}

	bool FSpatialVisualizer::HandleInputDelta(FEditorViewportClient* Client, FViewport*, FVector& Drag, FRotator& Rotation, FVector& Scale)
	{
		if (Client && !Client->IsLevelEditorClient()) return false;
		auto* Component = Spatial();
		if (!Component || Selection.Index == INDEX_NONE)
		{
			// Let an editable component use the native gizmo. A lock acquired since selection
			// must not turn the same drag into a transform of the component or its parent.
			auto* Edited = Cast<USceneComponent>(GetEditedComponent());
			return Edited && !CanEditComponent(Edited);
		}
		FPanelFrame Frame;
		if (!CanEditZones(Component) || !SelectedFrame(Frame))
		{
			// Never redirect an unresolved zone drag onto its parent actor.
			return true;
		}
		const FTransform World = TransformByDelta(Frame.World, Drag, Rotation, Scale);
		if (!World.Equals(Frame.World))
		{
			// The level viewport owns one transaction per gizmo drag. Avoid a nested transaction per delta.
			Component->Modify();
			if (Component->SetZoneWorldTransform(SelectedIndex(), World))
			{
				bDragging = true;
				ClearPreview();
				NotifyEdit(Component, EPropertyChangeType::Interactive);
			}
		}
		return true;
	}

	void FSpatialVisualizer::TrackingStopped(FEditorViewportClient* Client, bool)
	{
		if (Client && !Client->IsLevelEditorClient()) return;
		if (bDragging)
		{
			bDragging = false;
			if (auto* Component = Spatial(); CanEditZones(Component))
			{
				NotifyEdit(Component, EPropertyChangeType::ValueSet);
			}
		}
	}

	bool FSpatialVisualizer::HandleModifiedClick(FEditorViewportClient* Client, HHitProxy*, const FViewportClick& Click)
	{
		if (Client && !Client->IsLevelEditorClient()) return false;
		return Click.GetKey() == EKeys::LeftMouseButton && Click.IsControlDown() && !Click.IsAltDown()
			&& SnapToSurface(Click.GetOrigin(), Click.GetDirection(), Click.IsShiftDown());
	}

	bool FSpatialVisualizer::SnapToSurface(const FVector& Origin, const FVector& Direction, bool bBindTriangle)
	{
		auto* Component = Spatial();
		if (!CanEditZones(Component) || SelectedIndex() == INDEX_NONE)
		{
			return false;
		}

		const int32 Index = SelectedIndex();
		FDreamSpatialAnchor Anchor = Component->Zones[Index].Anchor;
		FTransform World;
		const bool bResolved = Component->GetZoneWorldTransform(Index, World);
		constexpr double Range = 1000000.;
		USceneComponent* Target = Component->ResolveTarget();
		if (bBindTriangle)
		{
			// Render triangles have different numbering from collision faces. Pick the mesh directly.
			const auto* Mesh = Cast<UStaticMeshComponent>(Target);
			FDreamSpatialHit Hit;
			if (!Mesh || !UDreamSpatialAnchorLibrary::TraceStaticMesh(Mesh, 0, Origin, Direction, Range, Anchor, Hit))
			{
				Status = LOCTEXT("MissMesh", "No readable LOD 0 triangle hit on the target static mesh.");
				return true;
			}
			World = SnapTransform(bResolved ? World : FTransform::Identity, Hit.WorldPoint + Hit.WorldNormal, Hit.WorldNormal);
		}
		else
		{
			FHitResult Hit;
			if (!bResolved || !Component->GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * Range,
				ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(DreamSpatialSnap), true))
				|| !Hit.IsValidBlockingHit() || Hit.ImpactNormal.IsNearlyZero())
			{
				Status = LOCTEXT("Miss", "Check the anchor and click a surface that blocks Visibility.");
				return true;
			}
			World = SnapTransform(World, Hit.ImpactPoint + Hit.ImpactNormal, Hit.ImpactNormal);
		}
		if (!Anchor.SetFromWorld(Target, World))
		{
			Status = LOCTEXT("Invalid", "This target cannot resolve the requested anchor.");
			return true;
		}
		const FScopedTransaction Transaction(LOCTEXT("Snap", "Snap DreamGUI zone to surface"));
		Component->Modify();
		Component->Zones[Index].Anchor = Anchor;
		Status = FText::GetEmpty();
		ClearPreview();
		NotifyEdit(Component, EPropertyChangeType::ValueSet);
		return true;
	}

	void FSpatialVisualizer::AddZone(UDreamSpatialInteractionComponent* Component, bool bDuplicate)
	{
		if (!CanEditZones(Component))
		{
			return;
		}
		const int32 CopyIndex = bDuplicate && Component == Spatial() ? SelectedIndex() : INDEX_NONE;
		if (bDuplicate && CopyIndex == INDEX_NONE)
		{
			return;
		}
		const FScopedTransaction Transaction(bDuplicate ? LOCTEXT("Copy", "Duplicate DreamGUI zone") : LOCTEXT("Add", "Add DreamGUI zone"));
		const FComponentPropertyPath Before(Component);
		Component->Modify();
		const FZoneKey NewKey = AppendZone(Component->Zones, CopyIndex);
		ClearPreview();
		NotifyEdit(Component, EPropertyChangeType::ArrayAdd);
		Activate(Cast<USceneComponent>(Before.GetComponent()), NewKey);
	}

	void FSpatialVisualizer::RemoveZone()
	{
		auto* Component = Spatial();
		const int32 Index = SelectedIndex();
		if (!CanEditZones(Component) || Index == INDEX_NONE)
		{
			return;
		}
		const FScopedTransaction Transaction(LOCTEXT("Remove", "Remove DreamGUI zone"));
		Component->Modify();
		Component->Zones.RemoveAt(Index);
		Selection = FZoneKey::At(Component->Zones, FMath::Min(Index, Component->Zones.Num() - 1));
		ClearPreview();
		NotifyEdit(Component, EPropertyChangeType::ArrayRemove);
	}
}

#undef LOCTEXT_NAMESPACE
