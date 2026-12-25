// Copyright 2019-Present LexLiu. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Components/DreamText.h"
#include "Components/DreamSprite.h"
#include "DreamUIRender/DreamUIBlendMode.h"
#include "Core/DreamUIClipMask.h"
#include "DreamUIRender/DreamUIMeshIndex.h"
#include "DreamUIRender/DreamUIMeshVertex.h"
#include "DreamUIRender/DreamUIRectAnimation.h"
#include "UObject/ObjectKey.h"

struct FDreamUISpriteInfo;
struct FDreamUITextLineProperty;
class UDreamUIFontData_BaseObject;
class UDreamCanvas;
class UDreamWidget;
class UDreamVisual;

/** Origin position/ normal/ tangent stored in UI item's local space */
struct FDreamUIOriginVertexData
{
public:
	FDreamUIOriginVertexData()
	{
		Position = FVector3f::ZeroVector;
		Normal = FVector3f(-1, 0, 0);
		Tangent = FVector3f(0, 1, 0);
	}
	FDreamUIOriginVertexData(FVector3f InPosition)
	{
		Position = InPosition;
		Normal = FVector3f(-1, 0, 0);
		Tangent = FVector3f(0, 1, 0);
	}
	FDreamUIOriginVertexData(FVector3f InPosition, FVector3f InNormal, FVector3f InTangent)
	{
		Position = InPosition;
		Normal = InNormal;
		Tangent = InTangent;
	}
	FVector3f Position;
	FVector3f Normal;
	FVector3f Tangent;
};

class DREAMGUI_API FDreamUIGeometry
{
public:
	FDreamUIGeometry() = default;

	// Explicit copy constructor
	FDreamUIGeometry(const FDreamUIGeometry& Other)
		: OriginVertices(Other.OriginVertices),
		  Vertices(Other.Vertices),
		  Triangles(Other.Triangles),
		  Texture(Other.Texture),
		  Font(Other.Font),
		  Material(Other.Material),
		  bIsFont(Other.bIsFont),
		  bSupportDrawcallBatching(Other.bSupportDrawcallBatching),
		  bUseRectInstancing(Other.bUseRectInstancing),
		  bRectHasClip(Other.bRectHasClip),
		  RectAnimation(Other.RectAnimation),
		  BlendMode(Other.BlendMode),
		  MaskTextures(Other.MaskTextures),
		  TransformRelativeToCanvas(Other.TransformRelativeToCanvas),
		  BoundsMin2DInCanvasSpace(Other.BoundsMin2DInCanvasSpace),
		  BoundsMax2DInCanvasSpace(Other.BoundsMax2DInCanvasSpace),
		  RenderLayer(Other.RenderLayer),
		  RenderLayerRow(Other.RenderLayerRow)
	{
		
	}

	// Explicit assignment operator
	FDreamUIGeometry& operator=(const FDreamUIGeometry& Other)
	{
		if (this != &Other)
		{
			OriginVertices = Other.OriginVertices;
			Vertices = Other.Vertices;
			Triangles = Other.Triangles;
			Texture = Other.Texture;
			Font = Other.Font;
			Material = Other.Material;
			bIsFont = Other.bIsFont;
			bSupportDrawcallBatching = Other.bSupportDrawcallBatching;
			bUseRectInstancing = Other.bUseRectInstancing;
			bRectHasClip = Other.bRectHasClip;
			RectAnimation = Other.RectAnimation;
			BlendMode = Other.BlendMode;
			MaskTextures = Other.MaskTextures;
			TransformRelativeToCanvas = Other.TransformRelativeToCanvas;
			BoundsMin2DInCanvasSpace = Other.BoundsMin2DInCanvasSpace;
			BoundsMax2DInCanvasSpace = Other.BoundsMax2DInCanvasSpace;
			RenderLayer = Other.RenderLayer;
			RenderLayerRow = Other.RenderLayerRow;
		}
		return *this;
	}

	/**
	 * Moves, so that a geometry the batching is done with can go into its draw call without its vertices being
	 * copied again. The atomic flag rules out the implicit ones; a moved-to geometry is not being calculated.
	 */
	FDreamUIGeometry(FDreamUIGeometry&& Other)
		: OriginVertices(MoveTemp(Other.OriginVertices)),
		  Vertices(MoveTemp(Other.Vertices)),
		  Triangles(MoveTemp(Other.Triangles)),
		  Texture(MoveTemp(Other.Texture)),
		  Font(MoveTemp(Other.Font)),
		  Material(MoveTemp(Other.Material)),
		  bIsFont(Other.bIsFont),
		  bSupportDrawcallBatching(Other.bSupportDrawcallBatching),
		  bUseRectInstancing(Other.bUseRectInstancing),
		  bRectHasClip(Other.bRectHasClip),
		  RectAnimation(Other.RectAnimation),
		  BlendMode(Other.BlendMode),
		  MaskTextures(Other.MaskTextures),
		  TransformRelativeToCanvas(Other.TransformRelativeToCanvas),
		  BoundsMin2DInCanvasSpace(Other.BoundsMin2DInCanvasSpace),
		  BoundsMax2DInCanvasSpace(Other.BoundsMax2DInCanvasSpace),
		  RenderLayer(Other.RenderLayer),
		  RenderLayerRow(Other.RenderLayerRow)
	{
	}

	FDreamUIGeometry& operator=(FDreamUIGeometry&& Other)
	{
		if (this != &Other)
		{
			OriginVertices = MoveTemp(Other.OriginVertices);
			Vertices = MoveTemp(Other.Vertices);
			Triangles = MoveTemp(Other.Triangles);
			Texture = MoveTemp(Other.Texture);
			Font = MoveTemp(Other.Font);
			Material = MoveTemp(Other.Material);
			bIsFont = Other.bIsFont;
			bSupportDrawcallBatching = Other.bSupportDrawcallBatching;
			bUseRectInstancing = Other.bUseRectInstancing;
			bRectHasClip = Other.bRectHasClip;
			RectAnimation = Other.RectAnimation;
			BlendMode = Other.BlendMode;
			MaskTextures = Other.MaskTextures;
			TransformRelativeToCanvas = Other.TransformRelativeToCanvas;
			BoundsMin2DInCanvasSpace = Other.BoundsMin2DInCanvasSpace;
			BoundsMax2DInCanvasSpace = Other.BoundsMax2DInCanvasSpace;
			RenderLayer = Other.RenderLayer;
			RenderLayerRow = Other.RenderLayerRow;
		}
		return *this;
	}

	//is calculating vertices?
	std::atomic<bool> bIsCalculating = false;
	//local space vertex position/ normal/ tangent
	TArray<FDreamUIOriginVertexData> OriginVertices;
	//vertex buffer, position/normal/tangent is stored as transformed space(Canvas space), origin position/normal/tangent is stored in originVertices/originNormals/originTangents
	TArray<FDreamUIMeshVertex> Vertices;
	//triangle indices
	TArray<FDreamUIMeshIndex> Triangles;

	TWeakObjectPtr<UTexture> Texture = nullptr;
	/** The font Texture belongs to when bIsFont; the draw call reads the atlas's field geometry from it. */
	TWeakObjectPtr<UDreamUIFontData_BaseObject> Font = nullptr;
	TWeakObjectPtr<UMaterialInterface> Material = nullptr;
	bool bIsFont = false;
	bool bSupportDrawcallBatching = true;
	/** Only opt-in rect quads may share an instance stream. A clip needs this canvas's widget records. */
	bool bUseRectInstancing = false;
	bool bRectHasClip = false;
	TSharedPtr<const FDreamUIRectAnimationBinding, ESPMode::ThreadSafe> RectAnimation;
	const FDreamUIRectAnimationState* RectAnimationGroup() const { return RectAnimation ? RectAnimation->State.Get() : nullptr; }
	/**
	 * How this element composites. Part of a draw-call's identity: two elements that composite
	 * differently cannot share one draw-call, because the blend state is set once per draw-call.
	 */
	EDreamUIBlendMode BlendMode = EDreamUIBlendMode::Alpha;
	/**
	 * The mask textures this element's clips read (FDreamUIClipData::GetMaskTextures). Part of a draw call's identity, as
	 * the blend mode is, but only for the slots it reads: see FDreamUIMaskTextures::CanDraw.
	 */
	FDreamUIMaskTextures MaskTextures;

	FTransform TransformRelativeToCanvas;
	FVector2D BoundsMin2DInCanvasSpace;
	FVector2D BoundsMax2DInCanvasSpace;
	/**
	 * The render layer the vertices are kept relative to (UDreamWidget::GetRenderLayer when they were transformed), or
	 * none, when they are in canvas space. So are TransformRelativeToCanvas and the 2D bounds above, for an element of a
	 * layer: all of it is relative to the layer and stays as it is while the layer moves, and the layer's row of the render
	 * layer table puts it on the canvas, on the GPU. A key the batching compares on its worker, never resolved there.
	 */
	TObjectKey<UDreamWidget> RenderLayer;
	/** That layer's row of its world's render layer table (UDreamWidget::GetRenderLayerRow), 0 for none: what boxes it on the canvas. */
	int32 RenderLayerRow = 0;
	bool IsInRenderLayer()const { return RenderLayer != TObjectKey<UDreamWidget>(); }
	/**
	 * What the element's own vertices are, as a widget clipping to it as the layer below reads them
	 * (UDreamVisualBatchMesh::GetClipUnderlay): set by the rect writers that make a simple or a nine-sliced quad, and
	 * reset by Clear, so that anything else an element draws reads as neither. Not a batching key, and not copied.
	 */
	enum class EDrawnQuad : uint8
	{
		None,
		Simple,
		Sliced,
		/** Nine-sliced without its centre. */
		SlicedFrame,
	};
	EDrawnQuad DrawnQuad = EDrawnQuad::None;
	/** A drawn quad's lines: across, the four columns' x and u; up, the four rows' y and v. A simple quad's inner lines sit on its edges. */
	struct FDrawnQuadLines
	{
		float X[4] = {};
		float Y[4] = {};
		float U[4] = {};
		float V[4] = {};
	};
	/**
	 * The lines DrawnQuad's vertices made, read off them before something moved them: the edge strip
	 * (DreamUIEdgeAntiAliasing) moves the quad's outer vertices half a pixel in and reads them a texture coordinate from
	 * there. Unset while nothing did, when the vertices still say it. Reset by Clear, and not copied.
	 */
	TOptional<FDrawnQuadLines> KeptQuadLines;
	/** DrawnQuad's lines as its vertices are now; false while it is None, or while they are fewer than it has. */
	bool ReadDrawnQuadLines(FDrawnQuadLines& OutLines) const;
	/** DrawnQuad's lines as the rect writer made them: those kept, else those the vertices say now. */
	bool GetDrawnQuadLines(FDrawnQuadLines& OutLines) const
	{
		if (DrawnQuad != EDrawnQuad::None && KeptQuadLines.IsSet())
		{
			OutLines = KeptQuadLines.GetValue();
			return true;
		}
		return ReadDrawnQuadLines(OutLines);
	}

	void CopyDataForPrepare(const FDreamUIGeometry& Other)
	{
		Vertices.SetNumUninitialized(Other.Vertices.Num());
		FMemory::Memcpy(Vertices.GetData(), Other.Vertices.GetData(), Other.Vertices.Num() * sizeof(FDreamUIMeshVertex));
		Triangles.SetNumUninitialized(Other.Triangles.Num());
		FMemory::Memcpy(Triangles.GetData(), Other.Triangles.GetData(), Other.Triangles.Num() * sizeof(FDreamUIMeshIndex));
		
		Texture = Other.Texture;
		Font = Other.Font;
		Material = Other.Material;
		bIsFont = Other.bIsFont;
		bSupportDrawcallBatching = Other.bSupportDrawcallBatching;
		bUseRectInstancing = Other.bUseRectInstancing;
		bRectHasClip = Other.bRectHasClip;
		RectAnimation = Other.RectAnimation;
		//a batching key, so it has to survive the copy for the same reason the transform below does
		BlendMode = Other.BlendMode;
		MaskTextures = Other.MaskTextures;
		/**
		 * The batching thread asks this transform whether the item is a flat 2D element or a rotated /
		 * depth-offset 3D one, and only 2D items are free to batch anywhere. A destination geometry starts
		 * on an identity FTransform, so leaving this out does not merely lose data -- it answers "2D" for
		 * every item, and the whole 3D path in BatchDrawCallAsync silently never runs.
		 */
		TransformRelativeToCanvas = Other.TransformRelativeToCanvas;

		BoundsMin2DInCanvasSpace = Other.BoundsMin2DInCanvasSpace;
		BoundsMax2DInCanvasSpace = Other.BoundsMax2DInCanvasSpace;
		//the space the vertices are in, which the batching tells 3D-like elements by, and the row that places it
		RenderLayer = Other.RenderLayer;
		RenderLayerRow = Other.RenderLayerRow;
	}

	/**
	 * Whether InPrepared holds what CopyDataForPrepare would copy from this geometry now: every field it copies, the
	 * vertices and indices byte for byte. When it does, the batching would see no difference between the two, and a
	 * copy made earlier can stand for this geometry. Comparing allocates nothing, where copying allocates twice.
	 */
	bool MatchesDataForPrepare(const FDreamUIGeometry& InPrepared) const;
	/** Matching batch keys, layer, vertex count and exact triangle indices, independent of positions and tint. */
	bool MatchesBatchLayout(const FDreamUIGeometry& InPrepared) const;

	/** 
	 * Clear vertices and triangle indices data and keep memory, so when the data array do SetNumUninitialized (or similar function, which just change num but not memory), the origin data is still there.
	 * e.g. The following lines use InTriangleChanged to tell if we need to set actual data in triangles, after SetNumUninitialized, the old triangles value is good to use.
	 *		
			auto& triangles = uiGeo->triangles;
			triangles.SetNumUninitialized(6);
			if (InTriangleChanged)
			{
				triangles[0] = 0;
				triangles[1] = 3;
				triangles[2] = 2;
				triangles[3] = 0;
				triangles[4] = 1;
				triangles[5] = 3;
			}
	 */
	void Clear()
	{
		Vertices.Reset();
		Triangles.Reset();
		OriginVertices.Reset();
		DrawnQuad = EDrawnQuad::None;
		KeptQuadLines.Reset();
	}

	/**
	 * Unlike default TArray's SetNum, this function only Construct new item when get new memory.
	 * SetNum will Construct item from Num to NewNum, include old existing memory (memory between Num and Max), which is not what I want.
	 * What I want is, use default value only on new memory, so new item will not contain NaN value.
	 */
	template<class T>
	static void DreamUIGeometrySetArrayNum(TArray<T>& InArray, int32 NewNum, bool bAllowShrinking = true)
	{
		auto PrevMax = InArray.Max();
		if (NewNum > InArray.Max())
		{
			InArray.AddUninitialized(InArray.Max() - InArray.Num());//Set Num to Max and can keep existing memory.
			InArray.SetNumZeroed(NewNum, bAllowShrinking ? EAllowShrinking::Yes : EAllowShrinking::No);//New memory will be Zeroed.
		}
		else
		{
			InArray.SetNumUninitialized(NewNum, bAllowShrinking ? EAllowShrinking::Yes : EAllowShrinking::No);
		}
		//SetNum could change array max, so mem-zero the additional memory
		if (InArray.Max() > PrevMax)
		{
			FMemory::Memzero((uint8*)InArray.GetData() + PrevMax * sizeof(T), (InArray.Max() - PrevMax) * sizeof(T));
		}
	}

#pragma region UISprite_UITexture_Simple
public:
	static void UpdateUIRectSimpleVertex(FDreamUIGeometry* uiGeo, 
		float width, float height, const FVector2f& pivot, const FDreamUISpriteInfo& spriteInfo, UDreamCanvas* renderCanvas, UDreamVisual* uiComp, FColor color,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged
	);
	static void UpdateRectBlockVertex(FDreamUIGeometry* uiGeo,
		bool bEnableOuterShadow, const FVector2f& outerShadowOffset, float outerShadowSize, float outerShadowBlur, bool bSoftEdge,
		float width, float height, const FVector2f& pivot, 
		const FDreamUISpriteInfo& uniformSpriteInfo, const FDreamUISpriteInfo& spriteInfo,
		UDreamCanvas* renderCanvas, UDreamVisual* uiComp, FColor color,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged,
		/** How far past the rect a layer style drawn in its pixels reaches (UDreamLayerStyle): the quad grows by it. */
		float styleReach = 0.0f,
		/** Bounds, in the quad's own space, it grows to cover as well: a shape blend group's, for the member that draws it. */
		const FBox2f* extraBounds = nullptr
	);
#pragma endregion
#pragma region UISprite_UITexture_Border
public:
	static void UpdateUIRectBorderVertex(FDreamUIGeometry* uiGeo, bool fillCenter,
		float width, float height, const FVector2f& pivot, const FDreamUISpriteInfo& spriteInfo, UDreamCanvas* renderCanvas, UDreamVisual* uiComp, FColor color,
		float pixelsPerUnitMultiplier,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged
	);
#pragma endregion
#pragma region UISprite_Tiled
public:
	static void UpdateUIRectTiledVertex(FDreamUIGeometry* uiGeo, 
		const FDreamUISpriteInfo& spriteInfo, UDreamCanvas* renderCanvas, UDreamVisual* uiComp, float width, float height, const FVector2f& pivot, const int& widthRectCount, const int& heightRectCount, float widthRemainedRectSize, float heightRemainedRectSize, FColor color,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged
	);
#pragma endregion
#pragma region UISprite_Fill_Horizontal_Vertical
public:
	static void UpdateUIRectFillHorizontalVerticalVertex(FDreamUIGeometry* uiGeo, float width, float height, const FVector2f& pivot
		, const FDreamUISpriteInfo& spriteInfo, bool flipDirection, float fillAmount, bool horizontalOrVertical
		, UDreamCanvas* renderCanvas, UDreamVisual* uiComp, FColor color,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged
	);
#pragma endregion
#pragma region UISprite_Fill_Radial90
public:
	static void UpdateUIRectFillRadial90Vertex(FDreamUIGeometry* uiGeo, float width, float height, const FVector2f& pivot
		, const FDreamUISpriteInfo& spriteInfo, bool flipDirection, float fillAmount, EDreamUISpriteFillOriginType_Radial90 originType
		, UDreamCanvas* renderCanvas, UDreamVisual* uiComp, FColor color,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged
	);
#pragma endregion
#pragma region UISprite_Fill_Radial180
public:
	static void UpdateUIRectFillRadial180Vertex(FDreamUIGeometry* uiGeo, float width, float height, const FVector2f& pivot
		, const FDreamUISpriteInfo& spriteInfo, bool flipDirection, float fillAmount, EDreamUISpriteFillOriginType_Radial180 originType
		, UDreamCanvas* renderCanvas, UDreamVisual* uiComp, FColor color,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged
	);
#pragma endregion
#pragma region UISprite_Fill_Radial360
public:
	static void UpdateUIRectFillRadial360Vertex(FDreamUIGeometry* uiGeo, float width, float height, const FVector2f& pivot
		, const FDreamUISpriteInfo& spriteInfo, bool flipDirection, float fillAmount, EDreamUISpriteFillOriginType_Radial360 originType
		, UDreamCanvas* renderCanvas, UDreamVisual* uiComp, FColor color,
		bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged
	);
#pragma endregion


public:
	static void UpdateUIColor(FDreamUIGeometry* uiGeo, FColor color);
	/**
	 * Everything TransformVertices needs to know about the canvas and the visual, read off them once
	 * on the game thread. The transform itself runs on a worker task, where touching a UObject races
	 * with garbage collection, so the worker gets this struct and the geometry -- and nothing else.
	 */
	struct FTransformVerticesParams
	{
		/** Inverse of the render canvas widget's world transform. */
		FTransform InverseCanvasTransform = FTransform::Identity;
		/** The visual's widget's world transform. */
		FTransform ItemWorldTransform = FTransform::Identity;
		/** The visual's widget's world matrix; only read when bUseWorldMatrix. */
		FMatrix ItemWorldMatrix = FMatrix::Identity;
		/** Local-space 2D bounds of the geometry, i.e. what CalculateLocalBounds worked out. */
		FVector2D LocalBoundsMin = FVector2D::ZeroVector;
		FVector2D LocalBoundsMax = FVector2D::ZeroVector;
		/**
		 * The widget is drawn somewhere its FTransform cannot describe, so the vertices have to come
		 * from ItemWorldMatrix instead.
		 *
		 * True for a perspective scope and for a render shear -- two features, one reason: both
		 * contribute a shear, and FTransform has no room for one. Named for what it decides rather
		 * than for either feature, because it now belongs to neither.
		 */
		bool bUseWorldMatrix = false;
		bool bRequireNormalAndTangent = false;
		/**
		 * The render layer the visual's widget is in (UDreamWidget::GetRenderLayer), or none. When it is in one, the
		 * vertices are taken to the layer's space by ItemToLayerTransform instead of to the canvas's.
		 */
		TObjectKey<UDreamWidget> RenderLayer;
		/** RenderLayer's row of its world's render layer table (UDreamWidget::GetRenderLayerRow); 0 for none. */
		int32 RenderLayerRow = 0;
		/**
		 * The widget's transform relative to RenderLayer, composed from the local transforms in between rather than
		 * divided out of the two world transforms: so it comes out the same, bit for bit, however the layer and what is
		 * above it move, and a geometry whose place in its layer did not change is not copied or uploaded again.
		 */
		FTransform ItemToLayerTransform = FTransform::Identity;
	};
	/** Gathers FTransformVerticesParams from the two objects. Game thread only. */
	static FTransformVerticesParams MakeTransformVerticesParams(class UDreamCanvas* canvas, class UDreamVisual* item);
	/** Thread-safe: touches only the params and the geometry. */
	static void TransformVertices(const FTransformVerticesParams& Params, FDreamUIGeometry* uiGeo);
	/** Game-thread convenience overload: gathers the params, then transforms. */
	static void TransformVertices(class UDreamCanvas* canvas, class UDreamVisual* item, FDreamUIGeometry* uiGeo);
	static void CalculatePivotOffset(
		float width, float height, const FVector2f& pivot
		, float& pivotOffsetX, float& pivotOffsetY
	);
	static void CalculateOffsetAndSize(
		float width, float height, const FVector2f& pivot, const FDreamUISpriteInfo& spriteInfo
		, float& pivotOffsetX, float& pivotOffsetY, float& halfWidth, float& halfHeight
	);
	/** Snaps emitted glyph quads to the canvas pixel grid; what a pixel-perfect text runs after painting. */
	static void AdjustPixelPerfectPos_For_UIText(TArray<FDreamUIOriginVertexData>& originVertices, const TArray<FDreamUITextCharProperty>& cacheCharPropertyArray, UDreamCanvas* RenderCanvas, UDreamVisual* Visual);
	/** Snaps originVertices[startIndex, endIndex) to the canvas pixel grid. endIndex, not a count. */
	static void AdjustPixelPerfectPos(
		TArray<FDreamUIOriginVertexData>& originVertices, int startIndex, int endIndex
		, UDreamCanvas* RenderCanvas, UDreamVisual* Visual
	);
private:
	static void OffsetVertices(TArray<FDreamUIOriginVertexData>& vertices, int count, float offsetX, float offsetY);
};
