---
title: Project layout
description: The runtime module layers and what each holds, which module your Build.cs adds, where .dui files live, what each plugin folder is, and the log categories.
---

## Module layers

DreamGUI 1.1.0 has nine runtime modules. Six load at `PostConfigInit` and three at `Default`.
See [Installation](installation.md) for the full load order. The `layering` rule in `Tools/Tests/static_checks.py`
checks includes between the numbered DreamGUI modules. Each can include its own headers and those of lower
layers. DreamTween is independent, and the Niagara integration uses the core and renderer.

```text
L4   DreamGUISamples       DreamGUIXR
L3   DreamGUIControls      DreamGUIExtensions
L2   DreamGUIInput
L1   DreamGUI (core)
L0   DreamGUIRenderer      DreamTween

     DreamGUINiagara -> DreamGUI + DreamGUIRenderer
     ------------------------------------------------------------
     UncookedOnly    DreamGUIEditor, DreamGUIK2Nodes, DreamGUIPsd, DreamGUINiagaraEditor
     Editor          DreamGUITests
```

| Module | Layer | Holds |
| --- | --- | --- |
| `DreamGUIRenderer` | L0, below the core | The view extension that draws DreamUI and the render command that draws a render-target canvas, their shaders, the vertex and index formats, the material proxies a canvas answers its parameters through, the post-process proxies with the screen reads and writes the effects share, and the stage timing behind `DreamUI.Stats`. It knows nothing of widgets: the core registers what it asks for |
| `DreamGUI` | L1, the core | Widgets, visuals, canvas batching, layout, text and `.dui`, animation, the event contracts, the render root that holds a canvas's sections for the renderer, and the PNG capture |
| `DreamGUIInput` | L2, above the core | The input system: the event systems and their preset actors, the raycasters and input modules, the action router, navigation, drag and drop, tooltips and modals, the selectable base the controls are built on, and the game viewport client |
| `DreamGUIControls` | L3, above input | The control library: the `Dream*` controls (button, toggle, slider, lists, dialog, tab view, ...), the `UI*` behaviours they are built from, the action bar, style sheets and the UMG interop |
| `DreamGUIExtensions` | L3, above input | 2D lines, polygons and rings, the static-mesh visual, the retainer box and the render-target helpers, lyrics, the concrete mesh modifiers, and the background blur, pixelate and pixel sort effects |
| `DreamGUIXR` | L4, above the extensions | Tracked pointers, wrist and floating panels, render-target surfaces and stereo layers. Loads at Default and uses UE tracking interfaces. |
| `DreamGUISamples` | L4, above the controls | The showcase and the controls gallery |
| `DreamTween` | L0, independent | Tweens; loads at `Default` |
| `DreamGUINiagara` | above the core and renderer | Particle visuals, mesh generation and Niagara triggers |
| `DreamGUIPsd` | uncooked only | PSD and PSB reading, writing and layer mapping |
| `DreamGUINiagaraEditor` | uncooked only | Niagara material conversion and details customization |
| `DreamGUIEditor`, `DreamGUIK2Nodes` | uncooked only | The designer and the asset tools; the Blueprint nodes. Loaded by every process that runs uncooked content, a game started from the editor (`-game`, Standalone Game) included: an editor build drops a Blueprint's saved bytecode on load and rebuilds it from the Blueprint, and the widget Blueprint class and its compiler live here. Outside the editor only the compiler starts |
| `DreamGUITests` | editor | The automation suite |

### Which module your C++ adds

C++ that uses a type from a split-off module adds that module to its `Build.cs`. Roughly:

| You use | Module |
| --- | --- |
| Drawing, effects' render proxies | `DreamGUIRenderer` |
| Widgets, visuals, canvases, `UDreamUIBPLibrary` | `DreamGUI` |
| Event systems, raycasters, navigation, the viewport client, `DreamUITextInputRouter` | `DreamGUIInput` |
| The `Dream*` controls and the `UI*` behaviours | `DreamGUIControls` |
| Tracked pointers, wrist panels and XR surfaces | `DreamGUIXR` |
| Niagara particle visuals | `DreamGUINiagara` |
| Standalone tweens | `DreamTween` |
| Lines, rings, effects, render-target helpers | `DreamGUIExtensions` |

```cpp
// MyGame.Build.cs
PublicDependencyModuleNames.AddRange(new string[] { "DreamGUI", "DreamGUIInput", "DreamGUIControls" });
```

Assets saved in 1.0.0 keep their class names. Before opening assets saved under older names, follow
[Migration](../guides/migration.md) to apply the temporary redirects and resave them.

## Where .dui files live

Under a source folder: the project's (`<Project>/DreamSource/UI/` by default) or an enabled plugin's
(`<Plugin>/DreamSource/UI/`). **Not under `Content/`** — a `.dui` is source, not an asset: under `Content/` the cooker
walks it, the Content Browser shows a file it cannot open, and a plugin shipping widget classes would have to ship its
sources inside its cooked content to have them found.

`DreamSource/` is where every Dream plugin keeps its text sources, one folder per language (`DreamSource/UI/`,
`DreamSource/FX/`, `DreamSource/Shader/`, …), so they are managed together instead of as separate folders at the
project root.

### Choosing the project's folder

*Project Settings ▸ Dream Source ▸ UI ▸ Source Directory* sets the project's folder, relative to the project directory.
It is saved in `Config/DefaultDreamSource.ini`, which the VS Code extension reads too:

```ini
[/Script/DreamGUI.DreamUISourceSettings]
SourceDirectory=(Path="DreamSource/UI")
```

An absolute or empty value reads as the default. A plugin's folder is not configurable: it is always
`<Plugin>/DreamSource/UI/`.

### The old DUI/ folder

Before this layout, sources lived in `<Project>/DUI/` and `<Plugin>/DUI/`. Those folders are deprecated but still
read, with no end date:

| `DreamSource/UI/` | `DUI/` | What is read | What you are told |
| --- | --- | --- | --- |
| exists | — | `DreamSource/UI/` | nothing |
| exists | exists | `DreamSource/UI/` | `DUI/` is ignored: merge what it still holds, then delete it |
| — | exists | `DUI/` | `DUI/` is deprecated: move it to `DreamSource/UI/` |
| — | — | nothing yet | nothing; a folder the editor creates (a new file, *Open DreamUI Workspace*) is `DreamSource/UI/` |

The notice goes to the Output Log once per session. In the editor it is also a notification with three buttons:
**Migrate** moves `DUI/` to the configured folder (it refuses when that folder already exists), **Don't show again**
stops the notification on this machine (the log line stays), and **Later**. A plugin still on `<Plugin>/DUI/` is only
logged. Moving the folder changes no file and no asset: paths are stored relative to the folder (below), so they
resolve the same from the new one.

A path to another file — in a Blueprint's Source File, or after `use` — is written one of three ways:

| Spelling | Means |
| --- | --- |
| `Panels/Settings.dui` | Relative to a source folder: the project's first, then each plugin's, the first that has the file |
| `Plugin.MyPlugin:Panels/Settings.dui` | That plugin's source folder |
| `D:/Work/Proj/DreamSource/UI/Panels/Settings.dui` | Absolute, used as written |

A bare relative path means "whichever root has it" — convenient, and ambiguous the moment two roots hold the same
relative path, which is why the plugin-qualified spelling exists. When you pick a file in the designer, the absolute
path the picker hands back is turned into a portable one: relative under the project's root, `Plugin.X:…` under a
plugin's, and absolute only when the file is under no root at all (refusing it would be a picker that silently
discards your choice).

```dui
use "Settings/SettingsLibrary.dui"
use "Plugin.MyPlugin:Panels/Row.dui" as Row
use /Game/UI/WBP_Slider as Slider

VerticalBox Root {
    Spacing = 12
    Row Audio { Label = "Audio" }
    Slider Volume
}
```

## What the editor writes

| File | What it is |
| --- | --- |
| `Intermediate/DreamSource/ui.db` | A SQLite database for editors that are not Unreal's: the `symbols` table (every tag, property, enum, event and view model the compiler knows — rewritten on start and on `DreamUI.ExportSymbols`, only the rows that changed) and the `diagnostics` table (each `.dui` compiled this session and its problems). The VS Code extension completes and reports from it. Only written when the project has a source folder. |
| `Intermediate/DreamSource/UI/Bridge/` | The drop folder the VS Code extension talks to the running editor through (see [VS Code extension](../tools/vscode.md)). |
| `<source folder>/DreamUI.code-workspace` | Rewritten from the current source folders, and opened, by *Tools ▸ Open DreamUI Workspace (VSCode)*. |

Everything under `Intermediate/DreamSource/` rebuilds by itself and stays out of version control. It replaces the
`DUI/.dui-symbols.json`, `DUI/.dui-diagnostics.json` and `Saved/DreamGUI/Bridge/` of earlier versions; Migrate deletes
the two json files, and otherwise they are no longer written or read by this plugin.

A project using DreamGUI looks roughly like this:

```text
MyProject/
  Config/
    DefaultDreamGUI.ini
    DefaultDreamSource.ini
    DefaultEngine.ini
  Content/
    UI/
      WBP_HelloDreamGUI.uasset
  DreamSource/
    UI/
      HelloDreamGUI.dui
      DreamUI.code-workspace
  Intermediate/
    DreamSource/
      ui.db
  Plugins/
    DreamGUI/
```

The project's `Config/DefaultDreamGUI.ini` holds the values of *Project Settings ▸ Plugins ▸ Dream GUI* (see
[Installation](installation.md)).

## What is in the plugin folder

```text
DreamGUI/
  Config/
    Game.ini
    FilterPlugin.ini
  Content/
  DreamSource/
    Shader/
    FX/
    UI/
  Docs/
  Images/
  Resources/
  Shaders/
  Source/
  ThirdParty/
  Tools/
  DreamGUI.uplugin
  CHANGELOG.md
  LICENSE
  README.md
  README.zh-CN.md
```

### Config

Since 1.0.0 the plugin ships no CoreRedirects; how an asset saved under an old name is resaved once is in
[Upgrading](../guides/upgrading.md#from-21-to-100).

- **`Game.ini`** — puts `/DreamGUI` into `DirectoriesToAlwaysCook`. The assets the plugin reaches for by itself (the
  default material, font, sprite presets, ...) are soft pointers on a native CDO and create no asset dependency; without
  this line, a cook driven by an explicit package list ships none of them and the whole UI draws blank. The file has to
  be called `Game.ini` to be layered into the Game branch.
- **`FilterPlugin.ini`** — BuildPlugin packages only `/Source`, `/Content`, `/Resources`, `/Shaders` and
  `/Binaries/ThirdParty` by default; this lists everything else that has to travel with the plugin: `Game.ini` above,
  the UI presets under `DreamSource/UI/Presets`, the definitions in `DreamSource/Shader` and `DreamSource/FX`,
  the README, the CHANGELOG, the documents and reference under
  `Docs/`, and msdfgen's source and licence.

### Content

The default fonts (`DefaultFont_DistanceField` with its `_Bold`, `_Italic`, `_BoldItalic` and `_CJK` faces, and
`DefaultFont_Bitmap`), the materials and material functions under `Materials/`, sprite and texture presets, the event
system actors under `Blueprints/`, the control Blueprints under `Controls/` (`BP_Button`, `BP_Toggle`, `BP_Dropdown`,
...), the input actions and mapping context under `EnhancedInput/` (`IA_*`, `IMC_DreamUIInputContext`), and
`Samples/HelloDreamGUI.dui`.

### DreamSource/Shader

The sources (`.dsm` / `.dsf`) of `Content/Materials`. The `.uasset` files are build output committed alongside them, so
**DreamGUI has no dependency on DreamShader**: without it the materials are ordinary `UMaterial` and
`UMaterialFunction` assets. DreamShader is only needed to rebuild them from text.

Existing materials can still record a source path under `DShader/`. For source navigation after
the move, use a DreamShader build that [resolves moved plugin sources](https://github.com/TypeDreamMoon/DreamShader/pull/114).
To check an installation, open the sources of `DreamUI_HoloFoil` and `MF_DreamUI_Shade` before
rebuilding any assets. Both should open under `DreamSource/Shader/` with no old folder present.
Rebuilding first can replace the original path stamp and hide a migration problem.

### DreamSource/FX

DreamFX reads the packaged Niagara definitions here. For example, opening the source of the
shipped `NS_DreamUI_FlyTo` system should lead to `DreamSource/FX/Niagara/NS_DreamUI_FlyTo.dfs`.

### Docs

Start at the [manual](../README.md). The [language reference](../language/index.md),
[migration guide](../guides/migration.md), [font packaging guide](../guides/fonts-and-packaging.md)
and [release notes](../changelog/1.1.0.md) live in their topic directories. The Chinese manual mirrors
those paths under `zh-CN/`. The [class reference](../Reference/index.md) comes from reflection. Regenerate
its English source with the editor commandlet.

```powershell
UnrealEditor-Cmd.exe "MyGame.uproject" -run=DreamGUIReferenceDocs -culture=en
```

### Resources

The plugin icon, the editor icons, and `UMGParity/`: one table per UMG class (58 of them), each member marked as here
under the same name and meaning, here under another name or on another type, or deliberately absent and why. The
automation suite holds the tables against UMG's own reflection, in both directions. See
[How it differs from UMG](about.md) and [UMG parity](../controls/umg-parity.md).

### Shaders, Source, ThirdParty

`Shaders/Private` holds the renderer's `.usf` / `.ush`; `Source/` the ten modules above; `ThirdParty/` the msdfgen
submodule and the committed single-file copy (see [Installation](installation.md)).

### Tools

| Folder | What it is |
| --- | --- |
| `Tools/Tests` | The test runner `Invoke-DreamGUITests.ps1`, its presets, the static checks, the result digest (see [Tests](../tools/tests.md)) |
| `Tools/TestHost` | A minimal host project that exists only to build the plugin and run its tests, and the packaged text smoke test |
| `Tools/Bench` | The two benchmarks the performance work was measured with: a screen of 5000 buttons and a level of 2688 world-space panels (see [Benchmarks](../tools/bench.md)) |
| `Tools/Fonts` | `make_default_fonts.py`, which builds the default font |
| `Tools/TextParity` | DreamGUI, Slate and Chrome on one text corpus |
| `Tools/ModuleSplit` | The scripts a runtime module is split off the core with |
| `Tools/UpdateMsdfgen.ps1` | Regenerates the single-file msdfgen copy from the submodule |
| `Tools/Get-DreamGUIEnvironment.ps1` | Prints the plugin, engine and system facts a bug report needs, without starting the engine |

## Log categories

| Category | Used by |
| --- | --- |
| `DreamGUI` | The core and the runtime modules above it (Input, Controls, Extensions, Samples); part of the editor uses it too |
| `LogDreamGUIRenderer` | `DreamGUIRenderer`. It sits below the core and cannot use the core's category, so it has its own |
| `DreamTween` | `DreamTween` |
| `DreamGUIEditor` | The designer and the asset tools |
| `DreamGUIK2Nodes` | The Blueprint nodes |
| `LogDreamGUIReferenceDocs` | The commandlet that prints the reference |

The stat groups are `stat DreamGUI` (declared in the renderer, so the renderer and every module above it count into the
same group) and `stat DreamTween`.
