---
title: "Installing the plugin and configuring your project"
description: "This page explains how to install DreamGUI 1.1.0 into a UE 5.8 project: check requirements, clone and build, confirm the installation, and cover module dependencies and the first round of project setup after installing."
---

DreamGUI is a project plugin for UE 5.8 and installs like any source plugin: put the repository into the project's `Plugins/`, regenerate project files and compile the editor target. This page covers the decisions and checks to make before and after installing; for the settings page after installation see [Project Settings and default assets](settings.md).

<a id="requirements"></a>

## Check versions and boundaries first

| Item | Value |
| --- | --- |
| Plugin version | `1.1.0` (`Version` is `110` and `VersionName` is `1.1.0` in the descriptor) |
| Engine | Unreal Engine `5.8`; source builds and Epic Games Launcher installations both work |
| Release and verification target | Win64 |
| Plugin dependencies | The descriptor enables `EnhancedInput`, `Niagara`, `SQLiteCore`; `DreamLoc` is declared as an optional dependency |
| Platform declarations | The descriptor's `SupportedTargetPlatforms` and each module's `PlatformAllowList` list Win64, Mac, Linux, IOS, Android |
| License | MIT, forked from Lex Liu's LGUI / LexUI |

A few limits worth knowing before installing:

- **Only public engine headers are needed.** The plugin does not include engine private headers, so a source-built engine is not required; a Launcher installation compiles directly. The static check `engine-private-path` blocks any include pointing at `Runtime/Renderer/Private` or `Internal` paths.
- **Bundled assets are saved by 5.8.** Even though `DreamGUIEngineCompat.h` handles API differences in older engines, the plugin's bundled assets still require 5.8 or newer and cannot be opened in an older engine.
- **The descriptor does not set `EngineVersion`.** Version compatibility is handled by `DreamGUIEngineCompat.h`, so do not expect the descriptor to catch an engine version mismatch for you.
- **Mac, Linux and iOS have never been compiled or run; Android arm64 only had a smoke test on one handset and Quest 3 on UE 5.8.4 Development, with Shipping and full automation unverified.** Consoles are not in any module's allow list, and dedicated servers have not been built either. For the full scope see [Platforms and known limits](../troubleshooting/platforms.md).

<a id="bundled-msdfgen"></a>

## Bundled msdfgen

Glyph rasterization uses msdfgen to generate multi-channel distance fields from outlines. Upstream does not provide a single-file release; the Launcher engine's `Engine/Source/ThirdParty/msdfgen/` only has an `msdfgen.tps`. DreamGUI has already committed the generated pair `msdfgen.h` / `msdfgen.cpp` under `ThirdParty/msdfgen-single-file/`, so:

- a normal `git clone` or a GitHub zip download compiles directly, with no submodule initialization and no Python required at build time;
- this copy lives in the `DreamMsdfgen` namespace to avoid symbol conflicts with the one bundled with SlateCore;
- the `ThirdParty/msdfgen` submodule is only used by `Tools/UpdateMsdfgen.ps1` to regenerate the single-file pair and does not participate in normal compilation; `Tools/UpdateMsdfgen.ps1 -Check` returns 1 when the two disagree.

If compilation reports missing msdfgen symbols, first confirm the repository you have actually contains those two files in `ThirdParty/msdfgen-single-file/`, rather than an old copy that only references the submodule.

<a id="install"></a>

## Install the plugin into your project

In the directory containing the `.uproject`, run:

```bash
git clone --branch v1.1.0 https://github.com/TypeDreamMoon/DreamGUI.git Plugins/DreamGUI
```

This command checks out the official release tag. To follow `main` development, drop `--branch v1.1.0`. If the project already has the plugin installed, save local changes before updating in place; to upgrade from 1.0.0, follow [Upgrade and migration](../upgrade/migration.md).

After installing, regenerate project files and compile the editor target. DreamGUI's source and assets build with the project, like any other source plugin in the project.

<a id="no-core-redirects"></a>

### No CoreRedirects after installation

DreamGUI does not bundle a redirect table. Assets saved by LGUI, LexUI or pre-1.0.0 development builds need 2.1.0's `[CoreRedirects]` temporarily placed in the project's `Config/DefaultEngine.ini`; open and re-save the assets once, then remove it. For the steps see [Upgrade and migration](../upgrade/migration.md).

<a id="verify-installation"></a>

## Confirm the installation

After starting the editor, check three places:

1. **Content Browser's Add menu** (or right-click in empty space): the top group contains **DreamGUI Widget**; the **DreamGUI** submenu below is split into Basic, Fonts, Graphics and Rich Text sections.
2. **Project Settings ▸ Plugins**: you can see the three pages **Dream GUI**, **DreamUI** and **DreamGUI Editor**; under Project Settings there is also **Dream Source ▸ UI**.
3. **Level editor's Tools menu**: there are **Open DreamUI Workspace (VSCode)** and **Rebuild DUI**.

If none of the three appear, check in order: whether DreamGUI is enabled in the `.uproject`'s `Plugins` section, whether the editor target actually compiled, and whether a plugin module failed to load in the startup log. If you only compiled the game target and not the editor target, none of these entry points will appear in the editor.

<a id="modules"></a>

## Module layout and loading stages

The descriptor declares 14 modules: 9 runtime modules, 4 UncookedOnly modules and 1 Editor module.

| Type | Modules | Loading stage |
| --- | --- | --- |
| Runtime | `DreamGUIRenderer`, `DreamGUI`, `DreamGUIInput`, `DreamGUIControls`, `DreamGUIExtensions`, `DreamGUISamples` | `PostConfigInit` |
| Runtime | `DreamGUIXR`, `DreamTween`, `DreamGUINiagara` | `Default` |
| UncookedOnly | `DreamGUIEditor`, `DreamGUIK2Nodes` | `PreDefault` |
| UncookedOnly | `DreamGUIPsd`, `DreamGUINiagaraEditor` | `Default` |
| Editor | `DreamGUITests` | `PostEngineInit` |

Runtime modules are organized in layers; higher layers can reference lower ones, not the other way around (the static check `layering` verifies header includes):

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

`UncookedOnly` modules appear in every process that runs uncooked content, including `-game` launched from the editor and Standalone Game. Editor builds discard Blueprint-saved bytecode and reconstruct it from Blueprints when loading them, and widget Blueprint classes and the compiler are at that step; such processes outside the editor only start the compiler. If your project references DreamGUI types split across modules, add the corresponding modules to `Build.cs`:

| What you are using | Module to add |
| --- | --- |
| Rendering proxies for drawing and effects | `DreamGUIRenderer` |
| Widgets, visuals, canvas, `UDreamUIBPLibrary` | `DreamGUI` |
| Event system, raycasters, navigation, viewport client, `DreamUITextInputRouter` | `DreamGUIInput` |
| `Dream*` widgets and `UI*` behaviors | `DreamGUIControls` |
| Tracking pointers, wrist panels, XR surfaces | `DreamGUIXR` |
| Tween animation | `DreamTween` |
| Lines, rings, effects, render target helpers | `DreamGUIExtensions` |
| Niagara particle visual elements | `DreamGUINiagara` |

```cpp
// MyGame.Build.cs
PublicDependencyModuleNames.AddRange(new string[] { "DreamGUI", "DreamGUIInput", "DreamGUIControls" });
```

<a id="plugin-folder"></a>

## What is in the plugin

| Path | Contents |
| --- | --- |
| `Source/` | C++ source for the modules above |
| `Content/` | Default fonts and materials, widget preset Blueprints, EnhancedInput assets, sample `Samples/HelloDreamGUI.dui` |
| `DreamSource/UI/` | The plugin's own `.dui` source and UI presets |
| `DreamSource/Shader/`, `DreamSource/FX/` | Sources for materials and Niagara definitions (moved here in 1.1.0 from the old location; generated `.uasset` paths are unchanged) |
| `Config/` | `Game.ini` and `FilterPlugin.ini` |
| `Docs/` | The plugin's bundled English/Chinese manual; this site is a rewrite of it |
| `Resources/UMGParity/` | One member parity table per UMG class |
| `ThirdParty/` | Single-file msdfgen copy |
| `Tools/` | Scripts for tests, benchmarks, glyph generation, reference docs, etc. |

`Config/Game.ini` adds `/DreamGUI` to `DirectoriesToAlwaysCook`. Assets such as the default materials and default fonts hang off native CDO soft paths and create no asset dependency; in a cook driven by an explicit package list they would not be pulled in, and the whole UI would draw blank. This file must be named `Game.ini` to be merged into the Game branch. `Config/FilterPlugin.ini` is responsible for including `Game.ini`, `DreamSource/UI/Presets`, `DreamSource/Shader`, `DreamSource/FX`, docs and msdfgen when BuildPlugin packages the plugin. Do not rename or delete either config file.

Log categories written by the plugin at runtime:

| Log category | Used by |
| --- | --- |
| `DreamGUI` | Core and runtime modules such as Input, Controls, Extensions, Samples |
| `LogDreamGUIRenderer` | `DreamGUIRenderer` (sits below core, hence its own category) |
| `DreamTween` | `DreamTween` |
| `DreamGUIEditor` | Designer and asset tools |
| `DreamGUIK2Nodes` | Blueprint nodes |
| `LogDreamGUIReferenceDocs` | Reference documentation generation command |

Stat groups are `stat DreamGUI` and `stat DreamTween`. For logs and troubleshooting entry points see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md).

<a id="not-umg-not-lexui"></a>

## It is neither UMG nor a direct upgrade from LexUI

DreamGUI's relationship to UMG is "vocabulary reused, structure different": widget, panel and property names follow UMG's naming wherever possible, but the object model, layout and bindings are DreamGUI's own.

- Widgets are `UObject`s in a tree (`UDreamWidget`), not `SWidget`s, and have no corresponding Slate widget; visuals, layout containers, behaviors and input are all attached as components or subobjects.
- Layout is "box-first": you supply the rect and text aligns inside the box and can overflow; `AnchorData` positions with anchors and pivots rather than UMG's slot rules.
- Only widget Blueprints that inherit from `UDreamTextUserWidget` can build their hierarchy from `.dui`; UMG's `UWidgetBlueprint` cannot be converted directly to `.dui`. To put UMG in a DreamGUI screen, go through `UDreamNativeWidgetHost`, see [Embedding UMG in DreamGUI](../features/umg-interop.md).
- The member-by-member differences from UMG are written under the plugin's `Resources/UMGParity/` (58 class tables, members marked `adopt`, `map` or `reject` with reasons), and automated tests cross-check them bidirectionally against UMG reflection.

DreamGUI forked from Lex Liu's LGUI / LexUI and is not a direct replacement for it. The fork baseline is upstream `LexUI/5.7` at `765efeaf1` (2026-07-13), later rebased to `97d281376` (2026-07-21), with upstream fixes ported by hand afterwards. The two largest differences from upstream are layout and the designer: upstream's FlexBox and Grid layout families are removed entirely here, keeping only UMG-shaped panels; and the designer is largely rewritten. It also rebuilds box-first text controls (`Margin`, `LineHeightPercentage`, `WrapTextAt`, Best Fit), 3D render transforms and perspective, per-local-player input, and a render path that only visits changed widgets and patches in place; upstream's prefab asset model and `Apply` flow are removed, and the interface tree becomes a class. For licensing and credits see the repository's `LICENSE` and [Contributing](../contributing/index.md).

<a id="first-decisions"></a>

## First round of setup after installation

Installation only gets "the plugin compiles and the menus appear". To actually get a screen running, there are three things worth deciding in order:

1. **Settings pages and default assets.** The default font, default UI material, event system Actor, Tab navigation and input behavior are all read from [Project Settings and default assets](settings.md). New projects usually keep the defaults; projects using EnhancedInput need to change `EventSystemActorClass`.
2. **Source directory.** `.dui` is source, not an asset, and goes in `<Project>/DreamSource/UI/` by default, not `Content/`. Old projects' `DUI/` is still read, and when both exist only the new one is read. For details see [Source directories and legacy DUI folders](source-directory.md).
3. **Keyboard character input and input modes.** Two optional settings worth deciding early: non-US keyboards need to take over `GameViewportClient` to type correctly; to let DreamGUI receive input in the engine's UI-only input mode, you need to enable the Slate input source; DreamGUI's own UI-only input mode needs the plugin viewport client or the Slate input source. For the approach and failure surface see [Keyboard character input and input modes](keyboard-input.md).

Then you can follow [Creating your first text widget Blueprint](first-widget.md) to display a `.dui` on screen. If you only want to confirm the C++ module dependencies first, the `Build.cs` example is above.

<a id="installation-problems"></a>

## Common installation problems

| Symptom | Common cause and fix |
| --- | --- |
| msdfgen not found during compilation | The repository you have lacks `ThirdParty/msdfgen-single-file/`; make sure you are using a full clone or zip that contains that directory, not an old copy with only the submodule |
| No DreamGUI menus in the editor | The plugin is not enabled in the project, only the game target was built, or a plugin module failed to compile; check the `.uproject` and the build log |
| Opening the project says assets are from a newer version | You are using an engine older than 5.8; the bundled assets are saved by 5.8, so 5.8 or newer is required |
| UI is blank after packaging | The cook used an explicit package list and `DirectoriesToAlwaysCook` in `Config/Game.ini` did not take effect; do not rename or change the contents of `Game.ini` |
| Class names fail to resolve or assets lose references in old projects | Old class names need temporary redirects and re-saving, see [Upgrade and migration](../upgrade/migration.md) |
| Settings changes have no effect | The two runtime settings pages are read where they are used, so runtime changes take effect on the next frame; editor settings and the DreamMCP endpoint switch need an editor restart |
