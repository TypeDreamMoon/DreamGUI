// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Core/DreamUIProfiler.h"
#include "Profiler/DreamProfilerCharts.h"

namespace DreamProfilerPanel
{
	enum class EPage : uint8 { Views, Widgets, Invalidations, Batches, Hits, Events, Bindings };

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
		inline const FName Pointer(TEXT("Pointer"));
		inline const FName Event(TEXT("Event"));
		inline const FName Handler(TEXT("Handler"));
		inline const FName Polls(TEXT("Polls"));
		inline const FName PollMs(TEXT("PollMs"));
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
			case EPage::Events: return Sample.Events.Num();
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
			case EPage::Events: return Frame->Events[Index].CanvasIndex;
			default: return Frame->Widgets[Index].CanvasIndex;
			}
		}

		int32 WidgetIndex() const
		{
			switch (Page)
			{
			case EPage::Widgets:
			case EPage::Bindings:
			case EPage::Invalidations: return Index;
			case EPage::Hits: return Frame->Hits[Index].WidgetIndex;
			case EPage::Events: return Frame->Events[Index].WidgetIndex;
			default: return INDEX_NONE;
			}
		}

		FString CanvasName() const
		{
			const int32 Id = CanvasIndex();
			return Frame->Canvases.IsValidIndex(Id) ? Frame->Canvases[Id].Name : TEXT("—");
		}

		FString PointerLabel() const
		{
			const auto& E = Frame->Events[Index];
			return FString::Printf(TEXT("U%d P%d"), E.UserIndex, E.PointerId);
		}

		bool Matches(const FString& Search, bool bFilterCanvas, int32 Canvas) const
		{
			if ((bFilterCanvas && (Canvas == INDEX_NONE || CanvasIndex() != Canvas)) ||
				(Page == EPage::Bindings && Frame->Widgets[Index].PollCount == 0) ||
				(Page == EPage::Invalidations && Frame->Widgets[Index].DirtyCount == 0))
			{
				return false;
			}
			if (Search.IsEmpty())
			{
				return true;
			}
			if (Page == EPage::Events && Search.StartsWith(TEXT("U")))
			{
				FString User, Pointer;
				if (Search.Split(TEXT(" P"), &User, &Pointer) && User.Mid(1).IsNumeric() && Pointer.IsNumeric())
				{
					return PointerLabel().Equals(Search, ESearchCase::IgnoreCase);
				}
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
				if (B.Type.Contains(Search) || B.SearchStop.Contains(Search) || B.FontAsset.Contains(Search) || B.BreakReason.Contains(Search) || B.Material.Contains(Search) ||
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
			if (Page == EPage::Events)
			{
				const auto& E = Frame->Events[Index];
				if (PointerLabel().Contains(Search) || E.Stage.Contains(Search) || E.Event.Contains(Search)
					|| E.Target.Contains(Search) || E.Handler.Contains(Search) || E.Raycaster.Contains(Search)) return true;
			}
			if (Page == EPage::Hits && Frame->Hits[Index].WidgetPath.Contains(Search))
			{
				return true;
			}
			if (Frame->Widgets.IsValidIndex(WidgetIndex()))
			{
				const auto& W = Frame->Widgets[WidgetIndex()];
				return W.Name.Contains(Search) || W.Path.Contains(Search) || W.DirtyReasons.Contains(Search)
					|| W.DirtySources.Contains(Search) || W.PollSources.Contains(Search);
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
			else if (Page == EPage::Events) return Index;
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
				if (Key == Column::Polls) return W.PollCount;
				if (Key == Column::PollMs) return W.PollMs;
				if (Key == Column::Vertices) return W.Vertices;
				if (Key == Column::Triangles) return W.Triangles;
				if (Key == Column::Hits) return W.HitCount;
			}
			return 0;
		}

		FString Cell(FName Key) const
		{
			if (Key == Column::Canvas) return CanvasName();
			if (Page == EPage::Events)
			{
				const auto& E = Frame->Events[Index];
				if (Key == Column::Pointer) return PointerLabel();
				if (Key == Column::Event) return E.Event;
				if (Key == Column::Reason) return E.Stage;
				if (Key == Column::Handler) return E.Handler.RightChop(E.Handler.Find(TEXT("."), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1);
				if (Key == Column::Name) return Frame->Widgets.IsValidIndex(E.WidgetIndex) ? Frame->Widgets[E.WidgetIndex].Name : E.Target;
			}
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
				if (Page == EPage::Bindings) return Frame->Widgets[Index].PollSources;
				if (Page == EPage::Invalidations)
				{
					const auto& W = Frame->Widgets[Index];
					return W.DirtySources.IsEmpty() ? W.DirtyReasons : W.DirtySources + TEXT(" · ") + W.DirtyReasons;
				}
				return FString();
			}
			if (Key == Column::CPU || Key == Column::Layout || Key == Column::Visual || Key == Column::PollMs)
			{
				return FString::Printf(TEXT("%.4f"), Number(Key));
			}
			if (Key == Column::Distance) return FString::Printf(TEXT("%.2f"), Number(Key));
			return FString::FromInt(static_cast<int32>(Number(Key)));
		}

		FString Details() const
		{
			if (Page == EPage::Events)
			{
				const auto& E = Frame->Events[Index];
				return FString::Printf(TEXT("#%d  %s  %s  %s\nTarget  %s\nHandler  %s\nRaycaster  %s\nCanvas  %s"),
					Index, *PointerLabel(), *E.Stage, *E.Event, *E.Target, *E.Handler, *E.Raycaster, *CanvasName());
			}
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
				const FString Decision = B.SearchStop.IsEmpty() ? TEXT("Unavailable") : B.SearchStop;
				FString Header = TEXT("Batch search  ") + Decision + TEXT("\n");
				if (!B.FontAsset.IsEmpty())
				{
					Header += FString::Printf(TEXT("%s\nLifetime field hits %lld  misses %lld  baked %lld  pending %d\n"),
						*B.FontAsset, B.FieldHits, B.FieldMisses, B.BakedGlyphs, B.PendingGlyphs);
				}
				Text = Header + Text;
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
			if (!W.DirtySources.IsEmpty()) Text += TEXT("\nSetters  ") + W.DirtySources;
			if (W.PollCount) Text += FString::Printf(TEXT("\nPolls  %d   %.4f ms\n%s"), W.PollCount, W.PollMs, *W.PollSources);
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
