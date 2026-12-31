---
title: "Custom meshes, sprites and atlases"
description: "The geometry and image data behind DreamGUI visuals: custom meshes and mesh sources, the canvas mesh and direct meshes, sprite data and the two atlas kinds, sequence players, data textures and the static mesh cache, with their defaults, costs and failure modes."
---

A visual answers "what is drawn"; this page answers "where the vertex and image data comes from". Three things that are easiest to mix up:

- A `Sprite` visual holds no image itself; it references a piece of sprite data to know which part of the atlas to draw;
- A `StaticMesh` cannot read the mesh data of a `UStaticMesh` at runtime; it needs a cache baked at edit time first;
- `CustomMesh` geometry is not necessarily a rectangle; a "mesh source" generates it on the spot when the geometry updates.

The only related visual tags `.dui` can write directly are `Sprite`, `Texture` and `StaticMesh` (2D lines are `Line2DRaw` / `Line2DChildren`); `CustomMesh` deliberately has no tag, and most of the rest are C++ and asset types. For a visual's drawing path, batching, backend differences and effects see [Rendering, blending, masks, gradients and effects](rendering.md); for authoring `.dui` nodes see [Writing interfaces in `.dui` text](../authoring/dui.md).

<a id="custom-mesh"></a>

## Custom meshes

<a id="mesh-and-source"></a>

### Meshes and mesh sources

`UDreamCustomMesh` (a subclass of `UDreamVisualBatchMesh`) does not assemble a rectangle itself: it outsources geometry generation to its `CustomMesh` property, a `UDreamUICustomMeshSource` (abstract base class, `EditInlineNew`, can be created inline). The class is `NotBlueprintable`, but the mesh source is `Blueprintable`, so it can be written as a Blueprint class and then put into the property.

| Method (`UDreamUICustomMeshSource`) | Blueprint event | Purpose |
| --- | --- | --- |
| `OnFillMesh(...)` | `ReceiveOnFillMesh`, display name *OnCreateMesh* | Fill vertices and triangles into the canvas geometry. |
| `GetHitUV(...)` | `ReceiveGetHitUV`, display name *GetHitUV* | Convert a point on a hit triangle to a UV; by default `GetHitUVbyFaceIndex(InDreamMesh, FaceIndex, HitPoint, OutUV)` performs barycentric interpolation. |
| `SupportDrawcallBatching()` | `ReceiveSupportDrawcallBatching`, display name *SupportDrawcallBatching* | Whether this kind of mesh can batch with 2D elements; default `false`. |

When these hooks are called, `InDreamMesh` is the `UDreamVisualBatchMesh` being drawn. The base implementation does nothing; the source forwards only to the Blueprint event for "a class compiled from a Blueprint" or a non-native class, and C++ subclasses override the virtual functions directly. Fill geometry with the tools of the base class `UDreamUIGeometryHelper`:

- `AddVertexSimple(Position, Color, UV0)`, `AddVertexStruct(Vertex)` add vertices;
- `AddTriangle(Index0, Index1, Index2)` adds a triangle;
- `SetMesh(Vertices, Indices)` replaces the whole block;
- `AddVertexTriangleStream(VertexStream)` appends a triangle stream.

**Geometry scales with the widget's size.** Both built-in sources read `Widget->GetWidth()`, `GetHeight()` and `GetPivot()` to generate vertices rather than reading a rectangle of their own, so the shape stretches when the widget rectangle changes; to keep a fixed shape, constrain the widget size.

| Built-in source (display name) | Properties and defaults | Notes |
| --- | --- | --- |
| `DreamCustomMeshSource Cylinder` | `CylinderArcAngle`: −180…180, default `45` | Bends the rectangle into a stretch of cylinder surface: the radius equals the widget width divided by the arc angle (in radians), and the segment count is interpolated between 4 and 32 by the arc angle. |
| `DreamCustomMeshSource CurvyPlane` | `Segment`: 1…200, default `10`; `ShapeCurve`, default three keys `(0,0) → (0.5,1) → (1,0)`; `CurveScale` default `100` | Raises or lowers the plane along the width by the curve; a larger `Segment` is smoother. |

Both built-in sources are 3D geometry and return `false` from `SupportDrawcallBatching()` by default, so they are not batched into the same draw call as flat 2D elements. They use edge anti-aliasing; without MSAA the outline is smoothed along the mesh edge path, see [the anti-aliasing notes on the rendering page](rendering.md#anti-aliasing).

<a id="no-dui-tag"></a>

### Why there is no `.dui` tag

`UDreamCustomMesh` has no `DECLARE_DREAM_GUI_VISUAL`. The reason given in the source is direct: it draws "what the source hands it", and the `.dui` language has no way to write the source; with a `CustomMesh` tag, the widget you write would only "draw nothing and not explain why". The derived class `UDreamUMGWidget` has the `UMGWidget` tag because what it hosts is a property.

The tradeoff is guarded in both directions by the automated test `DreamGUI.Text.EveryVisualIsSpellableOrIsDeliberatelyNot`: every concrete visual either has a `.dui` tag or is listed in the exception list of "deliberately given no tag" (with a reason); if a class on that list ever gets a tag, the test fails too. The designer palette can still add the *Custom Mesh* visual; it just cannot be written into `.dui`. For UMG interop see [Embedding UMG in DreamGUI](umg-interop.md).

<a id="canvas-mesh"></a>

## The canvas mesh and direct meshes

<a id="mesh-component"></a>

### The mesh that holds the geometry

`UDreamUIMeshComponent` is not a visual for authors to attach; it is the `UMeshComponent` the canvas uses to hold geometry. It divides render sections into five kinds:

| Section type | Purpose |
| --- | --- |
| `Mesh` | Ordinary 2D geometry batched by the canvas. |
| `DirectMesh` | Direct mesh visuals, such as `StaticMesh` and `NiagaraSystem`. |
| `PostProcess` | Post-process visuals. |
| `ChildCanvas` | Nested child canvases. |
| `Group` | Open/close markers for layer groups or composition groups; the content inside a group is drawn into its own texture first. |

Geometry refresh does in-place patching here (`TryPatchMeshSection`) and claims pooled sections (`ClaimPooledMeshSections`); the mesh section counts and vertex/index byte counts reported by `DreamGUI.Memory` come from it. For draw and data update statistics in `DreamUI.Stats` see [Using the editor debugging tools](../tools/editor-debugging.md).

<a id="direct-mesh"></a>

### Multiple sections and per-frame vertices for direct meshes

`UDreamVisualDirectMesh` is the base class for direct mesh visuals. By default it is one draw call per visual, but it can override `GetSegmentCount()` to split into multiple sections, each with a mesh section and a draw call; each section can override `GetSegmentShading()` to let the canvas set shading (built-in shader or material, clip data, mask texture and blend mode), and can override `WantsFrameRefresh()` / `RefreshMeshSegments()` to write its own vertices every frame before the canvas sends the mesh sections.

`StaticMesh` takes this path; Niagara visuals are built on it too, so each renderer in a Niagara system is a separate section, see [Niagara visuals](rendering.md#niagara). Direct meshes do not take part in 2D batching; for the specific limits that texture masks, layer groups and render layers impose on them see [Rendering](rendering.md#batching-rules).

<a id="2d-lines"></a>

### 2D lines

`UDream2DLineRendererBase` (`DreamGUIExtensions`, abstract, `NotBlueprintable`) is the common base class of the two `.dui` tags `Line2DRaw` and `Line2DChildren`. It inherits `UDreamImage`: lines are also drawn with a brush (image or material), only the vertices are generated along a point list instead of a rectangle.

| Property | Default | Notes |
| --- | --- | --- |
| `LineWidth` | `10` | Line width, minimum 0; `LineWidthTo(Value, Duration, Delay)` can tween it. |
| `EndType` | `Cap` | `None`, `Cap` (adds an end cap at each end), `ConnectStartAndEnd` (joins start and end, at least 3 points). |
| `bEndCapSizeAffectByLineWidth` | `false` | Only effective for `Cap`: whether the end caps scale when the line width is greater or less than the brush width. |
| `LineWidthOffset` | `0.5` | 0…1; pushes the visible line width along the travel direction for a flowing look. |

The base class "abstains" from preferred width and height (`GetPreferredWidth` / `GetPreferredHeight` cancel `UDreamImage`'s answer), because the brush cannot say how long the line is; the points decide the length. `Line2DRaw`'s points are supplied by the author, so it gives a real size again. Its outline is not a rectangular outline; edge anti-aliasing follows its own outline.

<a id="sprite-data"></a>

## Sprite data

**A sprite is "a small piece of a larger atlas".** `UDreamUISpriteData` (base class `UDreamUISpriteData_BaseObject`, abstract) stores where this piece comes from and how it is packed:

| Member | Notes |
| --- | --- |
| `SpriteTexture` | Source texture; used to generate the atlas when packing statically, and copied from at runtime into the dynamic atlas. |
| `SpriteInfo` | `FDreamUISpriteInfo`: `Width` / `Height` (`uint16`), `Border` / `Padding` (`FMargin`), plus `MinUV` / `MaxUV` and `BorderMinUV` / `BorderMaxUV` for nine-slice borders. |
| `PackingType` | `Static` or `Dynamic` (default). |
| `PackingAtlas` / `AtlasTextureIndex` | `Static` only: which `UDreamUIStaticSpriteAtlasData` it goes into, and its index in that atlas's texture array. |
| `PackingTag` | Dynamic packing only: sprites with the same tag are packed into the same dynamic atlas group; default `"Main"`. |
| `bUseEdgePixelPadding` | Default `true`: keeps edge pixel padding between adjacent sprites in the atlas to avoid sampling color bleeding. |

Color is not on the sprite data, it is on the visual that draws it; `UDreamSprite`'s `DrawType` (`Normal`, `Sliced`, `SlicedFrame`, `Tiled`, `Filled`), `PixelsPerUnitMultiplier`, `FillMethod`, `FillAmount` and so on belong to the visual, not the data. Nine-slice margins are decided by `SpriteInfo`'s `Border`.

A few entry points:

- `CreateDreamUISpriteData(Outer, Texture, Border, PackingTag = "Main")` can create sprite data from a `UTexture2D` at runtime;
- `GetDefaultWhiteSolid()` / `GetDefaultFrameRect()` are the built-in solid white and frame sprites;
- `ReloadTexture()` re-resolves the texture and UVs after the source texture changes (not supported for static atlases);
- `GetPackingTag()` / `HavePackingTag()` read the tag.

<a id="packing-tag-none"></a>

### `PackingTag = None` and fallback on failure

- For a dynamically packed sprite, `IsIndividual()` is true when `PackingTag` is `None` (and there is no `PackingAtlas`): the sprite is no longer packed, and the visual samples `SpriteTexture` directly as an ordinary texture, behaving much like a `Texture` visual. The default `PackingTag` row is hidden by `DreamGUI_Hidden`; under `Dynamic` it is edited by a row in the `AtlasPacking` category instead: you can type a tag directly or choose from the existing tags; there is also an *Open Atlas Viewer* button beside it.
- **The source texture must be `BGRA8`.** The atlas is `PF_B8G8R8A8`; when the source format is not `BGRA8` it cannot be copied into the atlas, so the source warns and automatically clears `PackingTag` to `None`, falling back to an individual texture.
- When dynamic packing does not fit (for example, the source is larger than the maximum atlas allowed for that tag), `PackSprite` returns failure; the source likewise warns, clears `PackingTag` to `None` and reloads the texture.
- `PackingType = Static` with an empty `PackingAtlas` does not fall back to dynamic packing: the static branch of `InitSpriteData` takes the atlas texture only when there is an atlas and does not read the source texture instead, so the visual gets no texture. Always specify an atlas for static sprites.

<a id="atlas-types"></a>

## The two atlas kinds

<a id="static-atlas"></a>

### Static atlases

`UDreamUIStaticSpriteAtlasData` (`NotBlueprintable`, `NotBlueprintType`, asset only) packs the sprites added to it into one atlas texture or a set of atlas textures (`AtlasTextureArray`) in the editor and at cook time, and saves the merged pixel data and sizes into the asset. There is no packing cost at runtime and mipmaps are supported; the price is that sprites cannot be added at runtime, and changing a source texture or adding/removing sprites makes the atlas re-pack in the editor.

| Setting | Default | Notes |
| --- | --- | --- |
| `AtlasTextureUseSRGB` | `true` | Whether the generated atlas textures are used as sRGB. |
| `AtlasTextureFilter` | `Trilinear` | Filter mode of the generated atlas textures. |
| `SpaceBetweenSprites` | `2` | Pixel spacing between sprites. |
| `EdgePixelPadding` | `2` | Edge pixel padding width. |
| `MaxTextureSize` | `2048×2048` | Upper limit of a single atlas texture; starts at `32×32` and doubles as needed; starts the next page when full. |

The atlas packs by page: exceeding one page's capacity creates the next texture array element until all sprites fit; if a sprite cannot fit within `MaxTextureSize`, `PackAtlas` returns failure directly, this packing run produces no atlas, and it reports an error in the editor and the log once (only once per packing run). Remove the oversized sprite or split it across several atlases. A static atlas caches its own copy of mip pixel data (`TexturePixelData` and `TexturePixelDataMD5`) to restore the texture when re-packing.

<a id="dynamic-atlas"></a>

### Dynamic atlases

Dynamic atlases are grouped by `PackingTag` and held by `UDreamUIDynamicSpriteAtlasManager` (a `UEngineSubsystem`), with tags as the keys of `AtlasMap`. Each group is a set of pages of `UTexture2D` (one square texture per page), each page with a MAXRECTS bin packer; the data lives in `FDreamUIDynamicSpriteAtlasData`: `AtlasTextureArray`, `AtlasBinPackArray`, `SpriteDataArray` sorted by least-recently-used, and `RenderSpriteArray` recording what is currently sampling the group.

Atlas sizes and texture parameters come from `DefaultAtlasSetting` (`FDreamUIAtlasSettings`) in *Project Settings ▸ Plugins ▸ DreamUI*, and can be overridden per tag in `AtlasSettingForSpecificPackingTag`; for the configuration see [Configuring Project Settings and default assets](../start/settings.md). Defaults:

| Setting | Default |
| --- | --- |
| `AtlasTextureMaxSize` | `2048×2048` |
| `AtlasTextureUseSRGB` | `true` |
| `AtlasTextureFilter` | `Trilinear` |
| `SpaceBetweenSprites` | `2` |

**The packing order is "reuse first, reclaim next, add a page last".** `PackSprite` tries existing pages first; if it does not fit, it uses `RenderSpriteArray` to see what is still in use, reclaims unused sprites, repacks the page from the surviving sprites and retries; only if it still does not fit does it add a page. "Unused" is not a guess: `RenderSpriteArray` records every element currently sampling this atlas, and each element can state which sprite it draws; only sprites that no one names can be reclaimed.

**How repacking works and what it costs:**

- The `MAXRECTS` bin packer has no "return one rectangle" operation, so reclaiming can only repack the surviving sprites into existing pages (`RepackPages`), picking from the oldest first in LRU order; `TouchSprite` maintains that order.
- Repacking moves the rectangles of surviving sprites, so all their UVs are stale; `NotifyRenderSpritesAtlasChanged` notifies each element still drawing to fetch its UVs again (`ApplyAtlasTextureChange`).
- Repacking does not clear pixels: no element samples the positions of reclaimed sprites, and the next sprite placed there overwrites them; clearing a whole page would upload the whole page, which the source deliberately does not do.
- `DropEmptyPages` drops only trailing empty pages; **the first page is always kept**.
- A sprite is packed again the next time it is used; a sprite that does not fit after repacking logs a warning and falls back to "unpacked", and is packed again the next time it is used.

There are three tiers of explicit memory release:

| Entry point | Effect |
| --- | --- |
| `DisposeAtlasByPackingTag(Tag)` | Releases the atlas textures for that tag and removes the map entry (the sprites themselves stay). The header comment states the default `Main` is not allowed to be released; the 1.1.0 implementation has no extra `Main` guard, so make sure nothing on screen is drawing those pages before calling it. |
| `TrimAtlasByPackingTag(Tag)` | Releases the pages for that tag only when `RenderSpriteArray` is already empty (nothing is drawing); keeps the entry and the tag settings. Returns `false` when there are no pages to release. |
| `TrimUnusedAtlases()` | Runs the operation above for every tag and returns how many atlas pages were released. |
| `EvictUnusedSpritesByPackingTag(Tag)` | Reclaims only sprites nothing is drawing and repacks, without emptying the whole group; returns the number of sprites reclaimed; drops trailing empty pages when pages free up. |

**Dynamic atlases do not shrink on their own.** Only the "need a page but reclaim first" path repacks automatically; to be sure video memory goes back to the system, call `TrimAtlasByPackingTag` or `TrimUnusedAtlases` yourself at points such as level transitions or closing the interface that owns a tag (or use `EvictUnusedSpritesByPackingTag` for a tag you want to keep). After `DisposeAtlasByPackingTag`, the group's sprites are marked "uninitialized" again and are re-added and packed on demand the next time they are used.

Fixes in 1.1.0: a packaged game keeps default sprite assets from being garbage collected and can recover when an atlas page is missing or a material falls back. `DreamGUI.Memory` reports the page count of each sprite atlas.

<a id="sequence-players"></a>

### Sequence players

Sprites and textures can both play frame by frame. Three classes share the clock of `UDreamImageSequencePlayer` (an abstract behavior component):

| Class | Module | Required visual |
| --- | --- | --- |
| `UDreamImageSequencePlayer` (abstract) | `DreamGUI` | — |
| `UUISpriteSequencePlayer` | `DreamGUI` | `Sprite` visual |
| `UUISpriteSheetTexturePlayer` | `DreamGUIExtensions` | `Texture` visual |

Base-class defaults: `Fps = 24` (ClampMin 0.0001; the comment says it must stay above zero and entry points using `Fps` pull it back above zero), `bLoop = true`, `bPlayOnStart = true`, `bAffectByGamePause = false`, `bAffectByTimeDilation = false`, and `bPreviewInEditor = true` in the editor. Entry points: `Play()`, `Stop()`, `Pause()`, `SeekFrame(Frame)`, `SeekTime(Seconds)`, `GetIsPlaying()`, `GetDuration()`, `SetFps()`, `SetLoop()`. It advances time through a `UDreamTweener` update callback, so it does not run on its own without a tween manager, see [Animation](animation.md).

- `UUISpriteSequencePlayer`: `SpriteSequence` is an array of `UDreamUISpriteData_BaseObject`; `bSnapSpriteSize` defaults to `true`, setting the widget's size to the sprite's size when a frame plays; `SetSpriteSequence` / `SetSnapSpriteSize` can change it at runtime. Adding it from the designer palette requires the visual to be `Sprite`.
- `UUISpriteSheetTexturePlayer`: treats a grid texture as a sequence; `WidthCount` / `HeightCount` both default to `8`, meaning the number of cells horizontally and vertically; the two counts derive the per-cell UV size and one whole cycle's duration, and `SetWidthCount` / `SetHeightCount` re-derive immediately and affect the animation currently playing. Requires a `Texture` visual.

<a id="data-textures"></a>

## Data textures

Shaders on the GPU need to read data the CPU computes every frame for every widget, every clip layer and every rectangle block; DreamGUI puts that data into a "data texture" that shaders read by row or block with `Load`.

| Type | Role |
| --- | --- |
| `UDreamUIDataAsTexture` | A `UDataAsset` that hands out texture rows in blocks: `Init(BlockSizeInByte, PixelFormat, InitialTextureHeight = 32)`, `RegisterBuffer()` takes a block, `UpdateBlock(Location, Data)` writes it, `UnregisterBuffer(Location)` returns it; in batch mode `PrepareForBatchUpdate()` → several `UpdateBlock` → `Flush()` sends them together. `GetDataTexture()` gives the underlying texture. |
| `UDreamUIDataTexture` | The actual texture underneath, a `UTexture` subclass, `Transient`, not a Blueprint type, created only at runtime, never saved or duplicated. Entry points: `Initialize(Width, Height, Format, BytesPerPixel)`, `Grow(Height)` (grows only), `Upload(Updates)`, `MakeReadOnly()`, `GetTextureForDraws()`. |

The pixel formats are `EDreamUIDataAsTexturePixelFormat`: `R8`, `R16`, `R32`, `R8G8B8A8`, `R16G16B16A16`, `R32G32B32A32`. One `Upload` takes a batch of `FDreamUIDataTextureUpdate`, each describing a few pixels on one row, or the same span of pixels repeated over consecutive rows (`Rows`).

**It replaces `UTexture2DDynamic`'s "swap the object" approach.** When rows run out, the render thread moves the data into a new, taller texture; in the same command it points the texture references bound by materials, material instances and built-in shaders at the new allocation, so anything sampling this texture follows automatically — no need to reset parameters, rebuild draw calls or refresh the RHI. The old `UTexture2DDynamic` swapped in a new object, so every material instance and every render-thread copy was easy to miss, leaving them holding a texture that had already been freed. `UDreamUIDataTexture` deliberately keeps its size out of a UPROPERTY: it is created in the transient package, never saved or duplicated; even if duplicated elsewhere, the copy has no size and does not create resources. It does not shrink either.

Do not confuse this with [materials and render-thread proxies](rendering.md#material-proxy): the material proxy explains "who answers material parameters"; the data texture explains "which texture the data lives on". For data update statistics and batching switches see [moving data and related switches](rendering.md#data-texture-updates).

<a id="static-mesh-cache"></a>

## The static mesh cache

`UDreamStaticMesh` wants to draw a `UStaticMesh` in the UI but cannot read the engine's mesh data at runtime, so a `UDreamUIStaticMeshCacheData` asset is baked in the editor first:

- Set its `MeshAsset` in the details panel; it bakes the mesh into `VertexData` (`FDreamUIStaticMeshVertex`: `Position`, `TangentX`, `TangentZ`, `Color`, `UV0`–`UV3`), `IndexData`, `Material` and `MeshBounds`.
- `EnsureValidData()` re-bakes from `MeshAsset` in the editor; in cooked builds it does nothing because the data is already saved with the asset. `InitFromStaticMesh` / `ClearMeshData` are for internal editor use.
- The preferred size is spread from the mesh bounds onto the UI plane; `UDreamStaticMesh` is a direct mesh visual, one draw call per instance.

`UDreamStaticMesh`'s knobs:

| Property | Default | Notes |
| --- | --- | --- |
| `MeshCache` | empty | Required static mesh cache asset. |
| `VertexColorType` | `NotAffectByUIColor` | `MultiplyWithUIColor` multiplies the mesh vertex color by DreamGUI's color parameter; `ReplaceByUIColor` replaces the mesh vertex color with the UI color; `NotAffectByUIColor` uses only the mesh's own vertex color and ignores the UI color. |
| `ReplaceMaterial` | empty | The mesh uses its cache material by default. Set `ReplaceMaterial` to override it. Clearing the field in Details or calling `SetReplaceMaterial(nullptr)` restores the current cache material. `GetRenderMaterial()` returns the material in use. `GetOrCreateDynamicMaterialInstance()` warns and returns null when no material is available. |

To tint a visible mesh at runtime, use a material that reads vertex color and choose `ReplaceByUIColor` or `MultiplyWithUIColor`. Changes to `Color`, alpha, inherited tint or opacity take effect on the next canvas update. Multiplication always starts from the cached vertex colors, so repeated changes do not accumulate. Switch to `NotAffectByUIColor` to restore the original colors without changing the mesh or material.

When the cache is empty, vertices or indices are empty, or the vertex count reaches the limit a draw call can index (`LEXUI_MAX_VERTEX_COUNT`, default `65535`), `HaveValidData()` returns `false` and nothing is drawn; the over-limit case reports an error once per mesh and suggests using a smaller mesh, or enabling the 32-bit index buffer in `DreamGUI.Build.cs` (the definition of `LEXUI_USE_32BIT_INDEXBUFFER` in the source file is commented out by default; recompiling the plugin is required). This visual carries the `Experimental` flag; its display name in the palette is *Static Mesh (Experimental)*; its `.dui` tag is `StaticMesh`.

<a id="limits"></a>

## Limits and troubleshooting

- `CustomMesh` does not exist in `.dui`; this is a decision guarded by a test. An empty custom mesh source draws nothing and reports no error automatically, so remember to give `CustomMesh` a source.
- Custom mesh sources read the widget's width, height and pivot, so the shape scales with the widget rectangle; the two built-in sources are 3D geometry and do not batch by default.
- Sprite source textures must be `BGRA8`; statically packed sprites should use `PackingType = Static` and specify `PackingAtlas`; do not count on an automatic fallback to dynamic packing.
- A failed dynamic pack clears `PackingTag` to `None` automatically, after which the sprite is drawn as an individual texture; to re-pack, set the tag back in the editor and save, or switch to a `BGRA8` source texture that fits.
- Static atlases cannot add sprites at runtime; a single sprite exceeding `MaxTextureSize` makes the whole packing run fail (one error); `MaxTextureSize` only applies in the editor and at cook time.
- Dynamic atlases do not shrink pages automatically; release with `TrimAtlasByPackingTag` / `TrimUnusedAtlases` / `EvictUnusedSpritesByPackingTag`, and make sure nothing on screen is drawing those pages before calling them. `DisposeAtlasByPackingTag`'s protection for the default tag `Main` exists only in the header comment; the 1.1.0 implementation does not intercept it.
- A dynamic atlas's `RenderSpriteArray` decides what counts as "still in use"; a sprite whose sprite data exists but that no visual draws can be reclaimed, and is packed again the next time it is used.
- `UDreamUIDataTexture` only grows and `Grow` never shrinks; a `UDreamUIDataAsTexture` data block must be returned with `UnregisterBuffer` when no longer used.
- The `StaticMesh` cache must be baked in the editor; changing `MeshAsset` at runtime does not re-bake automatically — go back to the editor and save. When the vertex count exceeds the limit, reduce faces first, or enable the 32-bit index buffer in the plugin source and recompile.
- Sequence players advance through `UDreamTween` update callbacks; check whether the world has a tween manager. A sequence that sits still is usually not an `Fps` problem (`Fps` at or below zero is pulled back up). For the `DreamGUI` log category, statistics and memory reports see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md) and [Using the editor debugging tools](../tools/editor-debugging.md).
