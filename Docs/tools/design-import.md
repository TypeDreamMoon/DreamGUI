---
title: Import Figma selections and Photoshop layers
description: Export a selection locally, preview a three-way merge and compile the result into an editable DreamGUI widget.
---

## Try the offline sample

Right-click a **folder** in the Content Browser and choose **DreamGUI → Import Figma or PSD as DreamUI Widget…**.
Select `Plugins/DreamGUI/Tools/Figma/Board.figma.json`. Review the preview and confirm. In `/Game/UI` with default
settings the output is `WBP_Board`, its textures in `/Game/UI/Board`, and two files beside each other in
`DreamSource/UI/UI`:

- `WBP_Board.dui` contains the class, typed resources, text styles, state groups and widget tree.
- `WBP_Board.dui.psdimport.json` records the source path and generated values for the next merge. Both formats use this suffix.

Open the Blueprint, compile and show it like any [text-authored widget](../language/overview.md). The sample has a
420 × 240 board. Click the small white switch to turn it blue, the lower blue rectangle to show the second screen,
and the button near the bottom of that screen to go back. Inspect the generated `Screens` and `Variant_…` groups
for the exact names to pass to `SetVisualState`. The styles live in the source and are available to other nodes by
name. The importer creates no global style sheet.

## Export a design

1. In the Figma desktop app, create a local development plugin for Figma Design with a UI using
   [Figma's new plugin guide](https://developers.figma.com/docs/plugins/plugin-quickstart-guide/). Keep the
   [ID Figma assigns](https://developers.figma.com/docs/plugins/manifest/) in that folder's manifest. Copy the
   other fields from `Tools/Figma/manifest.json` and put `code.js` and `ui.html` alongside the manifest. These files
   run as supplied. The repository template deliberately omits an account-specific publication ID.
2. Select a frame, component set or several destination frames. Run **DreamGUI Selection Export** from the development
   plugins menu, then **Save .figma.json**. The plugin uses the current selection, embeds PNG data and allows no network
   domains. The JSON includes visible text, hidden layers, names and pixels. Treat it as design source.
3. Import the JSON from a Content Browser folder. Only the `DreamGUI.Figma/1` selection format is accepted. A binary
   `.fig` or a Figma REST response needs a selection export first. Keep a stable name and destination folder between
   exports. Use separate folders for unrelated designs.

The first selected frame defines the root size. Other screens fill the same viewport. Use the same reference size
for each frame. For fonts, set **Project Settings → Plugins → DreamGUI Layered Document Import → Font Map**.
The lookup tries `Family-Style` then `Family`; unmapped faces use the default and appear in the report.

| Design feature | Generated source | Limits |
| --- | --- | --- |
| Horizontal or vertical auto layout | Box, padding, spacing, fill and alignment slots, flexible spacers | Wrapping and negative spacing are approximated. Grid uses exported positions. Absolute children stay outside the box. |
| Free placement | Per-axis anchors for minimum, maximum, centre, stretch and scale | Coordinates convert from top-down to DreamGUI's Y-up space. |
| Components and instances | Editable subtrees with stable instance-scoped IDs | Instances expand locally. Editing the master takes effect on the next export. |
| Component sets | One state group per set, one visible child per state | The current instance carries its overrides. Other variants use their master content. Nested instances inside expanded variants keep their current appearance. |
| Click navigation and Change to | Transparent native buttons route clicks to the destination state | Select all destinations. The first supported click action wins. External or missing destinations are reported. Other triggers require authoring. |
| Variables and styles | Resolved colour, opacity, spacing, string and font-size resources, named typography styles | Values are snapshots of the mode at export. Re-export after changing modes. |
| Text | Editable text, size, alignment, tracking, line height, decoration, paint | Mixed spans use the first run. Font metrics may differ. |
| Fills and effects | Rect blocks, corners, solid strokes, gradient stops, inner and drop shadows | Gradient placement and shadow spread are approximate. Complex leaf art, vectors and image fills use PNGs. Complex containers retain children and the first paint. |

An export is limited to 128 MiB, 10,000 expanded nodes in the plugin, 128 variants or screens per group and 96
nested source levels. Embedded PNGs are limited to 8192 pixels on each axis and 64 megapixels in total. Missing,
corrupt or oversized PNGs stop mapping before the importer writes assets.

## Reimport and resolve conflicts

Save your edits first. Keep the Blueprint, textures, source and manifest together. Right-click the Blueprint and
choose **Reimport Figma or PSD**. The preview compares the previous design, the current source and the incoming design.
The Output Log includes every reported change and conflict. **Cancel** leaves assets and source untouched.

- **Yes** keeps local edits. Changes to untouched properties still come from the design. Removed values and nodes
  with local edits are protected. A locally deleted generated node stays absent.
- **No** takes design values on generated properties and restores generated nodes. Both choices protect bindings and
  preserve author-created lines outside generated declarations.
- Keep the `_psd<number>` suffix on each imported ID, including Figma nodes. It identifies the layer after a rename.
  A generated resource, style or state group is merged as a whole between its two import markers. A layer style is
  also one value. Put additional logic outside those markers.

Review structural changes such as a retype or a deleted state target in the generated source. The merge is textual
and cannot infer a replacement for a missing target. Texture files are regenerated from their source. Unused textures
remain on disk. The report lists them for review. A normal import writes source and textures before compilation,
so review compiler errors even if the merge succeeded.

## PSD and PSB

Use the same folder command. Pixel layers become images, text stays editable when supported and simple shapes become
rect blocks. `!skip`, `@Button`, `@Toggle`, `@Slider` and `#9(left,top,right,bottom)` in layer names control mapping.
The ordinary Content Browser **Import** command still takes a PSD as a flat texture unless enabled in import settings.

[Layer styles](../concepts/layer-styles.md) carry drop and inner shadows, glows, satin, colour and gradient overlays,
solid and gradient strokes, and untextured bevels. Fill opacity is separate from the silhouette that casts the shadow.
The report identifies pending pattern effects, textured bevels, unsupported gradients, adjustments and text warps.

## Command line

Use absolute paths for source and report. In PowerShell, with the editor executable and project paths in
`$EditorCmd` and `$Project`, run from the game project root:

```powershell
$ErrorActionPreference = 'Stop'
$Source = (Resolve-Path -LiteralPath 'Plugins/DreamGUI/Tools/Figma/Board.figma.json').Path
$Report = Join-Path $PWD 'Board-preview.txt'
& $EditorCmd $Project -run=DreamPsdImport "-Figma=$Source" -Folder=/Game/UI -DryRun -KeepLocal "-Report=$Report" -unattended -nullrhi
$code = $LASTEXITCODE
if ($code -ne 0) { throw "Design preview failed ($code)" }
```

`-DryRun` maps and merges in memory. Only an explicitly requested report is written. It includes the proposed source.
Remove `-DryRun` to create textures, write the files and compile the Blueprint. Use `-Psd=<path>` for PSD or PSB.
Choose one policy, `-KeepLocal` or `-TakeDesign`. By default Figma keeps local edits and older PSD scripts take
design values. Re-running the command with the same paths performs a reimport.

Run `node Tools/Figma/test.cjs` from the plugin root for the exporter fixture check. The editor automation filter
`DreamGUI.Psd` covers both document formats, including reading the embedded image, building the sample tree and
merging a new revision.
