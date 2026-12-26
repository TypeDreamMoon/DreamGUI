// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Profiler/DreamProfilerCharts.h"

#include "Core/DreamUIProfiler.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "DreamProfilerCharts"

namespace DreamProfilerPanel
{
	static void Box(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
		FVector2D Position, FVector2D Size, const FLinearColor& Color)
	{
		if (Size.X > 0 && Size.Y > 0)
		{
			FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)),
				FAppStyle::GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
		}
	}

	void STimeline::Construct(const FArguments& Args)
	{
		Pick = Args._OnPick;
		SetToolTipText(TAttribute<FText>::CreateSP(this, &STimeline::DescribeSample));
	}

	void STimeline::SetSamples(const TArray<FFrame>& InSamples, int32 InSelection, double InThreshold)
	{
		Samples = InSamples;
		Selected = InSelection;
		Threshold = InThreshold;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	int32 STimeline::IndexAt(double X, double Width) const
	{
		return Samples.IsEmpty() || Width <= 0 ? INDEX_NONE :
			FMath::Clamp(FMath::FloorToInt32(X / Width * Samples.Num()), 0, Samples.Num() - 1);
	}

	int32 STimeline::SampleAt(const FGeometry& Geometry, const FPointerEvent& Event) const
	{
		return IndexAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X, Geometry.GetLocalSize().X);
	}

	FText STimeline::DescribeSample() const
	{
		if (!Samples.IsValidIndex(Hover))
		{
			return LOCTEXT("PickFrame", "Click or drag to pause and inspect a frame.");
		}
		const FDreamUIProfileFrame& Sample = *Samples[Hover];
		return FText::FromString(FString::Printf(TEXT("#%llu   %s\nDelta %.2f ms   UI tick %.3f ms\nLayout %.3f ms   Canvas %.3f ms   Submit %.3f ms\nRecorder %.3f ms   %.1f KiB"),
			Sample.FrameNumber, *Sample.WorldName, Sample.DeltaMs, Sample.TickMs, Sample.LayoutMs, Sample.CanvasMs, Sample.SubmitMs, Sample.CaptureMs, Sample.StorageBytes / 1024.));
	}

	FReply STimeline::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		if (Event.GetEffectingButton() == EKeys::LeftMouseButton && !Samples.IsEmpty())
		{
			Pick.ExecuteIfBound(SampleAt(Geometry, Event));
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		return FReply::Unhandled();
	}

	FReply STimeline::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		Hover = SampleAt(Geometry, Event);
		if (HasMouseCapture() && Hover != INDEX_NONE && Hover != Selected)
		{
			Pick.ExecuteIfBound(Hover);
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	FReply STimeline::OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event)
	{
		return Event.GetEffectingButton() == EKeys::LeftMouseButton && HasMouseCapture()
			? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
	}

	int32 STimeline::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Elements,
		int32 Layer, const FWidgetStyle&, bool) const
	{
		const FVector2D Size = Geometry.GetLocalSize();
		Box(Elements, Layer, Geometry, FVector2D::ZeroVector, Size, FLinearColor(0.013f, 0.017f, 0.024f));
		if (Samples.IsEmpty() || Size.Y < 2 || Size.X < 2)
		{
			return Layer;
		}

		double MaxMs = 1000.0 / 60.0;
		for (const FFrame& Sample : Samples)
		{
			MaxMs = FMath::Max3(MaxMs, Sample->DeltaMs, Sample->TickMs);
		}
		const double Scale = (Size.Y - 2) / MaxMs;
		const double Step = Size.X / Samples.Num();
		const double Width = Step > 2 ? Step - 1 : Step;
		for (int32 I = 0; I < Samples.Num(); ++I)
		{
			const FDreamUIProfileFrame& Sample = *Samples[I];
			const double Height = FMath::Max(0., Sample.DeltaMs * Scale);
			const bool bLong = Threshold > 0 && Sample.DeltaMs >= Threshold;
			Box(Elements, Layer + 1, Geometry, FVector2D(I * Step, Size.Y - Height), FVector2D(Width, Height),
				bLong ? FLinearColor(0.95f, 0.32f, 0.065f) : FLinearColor(0.08f, 0.23f, 0.44f));
			const double TickHeight = Sample.TickMs > 0 ? FMath::Max(1., Sample.TickMs * Scale) : 0;
			Box(Elements, Layer + 2, Geometry, FVector2D(I * Step, Size.Y - TickHeight), FVector2D(Width, TickHeight),
				FLinearColor(0.07f, 0.86f, 0.72f));
		}
		if (Threshold > 0 && Threshold <= MaxMs)
		{
			Box(Elements, Layer + 3, Geometry, FVector2D(0, Size.Y - Threshold * Scale), FVector2D(Size.X, 1),
				FLinearColor(1.f, 0.54f, 0.15f));
		}
		if (Samples.IsValidIndex(Selected))
		{
			const double X = FMath::Clamp((Selected + .5) * Step - 1, 0., Size.X - 2);
			Box(Elements, Layer + 4, Geometry, FVector2D(X, 0), FVector2D(2, Size.Y), FLinearColor::White);
		}
		return Layer + 4;
	}

	void SHeatmap::Construct(const FArguments& Args)
	{
		Pick = Args._OnPick;
		SetToolTipText(TAttribute<FText>::CreateSP(this, &SHeatmap::DescribeWidget));
	}

	void SHeatmap::SetCanvas(FFrame InFrame, int32 Canvas, EMetric Metric, int32 Widget)
	{
		Frame = MoveTemp(InFrame);
		Cells.Reset();
		Grid.Reset();
		GridPeak = 0;
		bHitGrid = Metric == EMetric::Hits;
		Selected = Widget;
		Hover = INDEX_NONE;
		Invalidate(EInvalidateWidgetReason::Paint);
		if (!Frame || !Frame->Canvases.IsValidIndex(Canvas))
		{
			return;
		}
		CanvasSize = Frame->Canvases[Canvas].Size;
		if (CanvasSize.ContainsNaN() || CanvasSize.X <= 0 || CanvasSize.Y <= 0)
		{
			return;
		}
		for (int32 I = 0; I < Frame->Widgets.Num(); ++I)
		{
			const FDreamUIProfileWidget& W = Frame->Widgets[I];
			if (W.CanvasIndex != Canvas || W.Min.ContainsNaN() || W.Max.ContainsNaN() || (Metric == EMetric::Overlap && !W.bVisible))
			{
				continue;
			}
			const FVector2D Min = W.Min.ComponentMax(FVector2D::ZeroVector);
			const FVector2D Max = W.Max.ComponentMin(CanvasSize);
			if (Max.X <= Min.X || Max.Y <= Min.Y)
			{
				continue;
			}
			const double Value = Metric == EMetric::CPU ? W.CpuMs : Metric == EMetric::Dirty ? W.DirtyCount :
				Metric == EMetric::Vertices ? W.Vertices : bHitGrid ? W.HitCount : 1;
			Cells.Add(FCell{ Min, Max, Value, I });
		}
		if (bHitGrid || Metric == EMetric::Overlap)
		{
			BuildGrid();
		}
		// Paint hotter cells last. At equal cost, keep small children reachable above their parents.
		Cells.Sort([](const FCell& A, const FCell& B)
		{
			if (A.Value != B.Value)
			{
				return A.Value < B.Value;
			}
			const FVector2D SA = A.Max - A.Min;
			const FVector2D SB = B.Max - B.Min;
			return SA.X * SA.Y > SB.X * SB.Y;
		});
	}

	// Difference array plus a 2D prefix sum, so even a stack of full-canvas panels costs O(widgets + grid).
	void SHeatmap::BuildGrid()
	{
		Grid.SetNumZeroed(Stride * (Rows + 1));
		auto Boundary = [this](const FVector2D& P)
		{
			return FIntPoint(
				FMath::Clamp(FMath::CeilToInt32(P.X / CanvasSize.X * Columns - .5), 0, Columns),
				FMath::Clamp(FMath::CeilToInt32(P.Y / CanvasSize.Y * Rows - .5), 0, Rows));
		};
		for (const FCell& Cell : Cells)
		{
			const FIntPoint A = Boundary(Cell.Min);
			const FIntPoint B = Boundary(Cell.Max);
			const int32 Weight = static_cast<int32>(Cell.Value);
			Grid[A.Y * Stride + A.X] += Weight;
			Grid[A.Y * Stride + B.X] -= Weight;
			Grid[B.Y * Stride + A.X] -= Weight;
			Grid[B.Y * Stride + B.X] += Weight;
		}
		for (int32 Y = 0; Y < Rows; ++Y)
		{
			int32 Across = 0;
			for (int32 X = 0; X < Columns; ++X)
			{
				const int32 I = Y * Stride + X;
				Across += Grid[I];
				Grid[I] = Across + (Y == 0 ? 0 : Grid[I - Stride]);
				GridPeak = FMath::Max(GridPeak, Grid[I]);
			}
		}
	}

	int32 SHeatmap::CoverageAt(FVector2D P) const
	{
		if (Grid.IsEmpty() || Cells.IsEmpty() || P.X < 0 || P.Y < 0 || P.X >= CanvasSize.X || P.Y >= CanvasSize.Y) return 0;
		return Grid[FMath::FloorToInt32(P.Y / CanvasSize.Y * Rows) * Stride + FMath::FloorToInt32(P.X / CanvasSize.X * Columns)];
	}

	double SHeatmap::FitScale(FVector2D Size) const
	{
		return Cells.IsEmpty() ? 0. : FMath::Min(Size.X / CanvasSize.X, Size.Y / CanvasSize.Y);
	}

	int32 SHeatmap::WidgetAt(FVector2D Point, FVector2D Size) const
	{
		const double Scale = FitScale(Size);
		if (Scale > 0)
		{
			const FVector2D At = (Point - (Size - CanvasSize * Scale) * .5) / Scale;
			for (int32 I = Cells.Num() - 1; I >= 0; --I)
			{
				const FCell& Cell = Cells[I];
				if (At.X >= Cell.Min.X && At.Y >= Cell.Min.Y && At.X < Cell.Max.X && At.Y < Cell.Max.Y)
				{
					return Cell.Widget;
				}
			}
		}
		return INDEX_NONE;
	}

	FText SHeatmap::DescribeWidget() const
	{
		if (Frame && Frame->Widgets.IsValidIndex(Hover))
		{
			const FDreamUIProfileWidget& W = Frame->Widgets[Hover];
			const FString Prefix = Grid.IsEmpty() ? FString() : FString::Printf(TEXT("Cell  %d %s\n"), HoverCount,
				bHitGrid ? TEXT("hits across covering widgets") : TEXT("visible widget bounds"));
			return FText::FromString(FString::Printf(TEXT("%s%s\n%.4f ms   %d invalidations   %d vertices   %d hits\n%s"),
				*Prefix, *W.Path, W.CpuMs, W.DirtyCount, W.Vertices, W.HitCount, *W.DirtyReasons));
		}
		return LOCTEXT("HeatHint", "Click a rectangle to inspect the widget. Warmer colors indicate higher values on this canvas.");
	}

	FReply SHeatmap::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
		const FVector2D Size = Geometry.GetLocalSize();
		Hover = WidgetAt(Local, Size);
		const double Scale = FitScale(Size);
		HoverCount = Scale > 0 ? CoverageAt((Local - (Size - CanvasSize * Scale) * .5) / Scale) : 0;
		return FReply::Unhandled();
	}

	FReply SHeatmap::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		const int32 Widget = WidgetAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()), Geometry.GetLocalSize());
		if (Event.GetEffectingButton() == EKeys::LeftMouseButton && Widget != INDEX_NONE)
		{
			Pick.ExecuteIfBound(Widget);
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	int32 SHeatmap::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Elements,
		int32 Layer, const FWidgetStyle&, bool) const
	{
		const FVector2D Size = Geometry.GetLocalSize();
		const double Scale = FitScale(Size);
		if (Scale <= 0)
		{
			return Layer;
		}
		const FVector2D Origin = (Size - CanvasSize * Scale) * .5;
		Box(Elements, Layer, Geometry, Origin, CanvasSize * Scale, FLinearColor(0.012f, 0.017f, 0.024f));
		const FLinearColor Cool(0.025f, 0.18f, 0.42f, 0.60f);
		const FLinearColor Warm(1.0f, 0.64f, 0.09f, 0.80f);
		const FLinearColor Hot(1.0f, 0.085f, 0.025f, 0.92f);
		auto ColorFor = [&](double Value)
		{
			const float T = Peak() > 0 ? static_cast<float>(FMath::Sqrt(Value / Peak())) : 0.f;
			return T < .5f ? FMath::Lerp(Cool, Warm, 2 * T) : FMath::Lerp(Warm, Hot, 2 * T - 1);
		};
		if (!Grid.IsEmpty())
		{
			const FVector2D Unit = CanvasSize * Scale / FVector2D(Columns, Rows);
			for (int32 Y = 0; Y < Rows; ++Y)
			{
				for (int32 X = 0; X < Columns; )
				{
					const int32 Start = X;
					const int32 Count = Grid[Y * Stride + X++];
					while (X < Columns && Grid[Y * Stride + X] == Count) ++X;
					if (Count == 0) continue;
					Box(Elements, Layer + 1, Geometry, Origin + Unit * FVector2D(Start, Y), Unit * FVector2D(X - Start, 1),
						ColorFor(Count));
				}
			}
		}
		for (const FCell& Cell : Cells)
		{
			if (!Grid.IsEmpty() && Cell.Widget != Selected) continue;
			const FVector2D A = Origin + Cell.Min * Scale;
			const FVector2D B = Origin + Cell.Max * Scale;
			if (Grid.IsEmpty()) Box(Elements, Layer + 1, Geometry, A, B - A, ColorFor(Cell.Value));
			if (Selected == Cell.Widget)
			{
				FSlateDrawElement::MakeLines(Elements, Layer + 2, Geometry.ToPaintGeometry(),
					TArray<FVector2D>{ A, FVector2D(B.X, A.Y), B, FVector2D(A.X, B.Y), A },
					ESlateDrawEffect::None, FLinearColor::White, true, 2.f);
			}
		}
		return Layer + 2;
	}
}

#undef LOCTEXT_NAMESPACE
