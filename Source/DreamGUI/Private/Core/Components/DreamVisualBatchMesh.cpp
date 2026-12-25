// Copyright 2019-Present LexLiu. All Rights Reserved.
// Modified by TypeDreamMoon.

#include "Core/Components/DreamVisualBatchMesh.h"
#include "Core/DreamUIEdgeAntiAliasing.h"
#include "Core/DreamUISettings.h"
#include "Core/DreamUIDetailTrace.h"
#include "DreamGUI.h"
#include "Core/Components/DreamCanvas.h"
#include "Utils/DreamUIUtils.h"
#include "DreamGUI/Public/MeshModifier/DreamMeshModifierBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Core/DreamUIDrawCall.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIClipData.h"
#include "Event/DreamPointerEventData.h"
#include "HAL/IConsoleManager.h"
#include "Core/Text/DreamTextPaint.h"
#include "Materials/MaterialInterface.h"
#include <atomic>

DECLARE_CYCLE_STAT(TEXT("DreamVisualBatchMesh UpdateGeometry"), STAT_DreamUpdateGeometry, STATGROUP_DreamGUI);
DECLARE_CYCLE_STAT(TEXT("DreamVisualBatchMesh TransformVertices"), STAT_TransformVertices, STATGROUP_DreamGUI);
DECLARE_CYCLE_STAT(TEXT("DreamVisualBatchMesh BeforeUpdateGeometry"), STAT_BeforeUpdateGeometry, STATGROUP_DreamGUI);

static TAutoConsoleVariable<int32> CVarDreamUIAsyncVertexTransformMinVertices(
	TEXT("r.DreamUI.AsyncVertexTransformMinVertices"),
	256,
	TEXT("A geometry with at least this many vertices has them transformed on a worker; a smaller one, here. Handing a task ")
	TEXT("over and waiting for it costs more than transforming a button's few dozen vertices. 0: every geometry on a worker."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarDreamUIRecycleGeometrySnapshots(
	TEXT("r.DreamUI.RecycleGeometrySnapshots"),
	1,
	TEXT("1: reuse storage from a released small geometry snapshot on the next change. 0: allocate a fresh copy each time."),
	ECVF_Default);

/**
 * One spare per changing visual. A draw call, the prepare cache or a section may keep a snapshot for many
 * frames. Its last reader can release it on any thread, even after the visual has gone. The shared pointer's
 * deleter gives us the storage only then, so old weak pointers also expire before storage can be reused.
 */
struct FDreamUIRetiredGeometry
{
	std::atomic<FDreamUIGeometry*> Spare{ nullptr };

	~FDreamUIRetiredGeometry()
	{
		delete Spare.load();
	}

	static TSharedPtr<FDreamUIGeometry> Acquire(const TSharedPtr<FDreamUIRetiredGeometry>& Slot)
	{
		FDreamUIGeometry* Storage = Slot->Spare.exchange(nullptr);
		if (Storage == nullptr)
		{
			Storage = new FDreamUIGeometry;
		}
		return TSharedPtr<FDreamUIGeometry>(Storage, [Slot](FDreamUIGeometry* Released)
		{
			delete Slot->Spare.exchange(Released);
		});
	}
};

namespace DreamVisualBatchMeshLocal
{
	/**
	 * Whether two pixel sizes an outline was and would be anti-aliased with are the same strip: within a twentieth, so a
	 * scale animation re-makes the strip now and then rather than on every frame, and 0 (no strip) only matches 0.
	 */
	bool IsSameEdgePixel(const float InA, const float InB)
	{
		if (InA <= 0.0f || InB <= 0.0f)
		{
			return InA <= 0.0f && InB <= 0.0f;
		}
		return FMath::Abs(InA - InB) <= 0.05f * FMath::Max(InA, InB);
	}

	/**
	 * Say once per material when an override material does not shade through MF_DreamUI_Shade: clipping, clip masks, mask
	 * transitions and the opacity of a group reach a draw only through that function, and a material without it draws its
	 * whole quad through all of them with nothing anywhere saying why. Its marker parameter answers in a cooked game too.
	 */
	void WarnIfNotShadedOnce(const UMaterialInterface* InMaterial, const UDreamWidget* InWidget)
	{
		float Marker = 0.0f;
		if (InMaterial == nullptr
			|| (InMaterial->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(DreamUIShadeMaterial::ShadeMarkerParameter), Marker) && Marker > 0.5f))
		{
			return;
		}
		static TSet<TObjectKey<UMaterialInterface>> Warned;
		bool bAlreadyWarned = false;
		Warned.Add(TObjectKey<UMaterialInterface>(InMaterial), &bAlreadyWarned);
		if (!bAlreadyWarned)
		{
			UE_LOG(DreamGUI, Warning, TEXT("Material %s, drawing '%s', does not shade through MF_DreamUI_Shade, so DreamGUI's clipping, clip masks, mask transitions and group opacity do not reach what it draws. Build it on MF_DreamUI_Shade (use its alpha as the opacity) to have them. Said once for each material."),
				*GetPathNameSafe(InMaterial), InWidget != nullptr ? *InWidget->GetDisplayName() : TEXT("a visual"));
		}
	}
}

UDreamVisualBatchMesh::UDreamVisualBatchMesh(const FObjectInitializer& ObjectInitializer) :Super(ObjectInitializer)
{
	VisualType = EDreamVisualType::BatchMesh;
	UIGeometry = TSharedPtr<FDreamUIGeometry>(new FDreamUIGeometry);

	bLocalVertexPositionChanged = true;
	bUVChanged = true;
	bTriangleChanged = true;
	bTextureChanged = true;
	bMaterialChanged = true;
	// Raised, not cleared: the run order (component index, mesh-duplicating modifiers last) has to
	// hold on the FIRST geometry build whichever way the list got filled -- modifiers registering
	// with the widget, a modifier moving here from a visual that was swapped out, or one added at
	// runtime. Each of those marks the order dirty on its own, and starting clean made that a
	// property of every one of them remembering to; starting dirty makes it a property of the list.
	bMeshModifierOrderChanged = true;
}

void UDreamVisualBatchMesh::BeginPlay()
{
	Super::BeginPlay();

	bLocalVertexPositionChanged = true;
	bUVChanged = true;
	bTriangleChanged = true;
}
void UDreamVisualBatchMesh::EndPlay()
{
	Super::EndPlay();
}

#if WITH_EDITOR
void UDreamVisualBatchMesh::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (auto Property = PropertyChangedEvent.Property)
	{

	}
}
#endif

void UDreamVisualBatchMesh::OnDimensionChanged(bool InPivotChange, bool InWidthChange, bool InHeightChange)
{
    Super::OnDimensionChanged(InPivotChange, InWidthChange, InHeightChange);
	if (InPivotChange || InWidthChange || InHeightChange)
    {
        MarkVertexPositionDirty();
    }
}

void UDreamVisualBatchMesh::MarkVerticesDirty()
{
	bTriangleChanged = true;
	bLocalVertexPositionChanged = true;
	bUVChanged = true;
	bColorChanged = true;
	GetWidget()->MarkCanvasUpdate(true);
}

UDreamMeshModifierBase* UDreamVisualBatchMesh::AddMeshModifier(TSubclassOf<UDreamMeshModifierBase> ModifierClass)
{
	UClass* Class = ModifierClass.Get();
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated))
	{
		return nullptr;
	}

	UDreamWidget* Widget = GetWidget();
	return IsValid(Widget)
		? Cast<UDreamMeshModifierBase>(Widget->AddComponent(ModifierClass))
		: nullptr;
}

void UDreamVisualBatchMesh::MarkVerticesDirty(bool InTriangleDirty, bool InVertexPositionDirty, bool InVertexUVDirty, bool InVertexColorDirty)
{
	bTriangleChanged = bTriangleChanged || InTriangleDirty;
	bLocalVertexPositionChanged = bLocalVertexPositionChanged || InVertexPositionDirty;
	bUVChanged = bUVChanged || InVertexUVDirty;
	bColorChanged = bColorChanged || InVertexColorDirty;
	GetWidget()->MarkCanvasUpdate(bLocalVertexPositionChanged);
}

void UDreamVisualBatchMesh::MarkVertexPositionDirty()
{
	MarkVerticesDirty(false, true, false, false);
}
void UDreamVisualBatchMesh::MarkVertexUVDirty()
{
	MarkVerticesDirty(false, false, true, false);
}

void UDreamVisualBatchMesh::MarkCanvasUpdate()
{
	GetWidget()->MarkCanvasUpdate(false);
}

void UDreamVisualBatchMesh::MarkTextureDirty()
{
	bTextureChanged = true;
	GetWidget()->MarkCanvasUpdate(true);
}
void UDreamVisualBatchMesh::MarkMaterialDirty()
{
	bMaterialChanged = true;
	GetWidget()->MarkCanvasUpdate(true);
}

void UDreamVisualBatchMesh::MarkAllDirty()
{
	bLocalVertexPositionChanged = true;
	bUVChanged = true;
	bTriangleChanged = true;
	bTextureChanged = true;
	bMaterialChanged = true;
	Super::MarkAllDirty();
}

void UDreamVisualBatchMesh::GeometryModifierWillChangeVertexData(bool& OutTriangleIndices, bool& OutVertexPosition, bool& OutUV, bool& OutColor)
{
	for (auto& ModifierComp : MeshModifierArray)
	{
		if (ModifierComp.IsValid() && ModifierComp->GetEnable())
		{
			bool TempTriangleIndices = false, TempVertexPosition = false, TempUV = false, TempColor = false;
			ModifierComp->ModifierWillChangeVertexData(TempTriangleIndices, TempVertexPosition, TempUV, TempColor);
			if (TempTriangleIndices)OutTriangleIndices = true;
			if (TempVertexPosition)OutVertexPosition = true;
			if (TempUV)OutUV = true;
			if (TempColor)OutColor = true;
		}
	}
}

void UDreamVisualBatchMesh::ApplyGeometryModifier(bool triangleChanged, bool uvChanged, bool colorChanged, bool vertexPositionChanged)
{
	if (bMeshModifierOrderChanged)
	{
		bMeshModifierOrderChanged = false;
		// The consume loop below tolerates stale entries, so the comparator must too — dereferencing a
		// stale weak pointer is a null-this call. Stale entries sort to the end, valid ones keep a
		// strict weak ordering on component index.
		MeshModifierArray.StableSort([](const TWeakObjectPtr<UDreamMeshModifierBase>& A, const TWeakObjectPtr<UDreamMeshModifierBase>& B) {
			const bool bAValid = A.IsValid();
			if (bAValid != B.IsValid())
			{
				return bAValid;
			}
			if (!bAValid)
			{
				return false;
			}
			// A modifier that appends whole copies of the mesh (outline, shadow) copies whatever the
			// modifiers before it produced, and its copies lie outside every char vertex range a text
			// animation addresses. Running those last makes the result independent of which component
			// was added first, instead of an outline that silently stops following an animated
			// character when the two components happen to be in the other order. The same holds one
			// stage earlier: a deform cuts the mesh finer, and what reads characters by their ranges
			// has to have run before it.
			const EDreamMeshModifierStage AStage = A->GetStage();
			const EDreamMeshModifierStage BStage = B->GetStage();
			if (AStage != BStage)
			{
				return AStage < BStage;
			}
			return A->GetComponentIndexInWidget() < B->GetComponentIndexInWidget();
		});
	}
	for (auto& ModifierComp : MeshModifierArray)
	{
		if (ModifierComp.IsValid() && ModifierComp->GetEnable())
		{
			ModifierComp->ModifyUIGeometry(*(UIGeometry.Get()), triangleChanged, uvChanged, colorChanged, vertexPositionChanged);
		}
	}
}


void UDreamVisualBatchMesh::OnRenderCanvasChanged(UDreamCanvas* InOldCanvas, UDreamCanvas* InNewCanvas)
{
	Super::OnRenderCanvasChanged(InOldCanvas, InNewCanvas);
}

void UDreamVisualBatchMesh::UpdateGeometry()
{
	auto Widget = this->GetWidget();
	auto Canvas = Widget != nullptr ? Widget->GetRenderCanvas() : nullptr;
	if (!ensureMsgf(Canvas != nullptr, TEXT("%s: asked for geometry with no widget or no canvas to draw in."), *GetPathName()))
	{
		return;
	}

	{
		SCOPE_CYCLE_COUNTER(STAT_BeforeUpdateGeometry)
		OnBeforeCreateOrUpdateGeometry();
		if (bTextureChanged)
		{
			bTextureChanged = false;
			UIGeometry->Texture = GetTextureToCreateGeometry();
		}
		if (bMaterialChanged)
		{
			bMaterialChanged = false;
			UIGeometry->Material = MaterialOverride != nullptr ? MaterialOverride.Get() : GetMaterialToCreateGeometry();
			if (MaterialOverride != nullptr)
			{
				DreamVisualBatchMeshLocal::WarnIfNotShadedOnce(MaterialOverride, Widget);
			}
		}
		//cheap, and unconditional so that it cannot go stale: the geometry is what the batcher sees,
		//and the blend mode is part of a draw-call's identity there
		UIGeometry->BlendMode = BlendMode;
		//the same for the mask textures the clips around read, which a draw-call binds
		if (TSharedPtr<FDreamUIClipData> Clip = Widget->GetClipData().Pin())
		{
			Clip->GetMaskTextures(UIGeometry->MaskTextures);
		}
		else
		{
			UIGeometry->MaskTextures = FDreamUIMaskTextures();
		}
	}
	
	//when use pixel-perfect, the pixel-perfect calculation will take consider transform matrix, so we need to recalculate geometry if pixel-perfect & bTransformChanged
	//asked only after a move: the snapping setting is looked up through the parents, and every element that did not move
	//paid for that walk on every update of its canvas. An element that places its own quads on the device pixel grid -- a
	//text drawing small-text coverage glyphs -- says whether this move needs the same repaint (GetRepaintsOnTransformChange).
	const bool pixelPerfectAffectTransform = bTransformChanged
		&& ((this->GetShouldAffectByPixelSnapping() && Widget->GetPixelSnappingInHierarchy()) || GetRepaintsOnTransformChange());
	// The outline's strip is a pixel wide in local units, so a pixel of another size -- the element or its canvas scaled, the
	// viewport resized, the setting switched -- re-makes it. And while there is a strip, every update makes the vertices
	// afresh: the strip moved the outline's vertices and rewrote their texture coordinates and colours, which an update of
	// only some of them would otherwise take as their starting point and move again.
	const float EdgeAntiAliasingPixel = GetEdgeAntiAliasingPixel();
	if (!DreamVisualBatchMeshLocal::IsSameEdgePixel(EdgeAntiAliasingPixel, BuiltEdgeAntiAliasingPixel))
	{
		bLocalVertexPositionChanged = true;
		bUVChanged = true;
		bColorChanged = true;
	}
	if (bColorChanged && !bTriangleChanged && !bLocalVertexPositionChanged && !bUVChanged && !pixelPerfectAffectTransform
		&& MeshModifierArray.IsEmpty() && EdgeAntiAliasingPixel <= 0.0f && BuiltEdgeAntiAliasingPixel <= 0.0f
		&& TryUpdateVertexTint(*UIGeometry))
	{
		// Transform, property and clip changes still run below, even on a frame that only tinted local vertices.
		bColorChanged = false;
	}
	if (GetAnythingDirty() || pixelPerfectAffectTransform)
	{
		SCOPE_CYCLE_COUNTER(STAT_DreamUpdateGeometry);
		DREAMUI_DETAIL_SCOPE(DreamUI_OnUpdateGeometry);
		if (EdgeAntiAliasingPixel > 0.0f || BuiltEdgeAntiAliasingPixel > 0.0f)
		{
			bLocalVertexPositionChanged = true;
			bUVChanged = true;
			bColorChanged = true;
		}
		UIGeometry->Clear();
		//check if GeometryModifier will affect vertex data, if so we need to update these data in OnUpdateGeometry
		{
			bool TempTriangleIndices = false, TempVertexPosition = false, TempUV = false, TempColor = false;
			GeometryModifierWillChangeVertexData(TempTriangleIndices, TempVertexPosition, TempUV, TempColor);
			if (TempTriangleIndices)bTriangleChanged = true;
			if (TempVertexPosition)bLocalVertexPositionChanged = true;
			if (TempUV)bUVChanged = true;
			if (TempColor)bColorChanged = true;
		}
		OnUpdateGeometry(*(UIGeometry.Get()), bTriangleChanged, bLocalVertexPositionChanged || pixelPerfectAffectTransform, bUVChanged, bColorChanged);
		ApplyGeometryModifier(bTriangleChanged, bUVChanged, bColorChanged, bLocalVertexPositionChanged);
		// Last, over what the modifiers made: the outline is that of the mesh as it is drawn.
		const bool bEdgeStrips = EdgeAntiAliasingPixel > 0.0f
			&& DreamUIEdgeAntiAliasing::Apply(*UIGeometry, EdgeAntiAliasingPixel).bApplied;
		// The pixel it was tried with, strips or none: a mesh that cannot take them (not flat) is not tried again each update.
		BuiltEdgeAntiAliasingPixel = EdgeAntiAliasingPixel;
		// The strips' vertices are copies, so they carry the record position the copied ones had; but their number moves
		// with the outline, and a moved vertex count is what a triangle change means here.
		if (bTriangleChanged || bEdgeStrips)//triangle change mostly means vertex count change, so we need to fill widget property
		{
			bWidgetPropertyDataStartPositionChanged = true;
		}
	}
	if (bWidgetPropertyDataStartPositionChanged)
	{
		bWidgetPropertyDataStartPositionChanged = false;
		UpdateGeometryWidgetPropertyData(UIGeometry->Vertices, UIGeometry->Vertices.Num(), this->WidgetPropertyDataStartPosition);
	}
	if (bWidgetPropertyDataFontMarkDirty)
	{
		bWidgetPropertyDataFontMarkDirty = false;
		FillWidgetPropertyDataForMaterial_InitialMark(Canvas->GetWidgetPropertyDataAsTexture(), GetFontMark_WidgetPropertyDataForMaterial());
		FillWidgetPropertyDataForMaterial_Extra(Canvas->GetWidgetPropertyDataAsTexture());
		// The row its vertices are kept in now; a transform below that puts them in another writes that one after.
		FillWidgetPropertyDataForMaterial_RenderLayerRow(Canvas->GetWidgetPropertyDataAsTexture(), UIGeometry->RenderLayerRow);
	}
	if (bClipDataPositionChanged)
	{
		bClipDataPositionChanged = false;
		/** Only update the clip data position coordinate. */
		FillWidgetPropertyDataForMaterial_ClipDataCoordinate(Canvas->GetWidgetPropertyDataAsTexture());
	}
	if (bLocalVertexPositionChanged || bTransformChanged || pixelPerfectAffectTransform)
	{
		{
			SCOPE_CYCLE_COUNTER(STAT_TransformVertices)
			DREAMUI_DETAIL_SCOPE(DreamUI_TransformVertices);
#if 1
			check(!UIGeometry->bIsCalculating);//this should not happen
			UIGeometry->bIsCalculating = true;
			/**
			 * Everything the transform needs off a UObject is read here, on the game thread, exactly as
			 * the draw-call batching worker was taught to do: the task below used to capture Canvas and
			 * this as bare pointers and call GetWorldTransform / GetGeometryBoundsInLocalSpace /
			 * GetActualRequireNormalAndTangent on them from a worker thread, which races with garbage
			 * collection and with the game thread's own writes.
			 *
			 * CalculateLocalBounds stays on the game thread for the same reason: it writes the visual's
			 * LocalMinPoint3D/LocalMaxPoint3D, which hit testing and layout read from the game thread,
			 * and MakeTransformVerticesParams needs its result.
			 *
			 * The geometry travels as a shared pointer so it outlives this visual if the visual is
			 * destroyed while the task is in flight.
			 */
			CalculateLocalBounds();
			FDreamUIGeometry::FTransformVerticesParams Params = FDreamUIGeometry::MakeTransformVerticesParams(Canvas, this);
			// Which row of the render layer table the vertices are placed on the canvas through, 0 for none: the record
			// says it to the vertex shaders (DreamUIRenderLayer.ush), in the same frame as the vertices change space.
			FillWidgetPropertyDataForMaterial_RenderLayerRow(Canvas->GetWidgetPropertyDataAsTexture(), Params.RenderLayerRow);
			auto Transform = [Params = MoveTemp(Params), Geometry = this->UIGeometry]()
			{
				DREAMUI_DETAIL_SCOPE(DreamUI_TransformVerticesTask);
				FDreamUIGeometry::TransformVertices(Params, Geometry.Get());
				Geometry->bIsCalculating = false;
			};
			if (UIGeometry->Vertices.Num() < CVarDreamUIAsyncVertexTransformMinVertices.GetValueOnGameThread())
			{
				Transform();
			}
			else
			{
				//it is safe to do async calculation because we can be sure it finish in same frame
				Canvas->PushAsyncFunction_TransformVertices(MoveTemp(Transform));
			}
#else
			CalculateLocalBounds();
			FDreamUIGeometry::TransformVertices(Canvas, this, this->UIGeometry.Get());
#endif
		}

		if (this->GetRequirePropertiesForMaterial_Size() || this->GetRequirePropertiesForMaterial_CenterPosition())
		{
			FillWidgetPropertyDataForMaterial(this->GetRequirePropertiesForMaterial_Size(), this->GetRequirePropertiesForMaterial_CenterPosition());
		}
	}
	
	if (UIGeometry->OriginVertices.Num() >= LEXUI_MAX_VERTEX_COUNT)
	{
		auto errorMsg = FText::Format(NSLOCTEXT("DreamVisualBatchMesh", "TooManyTrianglesInSingleUIElement", "{0} Too many vertex ({1}) in single UI element: {2}")
			, FText::FromString(FString::Printf(TEXT("[%s].%d"), ANSI_TO_TCHAR(__FUNCTION__), __LINE__))
			, UIGeometry->OriginVertices.Num()
			, FText::FromString(Widget->GetDisplayName())
		);
#if WITH_EDITOR
		FDreamUIUtils::EditorNotification(errorMsg, false, 10);
#endif
		UE_LOG(DreamGUI, Error, TEXT("%s"), *errorMsg.ToString());
	}

	bTriangleChanged = false;
	bLocalVertexPositionChanged = false;
	bUVChanged = false;
	bColorChanged = false;
	bTransformChanged = false;
}

bool UDreamVisualBatchMesh::LineTraceUI(FDreamUIHitResult& OutHit, const FVector& Start, const FVector& End)const
{
	switch (RaycastType)
	{
	default:
	case EDreamVisualRaycastType::Rect:
		return LineTraceUIRect(OutHit, Start, End);
	case EDreamVisualRaycastType::Mesh:
		return LineTraceUIGeometry(UIGeometry.Get(), OutHit, Start, End);
	case EDreamVisualRaycastType::VisiblePixel:
		return LineTraceVisiblePixel(VisiblePixelThreshold, OutHit, Start, End);
	case EDreamVisualRaycastType::Custom:
		return LineTraceUICustom(OutHit, Start, End);
	}
}

bool UDreamVisualBatchMesh::GetClipUnderlay(FDreamClipUnderlay& OutUnderlay) const
{
	OutUnderlay = FDreamClipUnderlay();
	const FDreamUIGeometry* Geometry = UIGeometry.Get();
	using EDrawnQuad = FDreamUIGeometry::EDrawnQuad;
	if (Geometry == nullptr || Geometry->Vertices.Num() == 0)
	{
		OutUnderlay.Unsupported = TEXT("the element under it has not drawn yet");
		OutUnderlay.bPending = true;
		return false;
	}
	if (Geometry->DrawnQuad == EDrawnQuad::None)
	{
		OutUnderlay.Unsupported = FString::Printf(TEXT("a %s that draws no simple or nine-sliced quad is under it"), *GetClass()->GetName());
		return false;
	}
	for (const TWeakObjectPtr<UDreamMeshModifierBase>& Modifier : MeshModifierArray)
	{
		if (Modifier.IsValid() && Modifier->GetEnable())
		{
			OutUnderlay.Unsupported = TEXT("the mesh modifiers of the element under it reshape what it draws");
			return false;
		}
	}
	// As the rect writer made them: an edge strip moves the quad's outer vertices half a pixel in (KeptQuadLines).
	FDreamUIGeometry::FDrawnQuadLines Lines;
	if (!Geometry->GetDrawnQuadLines(Lines))
	{
		OutUnderlay.Unsupported = TEXT("the element under it has not drawn yet");
		OutUnderlay.bPending = true;
		return false;
	}
	const float (&X)[4] = Lines.X;
	const float (&Y)[4] = Lines.Y;
	const float (&U)[4] = Lines.U;
	const float (&V)[4] = Lines.V;
	OutUnderlay.Kind = FDreamClipUnderlay::EKind::Image;
	OutUnderlay.Center = FVector2f((X[0] + X[3]) * 0.5f, (Y[0] + Y[3]) * 0.5f);
	OutUnderlay.HalfSize = FVector2f(FMath::Abs(X[3] - X[0]) * 0.5f, FMath::Abs(Y[3] - Y[0]) * 0.5f);
	OutUnderlay.Border = FVector4f(X[1] - X[0], X[3] - X[2], Y[1] - Y[0], Y[3] - Y[2]);
	OutUnderlay.U = FVector4f(U[0], U[1], U[2], U[3]);
	OutUnderlay.V = FVector4f(V[0], V[1], V[2], V[3]);
	OutUnderlay.bFillCentre = Geometry->DrawnQuad != EDrawnQuad::SlicedFrame;
	OutUnderlay.Texture = Geometry->Texture;
	return true;
}

TSharedPtr<const FDreamUIGeometry> UDreamVisualBatchMesh::GetGeometryForBatching()
{
	int32 Copies = 0;
	TSharedPtr<const FDreamUIGeometry> Result = CollectBatchGeometry(Copies);
	if (Copies != 0)
	{
		DreamUIRenderStats::AddCount(DreamUIRenderStats::ECounter::GeometryCopies, Copies);
	}
	return Result;
}

TSharedPtr<const FDreamUIGeometry> UDreamVisualBatchMesh::CollectBatchGeometry(int32& InOutCopies)
{
	if (!UIGeometry.IsValid())
	{
		return nullptr;
	}
	if (!GeometryForBatching.IsValid() || !UIGeometry->MatchesDataForPrepare(*GeometryForBatching))
	{
		// Static visuals pay for no spare. Bound the retained storage to the size of a nine-sliced quad
		// so a long text or a large mesh never keeps another large buffer alive.
		TSharedPtr<FDreamUIGeometry> Copy;
		if (GeometryForBatching.IsValid() && UIGeometry->Vertices.Num() <= 16 && UIGeometry->Triangles.Num() <= 54
			&& CVarDreamUIRecycleGeometrySnapshots.GetValueOnAnyThread() != 0)
		{
			if (!RetiredGeometry.IsValid())
			{
				RetiredGeometry = MakeShared<FDreamUIRetiredGeometry>();
			}
			Copy = FDreamUIRetiredGeometry::Acquire(RetiredGeometry);
		}
		else
		{
			RetiredGeometry.Reset();
			Copy = MakeShared<FDreamUIGeometry>();
		}
		Copy->CopyDataForPrepare(*UIGeometry);
		GeometryForBatching = MoveTemp(Copy);
		++InOutCopies;
	}
	return GeometryForBatching;
}

bool UDreamVisualBatchMesh::GetAnythingDirty()const
{
	return bTriangleChanged || bLocalVertexPositionChanged || bColorChanged || bUVChanged;
}

void UDreamVisualBatchMesh::AddMeshModifier(UDreamMeshModifierBase* InModifier)
{
	MeshModifierArray.AddUnique(InModifier);
	// A new entry lands at the end of the array, which is not where it necessarily runs: the order is
	// component index, with the mesh-duplicating modifiers last. Registration order used to stand in
	// for that until something else asked for a re-sort.
	MarkMeshModifierOrderChanged();
}
void UDreamVisualBatchMesh::RemoveMeshModifier(UDreamMeshModifierBase* InModifier)
{
	MeshModifierArray.Remove(InModifier);
	MarkVerticesDirty(true, true, true, true);
}

void UDreamVisualBatchMesh::SetEdgeAntiAliasing(EDreamEdgeAntiAliasing Value)
{
	if (EdgeAntiAliasing != Value)
	{
		EdgeAntiAliasing = Value;
		// The next update compares the pixel it would use with the one it built with, and re-makes the outline.
		if (GetWidget() != nullptr)
		{
			MarkVerticesDirty(false, true, true, true);
		}
	}
}

float UDreamVisualBatchMesh::GetEdgeAntiAliasingPixel()const
{
	// By default not under MSAA either: the samples smooth the outline already, and a strip on top only softens it.
	if (EdgeAntiAliasing == EDreamEdgeAntiAliasing::Off || !WantsEdgeAntiAliasing()
		|| (EdgeAntiAliasing == EDreamEdgeAntiAliasing::Default
			&& (!UDreamUISettings::GetEdgeAntiAliasing() || UDreamUISettings::GetMultisamplesInEffect() > 1)))
	{
		return 0.0f;
	}
	const UDreamWidget* Widget = GetWidget();
	const UDreamCanvas* RootCanvas = IsValid(Widget) ? Widget->GetRootCanvas() : nullptr;
	// A world-space canvas has no one size of pixel: it is as large as the camera makes it, and MSAA is what smooths it.
	if (!IsValid(RootCanvas) || RootCanvas->IsRenderToWorldSpace())
	{
		return 0.0f;
	}
	const FIntPoint ViewportSize = RootCanvas->GetViewportSize();
	if (ViewportSize.X <= 0 || ViewportSize.Y <= 0)
	{
		return 0.0f;
	}
	// Where a local point lands on the viewport, through the matrix the element is drawn with -- which folds in a
	// perspective or a shear its transform does not describe -- and the canvas's own view projection.
	const FMatrix LocalToClip = Widget->GetWorldMatrix() * RootCanvas->GetViewProjectionMatrix();
	const auto ToPixel = [&](const FVector& InLocal, FVector2D& OutPixel)
	{
		const FVector4 Clip = LocalToClip.TransformFVector4(FVector4(InLocal, 1.0));
		if (Clip.W <= UE_KINDA_SMALL_NUMBER)
		{
			return false;
		}
		OutPixel = FVector2D((Clip.X / Clip.W * 0.5 + 0.5) * ViewportSize.X, (0.5 - Clip.Y / Clip.W * 0.5) * ViewportSize.Y);
		return true;
	};
	// A rect's sides along the pixel rows and columns, as on an element nothing turns, have nothing to smooth. Asked
	// before the snapping setting is looked up through the parents: most images on a screen are such rects.
	if (HasRectilinearOutline())
	{
		const FVector2D Corners[4] = {
			FVector2D(Widget->GetLocalSpaceLeft(), Widget->GetLocalSpaceBottom()),
			FVector2D(Widget->GetLocalSpaceRight(), Widget->GetLocalSpaceBottom()),
			FVector2D(Widget->GetLocalSpaceRight(), Widget->GetLocalSpaceTop()),
			FVector2D(Widget->GetLocalSpaceLeft(), Widget->GetLocalSpaceTop()) };
		FVector2D OnViewport[4];
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			if (!ToPixel(FVector(0.0, Corners[Corner].X, Corners[Corner].Y), OnViewport[Corner]))
			{
				return 0.0f;
			}
		}
		// Off them once a side drifts across them by a sixteenth of a pixel over its length: less than that steps nowhere.
		bool bTurned = false;
		for (int32 Side = 0; Side < 4 && !bTurned; ++Side)
		{
			const FVector2D Along = OnViewport[(Side + 1) % 4] - OnViewport[Side];
			bTurned = FMath::Min(FMath::Abs(Along.X), FMath::Abs(Along.Y)) > 1.0 / 16.0;
		}
		if (!bTurned)
		{
			return 0.0f;
		}
	}
	// Snapped to the device pixel grid, the outline's vertices would collapse the strip onto it.
	if (GetShouldAffectByPixelSnapping() && Widget->GetPixelSnappingInHierarchy())
	{
		return 0.0f;
	}
	// A local unit along each axis of the element, on the viewport.
	FVector2D Origin, AlongY, AlongZ;
	if (!ToPixel(FVector::ZeroVector, Origin) || !ToPixel(FVector(0.0, 1.0, 0.0), AlongY) || !ToPixel(FVector(0.0, 0.0, 1.0), AlongZ))
	{
		return 0.0f;
	}
	const double PixelsPerUnit = 0.5 * (FVector2D::Distance(Origin, AlongY) + FVector2D::Distance(Origin, AlongZ));
	return PixelsPerUnit > UE_KINDA_SMALL_NUMBER && FMath::IsFinite(PixelsPerUnit) ? (float)(1.0 / PixelsPerUnit) : 0.0f;
}

void UDreamVisualBatchMesh::SetBlendMode(EDreamUIBlendMode Value)
{
	if (BlendMode != Value)
	{
		BlendMode = Value;
		//the draw-call list itself changes: this element can no longer sit in a draw-call with the old
		//blend mode, so a vertex refresh would draw it with the wrong blend state. MarkMaterialDirty
		//is what re-reads the geometry's render state and asks for the rebuild.
		MarkMaterialDirty();
	}
}

void UDreamVisualBatchMesh::MarkMeshModifierOrderChanged()
{
	bMeshModifierOrderChanged = true;
	MarkVerticesDirty(true, true, true, true);
}

bool UDreamVisualBatchMesh::LineTraceVisiblePixel(float InAlphaThreshold, FDreamUIHitResult& OutHit, const FVector& Start, const FVector& End)const
{
	auto Widget = this->GetWidget();
	// Same shadowing problem as UDreamRectBlock::LineTraceUIRect: this is the opt-in VisiblePixel
	// raycast type and it does its own world-to-local conversion, so it needs the drawn matrix too.
	const bool bPerspective = Widget->HasPerspectiveApplied();
	const FMatrix WidgetToWorldMatrix = bPerspective ? Widget->GetWorldMatrix() : FMatrix::Identity;
	const FMatrix WorldToWidgetMatrix = bPerspective ? WidgetToWorldMatrix.Inverse() : FMatrix::Identity;
	const auto InverseTf = Widget->GetWorldTransform().Inverse();
	const FVector LocalSpaceRayOrigin = bPerspective ? FVector(WorldToWidgetMatrix.TransformPosition(Start)) : InverseTf.TransformPosition(Start);
	const FVector LocalSpaceRayEnd = bPerspective ? FVector(WorldToWidgetMatrix.TransformPosition(End)) : InverseTf.TransformPosition(End);

	//DrawDebugLine(this->GetWorld(), Start, End, FColor::Red, false, 5.0f);//just for test
	//check Line-Plane intersection first, then check Line-Triangle
	//start and end point must be different side of X plane
	if (FMath::Sign(LocalSpaceRayOrigin.X) != FMath::Sign(LocalSpaceRayEnd.X))
	{
		//triangle hit test
		//triangle hit test
		auto& originVertices = UIGeometry->OriginVertices;
		auto& vertices = UIGeometry->Vertices;
		auto& triangleIndices = UIGeometry->Triangles;
		const int triangleCount = triangleIndices.Num() / 3;
		int index = 0;
		for (int i = 0; i < triangleCount; i++)
		{
			auto vertIndex0 = triangleIndices[index++];
			auto vertIndex1 = triangleIndices[index++];
			auto vertIndex2 = triangleIndices[index++];
			auto point0 = (FVector)(originVertices[vertIndex0].Position);
			auto point1 = (FVector)(originVertices[vertIndex1].Position);
			auto point2 = (FVector)(originVertices[vertIndex2].Position);
			FVector OutHitPoint, OutHitNormal;
			if (FMath::SegmentTriangleIntersection(LocalSpaceRayOrigin, LocalSpaceRayEnd, point0, point1, point2, OutHitPoint, OutHitNormal))
			{
				OutHit.TraceStart = Start;
				OutHit.TraceEnd = End;
				OutHit.Widget = Widget;
				OutHit.Location = bPerspective
					? FVector(WidgetToWorldMatrix.TransformPosition(OutHitPoint))
					: Widget->GetWorldTransform().TransformPosition(OutHitPoint);
				OutHit.Normal = bPerspective
					? FVector(WidgetToWorldMatrix.TransformVector(OutHitNormal))
					: Widget->GetWorldTransform().TransformVector(OutHitNormal);
				OutHit.Normal.Normalize();
				OutHit.Distance = FVector::Distance(Start, OutHit.Location);
				OutHit.ImpactPoint = OutHit.Location;

				auto baryCentric = FMath::ComputeBaryCentric2D(OutHitPoint, point0, point1, point2);
				auto& uv0 = vertices[vertIndex0].TextureCoordinate[0];
				auto& uv1 = vertices[vertIndex1].TextureCoordinate[0];
				auto& uv2 = vertices[vertIndex2].TextureCoordinate[0];
				auto uv = FVector2D(baryCentric.X * uv0 + baryCentric.Y * uv1 + baryCentric.Z * uv2);
				//get pixel
				FColor Pixel;
				if (ReadPixelFromMainTexture(uv, Pixel))
				{
					auto AlphaValue = Pixel.A;
					auto AlphaValue01 = FDreamUIUtils::ByteToFloat01(AlphaValue);
					if (AlphaValue01 > InAlphaThreshold)
					{
						return true;
					}
					else
					{
						return false;
					}
				}
				else
				{
					return true;
				}
			}
		}
	}
	return false;
}

void UDreamVisualBatchMesh::CalculateLocalBounds()
{
	auto& originVertices = UIGeometry->OriginVertices;
	float horizontalMin = MAX_flt, horizontalMax = -MAX_flt;
	float verticalMin = MAX_flt, verticalMax = -MAX_flt;
	float forwardMin = MAX_flt, forwardMax = -MAX_flt;
	if (originVertices.Num() == 0)
	{
		horizontalMin = horizontalMax = verticalMin = verticalMax = 0;
		forwardMin = forwardMax = 0;
	}
	else
	{
		for (auto& Vert : originVertices)
		{
			auto& VertPos = Vert.Position;
			if (VertPos.Y < horizontalMin)
			{
				horizontalMin = VertPos.Y;
			}
			if (VertPos.Y > horizontalMax)
			{
				horizontalMax = VertPos.Y;
			}
			if (VertPos.Z < verticalMin)
			{
				verticalMin = VertPos.Z;
			}
			if (VertPos.Z > verticalMax)
			{
				verticalMax = VertPos.Z;
			}
			if (VertPos.X < forwardMin)
			{
				forwardMin = VertPos.X;
			}
			if (VertPos.X > forwardMax)
			{
				forwardMax = VertPos.X;
			}
		}
	}
	this->LocalMinPoint3D = FVector(forwardMin, horizontalMin, verticalMin);
	this->LocalMaxPoint3D = FVector(forwardMax, horizontalMax, verticalMax);
}

void UDreamVisualBatchMesh::GetGeometryBoundsInLocalSpace(FVector2D& OutMinPoint, FVector2D& OutMaxPoint)const
{
	OutMinPoint = FVector2D(this->LocalMinPoint3D.Y, this->LocalMinPoint3D.Z);
	OutMaxPoint = FVector2D(this->LocalMaxPoint3D.Y, this->LocalMaxPoint3D.Z);
}

void UDreamVisualBatchMesh::GetGeometryBounds3DInLocalSpace(FVector& OutMinPoint, FVector& OutMaxPoint)const
{
	OutMinPoint = this->LocalMinPoint3D;
	OutMaxPoint = this->LocalMaxPoint3D;
}

UTexture* UDreamVisualBatchMesh::GetTextureToCreateGeometry()
{
	if (GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint) || !GetClass()->HasAnyClassFlags(CLASS_Native))
	{
		return ReceiveGetTextureToCreateGeometry();
	}
	return nullptr;
}

UMaterialInterface* UDreamVisualBatchMesh::GetMaterialToCreateGeometry()
{
	if (GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint) || !GetClass()->HasAnyClassFlags(CLASS_Native))
	{
		return ReceiveGetMaterialToCreateGeometry();
	}
	return nullptr;
}

void UDreamVisualBatchMesh::SetMaterialOverride(UMaterialInterface* InMaterial)
{
	if (MaterialOverride != InMaterial)
	{
		MaterialOverride = InMaterial;
		MarkMaterialDirty();
	}
}

void UDreamVisualBatchMesh::OnBeforeCreateOrUpdateGeometry()
{
	if (GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint) || !GetClass()->HasAnyClassFlags(CLASS_Native))
	{
		ReceiveOnBeforeCreateOrUpdateGeometry();
	}
}

DECLARE_CYCLE_STAT(TEXT("DreamVisualBatchMesh Blueprint.OnFillMesh"), STAT_DreamVisualBatchMesh_OnFillMesh, STATGROUP_DreamGUI);
void UDreamVisualBatchMesh::OnUpdateGeometry(FDreamUIGeometry& InGeo, bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged)
{
	if (GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint) || !GetClass()->HasAnyClassFlags(CLASS_Native))
	{
		if (!IsValid(GeometryHelper))
		{
			GeometryHelper = NewObject<UDreamUIGeometryHelper>(this);
		}
		GeometryHelper->UIGeo = &InGeo;
		SCOPE_CYCLE_COUNTER(STAT_DreamVisualBatchMesh_OnFillMesh);
		ReceiveOnUpdateGeometry(GeometryHelper, InTriangleChanged, InVertexPositionChanged, InVertexUVChanged, InVertexColorChanged);
	}
}


void UDreamUIGeometryHelper::AddVertexSimple(FVector position, FColor color, FVector2D uv0)
{
#if !UE_BUILD_SHIPPING
	if (position.ContainsNaN()
		|| uv0.ContainsNaN()
		)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Vertex data contains NaN!."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return;
	}
#endif
	auto& originVertices = UIGeo->OriginVertices;
	originVertices.Add(FVector3f(position));
	auto& vertices = UIGeo->Vertices;
	FDreamUIMeshVertex vert(FVector3f::ZeroVector);
	vert.Color = color;
	vert.TextureCoordinate[0] = FVector2f(uv0);
	vertices.Add(vert);
}
void UDreamUIGeometryHelper::AddVertexFull(FVector position, FColor color, FVector2D uv0, FVector2D uv1, FVector2D uv2, FVector2D uv3, FVector normal, FVector tangent)
{
#if !UE_BUILD_SHIPPING
	if (position.ContainsNaN()
		|| normal.ContainsNaN()
		|| tangent.ContainsNaN()
		|| uv0.ContainsNaN()
		|| uv1.ContainsNaN()
		|| uv2.ContainsNaN()
		|| uv3.ContainsNaN()
		)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Vertex data contains NaN!."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return;
	}
#endif
	auto& originVertices = UIGeo->OriginVertices;
	originVertices.Add(FDreamUIOriginVertexData((FVector3f)position, (FVector3f)normal, (FVector3f)tangent));
	auto& vertices = UIGeo->Vertices;
	FDreamUIMeshVertex vert(FVector3f::ZeroVector);
	vert.Color = color;
	vert.TextureCoordinate[0] = FVector2f(uv0);
	vert.TextureCoordinate[1] = FVector2f(uv1);
	vert.TextureCoordinate[2] = FVector2f(uv2);
	vert.TextureCoordinate[3] = FVector2f(uv3);
	vertices.Add(vert);
}
void UDreamUIGeometryHelper::AddVertexStruct(FDreamUIGeometryVertex vertex)
{
#if !UE_BUILD_SHIPPING
	if (vertex.position.ContainsNaN()
		|| vertex.normal.ContainsNaN()
		|| vertex.tangent.ContainsNaN()
		|| vertex.uv0.ContainsNaN()
		|| vertex.uv1.ContainsNaN()
		|| vertex.uv2.ContainsNaN()
		|| vertex.uv3.ContainsNaN()
		)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Vertex data contains NaN!."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return;
	}
#endif
	auto& originVertices = UIGeo->OriginVertices;
	originVertices.Add(FDreamUIOriginVertexData((FVector3f)vertex.position, (FVector3f)vertex.normal, (FVector3f)vertex.tangent));
	auto& vertices = UIGeo->Vertices;
	FDreamUIMeshVertex vert(FVector3f::ZeroVector);
	vert.Color = vertex.color;
	vert.TextureCoordinate[0] = FVector2f(vertex.uv0);
	vert.TextureCoordinate[1] = FVector2f(vertex.uv1);
	vert.TextureCoordinate[2] = FVector2f(vertex.uv2);
	vert.TextureCoordinate[3] = FVector2f(vertex.uv3);
	vertices.Add(vert);
}
void UDreamUIGeometryHelper::AddTriangle(int index0, int index1, int index2)
{
#if !UE_BUILD_SHIPPING
	int vertCount = UIGeo->Vertices.Num();
	if (index0 >= vertCount || index1 >= vertCount || index2 >= vertCount)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Triangle index reference out of vertex range."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return;
	}
#endif
	auto& triangles = UIGeo->Triangles;
	triangles.Reserve(triangles.Num() + 3);
	triangles.Add(index0);
	triangles.Add(index1);
	triangles.Add(index2);
}
void UDreamUIGeometryHelper::SetMesh(const TArray<FDreamUIGeometryVertex>& InVertices, const TArray<int>& InIndices)
{
	int vertCount = InVertices.Num();
#if !UE_BUILD_SHIPPING
	for (auto& i : InIndices)
	{
		if (i >= vertCount)
		{
			UE_LOG(DreamGUI, Error, TEXT("[%s].%d Triangle index reference out of vertex range."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
			return;
		}
	}
	if ((InIndices.Num() % 3) != 0)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Indices count must be multiple of 3."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return;
	}
	for (auto& vertex : InVertices)
	{
		if (vertex.position.ContainsNaN()
			|| vertex.normal.ContainsNaN()
			|| vertex.tangent.ContainsNaN()
			|| vertex.uv0.ContainsNaN()
			|| vertex.uv1.ContainsNaN()
			|| vertex.uv2.ContainsNaN()
			|| vertex.uv3.ContainsNaN()
			)
		{
			UE_LOG(DreamGUI, Error, TEXT("[%s].%d Vertex data contains NaN!."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
			break;
		}
	}
#endif
	auto& triangles = UIGeo->Triangles;
	triangles.SetNumUninitialized(InIndices.Num());
	for (int i = 0; i < InIndices.Num(); i++)
	{
		triangles[i] = InIndices[i];
	}

	auto& vertices = UIGeo->Vertices;
	auto& originVertices = UIGeo->OriginVertices;
	vertices.SetNumUninitialized(vertCount);
	originVertices.SetNumUninitialized(vertCount);

	for (int i = 0; i < vertCount; i++)
	{
		auto& originVert = InVertices[i];
		originVertices[i] = FDreamUIOriginVertexData((FVector3f)originVert.position, (FVector3f)originVert.normal, (FVector3f)originVert.tangent);
		auto& vert = vertices[i];
		vert.Color = originVert.color;
		vert.TextureCoordinate[0] = FVector2f(originVert.uv0);
		vert.TextureCoordinate[1] = FVector2f(originVert.uv1);
		vert.TextureCoordinate[2] = FVector2f(originVert.uv2);
		vert.TextureCoordinate[3] = FVector2f(originVert.uv3);
		//the array grew uninitialized: the gradient channel, which only text writes, says none
		vert.UV4 = FVector2f(0.0f, 0.0f);
	}
}

void UDreamUIGeometryHelper::AddVertexTriangleStream(const TArray<FDreamUIGeometryVertex>& InVertexTriangleStream)
{
#if !UE_BUILD_SHIPPING
	if ((InVertexTriangleStream.Num() % 3) != 0)
	{
		UE_LOG(DreamGUI, Error, TEXT("[%s].%d Indices count must be multiple of 3."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
		return;
	}
	for (auto& vertex : InVertexTriangleStream)
	{
		if (vertex.position.ContainsNaN()
			|| vertex.normal.ContainsNaN()
			|| vertex.tangent.ContainsNaN()
			|| vertex.uv0.ContainsNaN()
			|| vertex.uv1.ContainsNaN()
			|| vertex.uv2.ContainsNaN()
			|| vertex.uv3.ContainsNaN()
			)
		{
			UE_LOG(DreamGUI, Error, TEXT("[%s].%d Vertex data contains NaN!."), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
			return;
		}
	}
#endif
	auto& triangles = UIGeo->Triangles;
	auto& vertices = UIGeo->Vertices;
	auto& originVertices = UIGeo->OriginVertices;
	auto vertCount = vertices.Num();
	triangles.Reserve(InVertexTriangleStream.Num());
	for (int i = 0; i < InVertexTriangleStream.Num(); i++)
	{
		triangles.Add(vertCount + i);
	}

	vertices.Reserve(InVertexTriangleStream.Num());
	originVertices.Reserve(InVertexTriangleStream.Num());

	for (int i = 0; i < InVertexTriangleStream.Num(); i++)
	{
		auto& originVert = InVertexTriangleStream[i];
		originVertices.Add(FDreamUIOriginVertexData((FVector3f)originVert.position, (FVector3f)originVert.normal, (FVector3f)originVert.tangent));
		FDreamUIMeshVertex vert(FVector3f::ZeroVector);
		vert.Color = originVert.color;
		vert.TextureCoordinate[0] = FVector2f(originVert.uv0);
		vert.TextureCoordinate[1] = FVector2f(originVert.uv1);
		vert.TextureCoordinate[2] = FVector2f(originVert.uv2);
		vert.TextureCoordinate[3] = FVector2f(originVert.uv3);
		vertices.Add(vert);
	}
}

void UDreamUIGeometryHelper::Clear()
{
	UIGeo->Clear();
}

void UDreamUIGeometryHelper::GetVertexTriangleStream(TArray<FDreamUIGeometryVertex>& OutVertexTriangleStream)
{
	auto& triangles = UIGeo->Triangles;
	auto& vertices = UIGeo->Vertices;
	auto& originVertices = UIGeo->OriginVertices;
	auto vertCount = vertices.Num();
	OutVertexTriangleStream.Reserve(triangles.Num());
	for (int i = 0; i < triangles.Num(); i++)
	{
		FDreamUIGeometryVertex vertex;
		auto vertIndex = triangles[i];
		auto& vert = vertices[vertIndex];
		vertex.uv0 = FVector2D(vert.TextureCoordinate[0]);
		vertex.uv1 = FVector2D(vert.TextureCoordinate[1]);
		vertex.uv2 = FVector2D(vert.TextureCoordinate[2]);
		vertex.uv3 = FVector2D(vert.TextureCoordinate[3]);
		vertex.color = vert.Color;
		auto& originVert = originVertices[vertIndex];
		vertex.position = (FVector)originVert.Position;
		vertex.normal = (FVector)originVert.Normal;
		vertex.tangent = (FVector)originVert.Tangent;
		OutVertexTriangleStream.Add(vertex);
	}
}

FVector2D UDreamUIGeometryHelper::CalculatePivotOffset(float InWidth, float InHeight, const FVector2D& InPivot)
{
	FVector2D PivotOffset;
	PivotOffset.X = InWidth * (0.5f - InPivot.X);
	PivotOffset.Y = InHeight * (0.5f - InPivot.Y);
	return PivotOffset;
}
