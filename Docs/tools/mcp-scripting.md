---
title: "DreamMCP, scripting and the VS Code workflow"
description: "Connect to the DreamMCP endpoint and use the C++ and Blueprint entry points, command-line commandlets, editor Python, the VS Code extension and AI agent resources to tie checking, compiling, layout and automation for .dui together."
---

DreamGUI's engineering entry points revolve around the same `.dui` source file: the DreamMCP endpoint lets external agents check, compile, lay out and preview interfaces; commandlets let build scripts compile, convert, generate reference docs, bake glyph packs and import designs without an editor window; Python and the VS Code extension handle batch asset creation and daily editing; AI agents use the skills, reference docs and symbol tables shipped with the plugin.

The DreamMCP server, DreamGUI Gallery and the VS Code extension mentioned on this page are independent projects; the installation and interface notes about them below merely relay the official docs and do not replace verification of those external projects. The endpoints, files and commands written out on the plugin side all have clear provenance.

<a id="the-dreammcp-endpoint"></a>

## The DreamMCP endpoint

DreamMCP is an editor service in the `DreamGUIEditor` module: it exposes actions such as `check`, `compile`, `diagnostics`, `lookup`, `layout`, `preview` and `info` at `http://127.0.0.1:<port>/dream/gui`, which the DreamMCP server wraps as the agent-callable `dream_gui` tool. The endpoint adds no compiler of its own; every action forwards to the plugin's existing parser, tree builder, Blueprint compiler, diagnostics mailbox, symbol export and designer instantiation path; it adds a unified response structure, plus two things you cannot see while authoring `.dui`: a textual description after layout and an image.

| Item | Value |
| --- | --- |
| Protocol | DreamMCP protocol `1` |
| Manifest | `<Plugin>/Resources/DreamMCP.json`, containing actions, JSON Schema parameters, routes and host commandlets |
| Reference docs | `dui.md`, `example.md`, `presets.md`, `blocks.md`, `screens.md`, `pitfalls.md`, `controls.md`, `diagnostics.md` under `.skill/reference/`, shipped with the plugin and served by the server's `reference` |
| Route | `http://127.0.0.1:<port>/dream/gui`, tool name `dream_gui` |
| Bind address | `127.0.0.1` only, verified at startup |

<a id="port-binding-and-auth"></a>

### Port, binding and authentication

- **Port**: default `47800`, overridable with `-DreamMCPPort=<n>`. If a port cannot be bound, it tries successive ports, up to 16 in total; if all fail it logs an error to `LogDreamGUIMCP` reporting `no port ... could be bound on 127.0.0.1`. Other Dream plugins in the same process share this port, each serving its endpoint under its own route.
- **Token**: every request must carry `X-Dream-Token`. The token comes from the environment variable `DREAM_MCP_TOKEN` first, then `-DreamMCPToken=<t>`, otherwise it is generated randomly. A missing or wrong token returns `401 bad-token`, telling you to read the token again from `Saved/DreamMCP/gui.json`.
- **Origin**: requests with an `Origin` header are rejected with `403 origin-not-allowed` **before** authentication, refusing browser-initiated calls.
- **Discovery file**: after the endpoint responds to one hello, it writes `<Project>/Saved/DreamMCP/gui.json` (its own hello or the first hello sent by the server); on stop, it deletes the file if it still points to this process.
- **Switch**: `-NoDreamMCP` turns it off; in the user's editor it can also be turned off via **Project Settings ▸ Plugins ▸ Dream GUI ▸ Editor ▸ Enable DreamMCP Endpoint** (on by default, read at startup).
- **Outputs**: when the user compiles in the editor, compiled widget Blueprints stay in memory for you to save, as when saving `.dui`; compiling in a host saves them. `preview` images are written to `<Project>/Saved/DreamMCP/artifacts/<job>.png`.

<a id="which-process-answers"></a>

### Who answers calls

| Process | Endpoint | `mode` | Draws |
| --- | --- | --- | --- |
| User's editor | Yes, after engine initialisation | `editor` | Yes |
| Rendering host: editor with `-DreamMCPHost -RenderOffscreen` (without `-run=`) | Yes | `host` | Yes |
| Headless host: `-run=DreamGUIHost -nullrhi -DreamMCPHost`, or another Dream plugin's host commandlet | Yes | `host` | No |
| Other commandlets (such as `-run=DreamUICompileWidgets`, cook), automation runs, games | No | — | — |

A host is nobody's editor: it does not write editor settings, does not auto-save, does not render a live viewport, and caps the frame rate at 15 when it has no jobs (`DreamMCP.BusyEndpoints` is 0; each Dream plugin endpoint counts in when it has jobs and out when done); it accepts `POST /dream/gui/shutdown`, and exits when the process that started it disappears (`-DreamMCPParentPid=<pid>`, `0` when there is no parent). If it cannot start answering within `-DreamMCPStartupTimeout` seconds, a watchdog logs an error and exits with code `3` (default 600 seconds). In the user's editor `/shutdown` is refused (`409 not-a-host`). `layout` reads no pixels, so headless and rendering hosts give the same layout results; `preview` needs a process that can draw.

<a id="seven-actions"></a>

### The seven actions

Paths in parameters and responses are relative to the project root (`DreamSource/UI/Menu.dui`); paths relative to the source folder (`Menu.dui`) also resolve; `help` and `reference` are added by the server.

| Action | Takes time | Writes | Parameters | Response |
| --- | --- | --- | --- | --- |
| `check` | Yes | No | `file`, or `all: true` | Parses and builds the tree the way the compiler does, then discards the tree; reports lexical, syntax, semantic, value and build errors (DUI1xxx–5xxx). The property, event, viewmodel and expression binding errors only visible to `compile` (DUI6xxx) are not included. `DUI5018` while a component is not yet compiled is informational; the summary points it out, and `next` suggests running `layout` or `compile` |
| `compile` | Yes | Yes | `file`, `force` | Builds the widget Blueprint named by the `class` line, creating it if it does not exist, building every component the file places with `use "X.dui" as X` first. Content unchanged since this process last compiled is not recompiled unless `force` |
| `diagnostics` | No | No | `file` | What the engine retained from each file's last `check` or `compile`, errors first; no compilation is performed |
| `lookup` | No | No | `name`, `kind`, `limit` | An exact node type, component, enum or viewmodel class returns an entry (properties include type, default value and a one-line description from the C++ source, plus events); `Type.Property` narrows by prefix; otherwise lists all names containing that text. `Widget` lists what each node accepts, and `slot` lists what `@slot` accepts |
| `layout` | Yes | Yes | `file`, `width`, `height`, `sizes`, `root`, `depth`, `force` | Compiles like `compile`, lays out at the viewport size without drawing, and lists every node and problem found |
| `preview` | Yes | Yes | `file`, `width`, `height`, `background`, `timeline`, `time`, `frames`, `duration`, `force` | Compiles, draws to PNG and measures; requires a process that can draw |
| `info` | No | No | — | Plugin version and commit, engine version and type, operating system, locale, mode, whether this process draws, source folder |

<a id="what-layout-returns"></a>

### What layout returns

The interface is laid out on the endpoint's own stage: a preview world, a viewport-sized root, the compiled class instantiated the way the designer does, then laid out repeatedly until every glyph has landed and two passes agree. The user's level is not touched. The summary is one sentence (file, viewport, node count, problem count, most serious problem), followed by a line-by-line text interface, one node per line with children indented:

```text
Laid out DreamSource/UI/Menu.dui at 1920x1080: 7 nodes, 1 problem (1 warning(s), 0 info); the most serious: ...
The screen, one node a line (x, y from the top left of the viewport, in pixels):
Widget Root  x=0 y=0 w=1920 h=1080  [Overlay]
  Widget Card  x=701 y=466 w=519 h=148  [Overlay]
    Image Backdrop  x=701 y=466 w=519 h=148
    Widget Column  x=701 y=466 w=519 h=148  [VerticalBox]
      Text Heading  x=725 y=494 w=471 h=33  text="Hello, DreamGUI" size=28
```

Each line gives, in order, the type written in the file, the id, the viewport pixel rectangle (origin top-left, Y down, rounded), text and font size; when text does not fit it is marked `CUT` or `OVERFLOWS(needs WxH)`; in square brackets are `hidden`, `inactive`, `transparent`, `pressable`, the layout box of its own, how the anchor behaves when there is no box to place it in (`centred`, `fills its parent`, `held at the top left`, etc.), `partly clipped`, `turned in 3D`, `own canvas X`, and `part of its control` (content a control builds for itself, such as a button surface). `depth` defaults to 6 and lists at most 250 lines; the response's `next` says how many nodes were omitted and how to expand; `root` lists one node and its contents. `data.tree` is the same tree: each node has `type`, `name`, `path`, `rect`, `visibleRect` when clipped, `visible`, `order`, `canvas`, `pressable`, `container`, `placedBy`, `anchors`, `in3d`, `text`, `file`, `line`. For nodes rotated in 3D, clipped, or inside `Perspective`, the bounds are based on the outline of how the canvas camera draws them; when a corner is behind the viewpoint it is marked `rect approximate` and gives the approximate outline seen from the front.

`layout` also writes a separate line for each face tilted more than 2 degrees in 3D and slanting 24 px or more in every direction, saying whether it faces or turns away from the screen centre and which edge is farther; `data.faces` has all of it, listing up to 12 faces. `sizes` can rerun at up to 5 viewport sizes (such as `"1280x720, 2560x1440, 1080x1920"`); problems that appear only at one of those sizes report DUI8006 naming the size.

<a id="layout-rules"></a>

### Layout rules of layout

These rules never make compilation fail; they appear only as `layout` warnings/info and DUI8007 in `preview`; each carries the node path, the line that wrote it (or the widget that generated it) and a hint. One problem in a branch is reported only once, not repeated for every node in it; a problem inside a component placed multiple times is one entry that mentions the other instances; a finding repeated at the same location says `(reported N times)`. For full thresholds and examples see [Diagnostics](../diagnostics/index.md).

| Code | Severity | Reporting condition (summary) |
| --- | --- | --- |
| `DUI8001` | Warning | The visible part of a node crosses a viewport edge by more than 1 px, or lies completely outside the viewport; text that does not fit overflows the screen where nothing clips it |
| `DUI8002` | Warning | Text is truncated by its overflow policy, or layout exceeds its box; the message gives the needed size and the box it has |
| `DUI8003` | Warning (info for ordinary widgets with children) | A node that draws, holds children or can be pressed is less than 1 px wide or high; a pressable widget is smaller than 24 × 24 px |
| `DUI8004` | Warning | Two pressable widgets on the same canvas overlap by more than 2 px on both screen axes (unless one is inside the other); a small widget at least 95% inside a widget four times its area counts as intentional layering and is not reported |
| `DUI8005` | Info | Sibling nodes' edges or centres differ by more than 0.5 and no more than 3 px, or three or more rows/columns have nearly even spacing; purely visual small elements do not take part in the comparison |
| `DUI8006` | Warning | DUI8001–8004, DUI8008 or DUI8009 appears at another `sizes` viewport size but not at the first size |
| `DUI8007` | Warning / Info | In `preview`, WCAG contrast between text colour and the median of adjacent pixels inside the box is below 3:1 gives a warning; for text smaller than 24 px, below 4.5:1 is info |
| `DUI8008` | Warning | A node draws content more than 4 px beyond its panel or card and more than 5% of its own size (exemptions include clipping frames, `Bleed` nodes, and backplates the same size as the frame) |
| `DUI8009` | Warning | A visual element that does not receive pointers draws after text and covers more than 12% of its glyphs (or small decorations mostly inside text lines); text crossing the edge of a shape drawn beneath it that is not its backplate is reported too |
| `DUI8010` | Info | Panel content crowds to one side (38% or more blank on one side), leaves a wide blank band in the middle, or has sparse rows/columns; the panel must be at least 240 × 120 px and cover 2%–60% of the screen; bars or sidebars are not checked |

To let decorations such as glow, shadow and badges legitimately cross a card, write `@tag Bleed` on the node; `DUI8008` and `DUI8009` ignore it and everything inside it, and containers that clip (`Clipping = ClipToBounds`) need no tag.

<a id="what-preview-measures"></a>

### What preview measures

After three stable frames, with no shaders still compiling and no pending glyphs, `preview` draws the screen to a render target the same size as the image (waits up to two minutes; a timeout says so). Colours are the colours in the file: `#1B1E26` written reads back as `#1B1E26`. It then draws the same frame over black and over white and computes coverage (pixels whose channels differ by no more than 8 between black and white, or partially transparent pixels between that range and 247; pixels that change with the background do not count), `coverage`, `meanColor` and `meanColorName`, `luminance` computed from PNG-encoded values with Rec. 709 weights, `nearWhite` (covered pixels with every channel ≥ 240), `nearBlack` (every channel ≤ 12), `flat` (luminance and per-channel standard deviation at most 0.012 and at most 16 covered pixels deviating from the mean colour by more than 24 in some channel; a solid background carrying widgets and labels does not count). The summary gives the most important facts first: almost nothing drawn (coverage below 0.5%), near black (90% or more), near white (30% or more), a single flat colour, otherwise coverage, mean colour and luminance range; then the count of hard-to-read text (DUI8007), layout problem count and image path.

`background` is what sits behind the screen: `#RRGGBB` (default `#1C1E26`) or `checker`. `timeline` names a timeline in the file, played in a loop from the start once the screen is stable; `time` runs the screen for that many seconds before capturing and advances timelines, tweens and particles; `frames` (at most 16) are spread across `duration` seconds and written side by side into one PNG (at most 8192 px wide), and `data.animation` says whether frames differ, by how much, and whether they jump back and forth. Note that `RenderTranslation`'s X is depth, Y is right and Z is up: `(0, -400, 0)` to `(0, 400, 0)` is a horizontal slide, and `(-400, 0, 0)` pulls closer and draws larger. Render transforms that move widgets out of the canvas plane project in perspective; layer effects, blending, masks, rect blocks and text effects all draw; Niagara particles advance on the preview's own time; world-space panels are not drawn as seen through the level camera — the stage draws only the screen itself flat into the image.

<a id="commandlets-and-scripts"></a>

## Command line, commandlets and scripts

In build or CI environments without an editor window or Python, use these `UnrealEditor-Cmd.exe` entry points. All failures write the log and exit with a non-zero exit code.

<a id="commandlet-compile-widgets"></a>

### DreamUICompileWidgets

```powershell
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -All [-Path=/Game/UI]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -Manifest=Tools/widgets.json [-Only=WBP_A,WBP_B]
```

- You must give `-Manifest=<json>` or `-All`, otherwise it prints "Nothing to compile" and exits `1`.
- `-Manifest` paths resolve relative to the project directory, and the file must have a `widgets` array; each entry must contain a non-empty `asset`, with optional `parent` (default `UDreamTextUserWidget`) and `source` (`.dui` path; when empty, the Blueprint's current source file is kept). The manifest creates missing widget Blueprints; when the parent differs it resets the parent, then compiles and saves each one.
- `-All` recompiles existing text-backed widget Blueprints; `-Path` limits to a directory; `-Only` filters by asset name.
- Every compiler message is written to the log; if any compile or save fails, the exit code is `1`. For the manifest format and creation flow see [Creating your first text widget Blueprint](../start/first-widget.md).

<a id="commandlet-convert-blueprints"></a>

### DreamUIConvertBlueprints

```powershell
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Path=/Game/UI [-DryRun] [-AllowLoss]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Assets=/Game/UI/WBP_A,/Game/UI/WBP_B
```

- You must give `-Assets=<comma list>` or `-Path=<directory>`, otherwise it exits `1`.
- Only handles DreamGUI's own `UDreamWidgetBlueprint` (widget Blueprints built in the designer), not the engine's native UMG `UWidgetBlueprint`.
- `-DryRun` only pre-checks and prints a report without changing assets; anything the file cannot express is listed in the report first, and an actual conversion must add `-AllowLoss` to proceed.
- Conversion saves the converted widget Blueprint and a pre-conversion backup `<AssetName>_PreDui`; if any Blueprint is skipped or fails, the exit code is `1`. For conversion boundaries and steps see [Converting a designer-built widget Blueprint to .dui](../authoring/convert-to-dui.md).

<a id="commandlet-reference-docs"></a>

### DreamGUIReferenceDocs

```powershell
UnrealEditor-Cmd.exe "MyGame.uproject" -run=DreamGUIReferenceDocs [-Out=<dir>] [-culture=en]
```

- Regenerates per-class property and function reference from reflection; omitting `-Out` writes to `<Plugin>/Docs/Reference`, and `-culture` selects the generation language (for example `en`).
- Only deletes old `.md` files with the generated marker, leaving hand-written pages alone; failing to write a page or index returns `1`, and an unmounted plugin also returns `1`.
- For the full class reference on the site see [API reference](../Reference/index.md).

<a id="commandlet-glyph-bake"></a>

### DreamGlyphBake

```powershell
UnrealEditor-Cmd.exe $Project -run=DreamGlyphBake "-culture=ja" -Dui=$Root/DreamSource/UI `
  -Rows=$Root/Build/Labels.tsv -Table=/Game/UI/ST_Menu.ST_Menu -Blueprint=/Game/UI/WBP_Menu.WBP_Menu `
  -Out=$Root/Content/Glyphs/ja.dgp -Limit=256 -Strict -unattended -NullRHI
```

- `-Out=...dgp` is required; `-Limit=N` keeps the N most frequent shaped fields; omitted or `0` means all. A `<out>.dgp.tsv` report is written beside the output pack.
- Fonts are specified with `-Font=/Game/UI/F_Menu.F_Menu`, and the project default font is used when omitted; run once per language and per font family.
- All source switches are optional, but at least one non-empty source must be provided; each switch accepts a comma-separated list:

  | Source | What it reads |
  | --- | --- |
  | `-Dui=` | A file or recursive directory; style and resource libraries may have no root, while widget classes still need a hierarchy. The parser reads literal property strings, including lists, maps, components, styles and resource values; bindings are not executed. For localized values, use compiled assets or translated rows instead |
  | `-Rows=` | A UTF-8 tab-separated measurement table for the actual available content area (margins already removed); seven columns: language, source ID, font size, width, height, flags and content. `*` means all languages; size 0 means no fit limit; flags can be `plain`, `wrap`, `rich`, `vertical` and combinations; embedded line breaks are written `\n`, and `#` starts a comment |
  | `-Table=` | A String Table asset; each key is looked up as `FText` for the process locale, missing translations may fall back to the source string |
  | `-Blueprint=` | Direct `FText` fields on widget templates and generated-class defaults, plus saved `UDreamText` visual objects (including font size, language, font style, rich text data and furigana); does not create screens, execute graphs or resolve parent constraints |

- Under `-Strict`, if any row overflows or lacks a glyph, it returns `2` after writing the report and **does not overwrite the existing pack**; input, rasterization or file errors return `1`. The report lists per-source row/column counts, measured width and height, overflow and missing code points; it measures layout boxes, not drawing effects.
- Glyph packs are limited to 256 MiB; colour emoji and size-dependent fine-tuned coverage ranges are still generated dynamically. For loading, warming and packaging see [Glyph packs, font diagnostics and packaging](../features/glyph-packs.md).

<a id="commandlet-psd-import"></a>

### DreamPsdImport

```powershell
UnrealEditor-Cmd.exe <project> -run=DreamPsdImport -Psd=<file> [-Folder=/Game/UI] [-Name=<name>] [-Dui=<file>]
    [-NoBlueprint] [-NoSave] [-DryRun] [-Dump] [-Report=<file>] [-KeepLocal | -TakeDesign]
```

- At least one of `-Figma=<file.figma.json>`, `-Psd=<file>` or `-WriteSample=<file>` is required, otherwise exit `1`. Success returns `0`, failure returns `1`.
- `-DryRun` maps and merges in memory without writing anything; `-Dump` prints the document as the reader sees it (each layer's kind, data blocks and masks) without importing; only `-Report=<file>` writes a report; `-StyleSheet` additionally generates a standalone style sheet; `-Dui`, `-Name` and `-Folder` control the output location; `-NoBlueprint` and `-NoSave` control whether to create a Blueprint and whether to save.
- Choose one conflict policy: `-KeepLocal` or `-TakeDesign`; Figma keeps local edits by default, and older PSD scripts take design values by default. Re-running with the same paths reimports.
- For full usage, layer mapping and limits see [Importing Figma and PSD designs](design-import.md).

<a id="dui-ps1-and-headless-host"></a>

### .skill/dui.ps1 and the headless host

`.skill/dui.ps1 check <file>` / `check -All` only checks and writes nothing; `compile <file>` compiles the Blueprint named by the `class` line (components first); `layout <file> -Width -Height -Sizes` gives each node's rectangle and layout problems. It prefers an editor already serving the project; when there is none, it starts a headless host (`DreamGUIHost`) for that call. After diagnostics, the last line is `RESULT=OK` or `RESULT=FAILED`; exit code `0` means no errors, `1` means errors, and `2` means the call was refused or could not run. Suited to CI or agents without a DreamMCP server:

```powershell
pwsh -NoProfile -File Plugins/DreamGUI/.skill/dui.ps1 check -All
pwsh -NoProfile -File Plugins/DreamGUI/.skill/dui.ps1 layout DreamSource/UI/Menu.dui -Sizes "1280x720, 2560x1440"
```

<a id="blueprint-and-c"></a>

## Blueprint and C++ entry points

Runtime entry points are concentrated in `UDreamUIBPLibrary` (module `DreamGUI`, `DreamUIBPLibrary.h`), with names deliberately parallel to UMG:

| What you want to do | UMG | DreamGUI |
| --- | --- | --- |
| Instantiate a widget class without putting it anywhere yet | Create Widget node / `CreateWidget` | Create Dream Widget node / `CreateDreamWidgetOfClass` |
| Create it and put it on the viewport | `CreateWidget` + `AddToViewport` | Create Dream Widget + `AddToViewport`, or `AddWidgetOfClassToViewport` |
| Remove from the viewport | `RemoveFromParent` | `RemoveFromViewport` |
| Construct a bare widget | `WidgetTree::ConstructWidget<T>()` | `ConstructWidget` |
| Lay out immediately (size needed this frame) | `ForceLayoutPrepass` | `ForceLayoutPrepass` |
| Mark for the next layout | `InvalidateLayoutAndVolatility` | `InvalidateLayout` |
| Put into the world | `WidgetComponent` | `AttachWidgetToSceneComponent`, or place `ADreamWorldWidgetActor` |

Behaviours worth noting:

- The **Create Dream Widget node** gives a pin for every Expose on Spawn property (including `.dui` `props` and `viewmodels`) and provides an Owning Player pin; these values are assigned before the widget initialises, so Pre Construct, On Initialized and the first read of bindings all see them. It compiles to `BeginDeferredCreateDreamWidget`, each assignment, then `FinishDeferredCreateDreamWidget`; in C++ the counterparts are `BeginCreateDreamWidget` / `FinishCreateDreamWidget`. Therefore `CreateDreamWidgetOfClass` is BlueprintInternalUseOnly: it is not in the Blueprint menu, old graphs still compile, but from 1.1.0 **it has disappeared from Python**; editor scripts that instantiate can use `add_widget_of_class_to_viewport`, or expose their own C++ function. For upgrade notes see [What changed from 1.0.0 to 1.1.0](../changelog/release-1-1-0.md).
- The return pin follows the class's shape, so the Blueprint subclass's own variables and functions are accessible without a Cast.
- The screen root is created on demand: the first time something is put on the viewport, the shared screen-space root (`GetOrCreateScreenSpaceUIRoot`), raycaster and event system are created automatically; `AddWidgetOfClassToScreen` is the variant with a before-alive callback and sort order; `IsInViewport` queries membership.
- **Parked state**: a widget created by `ConstructWidget`, `CreateDreamWidgetOfClass` or Create Dream Widget exists before it is handed to `AddChild` or put on the viewport, but neither draws nor runs behaviour; the UI manager still holds it so it is not collected while you configure it. `IsWidgetParked` queries it, and `dreamgui.ListPendingWidgets` lists each parked widget.
- `AttachWidgetToSceneComponent(Root, Component)` is the world-space counterpart of AddToViewport: the root must carry DreamCanvas and have no parent; once attached it gets a world transform, otherwise it returns false and changes nothing. More commonly you place an `ADreamWorldWidgetActor` or add a `UDreamWorldWidgetComponent` to your own Actor and call `SetWidgetClass`; for details see [Spatial UI, world space and screen markers](../spatial/world-space.md).

Node ids in `.dui` become members of the generated class, and a C++ base class cannot name them at compile time, so look them up by variable name; route names are `UFUNCTION()`s:

```cpp
// MySettingsScreen.h -- Build.cs 里加入 "DreamGUI" 和 "DreamGUIControls"
#pragma once

#include "Core/DreamTextUserWidget.h"
#include "MySettingsScreen.generated.h"

UCLASS(Abstract)
class UMySettingsScreen : public UDreamTextUserWidget
{
    GENERATED_BODY()

protected:
    virtual void NativeOnInitialized() override;

    /** `OnClicked -> HandleApply` in the .dui lands here. */
    UFUNCTION()
    void HandleApply();
};
```

```cpp
// MySettingsScreen.cpp
#include "MySettingsScreen.h"
#include "Core/DreamWidgetTree.h"
#include "Controls/DreamDropdown.h"

void UMySettingsScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    // .dui 声明了节点，编译器把它变成生成类的成员。
    if (UDreamDropdown* Quality = Cast<UDreamDropdown>(GetWidgetTree()->FindWidgetByVariableName(TEXT("Quality"))))
    {
        Quality->SetOptions({ FText::FromString(TEXT("Low")), FText::FromString(TEXT("High")) });
    }
}

void UMySettingsScreen::HandleApply()
{
}
```

To display it, call `UDreamUIBPLibrary::AddWidgetOfClassToViewport(this, SettingsClass)`, which returns `UDreamWidget*`, and remove it with `RemoveFromViewport(this, Page)`. Animation entry points are on `UDreamUserWidget::PlayAnimation` (also `PlayAnimationByName`, `PlayAnimationForward`/`Reverse`, `PlayAnimationTimeRange`, `QueuePlayAnimation`, returning `FDreamUIAnimationHandle`); for input modes use `UDreamUIInputModeLibrary`'s `SetInputModeUIOnly`, `SetInputModeGameAndUI`, `SetInputModeGameOnly`. `DreamGUIK2Nodes` also provides three Blueprint nodes: `Play Animation with Finished event` and `Play Animation Time Range with Finished event` with a Finished pin, and `Get Component for DreamGUIComponentReference`. For full signatures see the [API reference](../Reference/index.md).

<a id="editor-python"></a>

## Editor Python

To create components or screens in bulk there is no need to click *Set Source File...* one by one. That button **sets the class default `SourceFile` and compiles**; Python can do the same in four steps:

1. Create a `UDreamWidgetBlueprint` with `unreal.DreamWidgetBlueprintFactory` (only DreamGUI's own compiler can compile it); if you skip the picker, the parent is the ordinary `UDreamUserWidget`.
2. Use `BlueprintEditorLibrary.reparent_blueprint` to change the parent to `UDreamTextUserWidget` (or your own derived class) — only classes inheriting from it can specify `.dui`.
3. Set `SourceFile` on the generated class's default object; relative paths are rooted at the source folder `DreamSource/UI/`.
4. `compile_blueprint` reads the file and builds the tree, then save the package.

```python
# make_settings_assets.py -- run inside the editor; see below for how.
import unreal

PACKAGE_PATH = "/Game/UI"
NAME = "WBP_Settings"
SOURCE = "UI/Settings.dui"   # relative to the project's source folder, DreamSource/UI/


def make_widget():
    unreal.AssetRegistryHelpers.get_asset_registry().wait_for_completion()
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

    blueprint = unreal.load_asset(PACKAGE_PATH + "/" + NAME)
    if blueprint is None:
        # DreamGUI 的工厂创建 UDreamWidgetBlueprint；此时父类还是普通 user widget。
        blueprint = asset_tools.create_asset(NAME, PACKAGE_PATH, unreal.DreamWidgetBlueprint,
                                             unreal.DreamWidgetBlueprintFactory())
    if blueprint is None:
        raise RuntimeError("cannot create " + PACKAGE_PATH + "/" + NAME)

    if not hasattr(unreal, "BlueprintEditorLibrary"):
        # Python 只包装已加载的模块；commandlet 里这个模块可能还没加载。
        unreal.load_module("BlueprintEditorLibrary")
    library = unreal.BlueprintEditorLibrary

    defaults = unreal.get_default_object(library.generated_class(blueprint))
    if not isinstance(defaults, unreal.DreamTextUserWidget):
        # 从 UDreamTextUserWidget 派生的类才由文本支撑。
        library.reparent_blueprint(blueprint, unreal.DreamTextUserWidget.static_class())
        defaults = unreal.get_default_object(library.generated_class(blueprint))

    # 这正是设计器 "Set Source File..." 设置的那个类默认值，编译从它读取层级。
    defaults.set_editor_property("SourceFile", unreal.FilePath(file_path=SOURCE))
    if not library.compile_blueprint(blueprint):
        raise RuntimeError(NAME + " did not compile from " + SOURCE + "; see the log")

    if not unreal.EditorLoadingAndSavingUtils.save_packages([blueprint.get_outermost()], False):
        raise RuntimeError("saving " + NAME + " failed")
    unreal.log("made " + blueprint.get_path_name() + " <- " + SOURCE)


make_widget()
```

The script is safe to run repeatedly: existing assets are kept, pointed at the source file again and recompiled, so a changed `.dui` is picked up. It uses only what core editor exposes to Python (asset registry, AssetTools, `EditorLoadingAndSavingUtils`, `BlueprintEditorLibrary`), with no dependency on the Editor Scripting Utilities plugin, which is off by default. When using your own native base class, change the parent to `unreal.load_class(None, "/Script/MyGame.MySettingsScreen")` and check it is a subclass of `UDreamTextUserWidget`. **Order matters**: compiling a screen loads the components it uses via `use … as`, so compile components first, then the screens that use them.

Run headless:

```powershell
UnrealEditor-Cmd.exe <project>.uproject -EnablePlugins=PythonScriptPlugin -run=pythonscript -script=<path>\make_settings_assets.py -unattended -nullrhi
```

or execute at editor startup:

```powershell
UnrealEditor.exe <project>.uproject -ExecutePythonScript=<path>\make_settings_assets.py
```

Scripts that only create Blueprints, set properties, compile and save can run under `-run=pythonscript`; scripts that also import **files** such as fonts or textures through `AssetImportTask` must run in the editor, because importing needs Slate, which that commandlet does not have. Once a class specifies a source file, saving `.dui` in the editor rebuilds that class; **Rebuild DUI** recompiles every text-backed class at once.

<a id="vscode-symbols-and-diagnostics"></a>

## VS Code extension, symbols and diagnostics

<a id="extension-and-install"></a>

### Extension and installation

DreamGUI Language Support is the VS Code extension for `.dui`, located in the separate repository `TypeDreamMoon/dreamgui-language-support`, with extension id `typedreammoon.dreamgui-language-support`. It provides highlighting, completion, hover, navigation, rename, formatting, diagnostics, and a bridge to the running Unreal editor; it does not guess the language: completion data comes from symbols exported by the plugin, and semantic verdicts come from the compiler's own diagnostics.

- Requires VS Code 1.147 or newer (0.13.0 uses VS Code's built-in `node:sqlite` to read editor data; 0.12 and earlier ran on 1.85).
- Search *DreamGUI Language Support* in the Extensions view, or run `code --install-extension typedreammoon.dreamgui-language-support`; you can also install a `.vsix` from the repository's GitHub releases via *Extensions: Install from VSIX...*.
- The id for 0.9.1 and earlier is `typedreammoon.dreamui-language-support`; VS Code treats it as a different extension, and having both enabled duplicates every diagnostic and completion. Uninstall the old one after installing the new one.
- The syntax covered by the extension follows the current version: highlighting includes binding expressions, member paths, `<->`, `+=`/`=` routes, `use`, component syntax, `viewmodels`, `rows` and `timeline`; completion filters functions, writable properties or array sources by the path's purpose and continues through object members and viewmodel lists; diagnostics use the same codes and wording as the compiler and link to [Diagnostics](../diagnostics/index.md), and offline the built-in code table explains `DUInnnn`. Quick fixes include declaring an unknown resource `DUI4007`, creating an unknown style `DUI3004`, and adding a `use` for a style or resource in another file.
- What the language deliberately lacks (compile-time conditions, macros, variables, pseudo-states, `A | B` flag enums, ternary expressions, array literals, etc.) the extension does not complete either.

<a id="symbols-and-diagnostics-files"></a>

### Where symbols and diagnostics are written

The plugin and the extension read the same manifest:

- **`<Project>/Intermediate/DreamSource/ui.db`** is an SQLite database. The `symbols` table holds tags (including registry tags such as `Native.Button`), properties (from the same reflection rules used by the write-back scan), enum values, layout containers and their properties, events, property descriptions, class defaults, and classes and members usable as `viewmodels` types. One row per member in an object section, one row for the rest, so changing one class rewrites one row; the `meta` table holds `schema`, `producer` and the `symbols_revision` watched by the extension.
- Symbols are written at two moments: **editor startup** (after the classes exist) and on demand through the console command `DreamUI.ExportSymbols`. Only changed rows are written; identical content is not written. The database only exists when the project already has a source folder (`DreamSource/UI/` or the legacy `DUI/`); a project that has never used `.dui` does not suddenly get one at startup.
- The **`diagnostics` table** is the diagnostics mailbox: every time a text-backed class compiles, the complete verdict is written and replaces that file's rows; a clean compile writes an empty array, clearing squiggles in the external editor. VS Code's Problems panel and DreamMCP's `diagnostics` action read the same table. Problems a single file can determine on its own (lexing, brackets, duplicate names, etc.) are checked while typing; the rest (unknown properties, wrong values, missing binding functions and other semantic errors) come from the compiler; the compiler is always authoritative.
- The **bridge directory `<Project>/Intermediate/DreamSource/UI/Bridge/`** is for requests and responses: the extension posts requests, the editor polls, handles them and writes responses. For older plugin layouts, the extension falls back to `DUI/.dui-symbols.json`, `DUI/.dui-diagnostics.json` and `Saved/DreamGUI/Bridge/`.
- **Workspace**: the editor menu *Tools ▸ Open DreamUI Workspace (VSCode)* (the *DreamUI Workspace* item in the toolbar's Dream dropdown is the same action) refreshes symbol exports, rewrites `DreamUI.code-workspace` in the project source folder (containing the project source folder and each enabled plugin's source folder), and opens it with VS Code; when there is no source folder it creates `DreamSource/UI/`. Open from the workspace rather than opening the folder directly to enable cross-file indexing and `use` resolution.
- **Reverse navigation**: *Reveal in VS Code* in the designer toolbar or hierarchy context menu writes `Bridge/reveal-to-editor.json`, and VS Code jumps to the corresponding node line; Runtime Inspector's **Reveal .dui** also goes through the bridge. The extension command *DreamUI: Reveal in Unreal Designer* (Ctrl+Alt+R) opens the designer and selects the node; *Compile This File* (Ctrl+Alt+B) compiles immediately and writes the verdict into Problems. A project should have only one editor at a time; two editors compete for requests (logged but not defended against).
- **Extension commands**: *Reload Symbols*, *New .dui File*, *Migrate DUI/ to DreamSource*, *Clear Bridge Caches*, plus the two above. The **setting** `dreamui.symbolsPath` defaults to empty; when empty it reads the project's `Intermediate/DreamSource/ui.db`, or for older plugins the `.dui-symbols.json` under `DUI/`. When a copy of the extension with an old id is present, the workspace recommendation and the editor log both prompt you to uninstall it.

<a id="ai-agents"></a>

## Resources for AI agents

`.dui` is not in general-purpose models' training data. Agents writing it from general knowledge alone invent node types and properties, and even with correct names they often lay screens out badly because they cannot see the layout. The plugin therefore provides:

| Resource | Location | What it provides |
| --- | --- | --- |
| DreamMCP | The `dream_gui` tool (the server is in the separate repository `TypeDreamMoon/dream-mcp`) | `check`, `compile`, `diagnostics`, `lookup`, `layout`, `preview`, `info`; answers in the user's editor or a background host |
| Skills | `.skill/dream-gui-create`, `dream-gui-verify`, `dream-gui-diagnose`, published to `.claude/skills/` by `.skill/sync-skills.ps1` | Fixed steps, one command per step: look up names, write, check, lay out, fix |
| Reference pages | `dui.md`, `example.md`, `presets.md`, `blocks.md`, `screens.md`, `pitfalls.md`, `controls.md`, `diagnostics.md` under `.skill/reference/` | Each page can be used on its own; DreamMCP's `reference` serves them too |
| Agent guide | `AGENTS.md` at the plugin root; `CLAUDE.md` imports it | The loop and the rules agents easily get wrong |
| Symbols and commands | `Intermediate/DreamSource/ui.db`, `.skill/dui.ps1`, `DreamUICompileWidgets` | Name lookup, command-line check/compile/layout, and bulk creation and saving of widget Blueprints |

When using an agent in a game project, add the line `Before writing or fixing any .dui file, read Plugins/DreamGUI/AGENTS.md and follow its Authoring section.` to the **project**'s instruction file; Claude Code can write `@Plugins/DreamGUI/AGENTS.md` in the project's `CLAUDE.md`. Run `pwsh -NoProfile -File Plugins/DreamGUI/.skill/sync-skills.ps1` to publish skills; rerun after updating the plugin, and `-Check` checks whether published copies are stale.

Typical loop:

1. Read the language pages in `reference`.
2. Before writing, look up every node type and property with `lookup`: `Text`, `Text.FontSize`, `VerticalBox`, `Widget` (parameters every node accepts), `slot` (parameters `@slot` accepts).
3. Write the file into `<Project>/DreamSource/UI/`, with the `class` line naming the widget Blueprint, for example `class /Game/UI/WBP_Hello`.
4. Check with `check`; it writes nothing and lists each error, line number and code.
5. Compile with `layout` (compile components first) and read each node's rectangle and problems; fix by DUI8xxx until no findings remain; `sizes` can check several viewports at once.
6. Draw the screen to PNG with `preview`; agents that cannot see images read coverage, colour and the count of hard-to-read text.

Without DreamMCP, `.skill/dui.ps1` performs `check`, `compile` and `layout` from the command line (see above). When the editor is open and *Enable DreamMCP Endpoint* is on, the endpoint is provided by the editor itself and agent calls go to it; a `compile` leaves the Blueprint in memory for the user to save, and the editor rewrites `ui.db` after every compile. Common agent mistakes include: using names from other UI systems (DUI3003, DUI4001), absolute positioning from the centre (DUI8001/DUI8006 when the size changes), putting text in a box whose width it determines without `WrapTextAt` (DUI8002), using `Style.X =` without setting `StyleSource = Inline` when the project has a style sheet, putting `.dui` under `Content/`, and editing a tree whose hierarchy is owned by `.dui` in the designer. For the skills' detailed flow and how to contribute see [Contributing](../contributing/index.md).

<a id="defaults-and-failure-modes"></a>

## Defaults and failure modes

| Item | Default / rule |
| --- | --- |
| DreamMCP port | `47800`; on bind failure it tries successive ports, up to 16; binds `127.0.0.1` only |
| Token and origin | `DREAM_MCP_TOKEN` > `-DreamMCPToken=<t>` > random; missing/wrong `401`; any request with `Origin` `403` |
| Endpoint switch | On by default in the user's editor (reads project settings at startup); `-NoDreamMCP` turns it off |
| Host timeout | `-DreamMCPStartupTimeout` defaults to 600 seconds; on timeout it exits with code 3 |
| Host idle | Frame rate capped at 15 with no jobs; reported via `DreamMCP.BusyEndpoints` when busy |
| Host shutdown | `POST /dream/gui/shutdown` or parent process exit; `409 not-a-host` in the user's editor |
| Compile writes | The user's editor leaves Blueprints in memory; a host saves them |
| `preview` images | `<Project>/Saved/DreamMCP/artifacts/<job>.png` |
| `DreamUICompileWidgets` | Must have `-Manifest` or `-All`, otherwise exits `1`; failures exit `1` |
| `DreamUIConvertBlueprints` | Must have `-Assets` or `-Path`, otherwise exits `1`; skips/failures exit `1`; lossy needs `-AllowLoss` |
| `DreamGUIReferenceDocs` | Writes to `<Plugin>/Docs/Reference` by default; failures exit `1` |
| `DreamGlyphBake` | Must have `-Out`; with `-Strict`, overflow or missing glyphs write the report then exit `2`, other errors `1` |
| `DreamPsdImport` | Must have input; success `0`, failure `1` |
| `.skill/dui.ps1` | Success `0`, errors `1`, refused or unable to run `2`; last line `RESULT=OK` / `RESULT=FAILED` |
| Python commandlet | Needs `-EnablePlugins=PythonScriptPlugin`; importing files must use an editor with Slate |
| VS Code extension | Needs VS Code 1.147+; `Intermediate/DreamSource/ui.db` is the exchange file for symbols and diagnostics |
| Endpoint log | `LogDreamGUIMCP`; host startup timeout logs an error |

For diagnostic codes, logs and more troubleshooting entry points see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md); for toolchain scripts and tests see [Running automated tests and pre-commit checks](automation-tests.md) and [Using the editor debugging tools](editor-debugging.md).
