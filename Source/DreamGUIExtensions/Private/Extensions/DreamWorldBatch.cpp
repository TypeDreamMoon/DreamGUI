// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamWorldBatch.h"

#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIGeometry.h"
#include "Core/DreamUIMesh/DreamUIMeshComponent.h"
#include "Core/DreamUIWidgetRegistry.h"
#include "Engine/Texture2D.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Utils/DreamUIUtils.h"

namespace DreamWorldBatchLocal
{
	constexpr int32 ItemsPerSegment = 2048;
	constexpr int32 StaticBlockSize = 128;
	constexpr int32 DynamicBlockSize = 8;
	static_assert(ItemsPerSegment * 8 < LEXUI_MAX_VERTEX_COUNT);

	bool IsValidItem(const FDreamWorldBatchItem& Item)
	{
		return (Item.Shape == EDreamWorldBatchShape::Bar || Item.Shape == EDreamWorldBatchShape::Icon)
			&& Item.LocalTransform.IsValid() && Item.Size.X > 0.0 && Item.Size.Y > 0.0
			&& !Item.Size.ContainsNaN() && !Item.UVMin.ContainsNaN() && !Item.UVMax.ContainsNaN()
			&& FMath::IsFinite(Item.Progress);
	}

	bool SameItem(const FDreamWorldBatchItem& A, const FDreamWorldBatchItem& B)
	{
		return A.Shape == B.Shape && A.bStatic == B.bStatic && A.LocalTransform.Equals(B.LocalTransform, 0.0)
			&& A.Size == B.Size && A.Color == B.Color && A.TrackColor == B.TrackColor
			&& A.Progress == B.Progress && A.UVMin == B.UVMin && A.UVMax == B.UVMax;
	}
}

UDreamWorldBatch::UDreamWorldBatch(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRaycastTarget = false;
}

bool UDreamWorldBatch::SetItem(const FDreamWorldBatchItem& Item)
{
	if (!DreamWorldBatchLocal::IsValidItem(Item))
	{
		return false;
	}
	FDreamWorldBatchItem Value = Item;
	Value.Progress = FMath::Clamp(Value.Progress, 0.0f, 1.0f);
	if (const int32* Index = IndexById.Find(Value.Id))
	{
		FDreamWorldBatchItem& Existing = Items[*Index];
		if (!DreamWorldBatchLocal::SameItem(Existing, Value))
		{
			const bool bLayoutChanged = Value.Shape != Existing.Shape || Value.bStatic != Existing.bStatic;
			Stats.StaticItemCount += int32(Value.bStatic) - int32(Existing.bStatic);
			Existing = Value;
			MarkItemDirty(*Index, bLayoutChanged);
		}
	}
	else
	{
		const int32 Added = Items.Add(Value);
		IndexById.Add(Value.Id, Added);
		Stats.StaticItemCount += int32(Value.bStatic);
		ResizeSegments(Added);
	}
	return true;
}

int32 UDreamWorldBatch::SetItems(const TArray<FDreamWorldBatchItem>& InItems)
{
	int32 Accepted = 0;
	for (const FDreamWorldBatchItem& Item : InItems)
	{
		Accepted += SetItem(Item) ? 1 : 0;
	}
	return Accepted;
}

bool UDreamWorldBatch::GetItem(int32 Id, FDreamWorldBatchItem& OutItem) const
{
	const int32* Index = IndexById.Find(Id);
	if (Index == nullptr)
	{
		return false;
	}
	OutItem = Items[*Index];
	return true;
}

bool UDreamWorldBatch::SetProgress(int32 Id, float Progress)
{
	const int32* Index = IndexById.Find(Id);
	if (Index == nullptr || Items[*Index].Shape != EDreamWorldBatchShape::Bar || !FMath::IsFinite(Progress))
	{
		return false;
	}
	const float Clamped = FMath::Clamp(Progress, 0.0f, 1.0f);
	if (Items[*Index].Progress != Clamped)
	{
		Items[*Index].Progress = Clamped;
		MarkItemDirty(*Index, false);
	}
	return true;
}

bool UDreamWorldBatch::SetItemTransform(int32 Id, const FTransform& LocalTransform)
{
	const int32* Index = IndexById.Find(Id);
	if (Index == nullptr || !LocalTransform.IsValid())
	{
		return false;
	}
	if (!Items[*Index].LocalTransform.Equals(LocalTransform, 0.0))
	{
		Items[*Index].LocalTransform = LocalTransform;
		MarkItemDirty(*Index, false);
	}
	return true;
}

bool UDreamWorldBatch::RemoveItem(int32 Id)
{
	int32 Index;
	if (!IndexById.RemoveAndCopyValue(Id, Index))
	{
		return false;
	}
	Stats.StaticItemCount -= int32(Items[Index].bStatic);
	// The mesh is translucent. Preserve the order of survivors even when removing from the middle.
	Items.RemoveAt(Index, 1, EAllowShrinking::No);
	for (int32 Moved = Index; Moved < Items.Num(); ++Moved)
	{
		IndexById.FindChecked(Items[Moved].Id) = Moved;
	}
	ResizeSegments(Index);
	return true;
}

void UDreamWorldBatch::ClearItems()
{
	Items.Reset();
	IndexById.Reset();
	Stats.StaticItemCount = 0;
	ResizeSegments(0);
}

void UDreamWorldBatch::SetAtlas(UTexture2D* InAtlas, FVector2D InWhiteUV)
{
	if (InWhiteUV.ContainsNaN() || (Atlas == InAtlas && WhiteUV == InWhiteUV))
	{
		return;
	}
	Atlas = InAtlas;
	WhiteUV = InWhiteUV;
	bLocalVertexPositionChanged = true;
	if (UDreamWidget* Widget = GetWidget())
	{
		Widget->MarkCanvasUpdate(true);
	}
}

FDreamWorldBatchStats UDreamWorldBatch::GetBatchStats() const
{
	FDreamWorldBatchStats Result = Stats;
	Result.ItemCount = Items.Num();
	Result.SegmentCount = GetSegmentCount();
	return Result;
}

int32 UDreamWorldBatch::GetSegmentCount() const
{
	return FMath::DivideAndRoundUp(Items.Num(), DreamWorldBatchLocal::ItemsPerSegment);
}

bool UDreamWorldBatch::GetSegmentShading(int32 InSegment, FDreamUIDirectMeshShading& OutShading) const
{
	OutShading = FDreamUIDirectMeshShading();
	OutShading.Texture = IsValid(Atlas) ? Atlas.Get() : FDreamUIUtils::GetDefaultWhiteTexture();
	return true;
}

void UDreamWorldBatch::ResizeSegments(int32 FirstChanged)
{
	const int32 OldCount = Segments.Num();
	Segments.SetNum(GetSegmentCount(), EAllowShrinking::No);
	BlockByIndex.SetNumUninitialized(Items.Num(), EAllowShrinking::No);
	for (int32 Index = FirstChanged / DreamWorldBatchLocal::ItemsPerSegment; Index < Segments.Num(); ++Index)
	{
		Segments[Index].bLayoutDirty = true;
		Segments[Index].bDirty = true;
	}
	RequestRefresh(OldCount != Segments.Num());
}

void UDreamWorldBatch::RequestRefresh(bool bRebuild)
{
	// A new section count requires a new draw list. Also wake automatic render targets once per
	// frame of edits. World canvases already collect the direct mesh at submission.
	if (bRebuild || !bPendingRefresh)
	{
		if (UDreamWidget* Widget = GetWidget())
		{
			const UDreamCanvas* Canvas = Widget->GetRenderCanvas();
			if (bRebuild || (Canvas && Canvas->IsRenderToRenderTarget()))
			{
				Widget->MarkCanvasUpdate(bRebuild);
			}
		}
	}
	bPendingRefresh = true;
}

void UDreamWorldBatch::MarkItemDirty(int32 Index, bool bLayoutChanged)
{
	FSegment& Segment = Segments[Index / DreamWorldBatchLocal::ItemsPerSegment];
	Segment.bLayoutDirty |= bLayoutChanged;
	if (!Segment.bLayoutDirty)
	{
		Segment.Blocks[BlockByIndex[Index]].bDirty = true;
	}
	Segment.bDirty = true;
	RequestRefresh(false);
}

void UDreamWorldBatch::RebuildLayout(int32 SegmentIndex)
{
	using namespace DreamWorldBatchLocal;
	FSegment& Segment = Segments[SegmentIndex];
	Segment.Blocks.Reset();
	Segment.Sources.Reset();
	int32 First = SegmentIndex * ItemsPerSegment;
	const int32 End = FMath::Min(First + ItemsPerSegment, Items.Num());
	while (First < End)
	{
		const int32 BlockIndex = Segment.Blocks.AddDefaulted();
		FBlock& Block = Segment.Blocks[BlockIndex];
		Block.First = First;
		const bool bStatic = Items[First].bStatic;
		const int32 Limit = bStatic ? StaticBlockSize : DynamicBlockSize;
		while (First < End && Items[First].bStatic == bStatic && Block.Count < Limit)
		{
			BlockByIndex[First++] = BlockIndex;
			++Block.Count;
		}
	}
	Segment.Sources.SetNum(Segment.Blocks.Num());
	Segment.bLayoutDirty = false;
}

void UDreamWorldBatch::WriteBlock(FBlock& Block, const FMatrix& WidgetToCanvas, FColor Tint)
{
	// The other buffer can be used again once no section retains its snapshot, including pooled
	// sections on an old canvas. Mutating a retained snapshot would also hide the edit from PatchMeshSection.
	Swap(Block.Current, Block.Spare);
	if (!Block.Current.IsValid() || !Block.Current.IsUnique())
	{
		Block.Current = MakeShared<FDreamUIGeometry>();
	}
	FDreamUIGeometry& Geometry = *Block.Current;
	Geometry.Vertices.Reset(Block.Count * 8);
	Geometry.Triangles.Reset(Block.Count * 12);
	Block.Bounds.Init();
	const FLinearColor Multiplier = FLinearColor::FromSRGBColor(Tint);
	const float Record = static_cast<float>(GetWidgetPropertyDataStartPosition());
	for (int32 Index = Block.First; Index < Block.First + Block.Count; ++Index)
	{
		const FDreamWorldBatchItem& Item = Items[Index];
		const FMatrix ToCanvas = Item.LocalTransform.ToMatrixWithScale() * WidgetToCanvas;
		const FVector Centre = ToCanvas.GetOrigin();
		const FVector Right = ToCanvas.GetScaledAxis(EAxis::Y);
		const FVector Up = ToCanvas.GetScaledAxis(EAxis::Z);
		const FVector3f Normal = FVector3f(FVector::CrossProduct(Up, Right).GetSafeNormal());
		const FVector3f Tangent = FVector3f(Right.GetSafeNormal());
		const FVector HalfWidth = Right * (Item.Size.X * 0.5);
		const FVector HalfHeight = Up * (Item.Size.Y * 0.5);

		auto Quad = [&](float Fraction, FColor Base, const FVector2D& UVMin, const FVector2D& UVMax)
		{
			const FColor Tinted = Tint == FColor::White ? Base : (FLinearColor::FromSRGBColor(Base) * Multiplier).ToFColorSRGB();
			const FVector Left = Centre - HalfWidth;
			const FVector End = Left + HalfWidth * (2.0 * Fraction);
			const int32 Start = Geometry.Vertices.Num();
			auto Corner = [&](FVector Point, double U, double V)
			{
				FDreamUIMeshVertex& Vertex = Geometry.Vertices.Emplace_GetRef(FVector3f(Point), Tinted);
				Vertex.TangentX = Tangent;
				Vertex.TangentZ = Normal;
				Vertex.TangentZ.Vector.W = -127;
				Vertex.TextureCoordinate[0] = FVector2f(static_cast<float>(U), static_cast<float>(V));
				Vertex.TextureCoordinate[1].X = Record;
				Block.Bounds += FVector(Vertex.Position);
			};
			Corner(Left - HalfHeight, UVMin.X, UVMax.Y);
			Corner(End - HalfHeight, UVMax.X, UVMax.Y);
			Corner(Left + HalfHeight, UVMin.X, UVMin.Y);
			Corner(End + HalfHeight, UVMax.X, UVMin.Y);
			for (int32 Offset : { 0, 3, 2, 0, 1, 3 })
			{
				Geometry.Triangles.Add(static_cast<FDreamUIMeshIndex>(Start + Offset));
			}
		};

		if (Item.Shape == EDreamWorldBatchShape::Bar)
		{
			// Keep the fill's two triangles even at zero. Progress never changes the index buffer.
			Quad(1.0f, Item.TrackColor, WhiteUV, WhiteUV);
			Quad(Item.Progress, Item.Color, WhiteUV, WhiteUV);
		}
		else
		{
			Quad(1.0f, Item.Color, Item.UVMin, Item.UVMax);
		}
	}
	Stats.RebuiltItems += Block.Count;
	Block.bDirty = false;
}

void UDreamWorldBatch::WriteSection(FSegment& Segment, FDreamUIRenderSection_DirectMesh& Section, bool bTangents)
{
	FBox Bounds(ForceInit);
	int32 TotalVertices = 0;
	int32 TotalIndices = 0;
	int32 ChangedVertices = 0;
	for (int32 Index = 0; Index < Segment.Blocks.Num(); ++Index)
	{
		const FBlock& Block = Segment.Blocks[Index];
		Bounds += Block.Bounds;
		TotalVertices += Block.Current->Vertices.Num();
		TotalIndices += Block.Current->Triangles.Num();
		if (!Section.SourceGeometries.IsValidIndex(Index) || Section.SourceGeometries[Index] != Segment.Sources[Index])
		{
			ChangedVertices += Block.Current->Vertices.Num();
		}
	}

	// The mesh's patcher checks the source layout and index contents. It coalesces adjacent changed
	// blocks and queues their vertices alongside the canvas's other updates. Bounds here are world space.
	if (Mesh->PatchMeshSection(&Section, Segment.Sources))
	{
		Section.BoundingBox = Bounds.TransformBy(Mesh->GetComponentTransform());
		if (ChangedVertices > 0)
		{
			++Stats.SectionPatches;
			Stats.SubmittedVertices += ChangedVertices;
		}
		return;
	}

	// First draw, a different topology, or a mesh without an active render proxy.
	const bool bGrew = TotalVertices > Section.Vertices.Num() || TotalIndices > Section.TriangleIndices.Num();
	if (Section.Vertices.Num() < TotalVertices)
	{
		Section.Vertices.SetNumUninitialized(TotalVertices);
	}
	if (Section.TriangleIndices.Num() < TotalIndices)
	{
		Section.TriangleIndices.SetNumUninitialized(TotalIndices);
	}
	int32 VertexBase = 0;
	int32 IndexBase = 0;
	for (const FBlock& Block : Segment.Blocks)
	{
		const FDreamUIGeometry& Geometry = *Block.Current;
		FMemory::Memcpy(Section.Vertices.GetData() + VertexBase, Geometry.Vertices.GetData(),
			Geometry.Vertices.Num() * sizeof(FDreamUIMeshVertex));
		for (FDreamUIMeshIndex Index : Geometry.Triangles)
		{
			Section.TriangleIndices[IndexBase++] = static_cast<FDreamUIMeshIndex>(VertexBase + Index);
		}
		VertexBase += Geometry.Vertices.Num();
	}
	Section.ValidVerticesNum = TotalVertices;
	Section.ValidTriangleIndicesNum = TotalIndices;
	Section.SourceGeometries = Segment.Sources;
	Section.bSourceNormalAndTangent = bTangents;
	// The full upload takes its box from canvas space to world space itself.
	Section.BoundingBox = Bounds;
	Mesh->UpdateDirectMeshSectionGeometry(&Section, bGrew);
	++Stats.FullSectionWrites;
	Stats.SubmittedVertices += TotalVertices;
	Stats.SubmittedIndices += TotalIndices;
}

void UDreamWorldBatch::OnSupplyMeshSegment(TWeakObjectPtr<UDreamUIMeshComponent> InMesh,
	TWeakPtr<FDreamUIRenderSection_DirectMesh> InSection, int32 InSegment)
{
	Super::OnSupplyMeshSegment(InMesh, InSection, InSegment);
	if (Segments.IsValidIndex(InSegment))
	{
		// A section from a destroyed visual may have served a different direct mesh since its
		// snapshots were written. Only our own snapshots establish what its indices mean.
		if (const auto Section = InSection.Pin(); Section && Section->SourceGeometries != Segments[InSegment].Sources)
		{
			Section->SourceGeometries.Reset();
		}
		// Assembly resets the section bounds to the widget rect, including on a pooled section.
		Segments[InSegment].bDirty = true;
		bPendingRefresh = true;
	}
}

void UDreamWorldBatch::OnRenderCanvasChanged(UDreamCanvas* InOldCanvas, UDreamCanvas* InNewCanvas)
{
	Mesh.Reset();
	MeshSection.Reset();
	Super::OnRenderCanvasChanged(InOldCanvas, InNewCanvas);
}

bool UDreamWorldBatch::RefreshMeshSegments()
{
	const bool bRewriteAll = bLocalVertexPositionChanged || bTransformChanged || bColorChanged || bWidgetPropertyDataStartPositionChanged;
	if (!bPendingRefresh && !bRewriteAll && !bClipDataPositionChanged && !bWidgetPropertyDataFontMarkDirty)
	{
		return false;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_WorldBatchRefresh);
	const UDreamWidget* Widget = GetWidget();
	UDreamCanvas* Canvas = Widget != nullptr ? Widget->GetRenderCanvas() : nullptr;
	const UDreamWidget* Root = Canvas != nullptr ? Canvas->GetWidget() : nullptr;
	if (!Root || !Mesh.IsValid() || Segments.IsEmpty() || MeshSegments.Num() != Segments.Num())
	{
		// An older asynchronous draw list may still be in use. Keep edits pending until resupplied.
		return false;
	}
	UpdateWidgetPropertyRecord();
	const FMatrix WidgetToCanvas = Widget->GetWorldTransform().ToMatrixWithScale() * Root->GetWorldTransform().ToMatrixWithScale().Inverse();
	const FColor Tint = GetFinalColor();
	bool bMoved = false;
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		FSegment& Segment = Segments[Index];
		if (!Segment.bDirty && !bRewriteAll)
		{
			continue;
		}
		const TSharedPtr<FDreamUIRenderSection_DirectMesh> Section = GetMeshSegment(Index);
		if (!Section.IsValid())
		{
			return bMoved;
		}
		if (Segment.bLayoutDirty)
		{
			RebuildLayout(Index);
		}
		for (int32 BlockIndex = 0; BlockIndex < Segment.Blocks.Num(); ++BlockIndex)
		{
			FBlock& Block = Segment.Blocks[BlockIndex];
			if (Block.bDirty || bRewriteAll)
			{
				WriteBlock(Block, WidgetToCanvas, Tint);
				Segment.Sources[BlockIndex] = Block.Current;
			}
		}
		const FBox Before = Section->BoundingBox;
		WriteSection(Segment, *Section, Canvas->GetActualRequireNormalAndTangent());
		bMoved |= !(Section->BoundingBox == Before);
		Segment.bDirty = false;
	}
	bLocalVertexPositionChanged = false;
	bTransformChanged = false;
	bColorChanged = false;
	bWidgetPropertyDataStartPositionChanged = false;
	bPendingRefresh = false;
	return bMoved;
}

DECLARE_DREAM_GUI_VISUAL("WorldBatch", UDreamWorldBatch)
