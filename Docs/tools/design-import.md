---
title: "Importing Figma and PSD designs"
description: "Import a local Figma selection export or layered PSD/PSB files as .dui, textures and widget Blueprints, with the supported layer mapping, style sheets, three-way reimport merge, command-line entry point and limits."
---

DreamGUI 1.1.0 can generate editable DreamGUI widgets from a local Figma selection export or layered PSD/PSB files: a `.dui`, the textures it uses, and a widget Blueprint whose Source File points to that `.dui`. The importer lives in the editor module `DreamGUIPsd`, reads design documents directly, has no third-party dependencies, and does not need the software that made the files.

It does **not** connect to Figma's cloud API and does no real-time sync or bidirectional editing. On the Figma side you must export locally with the selection export plugin included with the plugin; `.fig` files and Figma REST responses also have to go through this step to become the selection format.

<a id="two-entry-points-and-a-sample"></a>

## Two entry points and an offline sample

- **Content Browser**: right-click a folder, choose **DreamGUI → Import Figma or PSD as DreamUI Widget…**, then select one or more files. The notification summarises what was imported and what was skipped; the full report is in the Output Log.
- **Content Browser Import (or dragging files into the browser)**: by default the engine behaviour is kept and `.psd` is imported as a flat texture. Only after enabling *Handle Content Browser Import* under **Project Settings ▸ Plugins ▸ DreamGUI Layered Document Import** does it import as a DreamUI widget.
- **Commandlet**: scripts and CI use `DreamPsdImport`, see below.

To see the result first, import the offline sample that ships with the plugin: `Plugins/DreamGUI/Tools/Figma/Board.figma.json`. With default settings it writes `/Game/UI/WBP_Board`, the texture `/Game/UI/Board`, and `WBP_Board.dui` and `WBP_Board.dui.psdimport.json` under `DreamSource/UI/UI/` (the path mapping matches `-Folder=/Game/UI`). The sample contains one 420 × 240 board: clicking the small white switch turns it blue, clicking the blue rectangle below shows a second screen, and clicking the button near the bottom of that screen goes back. The generated `Screens` and `Variant_…` state group names can be passed directly to `SetVisualState`. Open the Blueprint, compile it and use it like any ordinary text widget.

<a id="local-figma-export"></a>

## Local Figma export

<a id="prepare-the-export-plugin"></a>

### Prepare the export plugin

1. In the Figma desktop app, create a local development plugin with a UI according to Figma's plugin guide, and keep the ID Figma assigns in the manifest.
2. Copy the remaining fields from `Tools/Figma/manifest.json`, and place `code.js`, `ui.html` and the manifest from `Tools/Figma/` in the same folder. The template deliberately omits the account-related publication ID; the other files work as supplied.
3. In Figma, select a frame, a component set or several target frames, run **DreamGUI Selection Export** from the development plugins menu, and choose **Save .figma.json**. The plugin only reads the current selection, embeds PNG data, and allows no network domains. The exported JSON contains visible text, hidden layers, names and pixels; keep it as the design source.

The export format is `DreamGUI.Figma/1`. The importer only accepts this selection format: binary `.fig` files or Figma REST responses need a selection export first. Keep layer/component names and destination folders stable between exports; put unrelated designs in different folders. The first selected frame defines the root size, other screens fill the same viewport, and every frame uses the same reference size.

<a id="figma-limits"></a>

### Limits and export size

One export is limited to 128 MiB, 10,000 expanded nodes in the plugin, 1–128 variants or screens per group, and 96 levels of nesting from the source. Embedded PNGs are limited to 8192 pixels per axis and 64 megapixels in total; missing, corrupt or oversized PNGs stop the mapping before the importer writes any asset.

<a id="what-the-design-becomes"></a>

### How design features map

| Design feature | Generated source | Limits |
| --- | --- | --- |
| Horizontal or vertical auto layout | Box, padding, spacing, fill and alignment slots, flexible spacers | Wrapping and negative spacing are approximated; grid uses the exported positions; absolutely positioned children stay outside the box |
| Free placement | Per-axis anchors for minimum, maximum, centre, stretch and scale | Coordinates convert from top-down to DreamGUI's Y-up space |
| Components and instances | Editable subtrees with stable instance-scoped IDs | Instances expand locally; edits to the master take effect only on the next export |
| Component sets | One state group per component set, one visible child per state | The current instance keeps its overrides; other variants use the master content; nested instances inside an expanded variant keep their current appearance |
| Click navigation and Change to | Transparent native buttons routing clicks to the destination state | After selecting all destinations, only the first supported click action is used; external or missing destinations are reported; other triggers need to be authored by hand |
| Variables and styles | Resolved colour, opacity, spacing, string and font-size resources, named typography styles | Values are a snapshot of the mode at export time; re-export after changing modes |
| Text | Editable text, font size, alignment, tracking, line height, decoration and paint | Mixed-style spans take the first text run; font metrics may differ |
| Fills and effects | Rect blocks, corner radii, solid strokes, gradient stops, inner shadows and drop shadows | Gradient positions and shadow spread are approximated; complex leaf artwork, vectors and image fills use PNG; complex containers keep children and the first paint |

Fonts are mapped through **Project Settings ▸ Plugins ▸ DreamGUI Layered Document Import ▸ Font Map**. The lookup tries `Family-Style` first, then `Family`; when there is no entry it uses **Default Font** (if empty, the DreamGUI default font), and every unmapped font is listed in the report. Text is redrawn by DreamGUI's text engine at pixel positions, so font substitution or different line-height metrics may shift it by one or two pixels; check text after import. See [Text layout, fonts and rich text](../features/text.md).

<a id="psd-and-psb"></a>

## PSD and PSB

Use the same folder command or `DreamPsdImport`. The result is a canvas-sized, centred `Widget` root node; layers become children in the document's stacking order (bottom-most first, which is the order `.dui` draws children in), and each widget sits on the pixels it covers, anchored to the parent's top-left corner.

| Layer | Becomes |
| --- | --- |
| Pixel layer, smart object | `Image`: a texture painting the layer's pixels, with transparent edges trimmed |
| Group | A `Widget` filling the parent; when the blend mode is not pass-through or opacity is not full, add `+ DreamLayerGroup` (isolate, opacity to `GroupOpacity`, blend mode to `GroupBlendMode`) |
| Artboard | An artboard-sized `Widget`, with content clipped to the artboard |
| Text | `Text`: content, the first style run's font (through font mapping), font size, colour, tracking, line spacing, underline, strikethrough, faux bold/italic, first-run alignment; paragraph text keeps its text box, point text sits at the pixels it drew |
| Live rectangle, rounded rectangle, ellipse | `RectBlock`: shape box, corner radii, fill as body, stroke as border (the box grows accordingly for centre or outside strokes) |
| Non-circular live ellipse | `RectBlock` with an ellipse clip mask |
| Other shapes | `Image` painting their rendered pixels; when the document did not save pixels, use the path fill |
| Solid, gradient fill | `RectBlock` filling the canvas; the gradient is painted into the body texture |
| Pattern fill | `Image` tiling the pattern |

Every layer also converts these properties: opacity becomes `RenderOpacity` (`GroupOpacity` for groups); fill opacity goes into the body alpha (image tint, text colour, RectBlock body and border); all 27 blend modes are mapped (linear dodge is `Additive`); clipping maps to `bClipToBelow`; hidden maps to `Visibility = Hidden` (with *Import Hidden Layers* off, hidden layers are not imported); pixel masks become clip masks reading a single-channel mask texture (feather and density are baked into the texture; when outside the mask is black, use `ClippingMargin` to tighten the clip to the mask rectangle); vector masks use the clip shape directly when they are live rectangles, rounded rectangles or ellipses, otherwise the path is filled into a mask texture; group masks are container clip masks for pass-through groups and `GroupMask` for isolated groups. Enabling *Bake Layer Masks* multiplies pixel layer masks into their textures: fewer textures, but they can no longer be edited afterwards.

<a id="naming-conventions"></a>

### Naming conventions

The importer reads the following words in layer names (with *Naming Conventions* off, names are read as they are):

| Written in the name | Effect |
| --- | --- |
| `!skip` | Do not import the layer; on a group, skip the whole group |
| `@Button`, `@Toggle`, `@Slider` | Add the corresponding behaviour to the generated widget (`+ UIButton`, `+ UIToggle`, `+ UISlider`) |
| `#9(l,t,r,b)` | Draw the pixel layer as a nine-slice, with margins in pixels; `#9(n)` uses the same margin on all four sides, `#9(h,v)` sets horizontal and vertical separately |

These words are removed from the generated widget id: `Play @Button #9(8,8,8,8)` generates the widget `Play_psd12`. For details of behaviour components see [The DreamUI control library](../authoring/controls.md).

<a id="editable-and-unimported-effects"></a>

### Editable effects and what is not imported

For supported effects, the importer builds layer styles: drop and inner shadows, outer and inner glows, satin, colour and gradient overlays, solid and gradient strokes, and untextured bevels. Check the preview when using custom blends, contours or global illumination.

The following effects are read from the document and listed in the report, but do not generate DreamGUI features:

- **Pattern-based effects and textured bevels**: the report lists the skipped effects on each affected layer.
- **Adjustment layers**: levels, curves, hue/saturation, brightness/contrast, colour balance, black & white, photo filter, channel mixer, gradient map, exposure, vibrance, invert, posterize, threshold; no nodes are generated.
- **Text warps**: warped text is exported as an image of its pixels.

<a id="psd-limits"></a>

### PSD limits

- **Colour**: RGB and greyscale import as they are; indexed colour goes through the colour table; CMYK and Lab are converted to sRGB by formula without reading colour profiles, so colours are close but not identical; for accuracy convert to RGB in the authoring software first. 16-bit and 32-bit documents are reduced to 8 bits (32-bit is linear and is encoded as sRGB).
- **Normal blending in render targets**: screen space blends normal layers by encoded values, matching the document's own composite; when drawing into a render target blending happens in linear space, so translucent layers differ slightly.
- **Text style runs**: text with multiple style runs uses the first run's style throughout.
- **Shapes**: only untransformed rectangles, rounded rectangles and ellipses are live shape blocks; rotated or skewed shapes, lines, custom shapes and compound paths are drawn as pixels.
- **Old documents**: when there are no layer ids, nodes are named by layer position, so adding or removing layers before reimporting may match the wrong nodes.

<a id="stylesheets-and-settings"></a>

## Style sheets and import settings

<a id="export-a-style-sheet"></a>

### Export a reusable widget style sheet

Choose **Import Figma Widget and Style Sheet…** on a Content Browser folder, or add `-StyleSheet` on the command line. It keeps the same widget and inline styles, and creates an additional standalone `UDreamUIStyleSheet` named `SS_<Name>` beside the Blueprint; the preview lists the variant names in the Output Log. With the artboard fixture and `-Folder=/Game/UI`, the result is `/Game/UI/SS_Board`.

| Style sheet | Source | Artboard name example |
| --- | --- | --- |
| `ButtonVariants` | Each component or instance face and each prototype click target supplies its solid normal colour, height, uniform corner radius and full four-side padding when available; the set name acts as the variant prefix | `Mode_State_Off`, `Mode_State_On`, `Continue`, `Back` |
| `RichTextVariants` | Solid text paint and font size; names come from typography styles, font-size variables or text layers | `Heading` |
| `BorderVariants` | A solid colour variable or named solid paint supplies the background colour | `Ink` |

Missing fields inherit the style family's defaults (including hover and disabled colours); component variants are separately named faces, and the name does not imply an interaction state; different values sharing the same name get numeric suffixes. Gradients, shadows and layout stay on the widget. The style sheet does not modify project settings. To reuse it without switching the project style sheet, read `Sheet->ButtonStyle(TEXT("Continue"))` and apply the resolved style to a button with `StyleSource = Inline`; if the project already uses that sheet, the widget can select `StyleVariant = "Continue"`. Existing packages or paths configured as project defaults are always skipped (including with `-TakeDesign`); to compare a new revision, run the optional import in another folder. Reimporting only the Blueprint does not change the standalone style sheet. For how style sheets are organized see [Control styles and style sheets](../authoring/styles.md).

<a id="import-settings"></a>

### Import settings

**Project Settings ▸ Plugins ▸ DreamGUI Layered Document Import** (`UDreamPsdImportSettings`, stored in `DefaultEditor.ini`):

| Setting | Default | Meaning |
| --- | --- | --- |
| Font Map | Empty | Mapping from PostScript font names or families to DreamGUI font assets |
| Default Font | DreamGUI default | Font used for unmapped fonts |
| Rasterize Text | Off | Export all text layers as images of their pixels |
| Import Hidden Layers | On | Hidden layers are imported as hidden; when off they are not imported |
| Trim Transparent Pixels | On | Textures have transparent edges trimmed |
| Naming Conventions | On | Read `!skip`, `@Button`, `@Toggle`, `@Slider`, `#9(...)` |
| Bake Layer Masks | Off | Multiply pixel layer masks into their textures |
| Mask Feather Scale | 1 | Mask blur sigma = feather × this value |
| Max Gradient Texture Size | 512 | Longest side of gradient textures |
| Handle Content Browser Import | Off | The Content Browser Import imports `.psd` as DreamUI widgets |
| Blueprint Prefix | `WBP_` | Blueprint name = prefix + document name |

<a id="reimport-and-three-way-merge"></a>

## Reimport and three-way merge

Reimporting does not write a new `.dui`; it merges into the file written last time, preserving your changes where possible. Save your edits first, and keep the Blueprint, textures, source files and manifest together; right-click the Blueprint and choose **Reimport Figma or PSD**. The preview compares **the previous design, the current source file and the incoming design**, and the Output Log lists every change and conflict; cancelling leaves both assets and source files untouched.

- **Keep local changes (KeepLocal, command line `-KeepLocal`)**: local edits are kept; properties without local changes still take design changes; removed values and nodes with local edits are protected; generated nodes deleted locally stay absent. Figma imports use this policy by default.
- **Take the design (TakeDesign, command line `-TakeDesign`)**: generated properties take design values and generated nodes are restored. Older PSD scripts default to taking design values. Both choices protect bindings and keep code lines written by the author outside generated declarations.
- Keep the `_psd<number>` suffix on every imported id (Figma nodes too), so layers can still be identified after renaming. A generated resource, style or state group is merged as a whole between its two import markers; a layer style is also merged as one value. Put additional logic outside these markers.
- Check structural changes in the generated source yourself, for example a node retyped or a state target deleted; the merge is text-based and cannot infer a replacement for a missing target.
- Textures are regenerated from the source files. Unused textures remain on disk, and the report lists them for you to review.
- A normal import writes source files and textures before compiling, so even if the merge succeeds, check for compiler errors; previewing with `-DryRun` first is safer.

For PSD reimports using design values there are a few more specific rules: when a layer is deleted its node is deleted too, and content you embedded in that node is first moved to the parent and listed; when a layer is renamed, the node is renamed with `(was: OldId)`, and graph references, bindings and animation tracks follow it; when a layer moves or changes order, the node moves with it, and new layer nodes are inserted at their position in the document; nodes you added keep their positions. On generated nodes, lines written by the importer (position, opacity, visibility, clipping, blend mode, clip masks, brushes, RectBlock body/border/corner radius, text properties, layer group properties) are rewritten to the new values or deleted, and every other line is yours; lines you changed to bindings (`<-`) are kept and listed; generated nodes you deleted come back and are listed, and to stop importing something entirely, write `!skip` in the layer name; the root node position is written only on the first import; textures generated last time but not used this time are listed and left for you to delete. PSD reimport uses the same text patcher as designer write-back, so the file keeps its formatting, comments and everything you added.

<a id="dreampsdimport-commandlet"></a>

## Command line: DreamPsdImport

```powershell
UnrealEditor-Cmd.exe <project> -run=DreamPsdImport -Psd=<file> [-Folder=/Game/UI] [-Name=<name>] [-Dui=<file>]
    [-NoBlueprint] [-NoSave] [-DryRun] [-Dump] [-Report=<file>] [-KeepLocal | -TakeDesign]
```

Provide at least one of `-Figma=<file.figma.json>`, `-Psd=<file>` or `-WriteSample=<file>`, otherwise exit `1`; success returns `0`, failure returns `1`. Use `-Figma=` for Figma `.figma.json` files and `-Psd=` for PSD/PSB. Other options:

| Option | Effect |
| --- | --- |
| `-Folder=<dir>`, `-Name=<name>`, `-Dui=<file>` | Control the output directory for Blueprints/textures, the asset name and the target path of the generated `.dui` |
| `-DryRun` | Map and merge in memory, reporting only what would be written, writing nothing |
| `-Dump` | Print the document as the reader sees it (each layer, kind, data block and mask) without importing |
| `-Report=<file>` | Write a report; not written automatically |
| `-KeepLocal` / `-TakeDesign` | Choose the conflict policy; pick one of the two |
| `-StyleSheet` | Also generate a standalone `SS_<Name>` style sheet |
| `-NoBlueprint`, `-NoSave` | Control whether to create a Blueprint and whether to save |
| `-WriteSample=<file>` | Write a small sample document covering the importer's features |

Figma preview example (use absolute paths; in PowerShell put the editor and project paths in `$EditorCmd` and `$Project`):

```powershell
$ErrorActionPreference = 'Stop'
$Source = (Resolve-Path -LiteralPath 'Plugins/DreamGUI/Tools/Figma/Board.figma.json').Path
$Report = Join-Path $PWD 'Board-preview.txt'
& $EditorCmd $Project -run=DreamPsdImport "-Figma=$Source" -Folder=/Game/UI -DryRun -KeepLocal "-Report=$Report" -unattended -nullrhi
if ($LASTEXITCODE -ne 0) { throw "Design preview failed ($LASTEXITCODE)" }
```

`-DryRun` maps and merges only in memory; the report includes the proposed source file path. Remove `-DryRun` to create textures, write files and compile the Blueprint. Re-running the same command with the same paths reimports. `-WriteSample=<file>` writes a small document containing a group fading as a whole, a rounded panel with a stroke, text, clipping, a nine-slice `@Button`, an image with a mask, a screen-blended glow, an adjustment layer and a drop shadow, which can be used to try the mappings. The exporter itself can be checked with `node Tools/Figma/test.cjs`; the editor automation filter `DreamGUI.Psd` covers both document formats, including reading embedded images, building the sample tree and merging new revisions, see [Running automated tests and pre-commit checks](automation-tests.md).

<a id="limits-and-recommendations"></a>

## Limits and recommendations

- **Figma**: only `DreamGUI.Figma/1` from a local selection export is accepted; direct cloud API calls, real-time sync and bidirectional editing are not supported; the import size limits are listed above. Auto-layout wrapping, negative spacing, grid positions and complex effects are approximations.
- **PSD/PSB**: colour conversion does not read profiles, normal blending in render targets is linear, multi-run text takes the first run, complex shapes are drawn as pixels, and old documents without layer ids depend on position. Pattern effects, textured bevels and adjustment layers are not imported.
- **Fonts and typography**: unmapped fonts fall back to the default font and are listed in the report; font substitution or line-height metric differences may shift text by one or two pixels; text effects and auto layout are approximations, so check them in the compiler and in the actual picture after import.
- **When something goes wrong**: if import fails, check the Output Log and report first; for compile problems look up the DUI code in [Diagnostics](../diagnostics/index.md). `-DryRun` is a cheap first step; compile errors after files are written need a separate look, because writing files happens before compilation.
