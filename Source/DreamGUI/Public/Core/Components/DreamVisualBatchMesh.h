// Copyright 2019-Present LexLiu. All Rights Reserved.
// Modified by TypeDreamMoon.

#pragma once

#include "DreamVisual.h"
#include "DreamUIRender/DreamUIBlendMode.h"
#include "DreamVisualBatchMesh.generated.h"

class UDreamMeshModifierBase;
class FDreamUIGeometry;
class UMaterialInterface;

USTRUCT(BlueprintType)
struct DREAMGUI_API FDreamUIGeometryVertex
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
		FVector position = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
		FColor color = FColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI")
		FVector2D uv0 = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI", AdvancedDisplay)
		FVector2D uv1 = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI", AdvancedDisplay)
		FVector2D uv2 = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI", AdvancedDisplay)
		FVector2D uv3 = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI", AdvancedDisplay)
		FVector normal = FVector(-1, 0, 0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI", AdvancedDisplay)
		FVector tangent = FVector(0, 1, 0);
};
/** a helper class for make DreamGUI geometry */
UCLASS(BlueprintType)
class DREAMGUI_API UDreamUIGeometryHelper : public UObject
{
	GENERATED_BODY()
public:
	FDreamUIGeometry* UIGeo = nullptr;
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void AddVertexSimple(FVector position, FColor color, FVector2D uv0);
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void AddVertexFull(FVector position, FColor color, FVector2D uv0, FVector2D uv1, FVector2D uv2, FVector2D uv3, FVector normal, FVector tangent);
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void AddVertexStruct(FDreamUIGeometryVertex vertex);
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void AddTriangle(int index0, int index1, int index2);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void SetMesh(const TArray<FDreamUIGeometryVertex>& InVertices, const TArray<int>& InIndices);

	/**
	 * Remove vertices and triangle indices data, left the geometry empty.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void Clear();

	/**
	 * Add a list of triangles.
	 * @param	InVertexTriangleStream	Vertices to add, length should be divisible by 3.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void AddVertexTriangleStream(const TArray<FDreamUIGeometryVertex>& InVertexTriangleStream);
	/**
	 * Get a stream of vertex in triangles.
	 * @param	OutVertexTriangleStream		Vertices stream, length is divisible by 3.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void GetVertexTriangleStream(TArray<FDreamUIGeometryVertex>& OutVertexTriangleStream);

	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		static FVector2D CalculatePivotOffset(float InWidth, float InHeight, const FVector2D& InPivot);
};

/** Widget's properties which can access in material */
UENUM(BlueprintType, meta = (Bitflags), Category = DreamGUI)
enum class EDreamVisualPropertiesForMaterial :uint8
{
	//width & height
	Size,
	//widget rect center position in canvas space
	CenterPosition,
};
ENUM_CLASS_FLAGS(EDreamVisualPropertiesForMaterial);

/** Whether an element drawn as a mesh anti-aliases its outline through its geometry (DreamUIEdgeAntiAliasing.h). */
UENUM(BlueprintType)
enum class EDreamEdgeAntiAliasing : uint8
{
	/** As the project's Edge Anti-Aliasing setting says, and not while MSAA smooths the outline already. */
	Default,
	/** Always, where it can: on a screen-space or render-target canvas, without pixel snapping, MSAA or not. */
	On,
	/** Never: the outline is drawn as its triangles fall on the pixels, as for pixel art. */
	Off,
};

/** UI element which have render geometry, and can be batched and renderred by DreamGUICanvas */
UCLASS(Abstract, Blueprintable, ClassGroup=(DreamGUI))
class DREAMGUI_API UDreamVisualBatchMesh : public UDreamVisual
{
	GENERATED_BODY()

public:	
	UDreamVisualBatchMesh(const FObjectInitializer& ObjectInitializer);

protected:
	friend class FDreamVisualBatchMeshCustomization;
	friend class FDreamUIDrawCall;
	/** Like GetGeometryForBatching, counting copies locally for a group of visuals refreshed on one task. */
	TSharedPtr<const FDreamUIGeometry> CollectBatchGeometry(int32& InOutCopies);
	virtual void BeginPlay() override;
	virtual void EndPlay() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	TSharedPtr<FDreamUIGeometry> UIGeometry = nullptr;
	/** The last copy GetGeometryForBatching made. */
	TSharedPtr<const FDreamUIGeometry> GeometryForBatching;
	/** One small snapshot's storage, recycled only after the last submit, section and batching reader released it. */
	TSharedPtr<struct FDreamUIRetiredGeometry> RetiredGeometry;
	
	/** Will any geometry modifier change these data? */
	void GeometryModifierWillChangeVertexData(bool& OutTriangleIndices, bool& OutVertexPosition, bool& OutUV, bool& OutColor);

	virtual void OnDimensionChanged(bool InPivotChange, bool InWidthChange, bool InHeightChange)override;
public:
	/**
	 * Run the modifier list over this element's geometry, in run order.
	 *
	 * Run order is component index with the mesh-DUPLICATING modifiers last, because a copy freezes
	 * whatever the modifiers before it produced -- see UDreamMeshModifierBase::GetDuplicatesMesh.
	 * Public rather than protected so that the order can be asserted without standing up a canvas:
	 * the only other way in is UpdateGeometry, which opens with check(Canvas) and hands the vertex
	 * transform to the canvas's async queue.
	 */
	void ApplyGeometryModifier(bool triangleChanged, bool uvChanged, bool colorChanged, bool vertexPositionChanged);
	void MarkVertexPositionDirty();
	void MarkVertexUVDirty();
	void MarkCanvasUpdate();
	virtual void MarkTextureDirty();
	virtual void MarkMaterialDirty();
	virtual void MarkVerticesDirty(bool InTriangleDirty, bool InVertexPositionDirty, bool InVertexUVDirty, bool InVertexColorDirty);

	/** 
	 * Mark vertices dirty, then DreamGUI will trigger UpdateGeometry process, and OnUpdateGeometry will execute in next render update.
	 * Call this if you want to update vertex data. 
	 * For blueprint easily use.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void MarkVerticesDirty();

	virtual void MarkAllDirty()override;
	FDreamUIGeometry* GetGeometry()const { return UIGeometry.Get(); }
	/**
	 * The geometry as the draw-call batching is to see it, asked after transforms finish, once per visual at a time:
	 * the copy made the last time, while the geometry still holds what that copy holds, and a new copy when it does
	 * not. A copy is never written once made -- the batching reads it on a worker thread, and draw calls keep it -- so
	 * an element that did not change is handed over again without being copied again.
	 */
	TSharedPtr<const FDreamUIGeometry> GetGeometryForBatching();
	UDreamMeshModifierBase* AddMeshModifier(TSubclassOf<UDreamMeshModifierBase> ModifierClass);

	virtual bool LineTraceUI(FDreamUIHitResult& OutHit, const FVector& Start, const FVector& End)const override;
	/**
	 * A simple or nine-sliced quad, read off the vertices it drew (FDreamUIGeometry::DrawnQuad): what an image, a texture
	 * or a sprite draws when it is neither tiled nor filled. Not while a mesh modifier reshapes it.
	 */
	virtual bool GetClipUnderlay(struct FDreamClipUnderlay& OutUnderlay)const override;
	/** is this UI element type support draw-call batching? */
	virtual bool SupportDrawCallBatching()const { return true; }
	/**
	 * Whether a change of this element's transform alone repaints it -- OnUpdateGeometry with the vertex positions marked
	 * changed, as pixel snapping does -- when nothing else is dirty. Asked by UpdateGeometry only on an update whose
	 * transform changed. A text drawing small-text coverage glyphs says yes, unless the move kept it on the device pixel
	 * grid (a whole-pixel translation at the same device scale, as scrolling is), since its quads are placed on that grid;
	 * a text kept on its font's field only by where it was (rolled, in a render layer) says yes once a move lets it draw
	 * from coverage again.
	 */
	virtual bool GetRepaintsOnTransformChange()const { return false; }

	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		EDreamEdgeAntiAliasing GetEdgeAntiAliasing()const { return EdgeAntiAliasing; }
	/** Whether this element anti-aliases its outline through its geometry; Default follows the project setting. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void SetEdgeAntiAliasing(EDreamEdgeAntiAliasing Value);
	/**
	 * One device pixel in this element's local units, when its outline is to be anti-aliased now, and 0 when it is not:
	 * switched off, a kind of element that has no outline to smooth (WantsEdgeAntiAliasing), a rect whose sides lie along
	 * the pixel rows and columns (HasRectilinearOutline), a world-space canvas (no one size of pixel), pixel snapping (the
	 * outline is on the grid already), or a canvas with no viewport yet.
	 */
	float GetEdgeAntiAliasingPixel()const;

	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		EDreamUIBlendMode GetBlendMode()const { return BlendMode; }
	/**
	 * How this element composites. Elements that composite differently never share a draw-call, so
	 * scattering blend modes through a screen costs draw-calls -- group them where you can.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI")
		void SetBlendMode(EDreamUIBlendMode Value);

	FORCEINLINE bool GetRequirePropertiesForMaterial_Size()const{ return PropertiesForMaterial & (1 << (int)EDreamVisualPropertiesForMaterial::Size); }
	FORCEINLINE bool GetRequirePropertiesForMaterial_CenterPosition()const{ return PropertiesForMaterial & (1 << (int)EDreamVisualPropertiesForMaterial::CenterPosition); }

	void AddMeshModifier(UDreamMeshModifierBase* InModifier);
	void RemoveMeshModifier(UDreamMeshModifierBase* InModifier);
	void MarkMeshModifierOrderChanged();

	/**
	 * A material to draw with in place of its own while set, by an effect that made it (a UDreamHoloFoil's); null puts its
	 * own back. Neither saved nor copied: the element's own material properties are left as the author set them.
	 */
	virtual void SetMaterialOverride(UMaterialInterface* InMaterial);
	UMaterialInterface* GetMaterialOverride() const { return MaterialOverride; }
protected:
	virtual bool LineTraceVisiblePixel(float InAlphaThreshold, FDreamUIHitResult& OutHit, const FVector& Start, const FVector& End)const;
	virtual bool ReadPixelFromMainTexture(const FVector2D& InUV, FColor& OutPixel)const { return false; }
protected:
	friend class FDreamVisualBatchMeshCustomization;

	/** enable properties for material */
	UPROPERTY(EditAnywhere, Category = DreamGUI, meta = (Bitmask, BitmaskEnum = "/Script/DreamGUI.EDreamVisualPropertiesForMaterial"))
	int8 PropertiesForMaterial = 0;
	/**
	 * How this element composites into what is already drawn. Honoured by DreamGUI's built-in shader;
	 * an element with a material of its own composites the way that material says, and this then only
	 * takes part in the batching decision.
	 */
	// In the Layer section of the widget's details, with its opacity and mask, rather than with the visual's own rows.
	UPROPERTY(EditAnywhere, Category = DreamGUI, meta = (DreamGUI_Section = "Layer", DreamGUI_Order = 20))
	EDreamUIBlendMode BlendMode = EDreamUIBlendMode::Alpha;
	/**
	 * Whether the outline of an element drawn as a mesh -- a polygon, shape, ring, path, line, custom mesh, a
	 * round-cornered or radially filled image, an image, texture or sprite turned off the pixel grid -- is anti-aliased by
	 * a strip one pixel wide along it. Text and RectBlock smooth their edges in the shader, so on them this changes nothing.
	 */
	UPROPERTY(EditAnywhere, Category = DreamGUI, AdvancedDisplay)
	EDreamEdgeAntiAliasing EdgeAntiAliasing = EDreamEdgeAntiAliasing::Default;
	/** One device pixel in local units, as the outline was last anti-aliased with; 0 when it was not. */
	float BuiltEdgeAntiAliasingPixel = 0.0f;
	/**
	 * Whether this kind of element draws an outline its geometry should anti-alias. False here: text and RectBlock smooth
	 * theirs in the shader. The mesh visuals say true, and so do an image, a texture and a sprite.
	 */
	virtual bool WantsEdgeAntiAliasing()const { return false; }
	/**
	 * Whether the outline runs only along the sides of the element's rect, as a plain, nine-sliced, tiled or linearly
	 * filled quad's does: those sides need no strip while they lie along the pixel rows and columns, as they do on an
	 * element nothing turns, and get one once a rotation or a tilt turns them off. False here; a round corner, a radial
	 * fill's cut and a mesh's slanted sides are smoothed however the element is turned.
	 */
	virtual bool HasRectilinearOutline()const { return false; }
	/** See SetMaterialOverride. */
	UPROPERTY(Transient, DuplicateTransient, TextExportTransient)
	TObjectPtr<UMaterialInterface> MaterialOverride = nullptr;
	TArray<TWeakObjectPtr<UDreamMeshModifierBase>> MeshModifierArray;

	/** texture for render this UI element */
	virtual UTexture* GetTextureToCreateGeometry();
	/** material to render this UI element. if CustomUIMaterial is not valid, then use this material. */
	virtual UMaterialInterface* GetMaterialToCreateGeometry();

	/** do anything before actually create or update geometry */
	virtual void OnBeforeCreateOrUpdateGeometry();
	/**
	 * Update a tint directly on the existing vertices, before clearing the geometry. Only offered when no other
	 * vertex data, modifiers or edge strips need rebuilding. False leaves the usual OnUpdateGeometry path in charge.
	 */
	virtual bool TryUpdateVertexTint(FDreamUIGeometry& InGeometry) { return false; }
	/** fill and update ui geometry */
	virtual void OnUpdateGeometry(FDreamUIGeometry& InGeo, bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged);
	virtual uint8 GetFontMark_WidgetPropertyDataForMaterial(){return 0;}
	/** Write anything this visual keeps in its widget property record beyond the common pixels; runs whenever the record is (re)written. */
	virtual void FillWidgetPropertyDataForMaterial_Extra(class UDreamUIDataAsTexture* DataAsTexture) {}
	virtual void OnRenderCanvasChanged(UDreamCanvas* InOldCanvas, UDreamCanvas* InNewCanvas) override;
	/** return true means any data dirty, then update geometry (go OnUpdateGeometry), otherwise return false. */
	virtual bool GetAnythingDirty()const;

	virtual void UpdateGeometry()override final;
	virtual void GetGeometryBoundsInLocalSpace(FVector2D& OutMinPoint, FVector2D& OutMaxPoint)const override;
	virtual void GetGeometryBounds3DInLocalSpace(FVector& OutMinPoint, FVector& OutMaxPoint)const override;

	/** texture for render this UI element */
	UFUNCTION(BlueprintImplementableEvent, Category = "DreamGUI", meta = (DisplayName = "GetTextureToCreateGeometry"))
		UTexture* ReceiveGetTextureToCreateGeometry();
	/** material to render this UI element. if CustomUIMaterial is not valid, then use this material. */
	UFUNCTION(BlueprintImplementableEvent, Category = "DreamGUI", meta = (DisplayName = "GetMaterialToCreateGeometry"))
		UMaterialInterface* ReceiveGetMaterialToCreateGeometry();
	/** do anything before actually create or update geometry */
	UFUNCTION(BlueprintImplementableEvent, Category = "DreamGUI", meta = (DisplayName = "OnBeforeCreateOrUpdateGeometry"))
		void ReceiveOnBeforeCreateOrUpdateGeometry();
	/** fill and update ui geometry */
	UFUNCTION(BlueprintImplementableEvent, Category = "DreamGUI", meta = (DisplayName = "OnUpdateGeometry"))
		void ReceiveOnUpdateGeometry(UDreamUIGeometryHelper* InGeometryHelper, bool InTriangleChanged, bool InVertexPositionChanged, bool InVertexUVChanged, bool InVertexColorChanged);

private:
	/** local space vertex position changed */
	uint8 bLocalVertexPositionChanged : 1;
	/** vertex's uv change */
	uint8 bUVChanged:1;
	/** triangle index change */
	uint8 bTriangleChanged:1;
	uint8 bTextureChanged:1;
	uint8 bMaterialChanged:1;
	uint8 bMeshModifierOrderChanged:1;
	FVector LocalMinPoint3D = FVector::ZeroVector, LocalMaxPoint3D = FVector::ZeroVector;
	void CalculateLocalBounds();
	UPROPERTY(Transient)TObjectPtr<UDreamUIGeometryHelper> GeometryHelper = nullptr;
};
