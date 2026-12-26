// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Core/DreamUIProfiler.h"
#include "Profiler/DreamProfilerCharts.h"

namespace DreamProfilerPanel
{
	enum class EPage : uint8 { Views, Widgets, Invalidations, Batches, Hits };

	namespace Column
	{
		inline const FName Name(TEXT("Name"));
		inline const FName Mode(TEXT("Mode"));
		inline const FName Canvas(TEXT("Canvas"));
		inline const FName Reason(TEXT("Reason"));
		inline const FName CPU(TEXT("CPU"));
		inline const FName Layout(TEXT("Layout"));
		inline const FName Visual(TEXT("Visual"));
		inline const FName Dirty(TEXT("Dirty"));
		inline const FName Vertices(TEXT("Vertices"));
		inline const FName Triangles(TEXT("Triangles"));
		inline const FName WidgetCount(TEXT("Widgets"));
		inline const FName BatchCount(TEXT("Batches"));
		inline const FName Draw(TEXT("Draw"));
		inline const FName Distance(TEXT("Distance"));
		inline const FName Hits(TEXT("Hits"));
	}

	/** All joins use indices from one immutable frame. Names need not be unique, and PIE may have ended. */
	struct FRecord
	{
		FFrame Frame;
		EPage Page;
		int32 Index;

		static int32 Count(const FDreamUIProfileFrame& Sample, EPage Sheet)
		{
			switch (Sheet)
			{
			case EPage::Views: return Sample.Canvases.Num();
			case EPage::Batches: return Sample.Batches.Num();
			case EPage::Hits: return Sample.Hits.Num();
			default: return Sample.Widgets.Num();
			}
		}

		int32 CanvasIndex() const
		{
			switch (Page)
			{
			case EPage::Views: return Index;
			case EPage::Batches: return Frame->Batches[Index].CanvasIndex;
			case EPage::Hits: return Frame->Hits[Index].CanvasIndex;
			default: return Frame->Widgets[Index].CanvasIndex;
			}
		}

		int32 WidgetIndex() const
		{
			switch (Page)
			{
			case EPage::Widgets:
			case EPage::Invalidations: return Index;
			case EPage::Hits: return Frame->Hits[Index].WidgetIndex;
			default: return INDEX_NONE;
			}
		}

		FString CanvasName() const
		{
			const int32 Id = CanvasIndex();
			return Frame->Canvases.IsValidIndex(Id) ? Frame->Canvases[Id].Name : TEXT("—");
		}

		bool Matches(const FString& Search, bool bFilterCanvas, int32 Canvas) const
		{
			if ((bFilterCanvas && (Canvas == INDEX_NONE || CanvasIndex() != Canvas)) ||
				(Page == EPage::Invalidations && Frame->Widgets[Index].DirtyCount == 0))
			{
				return false;
			}
			if (Search.IsEmpty())
			{
				return true;
			}
			const int32 Id = CanvasIndex();
			if (Frame->Canvases.IsValidIndex(Id))
			{
				const auto& C = Frame->Canvases[Id];
				if (C.Name.Contains(Search) || C.Path.Contains(Search) || C.ObjectPath.Contains(Search) || C.Mode.Contains(Search) || C.Target.Contains(Search))
				{
					return true;
				}
			}
			if (Page == EPage::Batches)
			{
				const auto& B = Frame->Batches[Index];
				if (B.Type.Contains(Search) || B.BreakReason.Contains(Search) || B.Material.Contains(Search) ||
					B.Texture.Contains(Search) || B.FontTexture.Contains(Search) || B.Blend.Contains(Search) || B.Masks.Contains(Search))
				{
					return true;
				}
				for (const int32 W : B.WidgetIndices)
				{
					if (Frame->Widgets.IsValidIndex(W) && Frame->Widgets[W].Path.Contains(Search))
					{
						return true;
					}
				}
			}
			if (Page == EPage::Hits && Frame->Hits[Index].WidgetPath.Contains(Search))
			{
				return true;
			}
			if (Frame->Widgets.IsValidIndex(WidgetIndex()))
			{
				const auto& W = Frame->Widgets[WidgetIndex()];
				return W.Name.Contains(Search) || W.Path.Contains(Search) || W.DirtyReasons.Contains(Search);
			}
			return false;
		}

		double Number(FName Key) const
		{
			if (Page == EPage::Views)
			{
				const auto& C = Frame->Canvases[Index];
				if (Key == Column::CPU) return C.UpdateMs;
				if (Key == Column::WidgetCount) return C.WidgetCount;
				if (Key == Column::BatchCount) return C.BatchCount;
				if (Key == Column::Vertices) return C.Vertices;
				if (Key == Column::Triangles) return C.Triangles;
			}
			else if (Page == EPage::Batches)
			{
				const auto& B = Frame->Batches[Index];
				if (Key == Column::Draw) return B.DrawIndex;
				if (Key == Column::Vertices) return B.Vertices;
				if (Key == Column::Triangles) return B.Triangles;
				if (Key == Column::WidgetCount) return B.WidgetIndices.Num();
			}
			else if (Page == EPage::Hits)
			{
				if (Key == Column::Distance) return Frame->Hits[Index].Distance;
			}
			else
			{
				const auto& W = Frame->Widgets[Index];
				if (Key == Column::CPU) return W.CpuMs;
				if (Key == Column::Layout) return W.LayoutMs;
				if (Key == Column::Visual) return W.VisualMs;
				if (Key == Column::Dirty) return W.DirtyCount;
				if (Key == Column::Vertices) return W.Vertices;
				if (Key == Column::Triangles) return W.Triangles;
				if (Key == Column::Hits) return W.HitCount;
			}
			return 0;
		}

		FString Cell(FName Key) const
		{
			if (Key == Column::Canvas) return CanvasName();
			if (Key == Column::Name)
			{
				if (Page == EPage::Views) return CanvasName();
				if (Page == EPage::Batches) return Frame->Batches[Index].Type;
				const int32 W = WidgetIndex();
				return Frame->Widgets.IsValidIndex(W) ? Frame->Widgets[W].Name : Frame->Hits[Index].WidgetPath;
			}
			if (Key == Column::Mode && Page == EPage::Views) return Frame->Canvases[Index].Mode;
			if (Key == Column::Reason)
			{
				if (Page == EPage::Batches) return Frame->Batches[Index].BreakReason;
				if (Page == EPage::Invalidations) return Frame->Widgets[Index].DirtyReasons;
				return FString();
			}
			if (Key == Column::CPU || Key == Column::Layout || Key == Column::Visual)
			{
				return FString::Printf(TEXT("%.4f"), Number(Key));
			}
			if (Key == Column::Distance) return FString::Printf(TEXT("%.2f"), Number(Key));
			return FString::FromInt(static_cast<int32>(Number(Key)));
		}

		FString Details() const
		{
			if (Page == EPage::Views)
			{
				const auto& C = Frame->Canvases[Index];
				return FString::Printf(TEXT("%s\n%s\n%s   %.0f × %.0f\nUpdate %.4f ms\n%d widgets   %d batches\n%d vertices   %d triangles\nTarget %s   %d × %d\nRequested this frame  %s"),
					*C.Path, *C.ObjectPath, *C.Mode, C.Size.X, C.Size.Y, C.UpdateMs, C.WidgetCount, C.BatchCount, C.Vertices, C.Triangles,
					*C.Target, C.TargetSize.X, C.TargetSize.Y, C.bTargetRequested ? TEXT("yes") : TEXT("no"));
			}
			if (Page == EPage::Batches)
			{
				const auto& B = Frame->Batches[Index];
				FString Text = FString::Printf(TEXT("%s   #%d   %s\nCompared with previous entry\n%s\n\nMaterial  %s\nTexture  %s\nFont  %s\nBlend  %s\nMasks  %s\nSection  %s\n%d vertices   %d triangles\n\nWidgets (%d)"),
					*CanvasName(), B.DrawIndex, *B.Type, *B.BreakReason, *B.Material, *B.Texture, *B.FontTexture,
					*B.Blend, *B.Masks, B.bHasSection ? TEXT("yes") : TEXT("no"), B.Vertices, B.Triangles, B.WidgetIndices.Num());
				for (int32 W : B.WidgetIndices)
				{
					if (Frame->Widgets.IsValidIndex(W))
					{
						Text += TEXT("\n") + Frame->Widgets[W].Path;
					}
				}
				return Text;
			}
			if (Page == EPage::Hits)
			{
				const auto& H = Frame->Hits[Index];
				return FString::Printf(TEXT("%s\nCanvas  %s\nDistance  %.3f\nWorld position  %s\nRay intersection before input routing."),
					*H.WidgetPath, *CanvasName(), H.Distance, *H.Location.ToString());
			}
			const auto& W = Frame->Widgets[Index];
			FString Text = FString::Printf(TEXT("%s\nCanvas  %s   %s\nBounds  (%.1f, %.1f) – (%.1f, %.1f)\nCPU  %.4f ms\nLayout  %.4f ms   Visual  %.4f ms\n%d vertices   %d triangles   %d hits\n\nInvalidations (%d)\n%s"),
				*W.Path, *CanvasName(), W.bVisible ? TEXT("visible") : TEXT("hidden"), W.Min.X, W.Min.Y, W.Max.X, W.Max.Y,
				W.CpuMs, W.LayoutMs, W.VisualMs, W.Vertices, W.Triangles, W.HitCount, W.DirtyCount, *W.DirtyReasons);
			for (const auto& B : Frame->Batches)
			{
				if (B.WidgetIndices.Contains(Index))
				{
					Text += FString::Printf(TEXT("\nBatch #%d   %s   %s"), B.DrawIndex, *B.Type, *B.BreakReason);
				}
			}
			return Text;
		}
	};
}
