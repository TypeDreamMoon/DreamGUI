---
title: "Rendering, blending, masks, gradients and effects"
description: "DreamGUI's drawing paths, batching, materials and color space, plus the entry points, defaults, backend differences and failure surfaces of the 27 blend modes, layer groups, clip masks, gradients, layer styles, background effects, mesh modifiers and Niagara visuals."
---

DreamGUI's image is determined together by `DreamGUIRenderer` and the visuals and behavior components attached to controls: the canvas batches the widget tree into draw calls, the renderer draws it onto the screen, world or a render target; blend modes, masks, gradients and effects change the final pixels at the visual element layer. This page follows the order "who draws → how it batches → how it composites → what effects can be added → on which backends it degrades" to explain common entry points, defaults and limits.

This is a reference page, not a tutorial. Before doing anything, confirm which render backend your canvas uses; the difference between the two world-space backends directly determines which effects are unavailable. For engine and platform verification scope see [Packaging, platforms and known limits](../troubleshooting/platforms.md), and for what 1.1.0 added on the rendering side see [What changed in 1.1.0](../changelog/release-1-1-0.md).

<a id="render-paths"></a>

## Render paths

<a id="who-draws"></a>

### Who draws a tree

The renderer `FDreamUIRenderer` is a scene view extension (`FSceneViewExtensionBase`) in the `DreamGUIRenderer` module. It depends only on public engine headers and reads scene depth through public scene texture APIs; its order among other view extensions is determined by `PriorityInSceneViewExtension` in Project Settings, with larger values coming earlier. It logs to `LogDreamGUIRenderer`, and `stat DreamGUI` shows its counters too.

The root canvas's `RenderMode` determines who draws:

| Mode | Name in editor | Drawn by | Result |
| --- | --- | --- | --- |
| `ScreenSpaceOverlay` | Screen Space Overlay | DreamGUI renderer | Drawn to the viewport after the scene; multiple screen-space roots in the same world are sorted by `SortOrder` |
| `WorldSpace_DreamUI` | World Space - DreamUI Renderer | DreamGUI renderer | Drawn after the scene in DreamUI's order; unlit, unaffected by post-processing, can be occluded by scene depth according to `BlendDepth` |
| `WorldSpace` | World Space - UE Renderer | Engine render pipeline | Canvas meshes are ordinary scene primitives, participating in lighting, fog, occlusion and post-processing, sorted by translucent rules |
| `RenderTarget` | Render Target | DreamGUI renderer | Drawn to a `UTextureRenderTarget2D` through the canvas's own render commands |

Nested canvases inherit the root canvas's render mode; `SetRenderMode` takes effect only on the root canvas. The renderer cannot share render data between two incompatible render modes: when a tree is attached under a canvas with an incompatible mode, its render data is recreated. For how to choose between the two world-space backends and how to place world components, see [Spatial UI, world space and screen markers](../spatial/world-space.md).

<a id="render-target"></a>

### Render target canvases

`RenderTarget` mode draws the canvas into a target; when no target is assigned it uses the canvas's own `AutoRenderTarget` (not saved, not copied). It is drawn by an independent render command that executes after mesh sections change, independent of whether the world it lives in is rendered by a view, so it updates even when no camera renders the world. Related defaults:

| Property | Default | Effect |
| --- | --- | --- |
| `RenderTargetClearColor` | transparent | Clear color for each update; even if the last drawable widget has disappeared, the target is cleared to this color |
| `RenderTargetUpdateMode` | `Automatic` | `Automatic` draws only on changes, `Always` draws every frame, `WhenRequest` draws only on `RequestUpdateForRenderTarget`; under `WhenRequest` the previous image remains until an update is requested |
| `RenderTargetSizeMode` | `RenderTargetFitToCanvas` | The target follows the canvas; `CanvasFitToRenderTarget` does the reverse; can also be set to `None` |
| `RenderTargetResolutionScale` | 1 | Resolution multiplier when the target follows the canvas |

To display the drawn content, place a `CanvasRenderTargetPreviewer` visual in another tree, or in the level use `UDreamUIRenderTargetGeometrySource` to generate plane, cylinder or static mesh geometry, together with `UDreamUIRenderTargetInteraction` to receive clicks. `UDreamRetainerBox` is also built on a render target canvas (the canvas on the same control turns on `bForceRenderToTarget`, and the update mode can use `WhenRequest`): it retains the subtree into a texture, uses `Phase` / `PhaseCount` to spread redraws across frames, and `RequestRender()` forces a redraw; the retained subtree is composited first and then `GroupRenderOpacity` is applied to the whole, so a group of overlapping child controls fading out together does not show through each other.

<a id="open-screen-budgeted"></a>

### Opening large screens across frames

`OpenScreenBudgeted(PageClass, OwningPlayer, SortOrder)` on the screen UI subsystem splits one page creation across frames and returns a creation request. Bind `OnFinished` on the request immediately after calling; `GetPage` gives the published instance only when the state is `Ready`; `Failed` and `Cancelled` have no page. Call `Cancel` when the navigation intent changes; cancellation takes effect only at a scheduling boundary and does not interrupt a callback currently executing. A world already being destroyed rejects submission and returns an empty handle.

The frame budget is controlled by project settings: `CreationFrameTargetMs` defaults to `33.3`, the frame time the creation process may fill; `CreationBudgetMs` defaults to `2`, the minimum creation budget per frame. Setting the target to 0 uses a fixed `CreationBudgetMs`. Asset loading is asynchronous, so construction and callbacks may still exceed the budget; Verbose logs of `DreamGUI` record steps that exceed it, and a successful publish logs a `Budgeted screen` line. `Ready` only means the page has been attached to the screen, not that the GPU has presented a frame; keep the old page usable before it enters `Ready`, and switch focus and navigation in the callback.

<a id="pso-precaching"></a>

### PSO precaching

Console variable `dreamgui.PSOPrecache` defaults to `1` (`0` turns it off, each pipeline is compiled by the first frame that draws with it; `2` turns it on and logs each pipeline precached per target). It relies on the engine's `r.PSOPrecaching`; when that switch is 0 or the RHI does not support PSO precaching, nothing is precached. On the first draw to a given target format and sample count, DreamGUI collects its own built-in pipelines used for that target — batches, compositing, post-processing, background effects, blur, pixel sorting, layer styles, HDR encoding and so on — and hands them to the engine's precache thread all at once; on supported platforms DreamGUI requests it proactively and does not depend on the engine's global shader collector. The request writes a line under `LogDreamGUIRenderer` reporting the target format, sample count and pipeline count.

It does not cover pipelines for materials used in canvas drawing (those belong to the material system), nor pipelines that the first frame drawing to that target must use — the request is issued on that frame and cannot complete in time. First launch on mobile may therefore hitch, and has to rely on the engine pipeline cache shipped with the game (`PipelineFileCache`); for platform notes see [Packaging, platforms and known limits](../troubleshooting/platforms.md).

<a id="fsr-frame-generation"></a>

### Coexisting with FSR frame generation

In a standalone game on UE 5.8, DX12 and FSR 4.1.2, if a `ScreenSpaceOverlay` canvas disappears on alternate frames while UMG remains visible, first try `r.FidelityFX.FI.Enabled 0`: disable frame generation, keep super resolution. If the flicker disappears, turn frame generation back on and try `r.FidelityFX.FI.CaptureDebugUI 1`. Verify in a game window outside PIE; FSR 4.1.2 skips frame interpolation in editor viewports.

With the engine swap chain (`r.FidelityFX.FI.OverrideSwapChainDX12=0`), FSR redraws Slate even when UI Extraction is selected. With FSR's own swap chain, FSR redraws Slate only when UI Extraction and async workloads are both off. Enabling either selects native presentation. The second Slate draw includes UMG but skips DreamGUI's scene view extension. `CaptureDebugUI` copies the overlay from the first draw to the second. When Slate redraw is active and capture is off by default, DreamGUI enables capture while a screen-space root has content and frame generation is running. Explicit values, including 0, take precedence. To keep capture enabled, add the following setting to `Config/DefaultEngine.ini`.

```ini
[ConsoleVariables]
r.FidelityFX.FI.CaptureDebugUI=1
```

<a id="batching-and-layers"></a>

## Batching, render layers and instancing

<a id="batching-rules"></a>

### Batching rules

The canvas collects visual elements in hierarchy order and merges adjacent elements whose material, texture and blend mode are all the same into one draw call. The rules for "adjacent and mergeable" are roughly as follows:

- **2D elements** may overlap, so they can be batched safely; whether an element is 2D is judged in canvas space, requiring the Z position and X and Y rotations to be below `AutoBatchThreshold` (*Project Settings ▸ Plugins ▸ DreamUI*, default `0.01`).
- **3D elements** cannot reliably determine overlap and can only be merged into the draw call at the end of the list; controls with depth, yaw or pitch therefore leave the 2D path.
- Elements with different blend modes do not share a draw call; elements using the built-in shader use the visual element's `BlendMode`, while elements with a material have their actual blend determined by the material.
- Text styles (outline, glow, etc.) are stored per control in the canvas's control property texture; texts with different styles can still be merged into the same draw call.
- Direct mesh visuals such as `StaticMesh` each take one draw call.

An update only traverses controls that requested changes: geometry changes patch the corresponding section in place, controls that only moved keep existing draw calls and update only vertices and bounds. `DreamUI.Stats` counts these paths separately. Rect writes are batched by world at the root canvas stage; unclipped canvases in the same world share one read-only empty clip row, and a private row is allocated only when real clipping or a group mask first appears. When the draw texture holding gradient rows grows, in-progress rendering continues using the old allocation until its render pass ends.

<a id="data-texture-updates"></a>

### Moving data and related switches

In `DreamUI.Stats`, `DataTextureUpdates` is the number of logical writes, `DataTextureCommands` the number of commands actually submitted to the texture resource, and `DataTextureRegions` and `DataTextureRegionBytes` count the actual update spans (including gaps included during merging, but not resource creation and growth). `UploadedBytes` counts all submitted payload, including mesh changes. Common switches for comparison:

| Variable | Default | When set to 0 |
| --- | ---: | --- |
| `r.DreamUI.RectTintOnly` | 1 | Shape rows are rebuilt together when vertex color changes |
| `r.DreamUI.BatchRectRows` | 1 | Rect writes are submitted immediately, unless the caller owns the batch itself |
| `r.DreamUI.CompactCanvasTextures` | 1 | Each table allocates 128 private rows first when a new canvas is created |
| `r.DreamUI.RefreshWorldRootMoves` | 1 | Rebuild when a world-space root moves, instead of keeping the section from before the translation |
| `r.DreamUI.DeferRefreshCombine` | 1 | Merge section geometry before making patch decisions |
| `r.DreamUI.ParallelGeometryRefreshMin` | 1024 | Collect geometry serially within each draw |
| `r.DreamUI.RecycleGeometrySnapshots` | 1 | Reallocate a geometry snapshot each time it changes |

For isolation comparisons, call `SetRectRowBatchingOverride` on the world UI manager; turning it off restores the original value; the override takes priority over project-level batching settings. Rebuild the scene between comparisons to avoid existing allocations and suitability decisions affecting the result.

<a id="render-layers"></a>

### Render layers

Controls whose render transform keeps changing become **render layers** of the canvas: the canvas keeps the geometry below them in coordinates relative to them and applies their transform on the GPU. When rotating or moving, content below is not re-transformed or re-uploaded; only one row in the render layer table changes; multiple render layers can share a draw call. The cost is batching and culling: a render layer can only merge into the draw call immediately before it, like a 3D element, and is not culled by canvas rectangles.

| `RenderLayer` | Behavior |
| --- | --- |
| `Auto` (default) | Promoted when the render transform changes for `r.DreamUI.RenderLayerPromoteFrames` (default 2) consecutive frames; demoted after `r.DreamUI.RenderLayerDemoteFrames` (default 60) frames at rest |
| `Always` | Stays on as long as it can become a render layer, regardless of animation |
| `Never` | Never becomes a render layer; content below transforms with the canvas on the CPU |

Each canvas keeps at most `r.DreamUI.RenderLayerMaxPerCanvas` (default 8192) `Auto` render layers; `Always` does not count toward this limit. `r.DreamUI.RenderLayers 0` disables render layers and reclaims existing ones. Every promotion or demotion rebuilds a draw call once. Text inside a render layer switches to the small-text coverage glyph path only after 3 frames at rest; for more A/B switches see [Using the editor debugging tools](../tools/editor-debugging.md).

<a id="rect-instancing"></a>

### Rect instancing

Calling `SetUseRectInstancing(true)` on `UDreamRectBlock` explicitly enables hardware instancing; it is off by default. The control's own layout, interaction and shape data keep independent identity; the renderer turns compatible sections into shared quads plus an instance stream containing affine position, bounds UV, color and row index. Changes in applicability invalidate the instance stream, even if vertex bytes happen to be unchanged.

This path requires the built-in renderer, the Alpha rectangle of the default shape asset and supported quads; devices support SM5 or higher views and Android Vulkan ES 3.1, while the desktop ES 3.1 preview and Android OpenGL ES use the mesh path. Custom materials, geometry modifiers, shape blending or deformation may require falling back to meshes; unsupported views automatically keep CPU meshes, and `SetUseRectInstancing(false)` returns to mesh rendering manually. After visibility and transparency sorting, adjacent world-space rectangles with matching state can share one instanced draw, but clip masks, private clip rows, render layers, texture mismatches and incompatible transforms prevent cross-canvas merging. `RectInstances`, `RectInstanceDraws`, `RectInstanceSections` in `DreamUI.Stats` show actual instance calls, and `RectInstanceFallbackSections` shows sections that were packed but rejected by the view.

Since 1.1.0 rect instancing can batch adjacent world-space canvases together, and supports a shared GPU clock driving rotation, scale, color and pulse changes, with hit testing following the animated pose; ray queries on large canvases also do conservative bounding-range culling first. Whether it pays off must be measured: in a scene already covered by a single mesh draw with thousands of moving elements, CPU cost may be lower than packing an instance stream every frame.

<a id="materials-and-color"></a>

## Materials, color and anti-aliasing

<a id="material-proxy"></a>

### Materials and the render-thread proxy

Most content is drawn by the built-in shader, but visual elements can also carry their own materials: text uses `OverrideMaterial`, images use `SetBrushFromMaterial`. Default materials come from the project settings `DefaultUIMaterial` and `DefaultRectBlockMaterial`, and `DefaultMaterial` on the canvas can override them; `bUseBuiltInUIShader` decides whether elements without a material of their own are drawn through the built-in shader. DreamGUI's own materials come from DreamShader output, whose source files are located in `DreamSource/Shader/` in 1.1.0 (generated asset paths are unchanged).

The canvas does not create a material instance per draw call. Parameters such as the main texture, font textures, clip data, control property textures and renderer flags are provided through the material's render-thread proxy (`FDreamUIMaterialProxy`); material instances you assign to controls are not written to either, so parameters you set remain yours, and parameters set after the first draw can still reach the screen. Visuals that need to answer parameters themselves can override `UDreamVisual::AddMaterialParameters` and the canvas makes the proxy answer these; the old `OnMaterialInstanceDynamicCreated` is no longer used.

<a id="premultiply"></a>

### Premultiplication and renderer flags

DreamGUI's own renderer outputs premultiplied color (RGB already multiplied by Alpha), which is why `Alpha`, `Additive` and `Multiply` can be blend states rather than shader variants. The engine renderer does not premultiply materials for you, so the canvas sets the scalar `DreamUI_IsRenderByDreamUIRenderer` on every draw: `1` under the DreamGUI renderer, otherwise `0`. Materials that may be drawn by either renderer should choose between "premultiply yourself" and "let the renderer premultiply" based on this; procedural materials that use only this scalar are also answered by the canvas, so double premultiplication by the DreamGUI renderer no longer occurs.

<a id="color-and-hdr"></a>

### Color space and HDR

Colors are authored in sRGB, and `#RRGGBB` in `.dui` is sRGB too; shaders convert vertex color to linear internally. Which values blending happens on depends on the target: in an SDR viewport the shader applies gamma correction at output and DreamGUI blends sRGB-encoded values; an sRGB render target encodes only after blending, so it blends in linear light; a multisampled sRGB canvas likewise blends in sRGB.

On an HDR display in use, the renderer switches to a linear floating-point working target: it decodes the scene from PQ/Rec2020 or scRGB, draws UI with `1.0` representing paper white, resolves MSAA, then encodes back to the display transfer format. Paper white comes from the render target and can be overridden with the engine's `r.HDR.UI.Luminance.Mode`, `r.HDR.UI.Luminance` and `r.HDR.UI.Level`. This path is enabled only when the target reports HDR output active; it does not turn on Windows HDR by itself, and HDR metadata alone is not enough. Materials that do their own compositing on the linear path must treat colors as linear. This HDR compositing path is available since 1.1.0.

<a id="anti-aliasing"></a>

### MSAA and edge anti-aliasing

`AntiAliasingMethod` (`None` or `MSAA`) and `MSAASampleCount` control all three modes of the DreamGUI renderer. When the RHI does not support MSAA, the renderer falls back to no anti-aliasing and warns once rather than pretending it is on.

Without MSAA, the edges of text and RectBlock are already computed in the shader, and clip edges are softened too; what remains to handle is the outlines of elements drawn as meshes, such as Polygon, Shape, Ring, Path, PolygonLine, 2D lines, custom meshes, and images drawn with RoundedBox or radial fill. **Edge anti-aliasing** handles exactly this part:

- Project setting `bEdgeAntiAliasing` is on by default; each visual element also has `EdgeAntiAliasing` (`Default`, `On`, `Off`).
- It adds a transparent strip one device pixel wide along the outline, implemented through vertex color, and applies to screen-space canvases and render target canvases without an extra render target or pass. World-space canvases have no uniform pixel size, so edges are still left to MSAA; elements already pixel-snapped already land on the pixel grid.
- When MSAA is on and the platform supports it, `Default` no longer adds the strip, while `On` still forces it. Ordinary rectangle images get a strip only when rotated, perspective-skewed or sheared; unrotated they stay sharp.
- Whether elements in a render layer have a strip is decided by the transform at the time their vertices were last generated; movement of the render layer itself does not regenerate those vertices.

Since 1.1.0 edge anti-aliasing is available for screen-space and render target canvases, and can be overridden at project level or per visual element.

<a id="vertex-format"></a>

### Custom shaders and vertex constraints

When writing your own shaders or mesh modifiers, follow the layout of `FDreamUIMeshVertex`. It is exactly 64 bytes, pinned in source with `static_assert`, and is the ABI shared by vertex declaration, upload and byte-wise comparison:

| Field | Attribute | Notes |
| --- | --- | --- |
| `Position` | 0 | `FVector3f` |
| `Color` | 1 | `FColor` |
| `TextureCoordinate[0..3]` | 2–5 | UV0–UV3 |
| `TangentX` / `TangentZ` | 6 / 7 | Packed normals |
| `UV4` | 8 | The fifth texture coordinate, placed last so old attribute positions do not move; read `TexCoord(4)` in the material |

Channel meanings and caveats:

- `UV0` is the texture coordinate; `UV1` is the control property data coordinate used by the canvas (x is the clip data coordinate, y is the texture array slice); a mesh modifier that writes `UV1` loses data and breaks glyph lookup.
- Text quads carry a paint slot in `UV2.x` (`UV2.x += 128 * slot`) for gradient drawing; a shader reading it must strip the slot first, and a mesh modifier rewriting it must preserve it; slots that are not drawn are 0.
- Indices are 16-bit by default (`FDreamUIMeshIndex` is `uint16`), so one draw call indexes at most 65,535 vertices (about 16k quads). If a single element really exceeds this, define `LEXUI_USE_32BIT_INDEXBUFFER`.
- When vertices exceed the budget, copy-type mesh modifiers report an error once per modifier and then skip that copy; copies such as shadows may disappear as a result.

<a id="blend-modes"></a>

## Blend modes

<a id="the-27-modes"></a>

### The 27 modes

`EDreamUIBlendMode` has 27 modes in total, computed with the W3C compositing and blending formulas, with modes W3C does not define implemented per common image-editor definitions:

| Group | Modes |
| --- | --- |
| Normal | `Alpha`, `Dissolve` |
| Darken | `Darken`, `Multiply`, `ColorBurn`, `LinearBurn`, `DarkerColor` |
| Lighten | `Lighten`, `Screen`, `ColorDodge`, `Additive`, `LighterColor` |
| Contrast | `Overlay`, `SoftLight`, `HardLight`, `VividLight`, `LinearLight`, `PinLight`, `HardMix` |
| Difference | `Difference`, `Exclusion`, `Subtract`, `Divide` |
| Component | `Hue`, `Saturation`, `Color`, `Luminosity` |

Only six modes — `Alpha`, `Additive`, `Multiply`, `Dissolve`, `Screen`, `Exclusion` — do not read the backdrop (`ReadsBackdrop` is false); all other modes read what has already been drawn. Blending happens on sRGB-encoded values: the viewport target already stores encoded values; on a linear render target both colors are encoded before blending and the result is decoded again. The `Dissolve` pattern moves with the control.

<a id="how-a-mode-is-drawn"></a>

### The three drawing methods and their cost

Chosen automatically by the mode and the visual it is on; the author does not choose:

1. **Blend hardware**: `Alpha`, `Additive`, `Multiply`, `Screen`, `Exclusion`, `Dissolve`. They batch as usual and blend directly on the values stored in the target, so on a linear render target they may differ slightly from image editors; `Multiply` is exact at any alpha, and translucent multiply darkens only half as much.
2. **Read a copy of the backdrop**: all remaining modes. Before drawing, the covered region is copied and the shader blends on the copy. Elements of the same mode and non-overlapping share one copy and draw; overlapping elements draw in order, the later blending on what the earlier left behind. `Subtract` and `LinearBurn` take this path too, because at partial alpha hardware clamps while the formulas do not.
3. **Single-element group**: an element with a material (its own material, or the default material when the built-in shader is off) using a backdrop-reading mode other than `Multiply` is first drawn into a texture and then placed with the mode. Elements with a material and mode `Alpha`, `Additive` or `Multiply` still draw with the material's own blend.

<a id="blend-backend-limits"></a>

### Degradation on the engine backend

DreamGUI's own renderer supports all 27 modes. On a `WorldSpace` canvas drawn by the engine renderer, only the six hardware modes work as-is: backdrop-reading modes draw as `Normal` and warn, naming the canvas, and layer groups draw as pass-through. Designer and level editor previews use DreamGUI's own renderer and behave the same as screen space.

<a id="layer-groups"></a>

## Layer groups

<a id="group-isolation"></a>

### Properties and isolation

`UDreamLayerGroup` is a behavior component attached to a container, used to draw a whole subtree into a texture first and then place it as one layer:

| Property | Default | Effect |
| --- | --- | --- |
| `bEnabled` | true | When off, the subtree draws as if there were no group, keeping the other settings for comparison |
| `Isolation` | `PassThrough` | `Isolated` forces a separate draw; when opacity, blend mode or mask is non-default, it draws separately regardless of what is set here |
| `GroupOpacity` | 1 | Multiplies the composited subtree once as a whole; overlapping children fading out together do not show through each other |
| `GroupBlendMode` | `Alpha` | How the composite result blends with the backdrop, any of the 27 |
| `GroupMask` | unset | An `FDreamClipMask` measured against the container rectangle, applied to the whole composited result when placed; does not participate in hit testing |

In a separately drawn group, child blending happens only with content already drawn inside the group, not with the backdrop behind the group; groups can nest. Background-type effects inside the group read the group texture, not the scene behind the group. Changing the group's opacity, blend mode or mask only redraws compositing; switching between `PassThrough` and `Isolated` makes the canvas rebuild draw calls.

<a id="group-cost"></a>

### Cost and applicability

A separate draw needs a texture as large as the covered area (taken from the frame's pool and returned at frame end), one clear and one composite; backdrop-reading modes need one region copy as well. The group's boundary breaks batching. The texture uses the target format; when the viewport back buffer's alpha precision is insufficient (for example 10:10:10:2 has only four alpha levels), half-precision float is used instead, doubling memory but preserving soft edges and translucent pixels.

These capabilities exist only on canvases drawn by the DreamGUI renderer: screen space, render target, `WorldSpace_DreamUI`, and designer and level editor previews. A screen-space canvas using groups or backdrop-reading elements is not drawn at a reduced `ScreenSpaceRenderScale`, and screen-space depth testing is turned off inside groups. On `WorldSpace_DreamUI` canvases, group textures are drawn in the same view and occluded by scene depth like their elements, and backdrop-reading modes are occluded first and then blended; a group ends the current render pass. Engine `WorldSpace` canvases degrade according to the previous section. `UDreamRetainerBox`'s retained texture goes through the same compositing and is constrained by the owning control's `GroupBlendMode`, `GroupRenderOpacity` and clip mask; when `EffectMaterial` is set, it still draws with that material.

<a id="clip-masks"></a>

## Clip masks

<a id="mask-properties"></a>

### Shape, source and threshold

When `Clipping` is set to `ClipToBounds` or `ClipToBoundsWithoutIntersecting`, a control clips its subtree to its own rectangle, with corner radius determined by `ClippingCornerRadius`. `ClipMask` (`FDreamClipMask`) further decides which pixels inside the rectangle pass. The default mask equals no mask, and the cost is exactly the same as no mask.

| Property | Values and default | Notes |
| --- | --- | --- |
| `Shape` | `Rect` (default), `Ellipse`, `Polygon`, `Star`, `Ring` | All fit the clipping rectangle; `Polygon` has `Sides` and `Roundness`; `Star` has `Sides` and `InnerRatio`; `Ring` uses `InnerRatio` for the hole in the middle; points face straight up |
| `Feather` | default 0 | Pixel width over which the mask fades in; `Rect` uses each side's own width, other shapes use `Left` as the feather for the whole outline, centered on the outline |
| `Source` | `None` (default), `Texture`, `Procedural` | Shape only, read a texture, or use a procedural pattern |
| Texture fields | `Texture`, `Channel`, `Fill` | Read `Alpha`, `Red`, `Green`, `Blue` or `Luminance`; fill modes are `Stretch`, `Fit`, `Fill` or `Tile` |
| `Pattern` | `Linear`, `Radial`, `Angular`, `Diamond`, `Blinds`, `Checker`, `Noise` | `Linear` / `Radial` / `Angular` (clock wipe) / `Diamond` go from 0 to 1 within the range; `Blinds` / `Checker` / `Noise` repeat `Frequency` times |
| `Rotation`, `Scale`, `Offset` | 0, 1, 0 | Rotation is clockwise around the clip center and also sets the linear gradient angle; scales and translates the texture or pattern at the same time |
| `Threshold`, `Softness` | 0.5, 0.5 | The hit formula for source value `v` is `saturate((v - Threshold + Softness) / (2 * Softness))`; at the defaults this is `v` itself; very small softness gives a hard cut at the threshold, and driving `Threshold` gives wipes or dissolves |
| `bReverse` | false | Reverses the texture or pattern value; does not change the shape or parts outside the clipping rectangle |
| `bInvert` | false | Inverts even outside the clipping rectangle; spotlight-like effects use it to cover the outside with an inverted ellipse |
| `HitTest` | `Bounds` (default) or `Mask` | `Bounds` hits by the clipping rectangle; `Mask` hits only where the mask value is at least half |

Behavior components can drive the mask at runtime with `UDreamWidget::SetDrivenClipMask`; that is how [Mask transitions](#mask-transitions) works; a driven mask is not saved, not displayed, and not written into `ClipMask`, and during driving a control that previously did not clip starts clipping too (`Inherit` follows `ClipToBounds`, `Disabled` follows `ClipToBoundsWithoutIntersecting`). `GetEffectiveClipMask` returns the mask actually used for drawing and hit testing.

<a id="texture-masks"></a>

### Texture masks and limits

At most two texture masks are active on a clip chain: the outermost texture-reading slot is 0 and the next is 1; a third on the same chain is ignored (its shape still clips) and a warning is logged. Content under the same mask texture continues to batch, while content under different mask textures belongs to different draw calls.

When `HitTest = Mask`, DreamGUI tries to read the texture on the CPU as far as possible: it requires the `Texture2D` to be CPU-readable and uncompressed (`UserInterface2D (RGBA)` or `VectorDisplacementmap`); otherwise it treats it as white with a warning, and render targets and dynamic atlases cannot be read. When mask values are stored in the red, green and blue channels, turn off sRGB. The default mask has no extra cost; a mask or a clipped layer using clip-to-below takes four more texels, and only pixels clipped by it read them.

<a id="mask-transitions"></a>

### Mask transitions

Besides the static `ClipMask`, behavior components can drive clip values at runtime, turning the reveal of a whole subtree into a transition. While driving, the mask's shape, feather, pattern, threshold and texture all change with the driven value; when driving stops, the control draws with its own `ClipMask` (or no mask). The difference between `bInvert` and `bReverse` holds here too: the former inverts even outside the clipping rectangle, the latter only reverses the source value. Custom materials participate in the mask only when shaded through `MF_DreamUI_Shade` or calling `DreamUI_CalculateClipData`; materials that do not read clip data draw in full and look unclipped.

<a id="clip-to-below"></a>

### Clipping to the layer below

With `bClipToBelow` on, the control and its subtree are shown only where the sibling before it in draw order that does not itself have the switch on (the layer below) has drawn, and show through the layer below's opacity and `RenderOpacity`; when the layer below is hidden it hides too; with no sibling before it, nothing clips. Consecutive siblings with the switch on share the same layer below. Any parent clipping or mask that clips the layer below also clips the current control; but with `ClipToBoundsWithoutIntersecting` or `Disabled`, outer clipping is excluded while the layer below is not.

When the layer below is a simple or nine-slice image, a texture, a sprite, or a RectBlock (by its rounded body), clipping follows its shape directly. When the layer below is text, a tiled/filled image, a custom mesh, an element whose shape was changed by a mesh modifier, a container or a layer group, screen-space and render-target canvases clip through a layer group; world-space canvases do not clip and warn naming the control. Hit testing uses the quads the layer below draws (without reading texture alpha) or the RectBlock's rounded body. Clip-to-below is a compositing capability added in 1.1.0.

<a id="gradients"></a>

## Gradients and gradient text

<a id="rectblock-gradients"></a>

### RectBlock gradients

Both the body and border of `UDreamRectBlock` can use a multi-stop gradient instead of a solid color: the body is enabled by `bEnableBodyGradient` (default false) with value `BodyGradient`; the border by `bEnableBorderGradient` (default false) with value `BorderGradient`. Both are `FDreamGradient`, sharing the same struct and the same set of GPU gradient rows as text coloring; identical gradients share one row on the GPU.

`FDreamGradient` defaults to `Linear`, `Angle` 180, `Center` `(0.5, 0.5)`, `Spread` `Pad`, `Scale` 1, `Interpolation` sRGB; drawing types are `None`, `Linear`, `Radial`, `Conic`, `Diamond`, `Corners`, `Reflected`, with at most 16 color stops. Each stop is an sRGB color plus position; `Spread` decides whether to extend, repeat or reflect beyond both ends; `Interpolation` can be sRGB, linear light or Oklab. A body gradient replaces `BodyColor` and tints the body texture like a color; a border gradient replaces `BorderColor`.

In `.dui`, gradients are written in the CSS form shown and copied by the Details panel (since 1.1.0 rect bodies and borders support multi-stop gradients and `reflected-gradient(...)`):

```dui
RectBlock Card {
    bEnableBodyGradient = true
    BodyGradient = "linear-gradient(135deg, #FFF3B0, #E8B64A 55%, #9C6A12)"
    bEnableBorder = true
    bEnableBorderGradient = true
    BorderGradient = "reflected-gradient(90deg at 50% 50%, #FFFFFF, #30B0C7)"
}
```

`diamond-gradient`, `reflected-gradient` and `corners-gradient` are names DreamGUI invented for types CSS does not have; writing an angle in `radial-gradient` rotates its ellipse. In C++ and Blueprint, set them with `SetBodyGradient` / `SetBorderGradient` and read the actual drawn value with `GetEffectiveBodyGradient` / `GetEffectiveBorderGradient`. The Body · Gradient and Border · Gradient rows in the Details panel provide a color band, type dropdown, `Presets` menu (the project's `UDreamGradientAsset` and the project setting `GradientPresets`), CSS input box, stop list and the fields the current type needs; they can also save the current gradient as an asset or named preset.

The old two-color radial gradient (`BodyGradientColor`, `BodyGradientCenter`, `BodyGradientRadius`, `BodyGradientRotation` and the same-named border properties) migrates automatically: when `BodyGradient` has no stops, it still draws as the old two-color radial, equivalent to converting it to two stops; old `.dui` still compiles, and the designer does not touch these lines until the gradient is first modified. The first modification writes the two stops into `BodyGradient`, replacing the old lines. The old setters and tweens still work but are marked deprecated: when the gradient already has stops, they modify the first stop's color, center, radius and angle. Two behavior differences to note: once there are stops, center and radius are rectangle fractions and scale with the rectangle; when the body texture is translucent, the gradient tints the texture like the body color and is no longer added on top of the texture alpha.

<a id="gradient-text"></a>

### Gradient text

The faces, outline and overlays of `UDreamText` can all be drawn with `FDreamGradient`, with the same types as rectangles; rich text can write `<gradient=Name>`, where the name may be a custom style, a project preset or CSS itself. The phase, angle, center and scale used for drawing can be animated without reflowing or redrawing text: keyframe `FacePaintPhase`, `OutlinePaintPhase`, `OverlayPaintPhase`, `PaintAngleOffset` in Sequencer, or use `PaintPhaseTo`, `PaintAngleTo`, `PlayShimmer` on `UDreamTextPaintLibrary`. Materials not shaded through `MF_DreamUI_Shade` fall back to vertex color. For the remaining capabilities of text see [Text layout, fonts and rich text](text.md).

<a id="gradient-handles"></a>

### Viewport handles and write-back

When a RectBlock is selected in the [designer](../authoring/designer.md), the gradient is drawn in the viewport: linear and reflected gradients show start and end points; radial, angular and diamond show the center and the endpoint deciding radius/rotation; each stop is a small square on the line, drag along the line to change position, drag far enough away to delete (at least two are kept), double-click the line to add a stop with the current color. Hold Shift to rotate in 15° steps, press Esc while dragging to restore the preview, and on release one drag is written back to `.dui` as one undo step. Body gradient and border gradient are two sets of handles; the viewport shows only one at a time, and Tab cycles among the available handles for the selection. *Edit in Viewport* under the gradient row in the Details panel shows the corresponding handles directly.

Viewport handles are an extensible framework: editor modules register an `IDreamDesignerHandleProvider` through `FDreamDesignerHandles::Register`, and properties can also carry `meta=(DreamGUI_Handle="Kind")` or `"Kind:Args"` to request a handle; gradients, clip masks, glass, shadows and lights each register their own kind, and dragging uniformly handles hit testing, drawing, transactions, Esc preview restore and write-back. Property meta tags belong to the designer/property documentation and are not expanded here.

<a id="layer-styles"></a>

## Layer styles, shape blending and light

<a id="layer-effect-kinds"></a>

### Effects at a glance

`UDreamLayerStyle` is a behavior component that gives controls image-editor-style layer styles (`FDreamLayerEffects`):

| Effect | Adjustable contents |
| --- | --- |
| Drop shadow (multiple) | Blend mode, color, opacity, angle or global light, distance, spread, size, contour, noise, layer knocks out drop shadow |
| Outer glow | Blend mode, opacity, noise, color or gradient, soft or precise, spread, size, contour, range, jitter |
| Inner shadow (multiple) | Same as drop shadow, with spread replaced by choke |
| Inner glow | Same as outer glow, source edge or center, uses choke |
| Bevel and emboss | Inner bevel, outer bevel, emboss, pillow emboss, stroke emboss; smooth, chisel hard, chisel soft; depth, up or down, size, soften, angle and altitude, gloss contour, highlight and shadow blend mode/color/opacity, contour and range |
| Satin | Blend mode, color, opacity, angle, distance, size, contour, invert |
| Color overlay (multiple) | Blend mode, color, opacity |
| Gradient overlay (multiple) | Blend mode, opacity, gradient, linear/radial/angle/reflected/diamond, angle, scale, offset, reverse, dither |
| Pattern overlay | Blend mode, opacity, pattern texture, scale, offset |
| Stroke (multiple) | Size, outside/inside/center, blend mode, opacity, color, gradient or pattern fill |

The style itself also has `Scale` (scales all sizes and distances, default 1), `FillOpacity` (fades only the control's own pixels, default 1) and global light (`GlobalLightAngle` default 120, `GlobalLightAltitude` default 30); `bEnabled` defaults to true. Values match the image editor dialog: angles are counterclockwise from the right in degrees, sizes are in units, percentages are written as decimals. The draw order from bottom to top is: drop shadow, outer glow, the control itself, pattern overlay, gradient overlay, color overlay, satin, inner glow, inner shadow, stroke, bevel and emboss; when there are multiple effects of the same kind, the later-added one draws above the earlier.

<a id="style-draw-paths"></a>

### Draw paths and presets

The draw path is given by `UDreamLayerStyle::GetPath`; no manual choice is needed:

- **The element's own pixels**: RectBlock. The shader measures the rounded rectangle exactly at the position it draws, draws all effects in the same pass, and expands the quad outward per effect; there is no extra cost when there is no style. Styles with patterns take a separate draw because they need to bind the pattern texture.
- **Separate draw**: text, images, sprites, empty visuals that only receive clicks, and effects applied to their own subtree. They first go into their own texture, run a jump flood on alpha to compute distance, then composite by distance in layers. This requires the canvas to be able to draw groups separately; engine `WorldSpace` canvases and places that cannot draw separately do not draw these styles. In a separate draw, the shape is measured from pixels whose alpha is at least half, so a fully transparent control gets no drop shadow; gradients and patterns are laid over the control rectangle.

`UDreamLayerStylePreset` is a data asset for shared styles: layer styles that reference a preset update with it, and `DetachFromPreset` copies the preset into the control's own style; `bIncludeBlending` and `Blending` also let the designer set the control's blend mode and opacity when applying a preset. Read and write lighting values with `DreamLayerStyleLight`; `GetAngle` / `GetAltitude` return the global light for effects using global light, and `SetAngle` / `SetAltitude` write to the corresponding place too; `GetShadowOffset` converts angle and distance to a position relative to the layer, and `GetAngleAndDistance` does the reverse. In the designer, the Shadows handle drags each shadow's landing point and the Lights handle drags the global light; for the unified viewport handle mechanism see [The designer](../authoring/designer.md).

RectBlock's built-in shadow, inner shadow, stroke and body gradient can also be converted into styles: `GetEffectsAsLayerStyle` writes them as drop shadow, inner shadow, stroke and gradient overlay, and `SetEffectsFromLayerStyle` writes the style's first drop shadow, inner shadow, stroke and gradient overlay back; blend modes, contours, noise, outside stroke and midpoints that cannot be expressed are lost. RectBlock still draws these effects with its own properties, and the control's layer style stacks on top.

<a id="shape-blend-and-light"></a>

### Shape blending, pointer light and holo foil

- `UDreamShapeBlendGroup` is attached to a container and blends the child RectBlocks into one shape with a smooth minimum of width `Smoothness`, up to 32 members; each member uses `ShapeBlendOperation` in child order to participate in union, subtraction or intersection. The blended color takes member body colors mixed by contribution; members' textures, strokes, gradients and shadows are not drawn; moving a child changes the shape. A click lands on the nearest member covered by the blended shape. `MakeShapeInFrame` transforms the blended shape into another control's coordinates for shaders to read; the glass effect can use it as a shape.
- `UDreamPointerLight` is a small light that follows the pointer, can be pinned to a position or driven by animation, with color, intensity, radius and height above the control. It lights the bevels of all layer styles below it (replacing the styles' own light angle) and moves the center of the border gradient of RectBlocks with a stroke below it to its own position. When following the pointer, it fades in while the pointer is on its control plane and within the lighting range; designer previews have no pointer to follow, so it stays at `LightPosition`.
- `UDreamTiltCard` tilts the control in 3D toward the pointer on a spring, the edge under the pointer sinking back and the card slightly scaling up on hover; it uses render transform, not layout, and only shows perspective foreshortening inside a parent with `Perspective` on. Since 1.1.0 card tilt stacks on top of existing transforms.
- `UDreamHoloFoil` adds a holographic foil material to images, sprites, textures or RectBlocks: rainbow stripes sliding with view angle, a highlight sweeping across the card face, and sparkles twinkling as it rotates, with the range set by a mask. The view angle comes from the pointer's offset from the center, the tilt of a tilt card on the same control, or a manual value. It uses the `DreamUI_HoloFoil` and `DreamUI_HoloFoilRect` materials generated from `DreamSource/Shader/` and takes a separate draw call.

Pointer light, card tilt and holo foil all have `bEnabled`; when off, the pointer light lights nothing, the tilt card lies flat, and the holo foil returns to its original material, keeping the other settings. The layer style's switch is the style's own `bEnabled`; the shape blend group's switch is `bBlendEnabled`. Since 1.1.0 layer styles, pointer light, card tilt and holo foil are all available capabilities.

<a id="backdrop-effects"></a>

## Background effects and post-processing

<a id="backdrop-visuals"></a>

### Four visuals acting on the backdrop

The following four visuals read pixels already drawn behind them:

- `UDreamAdjustmentLayer`: runs up to 8 color adjustments in order, blending the result with the original image by `EffectBlendMode` (27 modes) and `Opacity`;
- `UDreamBackgroundBlur` with `StrengthMap`: changes blur strength by position;
- `UDreamGlass`: a rounded-rectangle glass that refracts the backdrop at its edge, and can frost, tint and highlight;
- `UDreamStylizeEffect`: up to 8 stylize layers applied in sequence.

They are all subclasses of `UDreamVisualPostProcess`, attached to controls, with the rectangle being the control rectangle. They work only on canvases drawn by the DreamGUI renderer (screen space, render target, `WorldSpace_DreamUI` and editor previews); engine-rendered `WorldSpace` canvases do not draw them; the post-process element's `Tint` and output render target do not participate in these four effects. Each element has `bEnabled`; when off it is not drawn, and the area it covered behaves as if it did not exist; an adjustment or stylize applied to the subtree draws the subtree as-is. Effects take effect only within the range allowed by clipping, clip masks (including texture masks) and their own mask texture; pixels outside the range are unchanged.

<a id="adjustment-layer"></a>

### Adjustment layers

`UDreamAdjustmentLayer`'s `Adjustments` (`FDreamAdjustment` array) are applied in order, up to 8. There are 15 available operations: `BrightnessContrast`, `Levels`, `Curves`, `Exposure`, `HueSaturation`, `Vibrance`, `ColorBalance`, `BlackAndWhite`, `PhotoFilter`, `ChannelMixer`, `Invert`, `Posterize`, `Threshold`, `GradientMap`, `LookupTable`. Parameters are similar to the image-editor items of the same names; for example `Exposure` is computed in linear light, and `LookupTable` uses the engine's 256×16 color grading lookup table.

Operations run on sRGB-encoded colors, consistent with blend modes; the result blends with the original image by the 27 `EffectBlendMode`s and `Opacity` (which is also multiplied by the visual element's own alpha), preserving every pixel's alpha; transparent areas do not gain alpha. When the backdrop is opaque this matches W3C compositing; when the backdrop is translucent, it differs from directly stacking an element with the same mode there. Available since 1.1.0.

`Target` defaults to `Backdrop`, acting on the picture behind its own rectangle; when set to `Children` it acts on its own control's subtree — the subtree is first drawn into a separate texture as a group and then the operations are applied; a `UDreamLayerGroup` on the same control composites into the same group, and the group's opacity, blend mode and mask are applied after the effect.

<a id="progressive-blur-and-glass"></a>

### Progressive blur and glass

`UDreamBackgroundBlur::StrengthMap` is multiplied by the uniform `BlurStrength`:

| `Kind` | Strength |
| --- | --- |
| `None` | Same everywhere, i.e. uniform blur |
| `Texture` | A texture channel stretched across the rectangle |
| `Linear` | From `StartStrength` at `Start` to `EndStrength` at `End`; coordinates are fractions of the rectangle |
| `Radial` | Within `InnerRadius` of `Start` is `StartStrength`, beyond `OuterRadius` is `EndStrength`; radii are fractions of the rectangle height |
| `Procedural` | Uses the clip mask's procedural pattern (`Pattern`, `Frequency`, `Seed`), transitioning from `StartStrength` to `EndStrength` |

When strength is not `None`, a dual-filter blur pyramid is built on the copy (up to `MaxLevel` levels, each twice as wide), each pixel picks a level by strength and interpolates between adjacent levels. When full-size drawing is not supported, or the effect draws to an output render target, it falls back to uniform blur.

`UDreamGlass` is a control-sized rounded rectangle (corner radius from `CornerRadius`, in units or as a fraction of half the shorter side), with properties grouped into refraction (`EdgeWidth`, `Refraction`, `Profile`, `Dispersion`), frost (`Frost`), tint (`GlassTint`, `GlassTintStrength`, `Saturation`, `Brightness`) and highlight (`LightAngle`, `HighlightColor`, `HighlightStrength`, `HighlightWidth`, plus inner `ShadowWidth` and `ShadowStrength`). The flat middle, farther in than `EdgeWidth`, shows the backdrop as-is (apart from frost and tint); the visual element's alpha fades it out. When `Shape` is set to `ShapeBlend`, the glass takes the shape blended by a shape blend group, its own rectangle is only the coordinate frame for measuring the shape, and hit testing succeeds when a click lands on the shape; when shape blending is off or there are no RectBlock members, it falls back to its own rounded rectangle. Measuring the blended shape traverses all members, which costs more than ordinary glass when there are many members or large areas.

<a id="stylize-pixelate-pixelsort"></a>

### Stylize, pixelate and pixel sort

`UDreamStylizeEffect::Layers` has at most 8 layers, each a pass, acting on the result of the previous layers. There are 8 available types: `CRT`, `Glitch`, `ChromaticAberration`, `Halftone`, `Dither`, `FilmGrain`, `Vignette`, `Posterize`. `Glitch` can trigger a burst with `TriggerBurst(Duration, Intensity)`; sizes are in canvas units, scan lines, halftone dots, dither and grain are anchored to target pixels, so the pattern stays put when the element moves, while CRT curvature, vignette and radial chromatic aberration are calculated from the element rectangle. Animated effects change with world time. `Opacity`, `EffectBlendMode` and `Target` are the same as for the adjustment layer.

`UDreamBackgroundPixelate` is a separate post-process visual. `PixelateStrength` ranges from 0–100 and is not the block size:

```text
block = (strength / 100)^2 * 100 + 1     // 像素；0 或更小不绘制
```

Strength 10, 20, 30, 50, 70, 100 corresponds to block sizes 2, 5, 10, 26, 50, 101 pixels. The squared relationship makes a linear fade look fast first and slow later; for uniform growth, map a tween value `t` from 0 to 1 to strength `10 * sqrt(101^t - 1)`. `ApplyAlphaToStrength` is on by default, and strength is also multiplied by the visual element's alpha. `UDreamPixelSort` is a separate pixel-sorting visual; `SetMaxSortPasses` limits the count from 1 to 512.

<a id="effects-in-groups"></a>

### Inside layer groups and post-process results

If `UDreamBackgroundBlur` or another post-process visual is inside a container drawn separately (`GroupOpacity` less than 1, `GroupBlendMode` not `Alpha`, `GroupMask` set, `Isolation = Isolated`, or inside a clipping that clips to the layer below), it reads that group's texture, which holds only what the group has drawn so far, and cannot see the scene behind the group; the blur then produces a flat gray. To get the intended effect, move the effect outside the group, cover the area with a sibling element behind it, and use a `Kind = Texture` `StrengthMap` with the group's mask texture as strength. The container's own `ClipMask` is applied pixel by pixel when drawing the container and does not make the container a separate group, so effects inside the container can still see the backdrop and are clipped by that mask; the container's own `RenderOpacity` is not group opacity either — only the group's `GroupOpacity` is.

<a id="post-process-render-element"></a>

### Display a captured effect in another widget

Draw the background first, then the effect that captures it, then the element that displays its output. Give the effect a non-empty rectangle, set `RenderType = RenderTarget` and leave `bUseFullSize = false`. In the example below the left panel keeps a sharp blue/gold boundary. The copy on the right shows the blurred boundary.

Save this as `DreamSource/UI/PostProcessCopy.dui` and follow [the first widget walkthrough](../start/first-widget.md) using the class on the first line. `PostProcess = SourceBlur` takes the bare node ID. The compiler resolves it to the node's post-process visual. Omit quotes, `@` and path prefixes.

```dui
class /Game/UI/WBP_PostProcessCopy

Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)

    RectBlock BlueHalf {
        AnchorData.AnchoredPosition = (-170, 0)
        AnchorData.SizeDelta = (100, 160)
        BodyColor = #2060E0
    }
    RectBlock GoldHalf {
        AnchorData.AnchoredPosition = (-70, 0)
        AnchorData.SizeDelta = (100, 160)
        BodyColor = #FFB020
    }
    BackgroundBlur SourceBlur {
        AnchorData.AnchoredPosition = (-120, 0)
        AnchorData.SizeDelta = (200, 160)
        RenderType = RenderTarget
        bUseFullSize = false
        BlurStrength = 12
        ApplyAlphaToBlur = false
    }
    PostProcessRenderElement CopyPreview {
        AnchorData.AnchoredPosition = (120, 0)
        AnchorData.SizeDelta = (200, 160)
        PostProcess = SourceBlur
    }
}
```

At runtime, `SetRenderType(RenderTarget)` on a registered visual with a usable size publishes its assigned or automatic target immediately. The pixels arrive when the effect renders. If layout has not given the widget a size yet, wait for layout before reading `GetOutputRenderTarget()`. Switching to `Screen` or full size detaches the output. Switching back restores capture without a resize.

<a id="post-process-material"></a>

#### Choose the texture parameter

| .dui tag | Material property | Texture Sample Parameter 2D | How it gets the result |
| --- | --- | --- | --- |
| `PostProcessRenderElement` | `Material` | `DreamUI_MainTexture` | The canvas binds the draw's main texture. Leave the material unset to display the entire target with `UV0`. |
| `PostProcessRenderElementText` | `OverrideMaterial` | `DreamUI_PostProcessTexture` | The text visual sets the texture on its dynamic material instance. Keep the font's glyph coverage and compute capture UVs below. |

For the rectangle, add `Material = /Game/UI/M_PostProcessCopy` inside `CopyPreview` after creating that material or a material instance at this path. Use the exact parameter name in the table or the sample can keep its default texture. Multiply sampled RGB by `VertexColor.rgb`. For a panel whose opacity follows the widget, use `VertexColor.a` for opacity. Multiplying by the captured alpha as well can fade the edges. Follow the [premultiplication rules](#premultiply) for the chosen renderer.

The text tag maps to `UDreamPostProcessRenderElement_Text`, a subclass of `UDreamText`. Its `UV3` carries text data such as fill progress. It does not supply capture coordinates.

<a id="post-process-uv"></a>

#### Align a material with the source rectangle

Use `UV0` for the side-by-side rectangle above. For a lens or text placed over the source, sample the same world point instead. Both visuals supply four vector parameters. Their RGB channels hold the rows of the source widget's inverse world transform. Alpha carries rectangle data, so using the four vectors as a homogeneous transform gives the wrong result.

| Vector Parameter | RGB input to Custom | Alpha input to Custom |
| --- | --- | --- |
| `DreamUI_World2PostProcess_Row1` | `R1` | `SizeX` (width) |
| `DreamUI_World2PostProcess_Row2` | `R2` | `SizeY` (height) |
| `DreamUI_World2PostProcess_Row3` | `R3` | `MinX` (local left) |
| `DreamUI_World2PostProcess_Row4` | `R4` (translation) | `MinY` (local bottom) |

Connect each RGB output as a `float3` and its A output separately as a scalar. Connect Absolute World Position to `WP`. Paste the HLSL below into the Custom node, set its output to `Float2` and wire it to the texture sample's UVs. In widget space X is depth, Y runs right and Z runs up. Subtract the pivot-dependent bottom left, divide by size and flip V because the top of the target is V = 0.

```text
float2 localYZ = WP.x * R1.yz + WP.y * R2.yz + WP.z * R3.yz + R4.yz;
float2 uv = (localYZ - float2(MinX, MinY)) / max(float2(SizeX, SizeY), 1e-6);
return float2(uv.x, 1.0 - uv.y);
```

The source's top left, centre and bottom right should yield `(0, 0)`, `(0.5, 0.5)` and `(1, 1)`. Outside its rectangle the UVs can fall outside 0–1. Mask those pixels if the effect should stop at the edge.

<a id="mesh-modifiers"></a>

## Mesh modifiers and text on path

<a id="mesh-modifiers-and-text-animation"></a>

### Modifiers and text animation

A modifier is a behavior component attached to a visual that generates meshes (`UDreamMeshModifierBase : UDreamUIBehaviour`); it changes vertices, colors or UVs after the visual hands out its geometry, without swapping the visual or changing layout. Including the base class there are six concrete modifiers, seven in total:

| Class | Module | Effect and key defaults |
| --- | --- | --- |
| `UDreamMeshModifierBase` | `DreamGUI` | Abstract base class; `bEnable` defaults to true |
| `GradientColor` | `DreamGUIExtensions` | Applies a gradient color to vertices; `DirectionType` has five values, `Color1` / `Color2` |
| `LongShadow` | `DreamGUIExtensions` | Extrudes a long shadow in one direction; `ShadowSegment` defaults to 5 |
| `Mirror` | `DreamGUI` | Mirrors around the control rectangle's center; `bMirrorHorizontally` defaults to true, `bMirrorVertically` to false |
| `Outline` | `DreamGUIExtensions` | Spreads a silhouette stroke around all sides; `OutlineSize` defaults to (1, 1), `bUse8Direction` to false |
| `Shadow` | `DreamGUIExtensions` | Offsets a copy of the silhouette; `ShadowOffset` defaults to (0, 1, -1), `ShadowColor` to black |
| `PositionAsUV` | `DreamGUIExtensions` | Writes vertex position into one UV channel; `UVChannel` defaults to 0, `Scale` to 1 |

Only the base class and `Mirror` are in the core module; the other five and the whole text animation family are in `DreamGUIExtensions`. The three copy classes (`LongShadow`, `Outline`, `Shadow`) have `GetDuplicatesMesh()` true; duplicates do not carry the source text's gradient paint (`UV4` is (0,0), the paint slot is cleared), and color glyphs are drawn as silhouettes in duplicates; `PositionAsUV` cannot write `UV1`, writing `UV0` replaces the image, and whether `UV2` / `UV3` are available depends on the visual.

`UDreamMeshModifierTextAnimation` is the text animation modifier family: `Selector` decides which characters are selected and gives each a 0–1 interpolation (`RangeSelector`, `RandomSelector`, `RichTextTagSelector`, etc.), and `Properties` decides what is changed and how. There are 20 classes in total: 1 base class, 3 intermediate base classes (property root, with easing, with sine wave), 4 selectors and 12 properties (`Alpha`, two `Color` variants, three each of `Position` / `Rotation` / `Scale`). `SelectorOffset` proxies the selector's `Offset` specifically for keyframing in Sequencer. It registers on the text, making the text lay out per character and breaking ligatures; `Alpha`, `Color` and `ColorRandom`, which only change color, do not push text off the small-text coverage glyph path. Modifiers execute in stages by `GetStage`: Characters (text animation, gradient color, position to UV, Blueprint modifiers) → Layout (text on path) → Deform (warp and jelly) → Copies (shadow, outline, long shadow). Copy modifiers come after in-place modifiers regardless of component order; copies freeze the output of earlier modifiers, which text animation cannot reach.

`ModifyUIGeometry`, `ModifierWillChangeVertexData` and `GetDuplicatesMesh` are the three questions you answer when implementing a custom modifier. Declaring too much only costs one extra recompute; declaring too little loses writes; text also decides whether to stay on the small-text coverage glyph path based on whether vertices or UVs moved. On the Blueprint side use `ReceiveModifyUIGeometry`, which gets a `UDreamVisualBatchMeshModifierHelper` whose `UITextHelperFunction_*` can change transforms, colors or Alpha by character index, with position references `Relative` (relative to the glyph origin) and `Absolute` (relative to the text pivot).

<a id="warp-jelly-text-on-path"></a>

### Warp, jelly and text on path

`UDreamMeshModifierWarp` bends the mesh by a named style or a Bezier lattice. `Mode` defaults to `Style`, `Style` to `Arc`, with 15 styles in total (`EDreamWarpStyle` also has `None`): Arc, Arc Lower, Arc Upper, Arch, Bulge, Shell Lower, Shell Upper, Flag, Wave, Fish, Rise, Fisheye, Inflate, Squeeze, Twist. `Orientation` defaults to Horizontal, `Bend` to 50, `HorizontalDistortion` / `VerticalDistortion` to 0, `Phase` / `PhaseSpeed` to 0, `CellLength` to 8, `MaxVertices` to 8192. `Lattice` mode uses 2–5×2–5 Bezier control points (default 4×4), which can be dragged directly in the designer viewport. The styles look like the image-editor items of the same names but are not pixel-identical. At rest and unbent, warp neither splits the mesh nor moves vertices; once bent, text switches to the distance-field path.

`UDreamMeshModifierJelly` bends the mesh with a lattice on springs; `Columns` / `Rows` default to 3×3, `Frequency` to 4, `DampingRatio` to 0.3, `Inertia` to 1, `Anchor` to `Centre`, `MaxStretch` to 0.3, `PressSquash` to 0.08, `DragStretch` to 0.4. Springs step at a fixed 1/240 second independent of frame time; press and drag events continue to pass to controls below. At rest and untouched it is at rest, with zero cost like a resting warp.

`UDreamMeshModifierTextOnPath` lays glyphs on a circle, arc or path; `Source` defaults to `Circle`, `Radius` to 100, `StartAngle` to -90, `SweepAngle` to 180, `bClockwise` to on; you can also select `Path` and point `PathWidget` at a `UDreamPath`. `Align` defaults to `Centre`; `StartOffset` / `OffsetSpeed` move along the path or make a marquee; `LetterSpacing` and `BaselineOffset` default to 0; `Anchor` defaults to `Bottom`; `bFlip`, `bBendGlyphs` and `bHideOutside` are off by default. The `Path` visual (`UDreamPath`) passes through a number of local-space points and can be drawn as a polyline or Catmull-Rom curve; when `bDrawLine` is off it serves only as a path and draws no line; points can be dragged in the designer.

The modifier vertex budget applies here too: `Outline`'s 4 or 8 copies and `LongShadow`'s one per segment consume vertices quickly; when the index limit of a single draw call is exceeded, copy classes skip the corresponding copies. Controls whose hit testing is by rectangle still hit by rectangle; setting the visual element's Raycast Type to `Mesh` or `Visible Pixel` makes hit testing follow the bent shape; clip-to-below cannot follow an element reshaped by a modifier. A resting warp and jelly have no cost; phase animation, moving jelly and scrolling text rebuild the visual element on moving frames. Since 1.1.0 the 15 warp styles, spring deformation, text on path and staged execution are available.

<a id="niagara"></a>

## Niagara visuals

<a id="niagara-drawing"></a>

### What gets drawn

`UDreamNiagaraSystem` (`.dui` tag `NiagaraSystem`, in the `DreamGUINiagara` module) puts a Niagara system on a control. The element holds a Niagara component registered with its world but not attached to any scene object: the component only simulates; no proxy is created in the scene, and it is not subject to Niagara scalability culling. Before submitting mesh sections each frame, the canvas waits for the simulation tick to finish, then reads particles through renderer property bindings and writes them into its own mesh section; from then on particles are DreamGUI geometry and can be clipped, masked, blended and grouped like ordinary elements.

| Niagara side | DreamGUI side |
| --- | --- |
| CPU-simulated emitters | Read |
| GPU-simulated emitters, lightweight emitters | Not drawn, and stated in the renderer report |
| Sprite renderers | One quad mesh section |
| Ribbon renderers | One ribbon mesh section |
| Mesh, Light, Component, Decal renderers | Not drawn, and stated in the report |

Each drawn renderer is an independent mesh section and draw call, ordered by Niagara's sort hints, emitter position and renderer position. Sprites tile, rotate, align and scale UVs by Niagara's sprite vertex factory rules and handle atlas subimages and subimage blending; ribbons are split into strips by ribbon id, cut into segments along a Catmull-Rom curve, and support two UV sets and per-particle overrides. Each draw call indexes at most 65,535 vertices (about 16,383 sprites); the excess is not drawn and only warns once. The Details panel lists what each renderer draws as, which texture and blend it uses, or why it is not drawn; `GetRendererInfo()` gives the same report.

<a id="niagara-space-time"></a>

### Space and time

The simulation unit is the canvas unit: one unit equals `PixelsPerUnit` (default 1) canvas units, on the plane specified by `Plane`. With `XZ` (default), simulation X is to the control's right and Z is up, so an effect with -Z gravity falls toward the bottom of the screen; with `XY`, Y is up and Z is perpendicular out of the screen. `bFlattenDepth` is on by default, drawing all particles on the control plane. Particles from local-space emitters follow the control, while particles from world-space emitters stay at their spawn positions on the canvas, trailing behind as the control moves; `SimToCanvas` and `CanvasToSim` handle conversion.

Time-related settings include `bAutoActivate` (starts automatically when the control registers), `bPaused` / `SetPaused`, `TimeDilation`, `bTickWhenGamePaused` (on by default, usually needed by UI), `FixedTimeStep` (fixed step, at most 8 steps per frame), `WarmupTime` and `Advance(Seconds, Step)`. In a game world without a fixed step, the component ticks itself; with a fixed step, and in worlds that do not tick components (designer preview, level editor), the element advances its simulation itself while the canvas draws, so the designer can preview. Under `-nullrhi`, Niagara runs no systems at all.

<a id="niagara-shading-parameters"></a>

### Shading, parameters and triggers

Each renderer uses DreamGUI built-in shading by default (no material): the texture comes from the particle material's `Texture` parameter, the first texture parameter with a value, or the first sampled texture in the material graph; when none exists, a soft dot or ribbon is used. Blend mode is inferred from the particle material: additive materials use `Additive`, modulated materials use `Multiply`, and the rest use `Alpha`; `bOverrideBlendMode` / `BlendMode` override it globally, or `RendererOverrides` overrides shading, texture, blend or material per emitter and renderer index. Particle colors can exceed 1. Material paths use UI materials and require drawing by the DreamGUI renderer; all 27 blend modes are available, including backdrop-reading modes. Additive particles do not change the alpha behind them; in an isolated layer group containing only additive content, compositing weighted by alpha can look like nothing — use `Alpha` blending for such particles. **Convert Particle Materials** in the Details panel copies and converts particle materials: it preserves the source material's blend mode, maps Particle Color, SubUV, Dynamic Parameter and so on to DreamGUI vertex data, and routes opacity through clipping; particle properties that cannot be converted and scene-reading nodes are listed with reasons.

For effects whose systems use GPU emitters, mesh or component renderers, or materials that keep particle nodes inside material functions, **Convert Niagara System Copy** in the Details panel builds a separate copy system (NiagaraB, named `<Source>_DreamUI` beside the source) and points the visual at it with `Material` shading and the converted `MaterialMap`. The source system and its materials are never edited or saved. On NiagaraB, emitters with drawable sprite or ribbon renderers are switched from `GPUComputeSim` to `CPUSim`, renderers DreamGUI cannot draw (mesh, component, light, post-process, emitter-source sprite) are disabled, and emitters left with no drawable renderer are disabled. Materials are converted under one shared cache: a material instance chain (`instance -> instance -> master`) converts each shared parent once and preserves overrides, and `MaterialFunction` graphs that contain convertible nodes are copied and converted recursively while pure math or blend functions are reused as they are. `DepthFade` can be approximated by its `InOpacity` input. The completion notification lists emitter changes, approximations and unconverted nodes.

A system copy still cannot make every effect identical to Niagara: GPU-only modules, data interfaces or fixed bounds may behave differently or fail to compile once moved to CPU; mesh, component, light and post-process renderers have no flat-sprite equivalent and stay off; and material terms that read scene depth, `CustomDepth`, `SceneTexture` or scene color, refraction, world or screen position, or `ParticleRandom` have no matching per-particle or scene value on a UI draw (listed under `not converted`). Use the copy for UI playback and adjust it by hand, or keep effects that depend on those renderers or scene reads on a world-space presentation.

When the system declares the following user parameters, they are written every frame before the tick (`bWriteUIParameters`): `User.DreamUI_WidgetSize`, `User.DreamUI_PointerPosition`, `User.DreamUI_PointerInside`, `User.DreamUI_TargetPosition`. `SetPointerPositionOverride` substitutes for the real pointer; other parameters are set with `SetVariableFloat`, `SetVariableInt`, `SetVariableBool`, `SetVariableVec2`, `SetVariableVec3`, `SetVariableLinearColor`, `SetVariableObject`; `GetNiagaraComponent()` returns the component itself.

- `BurstAt(LocalPosition)` spawns the system again at a point on the control, coexisting with the running system; particles are drawn in the system's mesh sections.
- `BurstTo(Target, LocalPosition)` spawns a flight system (`FlightSystem`, otherwise `/DreamGUI/Niagara/NS_DreamUI_FlyTo`); particles fly to the target control's center and receive `User.DreamUI_TargetPosition` every frame, so a moving target can still be caught; a control that only flies needs no `System`. `OnBurstFinished(BurstId)` notifies when all particles of the burst have disappeared. The template source file is at `DreamSource/FX/Niagara/NS_DreamUI_FlyTo.dfs` (moved from the old location in 1.1.0).
- `UDreamNiagaraTrigger` plays the system on the control's pointer events without Blueprint; `OnClick`, `OnEnter`, `OnExit` can be configured to burst at the pointer, burst at the center, fly to a target, activate, stop, restart or do nothing. `FlightTarget` can reference an object or look up by display name; `ProgressWidget` can listen for `Percent` reaching 1 to run `OnProgressFull`; `ClickAddsProgress` advances progress on each click; `Fire(Action)` triggers directly in code.

The palette lists Niagara System under Effects and Niagara Trigger under Components; the designer can preview systems. Limits are that GPU simulation, Mesh renderers and lightweight emitters are not drawn and only appear in the report; emitters that read the scene read the simulation world (the canvas), not the level. Since 1.1.0 Niagara visuals can draw supported CPU particles on DreamGUI canvases, and active UI particles no longer flash in the world.

<a id="limits-and-debugging"></a>

## Limits and debugging entry points

<a id="common-limits"></a>

### The boundaries you are most likely to hit

- **Custom materials.** Only materials shaded through `MF_DreamUI_Shade` (or calling `DreamUI_CalculateClipData`) read DreamGUI clip data; elements drawn directly in the material without this path are not constrained by masks, clipping or group fade, and 1.1.0 warns. Gradient text materials that do not go through `MF_DreamUI_Shade` fall back to vertex color.
- **Backend differences.** Engine `WorldSpace` canvases do not draw background effects or post-process elements; backdrop-reading blend modes draw as `Normal`, layer groups draw as pass-through, and warnings are issued; places that rely on a group layer below (text, containers, etc.) do not clip in world space and warn; edge anti-aliasing applies only to screen-space and render target canvases; HDR linear compositing works only with active HDR output.
- **Silent failures.** [`PostProcessRenderElement` and `PostProcessRenderElementText`](#post-process-render-element) receive no capture when the source uses screen or full-size mode; `HitTest = Mask` treats unreadable textures as white and warns; a third texture mask on the same clip chain is ignored; Niagara's GPU, Mesh and lightweight emitters are not drawn and appear only in renderer reports; when the vertex budget is insufficient, copy-type modifiers skip copies and report an error only once.
- **Material parameters.** The canvas does not write your material instances; parameters are answered by the render-thread proxy. Parameters modified after the first draw are collected again only after the instance's own render proxy is rebuilt, so expect this timing when changing material instance parameters at runtime.
- **World space and effects.** World-space canvases have no uniform pixel size, and edge anti-aliasing depends on MSAA; background-type effects on `WorldSpace_DreamUI` read canvas content but cannot read the scene behind the group; groups, backdrop-reading modes and single-element groups split passes; when a world-space root moves, only sections with stable structure can be kept.

<a id="debugging"></a>

### Diagnostics and verification

Rendering state and counts can be confirmed from these entry points:

- `DreamUI.Stats` prints the time and counts for each stage since the last call (`ManagerTick`, `CanvasUpdate`, `Batching`, `DrawCallSubmit`, `RenderRecord`) and resets them; `stat DreamGUI` shows the plugin's stat group; `DreamUI.Capture [Directory]` writes the viewport and each render-target root canvas as PNGs, defaulting to `Saved/DreamUI/Captures`; `DreamGUI.Memory` reports font atlases, sprite atlas pages, and each world's canvas sections and draw rows. For the full command parameters and caveats see [Using the editor debugging tools](../tools/editor-debugging.md).
- `r.DreamUI.VerifyPartialPrepare 1` compares every incremental prepare against a full prepare and fires an ensure naming the canvas when they differ; `r.DreamUI.VerifyKeptPointers 1` re-finds the objects DreamGUI keeps and ensures when they differ. Both are off by default and both have a cost. `r.DreamUI.RenderLayers`, `r.DreamUI.RenderLayerPromoteFrames` / `DemoteFrames` / `MaxPerCanvas` can be used to tune or disable render layers.
- `RectInstances`, `RectInstanceDraws`, `RectInstanceSections` and `RectInstanceFallbackSections` in `DreamUI.Stats` confirm whether rect instancing is really active; `dreamgui.PSOPrecache` defaults to 1 and can be turned off when investigating PSOs; rect write switches such as `r.DreamUI.RectTintOnly` and `BatchRectRows` are in the table above.
- Shader compilation, PSO, clipping and renderer warnings are written to `LogDreamGUIRenderer`; the plugin's other runtime log category is `DreamGUI`; use `-LogCmds="DreamGUI Verbose"` to raise it to Verbose. For troubleshooting entry points see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md), for `.dui` diagnostic codes see [Diagnostics](../diagnostics/index.md), and for full signatures of classes and properties see the [API reference](../Reference/index.md).

1.1.0 moves the source files of shader and Niagara definitions to `DreamSource/Shader/` and `DreamSource/FX/` respectively; generated asset paths are unchanged; when upgrading a project, confirm the source directories per [Upgrading old versions and assets, and migrating source directories](../upgrade/migration.md).
