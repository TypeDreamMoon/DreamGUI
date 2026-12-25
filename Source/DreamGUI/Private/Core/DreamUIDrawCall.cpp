// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "Core/DreamUIDrawCall.h"
#include "Core/DreamUIGeometry.h"
#include "Core/DreamUIRenderLayerTable.h"
#include "Core/Components/DreamVisualBatchMesh.h"
#include "Async/ParallelFor.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"

static TAutoConsoleVariable<int32> CVarDreamUIParallelGeometryRefreshMin(
	TEXT("r.DreamUI.ParallelGeometryRefreshMin"),
	1024,
	TEXT("Minimum distinct visuals in a draw call for parallel geometry snapshots. 0: collect serially."),
	ECVF_Default);

namespace DreamUIDrawCallLocal
{
	/**
	 * InGeometry's box, into InOutCombined when it is in no render layer and into its layer's entry of InOutLayerBounds when
	 * it is in one: its 2D bounds are the layer's then, which only the layer's row puts on the canvas.
	 */
	void AddGeometryBounds(const FDreamUIGeometry& InGeometry, FBox& InOutCombined, TArray<FDreamUIDrawCall::FLayerBounds>& InOutLayerBounds)
	{
		const FVector Min(0.1f, InGeometry.BoundsMin2DInCanvasSpace.X, InGeometry.BoundsMin2DInCanvasSpace.Y);
		const FVector Max(0.1f, InGeometry.BoundsMax2DInCanvasSpace.X, InGeometry.BoundsMax2DInCanvasSpace.Y);
		if (!InGeometry.IsInRenderLayer())
		{
			InOutCombined += Min;
			InOutCombined += Max;
			return;
		}
		if (InOutLayerBounds.Num() == 0 || InOutLayerBounds.Last().Row != InGeometry.RenderLayerRow)
		{
			InOutLayerBounds.AddDefaulted_GetRef().Row = InGeometry.RenderLayerRow;
		}
		InOutLayerBounds.Last().Bounds += Min;
		InOutLayerBounds.Last().Bounds += Max;
	}

	/**
	 * The room a draw call of render layer elements is boxed with beyond what its layers need now: an eighth of its largest
	 * side, and no less than a unit, all round. A layer turning about the middle of what it holds boxes the same every
	 * frame only on paper -- rounding moves the box a hair each frame, and a layer turning about a point off the middle of
	 * its elements carries their box round in a small circle -- and a box given out again each time is the section's and
	 * the mesh's, and a render command, every frame, for every such canvas.
	 */
	double GetLayerBoundsRoom(const FBox& InPlaced)
	{
		return FMath::Max(InPlaced.GetSize().GetMax() * 0.125, 1.0);
	}

	/**
	 * Whether InKept, the box a draw call was given before, still does for InPlaced, where its layers stand now: it holds
	 * it, and is not more than InPlaced with twice the room all round -- so a box that grew for a layer that has since
	 * shrunk or stopped is given back its size.
	 */
	bool StillHolds(const FBox& InKept, const FBox& InPlaced)
	{
		if (!InKept.IsValid || !InPlaced.IsValid || !InKept.IsInsideOrOn(InPlaced))
		{
			return false;
		}
		const FVector Slack = InKept.GetSize() - InPlaced.GetSize();
		return Slack.GetMax() <= 4.0 * GetLayerBoundsRoom(InPlaced);
	}
}

void FDreamUIDrawCall::PrepareParallelRefresh()
{
	// A visual owns its snapshot cache. A repeated element must never update that cache from two tasks.
	// The list is fixed from here to the next rebuild. TWeakObjectPtrSetKeyFuncs compares indices and serials.
	bDistinctRefreshTargets = false;
	const int32 Minimum = CVarDreamUIParallelGeometryRefreshMin.GetValueOnAnyThread();
	if (Minimum <= 0 || BatchMeshVisualArray.Num() < Minimum)
	{
		return;
	}
	using FTarget = TWeakObjectPtr<UDreamVisualBatchMesh>;
	TSet<FTarget, TWeakObjectPtrSetKeyFuncs<FTarget>> Seen;
	Seen.Reserve(BatchMeshVisualArray.Num());
	for (const FTarget& Target : BatchMeshVisualArray)
	{
		bool bAlreadySeen = false;
		Seen.Add(Target, &bAlreadySeen);
		if (bAlreadySeen)
		{
			return;
		}
	}
	bDistinctRefreshTargets = true;
}

bool FDreamUIDrawCall::CopyBatchMeshGeometry(bool bForSection, bool* OutBoundsChanged)
{
	/**
	 * This is the cheap refresh path: the draw-call layout is left alone and only the vertices are taken again, from
	 * each visual's copy of its geometry. A visual whose geometry did not change hands over the very copy this draw
	 * call holds, so a draw call none of whose visuals changed is left as it is and has nothing to upload -- it used
	 * to be copied and uploaded again with every other one whenever anything in the canvas changed.
	 *
	 * The destination was sized by ApplyBatchMeshGeometryToCombined from the copies the batch was built from, so two
	 * things are checked before anything is written: that each visual is still alive (a widget can be destroyed between
	 * the batch and this refresh) and that it still has the vertex count its slot was sized for. Either way the answer is
	 * to stop and leave the buffer as it is; a rebuild is what fixes it.
	 */
	const int32 CombinedVertexCount = CombinedBatchMeshGeometryVertices.Num();
	//the multi-geometry branch of ApplyBatchMeshGeometryToCombined leaves out anything with no
	//triangles, so a refresh that walked every geometry wrote each later one at the wrong offset
	const bool bSkipTrianglelessGeometry = BatchMeshGeometryArray.Num() != 1;
	TArray<TSharedPtr<const FDreamUIGeometry>, TInlineAllocator<16>> Latest;
	const int32 Num = BatchMeshGeometryArray.Num();
	if (BatchMeshVisualArray.Num() != Num)
	{
		return false;
	}
	const int32 Minimum = bDistinctRefreshTargets ? CVarDreamUIParallelGeometryRefreshMin.GetValueOnAnyThread() : 0;
	const bool bParallel = Minimum > 0 && Num >= Minimum && FApp::ShouldUseThreadingForPerformance();
	if (bParallel)
	{
		// TakeDrawCallBatchData drained the transform tasks. The submit waits here, so these unique visuals
		// have no other writers. Each task owns disjoint slots. Validation and publication stay in draw order.
		Latest.SetNum(Num);
		constexpr int32 ChunkSize = 256;
		ParallelFor(TEXT("DreamUI_CollectBatchGeometry"), FMath::DivideAndRoundUp(Num, ChunkSize), 1,
			[this, &Latest, Num](int32 Chunk)
			{
				const int32 First = Chunk * ChunkSize;
				const int32 End = FMath::Min(Num, First + ChunkSize);
				int32 Copies = 0;
				for (int32 Index = First; Index < End; ++Index)
				{
					if (UDreamVisualBatchMesh* Visual = BatchMeshVisualArray[Index].Get())
					{
						Latest[Index] = Visual->CollectBatchGeometry(Copies);
					}
				}
				if (Copies != 0)
				{
					DreamUIRenderStats::AddCount(DreamUIRenderStats::ECounter::GeometryCopies, Copies);
				}
			});
	}
	else
	{
		Latest.Reserve(Num);
	}
	bool bAnyChanged = false;
	bool bSameTriangles = true;
	bool bBoundsChanged = false;
	int32 PrevVertCount = 0;
	for (int geoIndex = 0; geoIndex < BatchMeshGeometryArray.Num(); geoIndex++)
	{
		const TSharedPtr<const FDreamUIGeometry>& Built = BatchMeshGeometryArray[geoIndex];
		if (!Built.IsValid())return false;
		if (!bParallel)
		{
			UDreamVisualBatchMesh* BatchMeshVisual = BatchMeshVisualArray[geoIndex].Get();
			if (BatchMeshVisual == nullptr)return false;
			Latest.Add(BatchMeshVisual->GetGeometryForBatching());
		}
		const TSharedPtr<const FDreamUIGeometry>& Now = Latest[geoIndex];
		if (!Now.IsValid())return false;
		// Kept in another space than it was batched in -- a render layer came or went -- which only the rebuild that asked
		// for it can put right.
		if (Now->RenderLayer != Built->RenderLayer || Now->RenderLayerRow != Built->RenderLayerRow)return false;
		//the slot is the size the batch was built with, so that -- not the live count -- is what the layout says; a
		//count that no longer matches means the layout itself is stale
		const int32 VertexCount = Built->Vertices.Num();
		const bool bInBuffer = !(bSkipTrianglelessGeometry && Built->Triangles.Num() <= 0);
		if (!ensureMsgf(Now->Vertices.Num() == VertexCount && (!bInBuffer || bCombinePending || PrevVertCount + VertexCount <= CombinedVertexCount)
			, TEXT("[FDreamUIDrawCall::CopyBatchMeshGeometry] Geometry changed since the draw-call was built (%d vertices now, %d then; %d + %d > %d), skipping the refresh; the draw-call rebuild will pick it up.")
			, Now->Vertices.Num(), VertexCount, PrevVertCount, VertexCount, CombinedVertexCount))
		{
			return false;
		}
		if (bInBuffer)
		{
			PrevVertCount += VertexCount;
		}
		if (Now != Built)
		{
			bAnyChanged = true;
			bSameTriangles &= Now->Triangles.Num() == Built->Triangles.Num()
				&& (Built->Triangles.IsEmpty() || FMemory::Memcmp(Now->Triangles.GetData(), Built->Triangles.GetData(),
					Built->Triangles.Num() * sizeof(FDreamUIMeshIndex)) == 0);
			bBoundsChanged |= Now->BoundsMin2DInCanvasSpace != Built->BoundsMin2DInCanvasSpace
				|| Now->BoundsMax2DInCanvasSpace != Built->BoundsMax2DInCanvasSpace;
		}
	}
	if (!bAnyChanged)
	{
		return false;
	}
	// The section takes vertices straight from these copies. Even a draw call combined on its first frame
	// can now defer combining to the fallback. Keep the original indices if the topology ever differed.
	if (!bSameTriangles)
	{
		CombineIfPending();
		bTrianglesAsBuilt = false;
		bBoundsChanged = true;
	}
	else if (bForSection && bTrianglesAsBuilt && !bCombinePending)
	{
		CombinedBatchMeshGeometryVertices.Empty();
		CombinedBatchMeshGeometryTriangles.Empty();
		bCombinePending = true;
	}
	if (OutBoundsChanged != nullptr)
	{
		*OutBoundsChanged = bBoundsChanged;
	}
	const bool bUpdateBounds = bForSection && bBoundsChanged;
	if (bUpdateBounds)
	{
		CombinedBounds.Init();
		LayerBounds.Reset();
	}
	// Only vertices go into the buffer; the indices stay as the batch laid them out. The section can stand for these
	// copies only while their triangles are the ones it holds.
	FDreamUIMeshVertex* CombinedVertexData = bCombinePending ? nullptr : CombinedBatchMeshGeometryVertices.GetData();
	PrevVertCount = 0;
	for (int geoIndex = 0; geoIndex < BatchMeshGeometryArray.Num(); geoIndex++)
	{
		const FDreamUIGeometry& Built = *BatchMeshGeometryArray[geoIndex];
		const FDreamUIGeometry& Now = *Latest[geoIndex];
		if (CombinedVertexData != nullptr && !(bSkipTrianglelessGeometry && Built.Triangles.Num() <= 0))
		{
			// A copy that did not change is in the buffer already, as the batch or an earlier refresh wrote it.
			if (Latest[geoIndex] != BatchMeshGeometryArray[geoIndex])
			{
				FMemory::Memcpy(CombinedVertexData + PrevVertCount, Now.Vertices.GetData(), Now.Vertices.Num() * sizeof(FDreamUIMeshVertex));
			}
			PrevVertCount += Now.Vertices.Num();
		}
		if (bUpdateBounds && !(bSkipTrianglelessGeometry && Now.Triangles.IsEmpty()))
		{
			DreamUIDrawCallLocal::AddGeometryBounds(Now, CombinedBounds, LayerBounds);
		}
		if (Latest[geoIndex] != BatchMeshGeometryArray[geoIndex])
		{
			BatchMeshGeometryArray[geoIndex] = MoveTemp(Latest[geoIndex]);
		}
	}
	if (bUpdateBounds)
	{
		CanvasBounds = CombinedBounds;
	}
	return true;
}

void FDreamUIDrawCall::CombineIfPending()
{
	if (bCombinePending)
	{
		bCombinePending = false;
		// Both section setup and a whole-section refresh may have placed these local boxes already.
		if (HasRenderLayerElements())
		{
			const FBox PlacedBounds = CanvasBounds;
			ApplyBatchMeshGeometryToCombined();
			CanvasBounds = PlacedBounds;
		}
		else
		{
			ApplyBatchMeshGeometryToCombined();
		}
	}
}

void FDreamUIDrawCall::ApplyBatchMeshBoundsToCombined()
{
	// What ApplyBatchMeshGeometryToCombined adds to the bounds, and nothing else: every geometry when there is one, else
	// only those with triangles.
	CombinedBounds.Init();
	LayerBounds.Reset();
	for (int geoIndex = 0; geoIndex < BatchMeshGeometryArray.Num(); geoIndex++)
	{
		const FDreamUIGeometry& uiGeo = *BatchMeshGeometryArray[geoIndex];
		if (BatchMeshGeometryArray.Num() != 1 && uiGeo.Triangles.Num() <= 0)continue;
		DreamUIDrawCallLocal::AddGeometryBounds(uiGeo, CombinedBounds, LayerBounds);
	}
	CanvasBounds = CombinedBounds;
}

void FDreamUIDrawCall::PlaceBounds(const UDreamUIRenderLayerTable* InTable, int32 InParallelMinRuns)
{
	FBox Placed = CombinedBounds;
	auto PlaceRange = [this, InTable](FBox& OutBox, int32 First, int32 End)
	{
		for (int32 Index = First; Index < End; ++Index)
		{
			const FLayerBounds& Entry = LayerBounds[Index];
			if (!Entry.Bounds.IsValid)
			{
				continue;
			}
			/**
			 * The sphere around the run's box, where the layer's row takes its centre, and as big as the layer's largest scale
			 * makes it: the box of that on the canvas. A layer turning about the middle of what it holds -- a button spinning
			 * about its pivot, as animations turn them -- boxes the same every frame, so the section's box, and the mesh's
			 * with it, are left as they are rather than sent again each frame. A little larger than the turned box itself,
			 * which only ever makes the mesh less likely to be culled. A table that is gone places nothing: the layer's
			 * elements are boxed where they would stand in no layer.
			 */
			const FMatrix LayerToCanvas(InTable != nullptr ? InTable->ReadRow(Entry.Row) : FMatrix44f::Identity);
			const FVector Center = LayerToCanvas.TransformPosition(Entry.Bounds.GetCenter());
			const double Radius = Entry.Bounds.GetExtent().Size() * LayerToCanvas.GetMaximumAxisScale();
			OutBox += FBox(Center - FVector(Radius), Center + FVector(Radius));
		}
	};
	if (InParallelMinRuns > 0 && LayerBounds.Num() >= InParallelMinRuns && FApp::ShouldUseThreadingForPerformance())
	{
		// The table's writers have finished. Each task unions its own runs before any slack is applied.
		constexpr int32 ChunkSize = 256;
		TArray<FBox, TInlineAllocator<32>> Boxes;
		Boxes.SetNum(FMath::DivideAndRoundUp(LayerBounds.Num(), ChunkSize));
		ParallelFor(TEXT("DreamUI_PlaceLayerBounds"), Boxes.Num(), 1, [this, &PlaceRange, &Boxes](int32 Chunk)
		{
			const int32 First = Chunk * ChunkSize;
			FBox Part(ForceInit);
			PlaceRange(Part, First, FMath::Min(First + ChunkSize, LayerBounds.Num()));
			Boxes[Chunk] = Part;
		});
		for (const FBox& Box : Boxes)
		{
			Placed += Box;
		}
	}
	else
	{
		PlaceRange(Placed, 0, LayerBounds.Num());
	}
	if (LayerBounds.Num() == 0)
	{
		CanvasBounds = Placed;
		return;
	}
	// A box given out before is kept while it still holds the layers where they stand: see GetLayerBoundsRoom.
	if (!DreamUIDrawCallLocal::StillHolds(CanvasBounds, Placed))
	{
		CanvasBounds = Placed.ExpandBy(DreamUIDrawCallLocal::GetLayerBoundsRoom(Placed));
	}
}

void FDreamUIDrawCall::ApplyBatchMeshGeometryToCombined()
{
	CombinedBatchMeshGeometryVertices.Reset();
	CombinedBatchMeshGeometryTriangles.Reset();
	CombinedBounds.Init();
	LayerBounds.Reset();
	
	if (BatchMeshGeometryArray.Num() == 1)
	{
		const FDreamUIGeometry& uiGeo = *BatchMeshGeometryArray[0];
		CombinedBatchMeshGeometryVertices.SetNumUninitialized(uiGeo.Vertices.Num());
		FMemory::Memcpy(CombinedBatchMeshGeometryVertices.GetData(), uiGeo.Vertices.GetData(), uiGeo.Vertices.Num() * sizeof(FDreamUIMeshVertex));
		CombinedBatchMeshGeometryTriangles.SetNumUninitialized(uiGeo.Triangles.Num());
		FMemory::Memcpy(CombinedBatchMeshGeometryTriangles.GetData(), uiGeo.Triangles.GetData(), uiGeo.Triangles.Num() * sizeof(FDreamUIMeshIndex));
		DreamUIDrawCallLocal::AddGeometryBounds(uiGeo, CombinedBounds, LayerBounds);
	}
	else
	{
		int prevVertexCount = 0;
		int triangleIndicesIndex = 0;
		CombinedBatchMeshGeometryVertices.Reserve(this->VerticesCount);
		CombinedBatchMeshGeometryTriangles.SetNumUninitialized(this->IndicesCount);
		auto CombinedTriangleData = CombinedBatchMeshGeometryTriangles.GetData();
		for (int geoIndex = 0; geoIndex < BatchMeshGeometryArray.Num(); geoIndex++)
		{
			const FDreamUIGeometry& uiGeo = *BatchMeshGeometryArray[geoIndex];
			int triangleCount = uiGeo.Triangles.Num();
			if (triangleCount <= 0)continue;
			
			CombinedBatchMeshGeometryVertices.AddUninitialized(uiGeo.Vertices.Num());
			FMemory::Memcpy(CombinedBatchMeshGeometryVertices.GetData() + prevVertexCount, uiGeo.Vertices.GetData(), uiGeo.Vertices.Num() * sizeof(FDreamUIMeshVertex));

			auto TriangleData = uiGeo.Triangles.GetData();
			for (int geomTriangleIndicesIndex = 0; geomTriangleIndicesIndex < triangleCount; geomTriangleIndicesIndex++)
			{
				//in int32 first, then narrowed once, on purpose: the operands promote differently in the
				//16-bit build (int) and the 32-bit one (uint32), and the guards that keep the result in
				//range are all written in int32 (LEXUI_MAX_VERTEX_COUNT, TArray::Num)
				const int32 triangleIndex = (int32)TriangleData[geomTriangleIndicesIndex] + prevVertexCount;
				checkSlow(triangleIndex >= 0 && triangleIndex < LEXUI_MAX_VERTEX_COUNT);
				CombinedTriangleData[triangleIndicesIndex++] = (FDreamUIMeshIndex)triangleIndex;
			}

			DreamUIDrawCallLocal::AddGeometryBounds(uiGeo, CombinedBounds, LayerBounds);
			
			prevVertexCount += uiGeo.Vertices.Num();
		}
	}
	CanvasBounds = CombinedBounds;
}

bool FDreamUIDrawCall::GeometryListsShareLayout(const TArray<TSharedPtr<const FDreamUIGeometry>>& A,
	const TArray<TSharedPtr<const FDreamUIGeometry>>& B, FSectionPatch* OutPatch)
{
	FSectionPatch Patch;
	if (A.Num() != B.Num() || A.Num() == 0)
	{
		return false;
	}
	for (int32 Index = 0; Index < A.Num(); ++Index)
	{
		const FDreamUIGeometry* GeometryA = A[Index].Get();
		const FDreamUIGeometry* GeometryB = B[Index].Get();
		if (GeometryA == nullptr || GeometryB == nullptr)
		{
			return false;
		}
		if (GeometryA != GeometryB && (GeometryA->Vertices.Num() != GeometryB->Vertices.Num()
			|| GeometryA->Triangles.Num() != GeometryB->Triangles.Num()
			|| (GeometryA->Triangles.Num() > 0
				&& FMemory::Memcmp(GeometryA->Triangles.GetData(), GeometryB->Triangles.GetData(), GeometryA->Triangles.Num() * sizeof(FDreamUIMeshIndex)) != 0)))
		{
			return false;
		}
		// Match ApplyBatchMeshGeometryToCombined: only a single geometry keeps vertices without triangles.
		if (OutPatch != nullptr && (A.Num() == 1 || !GeometryA->Triangles.IsEmpty()))
		{
			const int32 Count = GeometryA->Vertices.Num();
			// A different transform or box can still round to the exact same vertex stream, especially on
			// the canvas widget itself. The section will take the new metadata without a GPU upload.
			// Changing instance eligibility, clip ownership or an animation binding must
			// also replace the render-thread stream even when all four vertices match.
			if (GeometryA != GeometryB && Count > 0
				&& (FMemory::Memcmp(GeometryA->Vertices.GetData(), GeometryB->Vertices.GetData(),
						Count * sizeof(FDreamUIMeshVertex)) != 0
					|| ((GeometryA->bUseRectInstancing || GeometryB->bUseRectInstancing)
						&& !GeometryA->MatchesBatchLayout(*GeometryB))))
			{
				if (!Patch.Runs.IsEmpty() && Patch.Runs.Last().Key + Patch.Runs.Last().Value == Patch.SectionVertices)
				{
					Patch.Runs.Last().Value += Count;
				}
				else
				{
					Patch.Runs.Emplace(Patch.SectionVertices, Count);
				}
				Patch.ChangedVertices += Count;
			}
			Patch.SectionVertices += Count;
		}
	}
	if (OutPatch != nullptr)
	{
		*OutPatch = MoveTemp(Patch);
	}
	return true;
}

bool FDreamUIDrawCall::CanConsumeUIGeometryForBatchMesh(const FDreamUIGeometry& geo)const
{
	if (this->Type != EDreamUIDrawCallType::BatchMesh)return false;
	// Keep an explicit opt-in stream separate from ordinary UI sharing the same atlas (including labels).
	if (!BatchMeshGeometryArray.IsEmpty() && BatchMeshGeometryArray[0].IsValid()
		&& (BatchMeshGeometryArray[0]->bUseRectInstancing != geo.bUseRectInstancing
			|| BatchMeshGeometryArray[0]->RectAnimationGroup() != geo.RectAnimationGroup()))return false;
	// Whatever render layers its elements are in: each vertex is placed through its own layer's row, on the GPU.
	// Compared as the keys they are, never resolved: this runs on the batching thread, and == and != resolve both weak
	// pointers whenever they differ, reading the object array while a collection may be under way on the game thread. Two
	// pointers set to the same object that has gone are still the same key; one set to nothing is not.
	if (!this->Material.HasSameIndexAndSerialNumber(geo.Material))return false;
	//the blend state is chosen once for the whole draw-call, so elements that composite differently
	//cannot share one however identical everything else is
	if (this->BlendMode != geo.BlendMode)return false;
	//one texture per mask slot for the whole draw-call: an element reading another there cannot join it
	if (!this->MaskTextures.CanDraw(geo.MaskTextures))return false;
	if (geo.bIsFont)
	{
		if (!this->FontTexture.IsExplicitlyNull() && !this->FontTexture.HasSameIndexAndSerialNumber(geo.Texture))//draw-call also contains font but different of geo's
			return false;
	}
	else
	{
		if (!this->Texture.IsExplicitlyNull() && !this->Texture.HasSameIndexAndSerialNumber(geo.Texture))//draw-call also contains non-font but difference of geo's
			return false;
	}
	if (this->VerticesCount + geo.Vertices.Num() >= LEXUI_MAX_VERTEX_COUNT)return false;
	return true;
}

FDreamUIRectInstanceSectionPtr FDreamUIDrawCall::BuildRectInstances(const TArray<TSharedPtr<const FDreamUIGeometry>>& InGeometries)
{
	if (InGeometries.IsEmpty() || !InGeometries[0] || !InGeometries[0]->bUseRectInstancing)
	{
		return nullptr;
	}
	auto Section = MakeShared<FDreamUIRectInstanceSection, ESPMode::ThreadSafe>();
	if (InGeometries[0]->RectAnimation)
	{
		Section->Animation = InGeometries[0]->RectAnimation->State;
	}
	Section->Instances.Reserve(InGeometries.Num());
	constexpr FDreamUIMeshIndex Indices[] = { 0, 3, 2, 0, 1, 3 };
	for (const TSharedPtr<const FDreamUIGeometry>& Geo : InGeometries)
	{
		if (!Geo || !Geo->bUseRectInstancing || !Geo->Material.IsExplicitlyNull()
			|| Geo->RectAnimationGroup() != Section->Animation.Get()
			|| Geo->BlendMode != EDreamUIBlendMode::Alpha || Geo->bIsFont
			|| Geo->Vertices.Num() != 4 || Geo->Triangles.Num() != UE_ARRAY_COUNT(Indices)
			|| FMemory::Memcmp(Geo->Triangles.GetData(), Indices, sizeof(Indices)) != 0)
		{
			return nullptr;
		}
		const auto& V = Geo->Vertices;
		const FVector3f U = V[1].Position - V[0].Position;
		const FVector3f W = V[2].Position - V[0].Position;
		// An affine transform can round each corner independently. Do not turn a genuine deformation into a quad.
		const float Tolerance = FMath::Max(1.0f, V[0].Position.GetAbsMax() + U.GetAbsMax() + W.GetAbsMax()) * 1.e-6f;
		if (!V[3].Position.Equals(V[0].Position + U + W, Tolerance)
			|| V[0].TextureCoordinate[1].X < 0.0f || V[0].TextureCoordinate[3].X < 0.0f)
		{
			return nullptr;
		}
		for (int32 Corner = 1; Corner < 4; ++Corner)
		{
			if (V[Corner].Color != V[0].Color || V[Corner].TextureCoordinate[1].X != V[0].TextureCoordinate[1].X
				|| V[Corner].TextureCoordinate[3].X != V[0].TextureCoordinate[3].X)
			{
				return nullptr;
			}
		}
		auto Box = [&](int32 Channel, FVector4f& Out)
		{
			const FVector2f A = V[0].TextureCoordinate[Channel], B = V[3].TextureCoordinate[Channel];
			Out = FVector4f(A.X, A.Y, B.X, B.Y);
			return V[1].TextureCoordinate[Channel].Equals(FVector2f(B.X, A.Y), 1.e-6f)
				&& V[2].TextureCoordinate[Channel].Equals(FVector2f(A.X, B.Y), 1.e-6f);
		};
		FDreamUIRectInstance& Instance = Section->Instances.AddDefaulted_GetRef();
		if (!Box(0, Instance.RectUV) || !Box(2, Instance.SpriteUV))
		{
			return nullptr;
		}
		Instance.OriginAndRow = FVector4f(V[0].Position, V[0].TextureCoordinate[3].X);
		Instance.AxisUAndWidget = FVector4f(U, V[0].TextureCoordinate[1].X);
		Instance.AxisVAndLayer = FVector4f(W, static_cast<float>(Geo->RenderLayerRow));
		Instance.Color = V[0].Color;
		if (Geo->RectAnimation)
		{
			Instance.Motion = Geo->RectAnimation->Motion;
			Instance.Position = Geo->RectAnimation->Position;
		}
		Section->bCanMerge &= !Geo->bRectHasClip && !Geo->IsInRenderLayer() && Geo->RenderLayerRow == 0
			&& Geo->MaskTextures.IsSameAs(FDreamUIMaskTextures());
	}
	return Section;
}
