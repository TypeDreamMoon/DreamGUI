// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/DreamUIProfiler.h"
#include "Core/DreamUIProfilerInternal.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamVisualBatchMesh.h"
#include "Core/Components/DreamVisualDirectMesh.h"
#include "Core/Components/DreamVisualPostProcess.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIBehaviour.h"
#include "Core/DreamUIFontData_BaseObject.h"
#include "Core/Components/DreamWidgetSubObjectBehaviour.h"
#include "Core/DreamUIDrawCall.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamUIMesh/DreamUIMeshComponent.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "DynamicRHI.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "RHIGlobals.h"

namespace DreamUIProfile
{
	constexpr int32 MaxWidgets = 8192;
	constexpr int32 MaxCanvases = 512;
	constexpr int32 MaxBatches = 4096;
	constexpr int32 MaxHits = 512;
	constexpr int32 MaxEvents = 1024;
	FPropertyScope* FPropertyScope::Current = nullptr;
	constexpr int32 MaxLinks = 16384;
	constexpr int32 HistoryRowBudget = 131072;
	constexpr uint64 HistoryByteBudget = 48ull * 1024 * 1024;
	constexpr int32 MaxPathChars = 384;
	constexpr int32 MaxNameChars = 128;

	struct FSample
	{
		double LayoutMs = 0;
		double VisualMs = 0;
		int32 DirtyCount = 0;
		uint32 Reasons = 0;
		TArray<FString> DirtySources;
		TArray<FString> PollSources;
		int32 PollCount = 0;
		double PollMs = 0;
	};

	struct FPending
	{
		FDreamUIProfileFrame Frame;
		bool bTicked = false;
		TMap<TWeakObjectPtr<UDreamWidget>, FSample> Samples;
		TMap<TWeakObjectPtr<UDreamCanvas>, double> UpdateTimes;
		TSet<TWeakObjectPtr<UDreamCanvas>> RequestedTargets;
		TArray<TWeakObjectPtr<UDreamWidget>> HitWidgets;
		TArray<TWeakObjectPtr<UDreamWidget>> EventWidgets;
	};

	struct FSession
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<UWorld> HistoryWorld;
		uint64 SessionId = 0;
		int32 MaxFrames = 120;
		double FreezeMs = 0;
		bool bFrozen = false;
		FPending Pending;
		DreamUIRenderStats::FSnapshot PreviousTotals;
		uint64 PreviousResetFrame = 0;
		TArray<TSharedPtr<const FDreamUIProfileFrame>> History;
		int32 HistoryRows = 0;
		uint64 HistoryBytes = 0;
	};

	static FSession Session;
	static uint64 LastInputTicket = 0;
	std::atomic_bool Recording{false};

	// A null destination establishes a baseline on start, clear or resume. Never reset shared counters or
	// wait for render work. These deltas provide context for an interval, not timing or attribution to a world.
	static void SampleProcess(FDreamUIProfileProcess* Out = nullptr)
	{
		using DreamUIRenderStats::ECounter;
		const auto Current = DreamUIRenderStats::TakeSnapshot(false);
		const uint64 Frame = GFrameCounter;
		const uint64 ResetFrame = Frame >= Current.Frames ? Frame - Current.Frames : 0;
		if (Out)
		{
			const auto& Previous = Session.PreviousTotals;
			// An external reset can be followed by enough new work to hide a decrease. Compare the
			// reset frame as well as the totals, including same-frame resets detectable by a decrease.
			Out->bCountersReset = ResetFrame != Session.PreviousResetFrame || Current.Frames < Previous.Frames;
			for (int32 Index = 0; Index < DreamUIRenderStats::CounterCount; ++Index)
			{
				if (Previous.Counters[Index] < 0 || Current.Counters[Index] < Previous.Counters[Index])
				{
					Out->bCountersReset = true;
					break;
				}
			}
			if (!Out->bCountersReset)
			{
				const auto Delta = [&](ECounter Counter)
				{
					const int32 Index = static_cast<int32>(Counter);
					return Current.Counters[Index] - Previous.Counters[Index];
				};
				Out->UploadedBytes = Delta(ECounter::UploadedBytes);
				Out->SectionUploads = Delta(ECounter::SectionUploads);
				Out->DataTextureRegions = Delta(ECounter::DataTextureRegions);
				Out->DataTextureRegionBytes = Delta(ECounter::DataTextureRegionBytes);
				Out->RectInstanceUploadBytes = Delta(ECounter::RectInstanceUploadBytes);
				Out->RectInstanceDraws = Delta(ECounter::RectInstanceDraws);
				Out->RectInstances = Delta(ECounter::RectInstances);
				Out->BatchesRecorded = Delta(ECounter::BatchesRecorded);
				Out->VerticesRecorded = Delta(ECounter::VerticesRecorded);
			}
			if (GDynamicRHI && !GUsingNullRHI)
			{
				const uint32 Cycles = RHIGetGPUFrameCycles();
				if (Cycles > 0) Out->AppGpuMs = FPlatformTime::ToMilliseconds(Cycles);
			}
		}
		Session.PreviousTotals = Current;
		Session.PreviousResetFrame = ResetFrame;
	}

	bool Captures(const UObject* Object)
	{
		return Active() && IsValid(Object) && Session.World.IsValid() && Object->GetWorld() == Session.World.Get();
	}

	static FSample* Sample(UDreamWidget* Widget)
	{
		if (!Captures(Widget)) return nullptr;
		FPending& Pending = Session.Pending;
		if (FSample* Found = Pending.Samples.Find(Widget)) return Found;
		if (Pending.Samples.Num() >= MaxWidgets)
		{
			Pending.Frame.bTruncated = true;
			return nullptr;
		}
		return &Pending.Samples.Add(Widget);
	}

	static void AddSource(TArray<FString>& Sources, const FString& Source)
	{
		if (Sources.Contains(Source)) return;
		if (Sources.Num() < 8 && Source.Len() <= MaxPathChars) Sources.Add(Source);
		else Session.Pending.Frame.bTruncated = true;
	}

	void Poll(UObject* Target, const FString& Source, double Ms)
	{
		if (!IsValid(Target)) return;
		auto* Behaviour = Cast<UDreamUIBehaviour>(Target);
		auto* SubObject = Cast<UDreamWidgetSubObjectBehaviour>(Target);
		auto* Widget = Behaviour ? Behaviour->GetWidget() : SubObject ? SubObject->GetWidget() : Cast<UDreamWidget>(Target);
		if (FSample* Entry = Sample(Widget))
		{
			++Entry->PollCount;
			Entry->PollMs += Ms;
			AddSource(Entry->PollSources, Source);
		}
	}

	void Dirty(UDreamWidget* Widget, EReason Reason)
	{
		if (FSample* Entry = Sample(Widget))
		{
			++Entry->DirtyCount;
			Entry->Reasons |= 1u << static_cast<uint8>(Reason);
			if (FPropertyScope* Scope = FPropertyScope::Current)
			{
				AddSource(Entry->DirtySources, Scope->Property);
			}
		}
	}

	void Timed(UDreamWidget* Widget, double Ms, bool bLayout)
	{
		if (FSample* Entry = Sample(Widget))
		{
			if (bLayout) Entry->LayoutMs += Ms;
			else Entry->VisualMs += Ms;
		}
	}

	void Timed(UDreamCanvas* Canvas, double Ms)
	{
		if (!Captures(Canvas)) return;
		auto& Times = Session.Pending.UpdateTimes;
		if (Times.Num() < MaxCanvases || Times.Contains(Canvas)) Times.FindOrAdd(Canvas) += Ms;
		else Session.Pending.Frame.bTruncated = true;
	}

	void TargetRequested(UDreamCanvas* Canvas)
	{
		if (!Captures(Canvas)) return;
		auto& Requested = Session.Pending.RequestedTargets;
		if (Requested.Num() < MaxCanvases) Requested.Add(Canvas);
		else Session.Pending.Frame.bTruncated = true;
	}

	// Keep the leaf, including for an overlong display name. Avoid retaining the original allocation,
	// and avoid starting the suffix on the second half of a UTF-16 surrogate pair.
	static FString Limited(const FString& Text, bool& bTruncated, int32 Limit = MaxPathChars)
	{
		if (Text.Len() <= Limit) return Text;
		bTruncated = true;
		int32 Start = Text.Len() - Limit + 3;
		const uint32 First = static_cast<uint32>(Text[Start]);
		if (First >= 0xdc00 && First <= 0xdfff) ++Start;
		return FString(TEXT("...")) + (*Text + Start);
	}

	// A display path starts with this widget's own outer, even if its parent has a different outer.
	// Cache the two parts separately, and only while taking a single snapshot. Normal canvas traversal
	// visits parents first, so each widget usually needs just one parent lookup.
	struct FDisplayPaths
	{
		TMap<const UDreamWidget*, FString> Hierarchies;
		TMap<const UObject*, FString> Outers;

		static FString Resolve(const UDreamWidget& Widget, bool& bTruncated, FDisplayPaths* Cache = nullptr)
		{
			const UObject* Outer = Widget.GetOuter();
			const FString* Prefix = Cache ? Cache->Outers.Find(Outer) : nullptr;
			FString Uncached;
			if (!Prefix)
			{
				Uncached = Limited(Outer->GetPathName(), bTruncated);
				Prefix = Cache ? &Cache->Outers.Add(Outer, MoveTemp(Uncached)) : &Uncached;
			}

			TArray<const FString*, TInlineAllocator<8>> Parts;
			int32 Chars = 0;
			for (const UDreamWidget* It = &Widget; It; It = It->GetParent())
			{
				if (const FString* Known = Cache ? Cache->Hierarchies.Find(It) : nullptr)
				{
					Parts.Add(Known);
					Chars += Known->Len();
					break;
				}
				const FString& Name = It->GetDisplayName();
				Parts.Add(&Name);
				Chars += FMath::Min(Name.Len(), MaxPathChars) + 1;
				if (Chars > MaxPathChars) break;
			}
			FString Path;
			Path.Reserve(Prefix->Len() + 1 + Chars);
			Path += *Prefix;
			for (int32 Index = Parts.Num() - 1; Index >= 0; --Index)
			{
				Path += TEXT("/");
				const FString& Part = *Parts[Index];
				if (Part.Len() > MaxPathChars) Path += Limited(Part, bTruncated);
				else Path += Part;
			}
			if (Cache && Widget.GetChildrenCount() > 0 && !Cache->Hierarchies.Contains(&Widget))
			{
				FString Hierarchy = Path.Mid(Prefix->Len() + 1);
				if (Hierarchy.Len() > MaxPathChars) Hierarchy = Limited(Hierarchy, bTruncated);
				Cache->Hierarchies.Add(&Widget, MoveTemp(Hierarchy));
			}
			return Path.Len() > MaxPathChars ? Limited(Path, bTruncated) : MoveTemp(Path);
		}
	};

	void Hit(UDreamWidget* Widget, double Distance, const FVector& Location)
	{
		if (!Captures(Widget)) return;
		FPending& Pending = Session.Pending;
		if (Pending.Frame.Hits.Num() >= MaxHits)
		{
			Pending.Frame.bTruncated = true;
			return;
		}
		Pending.HitWidgets.Add(Widget);
		FDreamUIProfileHit& Record = Pending.Frame.Hits.AddDefaulted_GetRef();
		Record.WidgetPath = FDisplayPaths::Resolve(*Widget, Pending.Frame.bTruncated);
		Record.Location = Location;
		Record.Distance = Distance;
	}

	void Tick(UDreamUIManagerWorldSubsystem* Manager, float DeltaTime, double TickMs, double LayoutMs, double CanvasMs, int32 LayoutPasses)
	{
		if (!Captures(Manager)) return;
		// Several updates may precede a single submission. Account for them all, publishing only the final draw list.
		FPending& Pending = Session.Pending;
		Pending.bTicked = true;
		Pending.Frame.FrameNumber = GFrameCounter;
		if (FMath::IsFinite(DeltaTime)) Pending.Frame.DeltaMs = FMath::Max(Pending.Frame.DeltaMs, double(DeltaTime * 1000.f));
		Pending.Frame.TickMs += TickMs;
		Pending.Frame.LayoutMs += LayoutMs;
		Pending.Frame.CanvasMs += CanvasMs;
		Pending.Frame.LayoutPasses += LayoutPasses;
	}

	static void Append(FString& Text, const TCHAR* Item)
	{
		if (!Text.IsEmpty()) Text += TEXT(", ");
		Text += Item;
	}

	static const TCHAR* DrawType(EDreamUIDrawCallType Type)
	{
		switch (Type)
		{
		case EDreamUIDrawCallType::BatchMesh: return TEXT("Batch mesh");
		case EDreamUIDrawCallType::DirectMesh: return TEXT("Direct mesh");
		case EDreamUIDrawCallType::PostProcess: return TEXT("Post process");
		case EDreamUIDrawCallType::ChildCanvas: return TEXT("Child canvas");
		case EDreamUIDrawCallType::GroupBegin: return TEXT("Group begin");
		case EDreamUIDrawCallType::GroupEnd: return TEXT("Group end");
		default: return TEXT("Unknown");
		}
	}

	// The preceding draw can contain elements added later by the backwards search. Compare the final
	// binding keys, respecting unused slots, and never report an unobserved historical decision.
	static FString Explain(const FDreamUIDrawCall& A, const FDreamUIDrawCall& B)
	{
		if (A.Type != EDreamUIDrawCallType::BatchMesh || B.Type != EDreamUIDrawCallType::BatchMesh)
		{
			return FString::Printf(TEXT("%s to %s boundary"), DrawType(A.Type), DrawType(B.Type));
		}

		FString Why;
		if (!A.Material.HasSameIndexAndSerialNumber(B.Material)) Append(Why, TEXT("Material"));
		if (A.BlendMode != B.BlendMode) Append(Why, TEXT("Blend mode"));
		if (!A.MaskTextures.CanDraw(B.MaskTextures)) Append(Why, TEXT("Conflicting mask slot"));
		auto Conflicts = [](const auto& X, const auto& Y)
		{
			return !X.IsExplicitlyNull() && !Y.IsExplicitlyNull() && !X.HasSameIndexAndSerialNumber(Y);
		};
		if (Conflicts(A.Texture, B.Texture)) Append(Why, TEXT("Texture"));
		if (Conflicts(A.FontTexture, B.FontTexture)) Append(Why, TEXT("Font atlas"));
		if (int64(A.VerticesCount) + B.VerticesCount >= LEXUI_MAX_VERTEX_COUNT) Append(Why, TEXT("Vertex limit"));
		if (!A.bIs2DSpace && B.bIs2DSpace) Append(Why, TEXT("3D order barrier"));
		if (!A.BatchMeshGeometryArray.IsEmpty() && !B.BatchMeshGeometryArray.IsEmpty())
		{
			const auto& First = A.BatchMeshGeometryArray[0];
			const auto& Next = B.BatchMeshGeometryArray[0];
			if (First && Next)
			{
				if (!Next->bSupportDrawcallBatching) Append(Why, TEXT("Batching disabled on element"));
				if (First->bUseRectInstancing != Next->bUseRectInstancing) Append(Why, TEXT("Rect instancing"));
				if (First->RectAnimationGroup() != Next->RectAnimationGroup()) Append(Why, TEXT("Rect animation group"));
				if (A.BlendMode == B.BlendMode && DreamUIBlend::ReadsBackdrop(B.BlendMode) && A.BatchMeshTreeNode
					&& A.BatchMeshTreeNode->Overlap(DreamUIQuadTree::Rectangle(Next->BoundsMin2DInCanvasSpace, Next->BoundsMax2DInCanvasSpace)))
				{
					Append(Why, TEXT("Backdrop overlap"));
				}
			}
		}
		return Why.IsEmpty() ? FString(TEXT("No adjacent key conflict (order or search undetermined)")) : Why;
	}

	static void Bounds(const UDreamWidget& Widget, const FMatrix& WorldToCanvas, const FVector2D& TopLeft, FDreamUIProfileWidget& Row)
	{
		const FMatrix LocalToCanvas = Widget.GetWorldMatrix() * WorldToCanvas;
		FBox2D Box(ForceInit);
		for (double Y : {double(Widget.GetLocalSpaceLeft()), double(Widget.GetLocalSpaceRight())})
		{
			for (double Z : {double(Widget.GetLocalSpaceBottom()), double(Widget.GetLocalSpaceTop())})
			{
				const FVector4 Point = LocalToCanvas.TransformPosition(FVector(0, Y, Z));
				if (FMath::IsNearlyZero(Point.W)) return;
				const FVector2D Corner(Point.Y / Point.W - TopLeft.X, TopLeft.Y - Point.Z / Point.W);
				if (Corner.ContainsNaN()) return;
				Box += Corner;
			}
		}
		Row.Min = Box.Min;
		Row.Max = Box.Max;
	}

	static FString WidgetName(const UDreamWidget& Widget, bool& bTruncated)
	{
		return Widget.GetDisplayName().IsEmpty() ? Limited(Widget.GetName(), bTruncated, MaxNameChars)
			: Limited(Widget.GetDisplayName(), bTruncated, MaxNameChars);
	}

	struct FSnapshot
	{
		FPending& Pending;
		FDreamUIProfileFrame& Frame;
		TMap<UDreamWidget*, int32> Indices;
		FDisplayPaths Paths;
		TMap<const UDreamUIFontData_BaseObject*, FDreamUIFontMemoryInfo> Fonts;
		int32 Links = 0;

		explicit FSnapshot(FPending& InPending) : Pending(InPending), Frame(InPending.Frame) {}

		void AddWidget(UDreamWidget* Widget, int32 CanvasIndex)
		{
			Indices.Add(Widget, Frame.Widgets.Num());
			auto& Row = Frame.Widgets.AddDefaulted_GetRef();
			Row.Widget = Widget;
			Row.Name = WidgetName(*Widget, Frame.bTruncated);
			Row.Path = FDisplayPaths::Resolve(*Widget, Frame.bTruncated, &Paths);
			Row.CanvasIndex = CanvasIndex;
			Row.bVisible = Widget->GetRenderVisibleInHierarchy();
			if (const FSample* Sampled = Pending.Samples.Find(Widget))
			{
				Row.LayoutMs = Sampled->LayoutMs;
				Row.VisualMs = Sampled->VisualMs;
				Row.CpuMs = Row.LayoutMs + Row.VisualMs;
				Row.DirtyCount = Sampled->DirtyCount;
				Row.DirtySources = Limited(FString::Join(Sampled->DirtySources, TEXT(", ")), Frame.bTruncated);
				Row.PollSources = Limited(FString::Join(Sampled->PollSources, TEXT(", ")), Frame.bTruncated);
				Row.PollCount = Sampled->PollCount;
				Row.PollMs = Sampled->PollMs;
				const TCHAR* Names[] = { TEXT("Measure"), TEXT("Arrange"), TEXT("Refresh"), TEXT("Rebatch"), TEXT("Transform"), TEXT("Hierarchy") };
				for (int32 Bit = 0; Bit < UE_ARRAY_COUNT(Names); ++Bit)
				{
					if (Sampled->Reasons & (1u << Bit)) Append(Row.DirtyReasons, Names[Bit]);
				}
			}
		}

		void Link(FDreamUIProfileBatch& Batch, UDreamWidget* Widget, int32 Vertices, int32 Triangles)
		{
			if (Links >= MaxLinks)
			{
				Frame.bTruncated = true;
				return;
			}
			if (const int32* Index = Indices.Find(Widget))
			{
				++Links;
				Batch.WidgetIndices.Add(*Index);
				Frame.Widgets[*Index].Vertices += Vertices;
				Frame.Widgets[*Index].Triangles += Triangles;
			}
		}

		void AddBatch(int32 CanvasIndex, int32 DrawIndex, const TArray<FDreamUIDrawCall>& Draws)
		{
			const auto& Draw = Draws[DrawIndex];
			auto& Batch = Frame.Batches.AddDefaulted_GetRef();
			Batch.CanvasIndex = CanvasIndex;
			Batch.DrawIndex = DrawIndex;
			Batch.Type = DrawType(Draw.Type);
#if !UE_BUILD_SHIPPING
			using EStop = FDreamUIDrawCall::ESearchStop;
			switch (Draw.SearchStop)
			{
			case EStop::First: Batch.SearchStop = TEXT("First draw"); break;
			case EStop::Disabled: Batch.SearchStop = TEXT("Batching disabled"); break;
			case EStop::LastOnly: Batch.SearchStop = TEXT("3D or layer: last draw rejected"); break;
			case EStop::Depth: Batch.SearchStop = TEXT("3D order barrier"); break;
			case EStop::Overlap: Batch.SearchStop = TEXT("Overlapping incompatible draw"); break;
			case EStop::Backdrop: Batch.SearchStop = TEXT("Backdrop overlap"); break;
			case EStop::Floor: Batch.SearchStop = TEXT("Reached structural barrier"); break;
			case EStop::Exhausted: Batch.SearchStop = TEXT("No compatible draw"); break;
			default: break;
			}
#endif
			if (const auto* Font = Draw.Font.Get())
			{
				auto* Info = Fonts.Find(Font);
				if (!Info)
				{
					Info = &Fonts.Add(Font);
					Font->GetMemoryInfo(*Info);
				}
				Batch.FontAsset = Limited(Font->GetPathName(), Frame.bTruncated);
				Batch.FieldHits = Info->FieldHits;
				Batch.FieldMisses = Info->FieldMisses;
				Batch.BakedGlyphs = Info->BakedGlyphs;
				Batch.PendingGlyphs = Info->PendingGlyphs;
			}
			Batch.BreakReason = DrawIndex ? Explain(Draws[DrawIndex - 1], Draw) : FString(TEXT("First on canvas"));
			Batch.bHasSection = Draw.RenderSection.IsValid();
			Batch.Vertices = Draw.VerticesCount;
			Batch.Triangles = Draw.IndicesCount / 3;
			if (Draw.Type == EDreamUIDrawCallType::BatchMesh || Draw.Type == EDreamUIDrawCallType::DirectMesh)
			{
				Batch.Blend = StaticEnum<EDreamUIBlendMode>()->GetNameStringByValue(static_cast<int64>(Draw.BlendMode));
				Batch.Material = GetPathNameSafe(Draw.Material.Get());
				Batch.Texture = GetPathNameSafe(Draw.Texture.Get());
				Batch.FontTexture = GetPathNameSafe(Draw.FontTexture.Get());
				for (int32 Slot = 0; Slot < DreamUIClipLayout::TextureSlots; ++Slot)
				{
					if (UTexture* Mask = Draw.MaskTextures.Slots[Slot].Get())
					{
						Append(Batch.Masks, *FString::Printf(TEXT("%d=%s"), Slot, *Mask->GetPathName()));
					}
				}
			}
			if (Draw.RenderSection && (Draw.RenderSection->Type == EDreamUIRenderSectionType::Mesh
				|| Draw.RenderSection->Type == EDreamUIRenderSectionType::DirectMesh))
			{
				const auto* Section = static_cast<const FDreamUIRenderSection_Mesh*>(Draw.RenderSection.Get());
				if (Section->Type == EDreamUIRenderSectionType::DirectMesh)
				{
					Batch.Vertices = Section->ValidVerticesNum;
					Batch.Triangles = Section->ValidTriangleIndicesNum / 3;
				}
				// Keep an explicit material key, otherwise identify the resolved default or built-in path.
				if (Section->BuiltIn.bEnabled) Batch.Material = TEXT("DreamGUI built-in shader");
				else if (!Draw.Material.IsValid() && IsValid(Section->Material)) Batch.Material = Section->Material->GetPathName();
			}

			for (FString* Binding : {&Batch.Material, &Batch.Texture, &Batch.FontTexture, &Batch.Masks})
			{
				if (Binding->Len() > MaxPathChars) *Binding = Limited(*Binding, Frame.bTruncated);
			}
			auto& Canvas = Frame.Canvases[CanvasIndex];
			++Canvas.BatchCount;
			Canvas.Vertices += Batch.Vertices;
			Canvas.Triangles += Batch.Triangles;

			for (int32 Index = 0; Index < Draw.BatchMeshVisualArray.Num(); ++Index)
			{
				if (Links >= MaxLinks)
				{
					Frame.bTruncated = true;
					break;
				}
				const auto* Visual = Draw.BatchMeshVisualArray[Index].Get();
				if (Visual && Draw.BatchMeshGeometryArray.IsValidIndex(Index))
				{
					const auto& Geo = Draw.BatchMeshGeometryArray[Index];
					if (Geo) Link(Batch, Visual->GetWidget(), Geo->Vertices.Num(), Geo->Triangles.Num() / 3);
				}
			}
			if (auto* Visual = Draw.DirectMeshVisualObject.Get()) Link(Batch, Visual->GetWidget(), Batch.Vertices, Batch.Triangles);
			if (auto* Visual = Draw.PostProcessVisualObject.Get()) Link(Batch, Visual->GetWidget(), 0, 0);
			if (auto* Child = Draw.ChildCanvas.Get()) Link(Batch, Child->GetWidget(), 0, 0);
			if (auto* Visual = Draw.CompositeVisual.Get()) Link(Batch, Visual->GetWidget(), 0, 0);
		}

		void Collect(const UDreamUIManagerWorldSubsystem& Manager)
		{
			Frame.WorldName = Limited(Manager.GetWorld()->GetPathName(), Frame.bTruncated);
			TArray<UDreamCanvas*> Sources;
			for (const auto& WeakCanvas : Manager.GetAllCanvasArray())
			{
				UDreamCanvas* Canvas = WeakCanvas.Get();
				if (!Canvas || !IsValid(Canvas->GetWidget())) continue;
				if (Sources.Num() >= MaxCanvases)
				{
					Frame.bTruncated = true;
					break;
				}
				const int32 CanvasIndex = Sources.Add(Canvas);
				auto& Row = Frame.Canvases.AddDefaulted_GetRef();
				const UDreamWidget* Root = Canvas->GetWidget();
				Row.Name = WidgetName(*Root, Frame.bTruncated);
				Row.Path = FDisplayPaths::Resolve(*Root, Frame.bTruncated, &Paths);
				Row.ObjectPath = Canvas->GetPathName();
				if (Row.ObjectPath.Len() > MaxPathChars)
				{
					// The panel filters by object path. Preserve identity even when two suffixes coincide.
					const FString Id = FString::Printf(TEXT("[%u] "), Canvas->GetUniqueID());
					Row.ObjectPath = Id + Limited(Row.ObjectPath, Frame.bTruncated, MaxPathChars - Id.Len());
				}
				Row.Size = Root->GetSize();
				Row.UpdateMs = Pending.UpdateTimes.FindRef(Canvas);
				const EDreamRenderMode Mode = Canvas->GetActualRenderMode();
				Row.Mode = StaticEnum<EDreamRenderMode>()->GetNameStringByValue(static_cast<int64>(Mode));
				if (Mode == EDreamRenderMode::RenderTarget)
				{
					UDreamCanvas* Owner = Canvas->GetRootCanvas();
					if (Owner)
					{
						Row.bTargetRequested = Pending.RequestedTargets.Contains(Owner);
						if (const auto* Target = Owner->GetRenderTarget(); IsValid(Target))
						{
							Row.Target = Limited(Target->GetPathName(), Frame.bTruncated);
							Row.TargetSize = FIntPoint(Target->SizeX, Target->SizeY);
						}
					}
				}

				const FVector2D TopLeft(Root->GetLocalSpaceLeft(), Root->GetLocalSpaceTop());
				const FMatrix WorldToCanvas = Root->GetInverseWorldMatrix();
				for (UDreamWidget* Widget : Canvas->GetWidgetArray())
				{
					if (Frame.Widgets.Num() >= MaxWidgets)
					{
						Frame.bTruncated = true;
						break;
					}
					// A subcanvas root also sits in its parent's clip traversal.
					if (!IsValid(Widget) || Widget->GetRenderCanvas() != Canvas || Indices.Contains(Widget)) continue;
					AddWidget(Widget, CanvasIndex);
					Bounds(*Widget, WorldToCanvas, TopLeft, Frame.Widgets.Last());
					++Row.WidgetCount;
				}
			}

			// Retain measured widgets even when an update has just detached them.
			for (const auto& Pair : Pending.Samples)
			{
				if (auto* Widget = Pair.Key.Get(); Widget && !Indices.Contains(Widget))
				{
					if (Frame.Widgets.Num() >= MaxWidgets)
					{
						Frame.bTruncated = true;
						break;
					}
					AddWidget(Widget, INDEX_NONE);
				}
			}
			for (int32 Index = 0; Index < Frame.Hits.Num(); ++Index)
			{
				if (const int32* Found = Indices.Find(Pending.HitWidgets[Index].Get()))
				{
					auto& HitRow = Frame.Hits[Index];
					HitRow.WidgetIndex = *Found;
					HitRow.CanvasIndex = Frame.Widgets[*Found].CanvasIndex;
					++Frame.Widgets[*Found].HitCount;
				}
			}
			for (int32 Index = 0; Index < Frame.Events.Num(); ++Index)
			{
				if (const int32* Found = Indices.Find(Pending.EventWidgets[Index].Get()))
				{
					Frame.Events[Index].WidgetIndex = *Found;
					Frame.Events[Index].CanvasIndex = Frame.Widgets[*Found].CanvasIndex;
				}
			}
			// All indices are stable now, including connections from parent draws to child canvas roots.
			for (int32 Index = 0; Index < Sources.Num(); ++Index)
			{
				const auto& Draws = Sources[Index]->GetCurrentDrawCalls();
				for (int32 DrawIndex = 0; DrawIndex < Draws.Num(); ++DrawIndex)
				{
					if (Frame.Batches.Num() >= MaxBatches)
					{
						Frame.bTruncated = true;
						return;
					}
					AddBatch(Index, DrawIndex, Draws);
				}
			}
		}
	};

	// Arrays include unused capacity. Rows live in those arrays, so only add their dynamic allocations.
	static uint64 StorageBytes(const FDreamUIProfileFrame& Frame)
	{
		uint64 Bytes = sizeof(Frame) + Frame.WorldName.GetAllocatedSize() + Frame.Widgets.GetAllocatedSize()
			+ Frame.Canvases.GetAllocatedSize() + Frame.Batches.GetAllocatedSize() + Frame.Hits.GetAllocatedSize();
		for (const auto& Widget : Frame.Widgets)
		{
			Bytes += Widget.Name.GetAllocatedSize() + Widget.Path.GetAllocatedSize() + Widget.DirtyReasons.GetAllocatedSize();
			Bytes += Widget.DirtySources.GetAllocatedSize() + Widget.PollSources.GetAllocatedSize();
		}
		for (const auto& Canvas : Frame.Canvases)
		{
			Bytes += Canvas.Name.GetAllocatedSize() + Canvas.Path.GetAllocatedSize() + Canvas.ObjectPath.GetAllocatedSize()
				+ Canvas.Mode.GetAllocatedSize() + Canvas.Target.GetAllocatedSize();
		}
		for (const auto& Batch : Frame.Batches)
		{
			Bytes += Batch.FontAsset.GetAllocatedSize();
			Bytes += Batch.Type.GetAllocatedSize() + Batch.Material.GetAllocatedSize() + Batch.Texture.GetAllocatedSize()
				+ Batch.FontTexture.GetAllocatedSize() + Batch.Blend.GetAllocatedSize() + Batch.Masks.GetAllocatedSize()
				+ Batch.BreakReason.GetAllocatedSize() + Batch.SearchStop.GetAllocatedSize() + Batch.WidgetIndices.GetAllocatedSize();
		}
		for (const auto& HitRow : Frame.Hits) Bytes += HitRow.WidgetPath.GetAllocatedSize();
		Bytes += Frame.Events.GetAllocatedSize();
		for (const auto& Event : Frame.Events)
		{
			Bytes += Event.Stage.GetAllocatedSize() + Event.Event.GetAllocatedSize() + Event.Target.GetAllocatedSize()
				+ Event.Handler.GetAllocatedSize() + Event.Raycaster.GetAllocatedSize();
		}
		return Bytes;
	}

	static int32 Rows(const FDreamUIProfileFrame& Frame)
	{
		return Frame.Widgets.Num() + Frame.Canvases.Num() + Frame.Batches.Num() + Frame.Hits.Num() + Frame.Events.Num();
	}

	void Submit(UDreamUIManagerWorldSubsystem* Manager, double SubmitMs)
	{
		if (!Captures(Manager) || !Session.Pending.bTicked) return;
		const uint64 CaptureStart = FPlatformTime::Cycles64();
		FPending& Pending = Session.Pending;
		Pending.Frame.SubmitMs = SubmitMs;
		SampleProcess(&Pending.Frame.Process);
		Session.HistoryWorld = Manager->GetWorld();
		FSnapshot(Pending).Collect(*Manager);
		const bool bFreeze = Session.FreezeMs > 0.0 && Pending.Frame.DeltaMs >= Session.FreezeMs;
		Pending.Frame.StorageBytes = StorageBytes(Pending.Frame);
		if (Pending.Frame.StorageBytes > HistoryByteBudget)
		{
			// Keep the triggering frame's timings even if an unusual allocator or payload exceeds the
			// entire budget. Never silently publish broken indices into partially removed arrays.
			Pending.Frame.bTruncated = true;
			Pending.Frame.Widgets.Empty();
			Pending.Frame.Canvases.Empty();
			Pending.Frame.Batches.Empty();
			Pending.Frame.Hits.Empty();
			Pending.Frame.Events.Empty();
			Pending.Frame.StorageBytes = StorageBytes(Pending.Frame);
		}
		Session.HistoryBytes += Pending.Frame.StorageBytes;
		Session.HistoryRows += Rows(Pending.Frame);
		auto& History = Session.History;
		while (!History.IsEmpty() && (History.Num() >= Session.MaxFrames || Session.HistoryRows > HistoryRowBudget
			|| Session.HistoryBytes > HistoryByteBudget))
		{
			Session.HistoryBytes -= History[0]->StorageBytes;
			Session.HistoryRows -= Rows(*History[0]);
			History.RemoveAt(0, 1, EAllowShrinking::No);
		}
		auto Snapshot = MakeShared<FDreamUIProfileFrame>(MoveTemp(Pending.Frame));
		Pending = FPending();
		Snapshot->CaptureMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - CaptureStart);
		History.Add(MoveTemp(Snapshot));
		if (bFreeze)
		{
			Session.bFrozen = true;
			Recording = false;
		}
	}
}

uint64 FDreamUIProfiler::TraceInput(UWorld* World, int32 User, int32 Pointer, const TCHAR* Stage, const TCHAR* Event,
	UObject* Target, const UObject* Handler, const UObject* Raycaster)
{
	using namespace DreamUIProfile;
	if (!Active() || !World || World != Session.World.Get()) return 0;
	auto& Pending = Session.Pending;
	auto& Frame = Pending.Frame;
	if (Frame.Events.Num() >= MaxEvents)
	{
		Frame.bTruncated = true;
		return 0;
	}
	auto* Widget = IsValid(Target) ? Cast<UDreamWidget>(Target) : nullptr;
	Pending.EventWidgets.Add(Widget);
	auto& Row = Frame.Events.AddDefaulted_GetRef();
	Row.UserIndex = User;
	Row.PointerId = Pointer;
	Row.Stage = Limited(Stage, Frame.bTruncated, MaxNameChars);
	Row.Event = Limited(Event, Frame.bTruncated, MaxNameChars);
	if (Widget) Row.Target = FDisplayPaths::Resolve(*Widget, Frame.bTruncated);
	else if (IsValid(Target)) Row.Target = Limited(Target->GetPathName(), Frame.bTruncated);
	if (IsValid(Handler)) Row.Handler = Limited(Handler->GetPathName(), Frame.bTruncated);
	if (IsValid(Raycaster)) Row.Raycaster = Limited(Raycaster->GetPathName(), Frame.bTruncated);
	return ++LastInputTicket;
}

void FDreamUIProfiler::MarkConsumed(uint64 Ticket)
{
	using namespace DreamUIProfile;
	if (!Ticket || !Active()) return;
	auto& Events = Session.Pending.Frame.Events;
	const uint64 Age = LastInputTicket - Ticket;
	if (Age < static_cast<uint64>(Events.Num())) Events.Last(static_cast<int32>(Age)).Stage = TEXT("Consumed");
}

bool FDreamUIProfiler::Start(UWorld* World, int32 MaxFrames, double FreezeMs)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	check(IsInGameThread());
	if (!IsValid(World) || World->bIsTearingDown || !World->GetSubsystem<UDreamUIManagerWorldSubsystem>()) return false;
	Stop();
	Clear();
	DreamUIProfile::Session.World = World;
	++DreamUIProfile::Session.SessionId;
	DreamUIProfile::Session.MaxFrames = FMath::Clamp(MaxFrames, 1, 600);
	SetFreezeMs(FreezeMs);
	Resume();
	return true;
#endif
}

void FDreamUIProfiler::Stop()
{
	Pause();
	DreamUIProfile::Session.World.Reset();
	DreamUIProfile::Session.bFrozen = false;
}

void FDreamUIProfiler::Pause()
{
	check(IsInGameThread());
	DreamUIProfile::Recording = false;
	DreamUIProfile::Session.Pending = DreamUIProfile::FPending();
}

void FDreamUIProfiler::Resume()
{
	check(IsInGameThread());
	if (!GetWorld() || IsRecording()) return;
	DreamUIProfile::SampleProcess();
	DreamUIProfile::Session.bFrozen = false;
	DreamUIProfile::Recording = true;
}

void FDreamUIProfiler::Clear()
{
	check(IsInGameThread());
	auto& State = DreamUIProfile::Session;
	State.History.Reset();
	State.HistoryWorld.Reset();
	State.HistoryRows = 0;
	State.HistoryBytes = 0;
	State.Pending = DreamUIProfile::FPending();
	State.bFrozen = false;
	if (IsRecording()) DreamUIProfile::SampleProcess();
}

bool FDreamUIProfiler::IsRecording()
{
	return DreamUIProfile::Active() && GetWorld() != nullptr;
}

bool FDreamUIProfiler::IsPaused()
{
	return GetWorld() != nullptr && !IsRecording();
}

bool FDreamUIProfiler::IsFrozen()
{
	return IsPaused() && DreamUIProfile::Session.bFrozen;
}

UWorld* FDreamUIProfiler::GetWorld()
{
	check(IsInGameThread());
	return DreamUIProfile::Session.World.Get();
}

uint64 FDreamUIProfiler::GetSessionId()
{
	check(IsInGameThread());
	return DreamUIProfile::Session.SessionId;
}

void FDreamUIProfiler::SetFreezeMs(double FreezeMs)
{
	check(IsInGameThread());
	DreamUIProfile::Session.FreezeMs = FMath::IsFinite(FreezeMs) ? FMath::Max(FreezeMs, 0.0) : 0.0;
}

double FDreamUIProfiler::GetFreezeMs()
{
	check(IsInGameThread());
	return DreamUIProfile::Session.FreezeMs;
}

const TArray<TSharedPtr<const FDreamUIProfileFrame>>& FDreamUIProfiler::GetHistory()
{
	check(IsInGameThread());
	return DreamUIProfile::Session.History;
}

#if !UE_BUILD_SHIPPING
namespace DreamUIProfile
{
	static void Console(const TArray<FString>& Args, UWorld* World, FOutputDevice& Out)
	{
		using Profiler = FDreamUIProfiler;
		if (!IsInGameThread() || !IsValid(World))
		{
			Out.Log(TEXT("DreamGUI.Profile requires a live world on the game thread."));
			return;
		}
		UWorld* Attached = Profiler::GetWorld();
		if (Attached && Attached != World)
		{
			Out.Log(TEXT("DreamGUI.Profile is attached to another world."));
			return;
		}
		const FString Action = Args.IsEmpty() ? FString(TEXT("Status")) : Args[0];
		if (Action == TEXT("Start") && !Attached && Args.Num() <= 3)
		{
			int32 Frames = 120;
			double Threshold = 0;
			if ((Args.Num() >= 2 && (!Args[1].IsNumeric() || Args[1].Contains(TEXT(".")) || !LexTryParseString(Frames, *Args[1]) || Frames < 1 || Frames > 600))
				|| (Args.Num() >= 3 && (!Args[2].IsNumeric() || !LexTryParseString(Threshold, *Args[2]) || !FMath::IsFinite(Threshold) || Threshold < 0)))
			{
				Out.Log(TEXT("DreamGUI.Profile Start [frames 1-600] [freeze threshold in ms, zero disables]"));
				return;
			}
			if (!Profiler::Start(World, Frames, Threshold))
			{
				Out.Log(TEXT("DreamGUI.Profile could not start in this world."));
				return;
			}
		}
		else if (Action == TEXT("Export") && Args.Num() == 1)
		{
			FString Path;
			if (Session.HistoryWorld.Get() == World && Profiler::ExportJson(Path)) Out.Logf(TEXT("DreamGUI.Profile wrote %s"), *Path);
			else Out.Log(TEXT("DreamGUI.Profile could not export frames for this world."));
			return;
		}
		else if (Attached && Action == TEXT("Freeze") && Args.Num() == 2)
		{
			double Threshold = 0;
			if (!Args[1].IsNumeric() || !LexTryParseString(Threshold, *Args[1]) || !FMath::IsFinite(Threshold) || Threshold < 0)
			{
				Out.Log(TEXT("DreamGUI.Profile Freeze requires a nonnegative number of milliseconds."));
				return;
			}
			Profiler::SetFreezeMs(Threshold);
		}
		else if (Attached && Action == TEXT("Pause") && Args.Num() == 1) Profiler::Pause();
		else if (Attached && Action == TEXT("Resume") && Args.Num() == 1) Profiler::Resume();
		else if (Attached && Action == TEXT("Stop") && Args.Num() == 1) Profiler::Stop();
		else if (Action != TEXT("Status") || Args.Num() > 1)
		{
			Out.Log(TEXT("DreamGUI.Profile Start [frames] [freezeMs] while stopped, Freeze <ms> / Pause / Resume / Stop while attached, Export / Status."));
			return;
		}
		const TCHAR* State = Profiler::IsRecording() ? TEXT("recording") : Profiler::IsFrozen() ? TEXT("frozen")
			: Profiler::IsPaused() ? TEXT("paused") : TEXT("stopped");
		Out.Logf(TEXT("DreamGUI.Profile %s in %s, %d frames, freeze %.3f ms"), State, *World->GetPathName(),
			Session.HistoryWorld.Get() == World ? Session.History.Num() : 0, Profiler::GetWorld() == World ? Profiler::GetFreezeMs() : 0.0);
	}

	static FAutoConsoleCommandWithWorldArgsAndOutputDevice ProfileCommand(
		TEXT("DreamGUI.Profile"),
		TEXT("Capture this world's DreamGUI CPU frames. Start [frames] [freezeMs], Freeze <ms>, Pause, Resume, Stop, Export or Status."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Console));
}
#endif
