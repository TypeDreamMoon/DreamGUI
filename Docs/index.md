---
title: "Overview"
description: "DreamGUI is a 3D UI plugin for Unreal Engine 5.8: widgets are UObjects arranged in a tree with a rect, pivot and anchors, batched by a canvas, and can be laid out on screen or stand in a level."
---

DreamGUI is the 3D UI system for Unreal Engine 5.8. It models the interface tree as a tree of `UObject`s: each widget has a rect, a pivot and anchors, and the whole tree is batch-drawn by a single canvas (`UDreamCanvas`). This is Unity uGUI's shape, not Slate's.

The same tree can be drawn on the screen or stand in a level, seen and clicked from any angle. A tree is a widget Blueprint (`UDreamWidgetBlueprint`), which can be subclassed and nested inside another tree; its hierarchy can also be written as a `.dui` text file and edited in the visual designer. The current version is 1.1.0.

Its relationship to UMG is "vocabulary reused, structure different": widget, panel and property names follow UMG's naming wherever possible, but the object model, layout and bindings are DreamGUI's own. Its relationship to LGUI / LexUI is a fork, not a direct replacement; for the differences and lineage see [How it differs from UMG and from upstream](index.md#umg-and-lexui).

<a id="at-a-glance"></a>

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

`Root` is anchored to all four corners with no inset, so it fills whatever it is added to; `+ Overlay` lays out its children on top of each other; `Greeting` is a 600 × 60 text, and the two `@slot` lines are the alignment it asks of the Overlay above it.

Point a widget Blueprint's *Source File* at this file and compile it, and it becomes a class you can add to the viewport or drag into a level. The full procedure is in [Creating your first text widget Blueprint](start/first-widget.md).

<a id="object-model"></a>

## Object model

A widget is not an `SWidget`, nor an Actor or an ActorComponent. `UDreamWidget` derives from `UObject`, has a rect, a pivot and anchors, and hangs in another `UDreamWidget` tree. Appearance, layout and behavior all hang off the widget as components or subobjects:

- `Visual`: what is drawn, such as text, images, rect blocks, grids;
- `LayoutContainer`: how it lays out its children, such as Canvas, Overlay, VerticalBox;
- `LayoutSelf`: how it is laid out inside its parent container;
- `PanelSlot`: the slot the parent panel stores for this child;
- `Components`: behavior attached to the widget, such as Canvas, input, animation, styles and interaction.

The canvas (`UDreamCanvas`) is itself a behavior component: it decides how the tree is drawn and whether it is drawn in screen space or world space. It offers four render modes: screen space overlay, world space (UE renderer), render target, and world space (DreamGUI's own renderer). The entry points for screen UI are `UDreamUIBPLibrary`'s `GetOrCreateScreenSpaceUIRoot` and `AddWidgetOfClassToViewport`; world UI is hosted by `ADreamWorldWidgetActor` / `UDreamWorldWidgetComponent`.

Layout is split into a measure phase and an arrange phase, submitting results as immutable layout fragments; layout containers are UMG-shaped panels rather than the FlexBox/Grid family of the Lex era. Text uses a box-first model: the author's rect comes first and the text is laid out into it, so text can overflow the box and additionally has `Margin`, `LineHeightPercentage`, `WrapTextAt` and Best Fit controls. These choices are expanded in [Widgets](index.md#object-model), [Canvas](features/rendering.md) and [Layout](authoring/layout.md).

<a id="umg-and-lexui"></a>

## Relationship to UMG and LexUI

DreamGUI follows UMG's widget names wherever possible, but it is not a wrapper or reskin of UMG: `UDreamWidget` is a `UObject`, with visuals, layout containers, slots and behaviors all attached to it; layout and text also use their own models. It keeps UMG-style widget Blueprints and some familiar names, and provides a host component for embedding UMG widgets in DreamGUI. For the exact boundaries see [Embedding UMG in DreamGUI](features/umg-interop.md) and [The DreamUI control library](authoring/controls.md).

DreamGUI is also forked from Lex Liu's LGUI / LexUI rather than being a direct replacement for it. It redoes layout, the designer and several runtime structures, so old LGUI / LexUI assets need to be handled according to [Upgrading old versions and assets, and migrating source directories](upgrade/migration.md); the project is released under the MIT license, and upstream attribution is kept in the repository's `LICENSE`.

<a id="authoring"></a>

## Text, the designer and Widget Blueprints

`.dui` is source, not an asset. By default, a project's source files live in `DreamSource/UI/`, and the plugin's source files live in `DreamSource/UI/` in the plugin directory; the old `DUI/` in existing projects is still read, and when both directories exist only the new one is read. For where source files live and how paths resolve, see [Project layout](start/source-directory.md).

Only widget Blueprints (or their C++ derivatives) that inherit from `UDreamTextUserWidget` can point `SourceFile` at a `.dui` in their class defaults. The compiler reads that path from the generated class's CDO and then builds the widget tree; if the file cannot be opened, fails to parse or fails to build a tree, it reports the corresponding `DUInnnn` diagnostic. A parse failure does not clear the existing hierarchy; until the next successful compile the designer still shows the previous version.

The designer and the text are two entry points to the same class. Property changes in the designer are written back to the corresponding lines in the `.dui`; write-back first rebuilds a reference tree from the current text, then compares values and structure, so lines that did not change are not touched. Not every edit can find a line in the text: visibility controlled by `if`, template rows and some bindings or routes are refused write-back, with the reason given. After the `.dui` is saved in an external editor, already-loaded classes recompile automatically; batch rebuild is available from the toolbar or the `DreamUICompileWidgets` command. For details see [Workflow](authoring/designer.md) and [Text write-back](authoring/designer.md).

`.dui` can express more than nodes and properties. `use` brings in another `.dui` component; `props` declares values exposed on the generated class; `events` and slots let a component be filled by a subtree; `rows` expands tabular data into a set of widgets; `if` / `else`, `for` and `each` express conditions and repetition; bindings (`<-`, `<->`) connect properties to expressions or fields, and `viewmodels` let several widgets share a data source; `visual states` describe state groups and transitions for things like focus and quality; `timeline` defines keyframe animation in the file. For the language entry point see [The .dui language](authoring/dui.md).

For a widget Blueprint already built by hand in the DreamGUI designer, **Convert to Text** (or the `DreamUIConvertBlueprints` command) can export its hierarchy, values, behaviors, panels, bindings, event routes and animations to `.dui`, keeping a pre-conversion backup. It works on DreamGUI's own `UDreamWidgetBlueprint`; conversion reports first wherever it cannot fully express something and continues only after confirmation. For the relation between text and class, conversion and loss checks see [The designer](authoring/designer.md).

<a id="capabilities"></a>

## Capabilities at a glance

The groups below follow "what a user wants to do" rather than source modules. Each entry points to the corresponding page.

<a id="controls-layout-and-styles"></a>

### Widgets, layout and styles

The control library has two layers: `Dream*` widgets are `UDreamUserWidget` subclasses that assemble their hierarchy in C++ and attach the `UI*` behaviors they need; `UI*` behaviors can also be attached to a plain widget on their own. Buttons, switches, radio buttons, key selectors, sliders, numeric boxes, progress bars, Throbbers, single-line/multi-line text input, rich text, lists, tile lists, trees, scroll boxes, scroll bars, Border, ExpandableArea, TabView, dialogs, menu anchors, dropdowns and radial menus are all found here. A widget's hierarchy is generated in code, so unlike UMG you cannot expand it in the editor and change the tree; appearance and behavior are reached through their own properties and styles.

Layout containers follow UMG's names, such as CanvasPanel, Overlay, VerticalBox, HorizontalBox, GridPanel, UniformGridPanel, WrapBox, SizeBox, ScaleBox, SafeZone, ScrollBox, WidgetSwitcher, Border and MenuAnchor. They are all components attached to a widget, and all panels share the same `UDreamPanelSlot`. Styles are centralized in `F*Style` structs and the `UDreamUIStyleSheet` data asset; `StyleSource` chooses the project style sheet or the widget's own inline style, and named variants switch appearance.

Where names line up with UMG, there is a table to check: `Resources/UMGParity` records for each UMG class which members are kept, mapped to another name or type, or deliberately rejected, with the reason in the table too. Entry points are [The DreamUI control library](authoring/controls.md), [Styles](authoring/styles.md), [UMG parity](authoring/styles.md) and [Layout](authoring/layout.md).

<a id="input-and-events"></a>

### Input, focus and events

The input system centers on `UDreamEventSystem`, which together with screen/world raycasters and input modules delivers pointer events to widgets. Each local player has its own pointer, focus and text input target, so a second player in split screen can operate independently too; mouse, touch and script pointers use different id ranges. C++ or Blueprint can set the input mode, show the mouse, lock the mouse, and query each player's controller at runtime.

Navigation, focus, modality and popups belong to the input layer. Tab navigation walks the hierarchy in order by default and supports arrow keys, Confirm/Back keys and gamepads; modality and popups constrain focus and restore it when closed; drag and drop, tooltips and action bars are handled by their own subsystems or components. Text input is a separate problem: DreamGUI's text boxes are not Slate widgets, so characters must be routed where they are needed via `UDreamGameViewportClient` or a custom `InputChar`; without that, a text box falls back to a key-to-character table that is only correct for US QWERTY and logs a warning. For finer configuration see [Input](features/input.md) and [Installation](start/install.md).

Event routes are written in `.dui` (`OnClicked -> HandleApply`) and resolved at compile time into `EventBindings` attached to the generated class; a missing handler or a mismatched signature reports DUI6004 and DUI6005 respectively. Property bindings use `<-` or `<->`, and how they are driven depends on their dependencies: when dependencies are complete and every hop supports FieldNotify, field changes are subscribed to; otherwise they are polled every frame. `viewmodels` declares shared view models; a `FieldNotify` C++ setter must broadcast changes for bindings to update. The related pages are [Events and bindings](authoring/bindings.md), [View models](authoring/bindings.md) and [Widget Blueprints](authoring/dui.md).

<a id="text-and-fonts"></a>

### Text, fonts and localization

Text is drawn by `UDreamText`. Its properties cover overflow policy, margin, line height, wrap width, wrapping, Best Fit minimum font size, glyph spacing, underline, strikethrough, rich text and language. Rich text supports bold, italic, underline, color, font size, colors and gradients, links, inline images, language switching and custom styles; filtered tags are displayed literally. `UDreamRichTextBlock` is a widget built on the same text capabilities.

Fonts are assets, not a direct reference to `UFont`. Distance field fonts are the default choice, alongside bitmap fonts and FreeType-rendered fonts; distance field fonts can use single-channel, multi-channel or MTSDF, and small text can be drawn from coverage glyphs with hinting and refined by the distance field. A font's fallback list, language preferences, and color emoji (CBDT/CBLC, sbix, COLRv0) affect the actual glyph selection; out-of-range and missing glyphs give warnings. ICU data is packaged with the game, and CJK, Thai, Lao, Khmer and Burmese use different ICU presets, otherwise line breaking and language switching degrade. The text production pipeline can prewarm known strings, measure text bounds within a screen, and pre-bake multilingual glyphs into `.dgp` glyph packs. Entry points are [Text](features/text.md), [Fonts and packaging](features/glyph-packs.md) and [Text production](features/glyph-packs.md).

<a id="animation-and-motion"></a>

### Animation, visual states and Motion

Animation has three paths. The simplest property tweens come from the standalone `DreamTween` module: `RenderOpacityTo`, `RenderOffsetTo`, `RenderScaleTo` and other functions operate on a widget's render transform without changing layout; each property has 28 named easings plus curve assets. Widget animation is carried by `UDreamWidgetAnimation`, which can be stored in an asset and edited with Sequencer, or compiled from a `timeline` block in `.dui`; the latter is owned by the file, and only `timeline Name external` hands it over to the asset and Sequencer. The runtime entry point is the `PlayAnimation` family of functions on `UDreamUserWidget`. Starting in 1.1.0, a new tween on the same object and property replaces the earlier one by default; call `SetReplacesEarlierTweens(false)` to keep them both.

`UDreamMotion` is aimed at transitions between interfaces: tracking layout changes by item identity, springs, staggered entrances, shared element projection and explicit reveals. Visual states combine independent state groups such as "Focus", "Equipped" and "Quality" at the component level; each group consists of states, transitions and triggers, can bind to FieldNotify properties or a view model, and smoothly transitions from the current state when a target state is set; the editor can preview the result and write the declarations back to `.dui`. The related pages are [Animation](features/animation.md), [Motion](features/animation.md), [Visual states](features/animation.md) and [Timelines](features/animation.md).

<a id="rendering-and-effects"></a>

### Rendering and effects

`DreamGUIRenderer` is the plugin's own renderer: it draws screen space canvases after the scene through a view extension, and provides the DreamGUI renderer backend for world space canvases; the other world space backend hands the canvas to the engine pipeline so it participates in lighting, post-processing and occlusion. The canvas only visits widgets that request changes, patches geometry in place when it changes, and passes material parameters through render thread proxies instead of creating material instances per draw call. Render target canvases are drawn with their own render commands; `OpenScreenBudgeted` spreads screen creation over multiple frames; the graphics pipeline can hand PSO precaching to the engine.

Effects cover 27 blend modes, layer groups (unified opacity, blend mode and masks), clip masks (rect, ellipse, polygon, star, ring and texture masks, including inversion and procedural patterns), multi-stop gradients, gradient text, layer styles (drop shadow, outer glow, inner shadow, stroke, etc.), background effects (glass, blur, pixelate, adjustment layers and stylize), grid modifiers, text on a path, Niagara particles and HDR output. Actual support depends on the render backend: the engine world space backend does not draw background effects, and some blend modes and groups degrade; custom materials only participate in DreamGUI's clipping, masking and fades if they go through `MF_DreamUI_Shade`. Entry points are [Rendering](features/rendering.md), [Blending and groups](features/rendering.md), [Clip masks](features/rendering.md), [Gradients](features/rendering.md), [Layer styles](features/rendering.md), [Background effects](features/rendering.md) and [Grid modifiers](features/rendering.md).

<a id="world-spatial-and-xr"></a>

### World space, spatial UI and XR

World space UI uses the same widget classes: drag one into a level to get an `ADreamWorldWidgetActor`, or add a `UDreamWorldWidgetComponent` to any Actor. The component can choose the render backend, design size, pixels-to-world size, pivot, sorting and trace channel; world space input is handled by the world raycaster, and usually needs no extra UI setup. A canvas can also serve only as a display target in the scene, with content supplied by a render target.

Spatial UI further binds interaction areas, labels and panels to Actors, Sockets, bones or mesh surfaces: spatial anchors align position and orientation to those targets; spatial interaction components generate clickable world panels for areas; spatial layout and callout solvers place labels or action points near a main panel; Smart World switches between interactive widgets, batched graphics and hardware instancing by distance to support large numbers of distant markers. Screen space markers are managed by `UDreamScreenWidgetComponent` and `UDreamScreenMarkerSubsystem`, supporting split screen and player views. The `DreamGUIXR` module provides panels, pointers and surface components: panels can hang on a wrist or in space, pointers support ray, hand and gaze, and surfaces support planes, cylinders, static meshes and volume layers. XR projects need to enable OpenXR, headset drivers and vendor plugins themselves; the plugin does not enable them automatically in desktop projects. Relevant entry points are [World space](spatial/world-space.md), [Spatial interaction](spatial/world-space.md), [Spatial layout](spatial/world-space.md), [Spatial callouts](spatial/world-space.md), [Smart World](spatial/world-space.md), [Screen markers](spatial/world-space.md), [XR panels](spatial/xr.md) and [XR input](spatial/xr.md).

<a id="editor-tools-and-automation"></a>

### Editor, automation and AI

The designer itself is the front end for `.dui`: rect picking, anchors and pivots, marquee selection, dragging to reparent, property write-back, event route generation and diagnostics all happen here; the `DreamUI Source` menu chooses source files, creates starter files, opens external editors and rebuilds. The compiler groups `.dui` diagnostics into families from `DUI1xxx` (lexing) to `DUI7xxx` (write-back) by stage, with `DUI8xxx` for non-compile diagnostics from layout/preview tools; for the full list see [Diagnostics](diagnostics/index.md).

The toolchain also includes Component Studio (preview two instances of the same component side by side, compare viewport, size, language, input device and sample data, step animations and compare screenshots), 3D Designer (place and align spatial interaction areas in a level), Profiler (record each frame's bindings, invalidations, batches and draw decisions, and export JSON), Runtime Inspector (trace from a real hit to the widget, event route and binding) and the DreamMCP endpoint. DreamMCP provides `check`, `compile`, `diagnostics`, `lookup`, `layout`, `preview`, `info` and other actions for external agents to inspect and compile `.dui`; for its local endpoint, authentication and startup see [DreamMCP](tools/mcp-scripting.md).

Engineering entry points also live in the plugin: `DreamUICompileWidgets` can create/recompile widget Blueprints from a manifest; `DreamUIConvertBlueprints` converts designer-built widget Blueprints to `.dui`; `DreamGUIReferenceDocs` generates `Docs/Reference` from reflection; `DreamGlyphBake` generates glyph packs; `DreamPsdImport` imports layered design files. Automated tests run by preset, Quick covers a minimum check count of 2986 and All is 3303 (the 1.1.0 floor), and before release there is also a packaged-game text smoke test. For the scripting interface, Python examples, AI assistance and the VS Code extension see [Scripting](tools/mcp-scripting.md), [AI assistance](tools/mcp-scripting.md), [VS Code](tools/mcp-scripting.md) and [Tests](tools/automation-tests.md).

Design import supports local Figma exports and layered PSD/PSB. On the Figma side you need DreamGUI's Figma selection export plugin to export a selection or component set as `.fig` (or a Figma REST selection result), then import through `DreamGUI Selection Export`; PSD/PSB layers, text, effects and naming conventions map automatically to `.dui`, textures and widget Blueprints, and re-import lets you preview conflicts and choose between keeping local changes and taking the design; the command line entry point is `DreamPsdImport`. For details see [Design import](tools/design-import.md) and [Layered document import](tools/design-import.md).

<a id="whats-new-in-1-1-0"></a>

## What changed in 1.1.0

1.1.0 was released on 2026-12-27. This release focuses on authoring, tools and spatial UI:

- **Authoring**: visual states, view model bindings and field-notify subscriptions; Component Studio; `.dui`'s `rows`, `@tag`, `@slot Size`, style combination and `+=`/`=` event routes; local Figma export and layered PSD/PSB import. Based on [the 1.1.0 release notes](changelog/release-1-1-0.md).
- **Spatial and XR**: spatial interaction areas, spatial anchors, layout and callout solvers, Smart World, screen space markers, XR panels/pointers/surfaces, and 3D Designer. See [Spatial interaction](spatial/world-space.md) and [XR panels](spatial/xr.md).
- **Motion, text and rendering**: Motion's relocateable springs, layout transitions by item identity and shared elements; per-language baked glyph packs, first-frame text drawing and incremental layout; rect instancing, 27 blend modes, masks and mask transitions, gradients and gradient text, layer styles, background effects, HDR, grid modifiers and Niagara visuals. See [Changelog](changelog/index.md) and [Rendering](features/rendering.md).
- **Tools and diagnostics**: Profiler, Runtime Inspector, DreamMCP, `DUI8001`–`DUI8010` layout diagnostics, `OpenScreenBudgeted` and PSO precaching. See [Tools](authoring/designer.md).
- **Upgrade highlights**: the default source directory becomes `DreamSource/UI/`; `Create Dream Widget Of Class` no longer appears in Blueprint menus or Python; a tween on the same property replaces the earlier tween by default; new text defaults to `bRaycastTarget = false`; outside clicks on menus pass through to the widget below by default. For the full migration steps see [Upgrading from 1.0.0](upgrade/migration.md).

<a id="versions-platforms-and-boundaries"></a>

## Versions, platforms and boundaries

DreamGUI 1.1.0 targets Unreal Engine 5.8, and works with both a source-built engine and an Epic Games Launcher installation. The release and verification target is Win64; the release passes BuildPlugin on Editor, Development and Shipping, and uses a packaged Development game for text smoke comparison. Mac, Linux and iOS have not been compiled or run; earlier builds had separate mobile and OpenXR smoke tests on Android arm64 and Quest 3, but those are not equivalent to full automation or Shipping verification; console platforms are not in any module's allow list, and dedicated servers have not been built either. For the full verification scope see [Platforms and status](troubleshooting/platforms.md).

Runtime modules are grouped into core, renderer, input, controls, extensions, samples, Tween, XR and Niagara; editor and importer code lives in `UncookedOnly` modules, and tests live in Editor modules. Project C++ only needs to add the modules for the types it actually uses; the Build.cs cross-reference table is in [Project layout](start/source-directory.md). Source files live in `DreamSource/UI/` by default, and the old `DUI/` is still read; the plugin's own `Game.ini` adds `/DreamGUI` to the directories that are always cooked, so default assets are not lost when cooking with an explicit package list.

Its boundaries are worth stating too: UMG widgets, styles and bindings cannot be reused as they are — DreamGUI has its own control library and a parity table using UMG names; LGUI / LexUI assets and class names need to be redirected and re-saved according to the migration guide; text input, Slate input sources, and UI being created only locally during multiplayer each have their own preconditions. Details on input modes and multiplayer are in [Input](features/input.md), [Installation](start/install.md) and [Networking and multiplayer](features/multiplayer.md) respectively.

<a id="project-facts"></a>

## Project facts

| | |
| --- | --- |
| Plugin version | `1.1.0` · [Release notes](changelog/release-1-1-0.md) · [Upgrade from 1.0.0](upgrade/migration.md) |
| Engine | Unreal Engine `5.8`, source-built or installed from the Epic Games Launcher |
| Platforms | Win64 for automation and release checks; Android handsets and Quest 3 have separate smoke test records, see [Platforms](troubleshooting/platforms.md) |
| Runtime modules | `DreamGUIRenderer`, `DreamGUI`, `DreamGUIInput`, `DreamGUIControls`, `DreamGUIExtensions`, `DreamGUISamples`, `DreamTween`, `DreamGUIXR`, `DreamGUINiagara` |
| `UncookedOnly` modules | `DreamGUIEditor`, `DreamGUIK2Nodes`, `DreamGUIPsd`, `DreamGUINiagaraEditor` |
| Editor module | `DreamGUITests` |
| Plugin dependencies | `EnhancedInput`, `Niagara`, `SQLiteCore`; `DreamLoc` optional |
| Source files | `.dui`, under the project's or plugin's `DreamSource/UI/` directory (the old `DUI/` is still read) |
| Project settings | *Project Settings ▸ Plugins ▸ Dream GUI*, *DreamUI*, *DreamGUI Editor* and *Dream Source ▸ UI* |
| License | MIT |
| Lineage | A fork of Lex Liu's [LGUI / LexUI](https://github.com/liufei2008/LGUI), not a direct replacement for it |

<a id="chapters"></a>

## Documentation map

The manual is organized into 9 chapters; the pages in each chapter can be read directly.

- **Getting started**: [Installing the plugin and configuring your project](start/install.md) · [Project Settings and default assets](start/settings.md) · [Source directories and legacy DUI folders](start/source-directory.md) · [Keyboard character input and input modes](start/keyboard-input.md) · [Creating your first text widget Blueprint](start/first-widget.md)
- **Authoring interfaces**: [Writing interfaces in .dui text](authoring/dui.md) · [The designer and text editing](authoring/designer.md) · [Layout containers, anchors and pivots](authoring/layout.md) · [The DreamUI control library](authoring/controls.md) · [Control styles and style sheets](authoring/styles.md) · [Event routes, bindings and viewmodels](authoring/bindings.md) · [Converting a designer-built widget Blueprint to .dui](authoring/convert-to-dui.md) · [The widget tree, parking and hosts](authoring/widget-tree.md) · [.dui cheat sheet](authoring/cheatsheet.md) · [Interface presets](authoring/presets.md) · [Building blocks](authoring/building-blocks.md) · [Starter screens](authoring/starter-screens.md)
- **Interaction, text and animation**: [Input, focus navigation, drag and drop and popups](features/input.md) · [Text layout, fonts and rich text](features/text.md) · [Glyph packs, font diagnostics and packaging](features/glyph-packs.md) · [Lyrics](features/lyrics.md) · [Animation: tweens, timelines, motion and visual states](features/animation.md) · [Rendering, blending, masks, gradients and effects](features/rendering.md) · [Custom meshes, sprites and atlases](features/sprites-and-meshes.md) · [Mask transitions](features/mask-transitions.md) · [Multiplayer and local UI](features/multiplayer.md) · [Embedding UMG in DreamGUI](features/umg-interop.md)
- **Spatial UI and XR**: [Spatial UI, world space and screen markers](spatial/world-space.md) · [XR panels, pointers and interaction](spatial/xr.md)
- **Editor tools and engineering**: [Using the editor debugging tools](tools/editor-debugging.md) · [DreamMCP, scripting and the VS Code workflow](tools/mcp-scripting.md) · [Importing Figma and PSD designs](tools/design-import.md) · [Running automated tests and pre-commit checks](tools/automation-tests.md) · [Property meta tags](tools/property-meta.md)
- **Limits and troubleshooting**: [Diagnostics, logs and troubleshooting entry points](troubleshooting/diagnostics.md) · [Packaging, platforms and known limits](troubleshooting/platforms.md)
- **Upgrading, migration and uninstall**: [Upgrading old versions and assets, and migrating source directories](upgrade/migration.md) · [Uninstalling, cleanup and leftovers](upgrade/uninstall.md)
- **Release history**: [What changed from 1.0.0 to 1.1.0](changelog/release-1-1-0.md) · [Full changelog](changelog/index.md)
- **Appendix**: [API reference](Reference/index.md) · [Diagnostic code index](diagnostics/index.md) · [Contributing](contributing/index.md)

`/docs` is the overview of this manual; `/docs/diagnostics` and `/docs/reference` are reference pages generated from code and reflection and update with the plugin; `/docs/changelog` keeps the full release history.
