---
title: Overview
description: DreamGUI is a 3D UI plugin for Unreal Engine 5.8 — widgets are UObjects with a rect, a pivot and anchors in a tree, batched by a canvas, on the screen or standing in the level.
---

DreamGUI is a UI system for Unreal Engine 5.8. A widget here is a `UObject` with a rect, a pivot and anchors,
arranged into a tree; a canvas (`UDreamCanvas`) batches the whole tree into as few draw calls as it can. That is
Unity's uGUI shape rather than Slate's.

The shape buys three things UMG cannot do as directly:

- **UI in the world.** A canvas can render in screen space or sit on a surface in the level, at any angle, lit or
  unlit, with correct hit testing either way.
- **A tree that is a class.** A UI tree is authored in a widget Blueprint (`UDreamWidgetBlueprint`) and reused by
  subclassing and by nesting one widget class inside another tree — the way UMG's widget Blueprints work. The tree can
  also be written as text: a `.dui` file is the source of a widget Blueprint, and the designer writes its edits back
  into it.
- **Per-widget perspective.** A widget can establish a perspective its subtree is foreshortened into, the way CSS
  `perspective` works.

It costs you Slate's ecosystem: none of UMG's widgets, styles or bindings apply. DreamGUI has a control library of its
own whose names deliberately follow UMG's, and where a name could not be kept the reason is written down (see
[How it differs from UMG and from upstream](getting-started/about.md)).

| | |
| --- | --- |
| Plugin version | `1.1.0` · [Release notes](changelog/1.1.0.md) · [Upgrade from 1.0.0](guides/upgrading.md) |
| Engine | Unreal Engine `5.8`, from source or the Epic Games Launcher. See [Engine versions](guides/platforms.md#engine-versions) for earlier compile checks. |
| Platform | Win64 for automation and release checks. See [Platforms](guides/platforms.md) for previous Android handset and Quest 3 tests. |
| Runtime modules | `DreamGUIRenderer`, `DreamGUI`, `DreamGUIInput`, `DreamGUIControls`, `DreamGUIExtensions` and `DreamGUISamples` load at `PostConfigInit`. `DreamTween`, `DreamGUIXR` and `DreamGUINiagara` load at `Default`. |
| `UncookedOnly` modules | `DreamGUIEditor` and `DreamGUIK2Nodes` load at `PreDefault`. `DreamGUIPsd` and `DreamGUINiagaraEditor` load at `Default`. |
| Editor module | `DreamGUITests` loads at `PostEngineInit`. |
| Plugin dependencies | The descriptor enables `EnhancedInput`, `Niagara` and `SQLiteCore`. `DreamLoc` is optional. |
| Source files | `.dui`, under a project's or a plugin's `DreamSource/UI/` folder (an older project's `DUI/` is still read) |
| Project settings | *Project Settings ▸ Plugins ▸ Dream GUI* and *Project Settings ▸ Plugins ▸ DreamUI* |
| License | MIT |
| Origin | A fork of [LGUI / LexUI](https://github.com/liufei2008/LGUI) by Lex Liu — not a drop-in replacement for it |

## At a glance

```dui
class /Game/UI/WBP_Hello

Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)
    + Overlay {}

    Text Greeting {
        AnchorData.SizeDelta = (600, 60)
        Text     = "Hello, DreamGUI"
        FontSize = 32
        HAlign   = Center
        @slot HorizontalAlignment = Center
        @slot VerticalAlignment   = Center
    }
}
```

`Root` is anchored to all four corners with no inset, so it fills whatever it is added to; `+ Overlay` makes it stack
its children; `Greeting` is a 600 × 60 text, and its two `@slot` lines are what it asks of the Overlay above it:
centred both ways. Point a widget Blueprint's *Source File* at this file and compile, and it is a class you can add to
the viewport or drag into a level — step by step in [Your first screen](getting-started/first-screen.md).

## Where to start

  - [Getting started](getting-started/installation.md) — Install, your first screen, where things live in a project, the everyday authoring loop.
  - [Concepts](concepts/widgets.md) — Widgets, canvases, world space, widget Blueprints, layout, text, rendering, input, animation.
  - [The .dui language](language/overview.md) — Nodes and values, slots and components, styles, use, components, view models, bindings, if and for, rows, timelines, write-back.
  - [Controls](controls/index.md) — Buttons, toggles, sliders, lists, dialogs, tab views... plus style sheets and the member-by-member UMG comparison.
  - [Spatial UI](guides/spatial-interaction.md) — Attach interactive zones to an object and edit them in [3D Designer](tools/spatial-designer.md).
  - [DreamGUI Profiler](tools/profiler-panel.md) — Record an interaction and inspect individual frames.
  - [Visual states](language/visual-states.md) and [Motion](concepts/motion.md) let a component respond to data and move between layouts.
  - [Component Studio](tools/component-studio.md) previews and compares two instances. [Runtime Inspector](tools/runtime-inspector.md) follows live input and binding updates.
  - [XR panels](guides/xr-panels.md) — Mount a panel on a wrist or in space and interact by ray, touch or gaze.
  - [Smart World](guides/smart-world.md) adapts large sets of markers to distance and interaction.
  - [Design import](tools/design-import.md) brings in Figma and PSD sources. [Multilingual text](guides/text-production.md) checks labels and prepares glyph packs.
  - [Tools](tools/designer.md) — The designer, the VS Code extension, debugging commands, the test suite, benchmarks, scripting, AI agents and the DreamMCP endpoint.
  - [Migration](guides/migration.md) covers legacy assets. [Upgrading](guides/upgrading.md) covers changes since 1.0.0 and the older development builds.
  - [Networking and multiplayer](guides/networking.md) — UI only where a local player sees it: dedicated and listen servers, the play-in-editor net modes, the warning a server world gives.
  - [Packaging and platforms](guides/fonts-and-packaging.md) — Shipping fonts, colour emoji and ICU data with a game; which platforms have actually run.
  - [Importing layered documents](guides/layered-document-import.md) — A .psd or .psb as a DreamUI widget: what each layer becomes, naming conventions, fonts, importing again.
  - [Common pitfalls](guides/pitfalls.md) — Things that look like bugs and are not: tweens on one property, angle conventions, raycast targets, style overrides, fonts, effects inside groups, and where UMG's names differ.
  - [Property meta tags](guides/property-meta.md) — The `DreamGUI_` tags that place a property in the details panels, hide it or pick its control; how an extension's classes use them.
  - [Diagnostics](diagnostics/index.md) — Every .dui diagnostic is a DUInnnn code, in eight families by stage.
  - [API reference](Reference/index.md) — Per-class property and function reference printed from reflection, each page ending with its UMG comparison.
  - [Changelog](changelog/index.md) — What changed in each version.
