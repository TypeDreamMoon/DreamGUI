// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "ComponentVisualizer.h"
#include "Extensions/DreamSpatialInteractionComponent.h"

class SDockTab;
class UDreamWorldWidgetComponent;
class FSpawnTabArgs;

namespace DreamSpatialDesigner
{
	// The index disambiguates identical hand-authored IDs. A missing ID after undo or deletion
	// must not silently transfer the transform gizmo to a different zone at that index.
	struct FZoneKey
	{
		FName Id;
		int32 Index = INDEX_NONE;

		static FZoneKey At(const TArray<FDreamSpatialZone>& Zones, int32 Index);
		int32 Find(const TArray<FDreamSpatialZone>& Zones) const;
	};

	struct FPanelFrame
	{
		FTransform World;
		FVector2D Size;
		FVector2D Pivot = FVector2D(0.5, 0.5);

		bool IsValid() const;
		FVector Point(double U, double V) const;
		FBox Bounds() const;
	};

	bool CanEdit(AActor* Actor);
	bool CanEditComponent(USceneComponent* Component);
	bool CanEditZones(UDreamSpatialInteractionComponent* Component);
	FZoneKey AppendZone(TArray<FDreamSpatialZone>& Zones, int32 CopyIndex);
	FTransform SnapTransform(const FTransform& World, const FVector& Location, const FVector& Normal);
	FTransform TransformByDelta(const FTransform& World, const FVector& Drag, const FRotator& Rotation, const FVector& Scale);
	FArrayProperty* ZoneProperty();
	void NotifyEdit(UDreamSpatialInteractionComponent* Component, EPropertyChangeType::Type Change);

	class FSpatialVisualizer final : public FComponentVisualizer
	{
	public:
		virtual void DrawVisualization(const UActorComponent*, const FSceneView*, FPrimitiveDrawInterface*) override;
		virtual void DrawVisualizationHUD(const UActorComponent*, const FViewport*, const FSceneView*, FCanvas*) override;
		virtual bool VisProxyHandleClick(FEditorViewportClient*, HComponentVisProxy*, const FViewportClick&) override;
		virtual bool HandleModifiedClick(FEditorViewportClient*, HHitProxy*, const FViewportClick&) override;
		virtual bool HandleInputDelta(FEditorViewportClient*, FViewport*, FVector&, FRotator&, FVector&) override;
		virtual void TrackingStopped(FEditorViewportClient*, bool) override;
		virtual bool GetWidgetLocation(const FEditorViewportClient*, FVector&) const override;
		virtual bool GetCustomInputCoordinateSystem(const FEditorViewportClient*, FMatrix&) const override;
		virtual bool HasFocusOnSelectionBoundingBox(FBox&) override;
		virtual UActorComponent* GetEditedComponent() const override;
		virtual void EndEditing() override;

		UDreamSpatialInteractionComponent* Spatial() const;
		int32 SelectedIndex() const;
		// Select changes the visualizer binding alone. Activate also selects the component in the level.
		void Select(USceneComponent* Component, FZoneKey Key);
		void Activate(USceneComponent* Component, FZoneKey Key);
		void AddZone(UDreamSpatialInteractionComponent* Component, bool bDuplicate);
		void RemoveZone();
		bool SnapToSurface(const FVector& Origin, const FVector& Direction, bool bBindTriangle);

		bool bLabels = true;
		bool bThroughWalls = false;
		FText Status;
		TWeakObjectPtr<UDreamSpatialInteractionComponent> LayoutTarget;
		TArray<FTransform> LayoutPreview;
		void ClearPreview();

	private:
		bool SelectedFrame(FPanelFrame& Frame) const;
		FComponentPropertyPath Path;
		FZoneKey Selection;
		bool bDragging = false;
	};

	// A separate selection provider allows isolated preview worlds without selecting their actors in the level.
	TSharedRef<SWidget> CreatePanel(TSharedRef<FSpatialVisualizer> Visualizer, TFunction<AActor*()> Selection);
	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args, TSharedRef<FSpatialVisualizer> Visualizer);
}
