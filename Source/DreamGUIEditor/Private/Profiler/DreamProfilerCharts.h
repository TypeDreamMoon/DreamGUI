// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

struct FDreamUIProfileFrame;

namespace DreamProfilerPanel
{
	using FFrame = TSharedPtr<const FDreamUIProfileFrame>;
	DECLARE_DELEGATE_OneParam(FOnPick, int32);

	/** Holds exactly what was painted. The recorder may already have evicted a frame by the time the user clicks it. */
	class STimeline : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(STimeline) {}
			SLATE_EVENT(FOnPick, OnPick)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args);
		void SetSamples(const TArray<FFrame>& InSamples, int32 InSelection, double InThreshold);
		int32 IndexAt(double X, double Width) const;
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(240, 72); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
			int32, const FWidgetStyle&, bool) const override;
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
		virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override;

	private:
		int32 SampleAt(const FGeometry& Geometry, const FPointerEvent& Event) const;
		FText DescribeSample() const;
		TArray<FFrame> Samples;
		FOnPick Pick;
		int32 Selected = INDEX_NONE;
		int32 Hover = INDEX_NONE;
		double Threshold = 0;
	};

	enum class EMetric : uint8 { CPU, Dirty, Vertices, Overlap, Hits };

	/** One canvas at a time. Picking and painting share the same aspect-preserving transform and overlap order. */
	class SHeatmap : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHeatmap) {}
			SLATE_EVENT(FOnPick, OnPick)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args);
		void SetCanvas(FFrame InFrame, int32 Canvas, EMetric Metric, int32 Widget);
		int32 WidgetAt(FVector2D Point, FVector2D Size) const;
		double Peak() const { return Grid.IsEmpty() ? (Cells.IsEmpty() ? 0 : Cells.Last().Value) : GridPeak; }
		int32 CoverageAt(FVector2D CanvasPoint) const;
		bool HasBounds() const { return !Cells.IsEmpty(); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(180, 120); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
			int32, const FWidgetStyle&, bool) const override;
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
		virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;

	private:
		struct FCell
		{
			FVector2D Min, Max;
			double Value;
			int32 Widget;
		};
		FText DescribeWidget() const;
		double FitScale(FVector2D Size) const;
		FFrame Frame;
		TArray<FCell> Cells;
		// Center samples in canvas space. The extra row and column hold rectangle end markers.
		static constexpr int32 Columns = 64;
		static constexpr int32 Rows = 36;
		static constexpr int32 Stride = Columns + 1;
		TArray<int32> Grid;
		int32 GridPeak = 0;
		int32 HoverCount = 0;
		bool bHitGrid = false;
		void BuildGrid();
		FVector2D CanvasSize = FVector2D::ZeroVector;
		FOnPick Pick;
		int32 Selected = INDEX_NONE;
		int32 Hover = INDEX_NONE;
	};
}
