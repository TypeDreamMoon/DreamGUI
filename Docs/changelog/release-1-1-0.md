---
title: "What changed from 1.0.0 to 1.1.0"
description: "DreamGUI 1.1.0's new capabilities, behaviour changes, upgrade impact, fixes and validation scope compared with 1.0.0, organized by area and pointing to the matching feature, migration and reference pages."
---

DreamGUI **1.1.0 was released on December 27, 2026, for Unreal Engine 5.8**, and the integer version in the plugin descriptor rose from 100 to 110. 1.0.0 is the first public release; 2.0.0 and 2.1.0 are development builds before it. This page organizes the changes in 1.1.0 relative to 1.0.0 as "what the new version can do, what changed, what to check when upgrading"; for the item-by-item history and fixes the [changelog](index.md) is authoritative, and for upgrade steps see [Upgrading old versions and assets, and migrating source directories](../upgrade/migration.md).

<a id="release-overview"></a>

## Release overview

1.1.0 focuses on four areas:

- **Authoring and tools**: visual states, Component Studio, `viewmodels` and FieldNotify subscriptions, design import, Profiler and Runtime Inspector, layout and preview in DreamMCP.
- **Spatial and XR**: spatial interaction zones and 3D Designer, seven spatial layouts and a callout solver, Smart World and panel scheduling, screen-space markers, XR panels/pointers/surfaces.
- **Motion, text and rendering**: Motion springs and shared elements, per-language glyph packs, immediate glyph preview, rect instancing, 27 blend modes, masks, layer styles, backdrop effects, HDR and more.
- **Upgrade impact**: the source directory changed to `DreamSource/UI/`, `Create Dream Widget` replaces the old node, FieldNotify bindings subscribe to notifications, property tweens replace earlier ones by default, text does not receive pointer input by default, and outside clicks on menus pass through.

<a id="authoring-and-components"></a>

## Authoring screens and components

- **Visual states**: the same widget can combine independent state groups such as focus, equipped and quality; state groups can bind to viewmodels, can interrupt a running transition, and can be previewed in the designer and written back to `.dui`. For the data model, transition defaults (0.2 seconds, `OutCubic`) and runtime entry points, see [Animation: tweens, timelines, motion and visual states](../features/animation.md).
- **Component Studio**: runs two instances of the same component side by side, sets viewport size, DPI, language, input device, sample data and visual state for each side, steps animation, and compares screenshots against a baseline. For entry points and limits see [Using the editor debugging tools](../tools/editor-debugging.md).
- **Viewmodels and FieldNotify**: the `viewmodels` block formally enters the language; bindings driven entirely by FieldNotify variables subscribe to the fields they read, including members on C++ user widgets. When a list item changes, only its own row can update, and a recycled row sends events to the item it currently displays. For syntax see [Event routes, bindings and viewmodels](../authoring/bindings.md).
- **Language and styles**: `@tag` finds controls by tag; `@slot Size` sets both the lower and upper bounds of the desired size; struct values use named fields; styles stack left to right; event routes support `+=` (multicast) and `=` (unicast) in addition to `->`. See [Writing interfaces in .dui text](../authoring/dui.md) and [Control styles and style sheets](../authoring/styles.md).
- **Create Dream Widget**: the new node exposes properties that can be set at creation time, including `.dui` `props`; after adding the widget to the viewport or the player's screen, component functions can be called directly from the widget pin, and the compiler checks that the component still exists. For details on what replaces `Create Dream Widget Of Class`, see [Installing the plugin and configuring your project](../start/install.md) and the [upgrade section](../upgrade/migration.md).
- **Design import**: imports local Figma exports and layered PSD/PSB files, generating editable widget source files, textures and Blueprints; it can extract reusable Figma styles, map supported layer effects, and preview local modifications that will conflict before reimporting. See [Importing Figma and PSD designs](../tools/design-import.md).
- **Starter content**: four switchable UI presets, building-block modules for flat and tilted layouts, and complete starter screens ship in the plugin package; after the source directory migration the plugin package still carries four preset libraries.

<a id="spatial-and-xr"></a>

## Spatial UI and XR

- **Interaction zones and 3D Designer**: interaction zones can be placed on Actors, sockets, bones and mesh surfaces; 3D Designer moves, snaps and previews them in the level. See [Spatial UI, world space and screen markers](../spatial/world-space.md).
- **Layouts and callouts**: seven spatial layouts, plus a callout solver that keeps labels out of each other's way, groups them and draws leader lines on a shared canvas; the same location also supports rigid grid picking, camera-facing anchors, batch size guides and staggered ring menus. `ProjectWorldToAnchoredPosition` converts world points to canvas positions.
- **Screen-space markers**: `UDreamScreenWidgetComponent` and `ADreamScreenWidgetActor` project world markers onto the owning player's screen, with each player using their own viewport and camera in split screen; hosted markers share projection per player and support pooling, budgets, priorities and clustering.
- **Smart World and scheduling**: Smart World switches between interactive widgets, batched geometry and hardware instances while keeping marker IDs; WorldLOD selects full, reduced or dormant for an entire panel by distance, view angle and interaction state, plus tag clustering and a shared world-space ray index.
- **XR**: panels can be attached to the wrist or float/soft-follow; surfaces support planes, cylinders, static meshes and stereo layers with a planar fallback; controller Aim, fingertip contact and head gaze feed input, and each eye uses its own depth and viewport. See [XR panels, pointers and interaction](../spatial/xr.md).

<a id="motion-text-input"></a>

## Motion, text and input

- **Motion**: springs whose targets can change at runtime, layout transitions tracked by item identity, staggered entrances and shared elements after projection; offsets, rotations or whole poses can be tweened without changing widget layout. See [Animation: tweens, timelines, motion and visual states](../features/animation.md).
- **Glyph packs and typography**: bake and load `.dgp` glyph packs per language, warm known strings, measure text bounds for a whole screen; missing-glyph warnings give the code point and the font; vertical writing columns, ruby, inline live widgets and explicit character reveal are supported. See [Text layout, fonts and rich text](../features/text.md) and [Glyph packs, font diagnostics and packaging](../features/glyph-packs.md).
- **Input and widget events**: expandable areas and ring menus accept custom fonts; widgets expose native C++ events in addition to Blueprint events; `GetOnInputActivateEvent()` reports editing start and end, `UUIButton::GetClickEventData()` gives the pointer that triggered the click; drag visuals and tooltips can receive the manipulated object or source at creation time.
- **Navigation details**: action bar buttons execute the action they display; `TapNavigation` can schedule just one step, and repeats can follow game time; setting the indicator duration to 0 makes focus jump immediately; `bIgnoreMouseUntilItMoves` prevents a mouse resting in place from taking hover when a screen opens. For related defaults and entry points see [Input, focus navigation, drag and drop and popups](../features/input.md).

<a id="rendering-and-effects"></a>

## Rendering and effects

- **Batching and screen creation**: rect instancing batches compatible consecutive draws, including adjacent world-space canvases; a shared GPU clock drives rotation, scale, colour and pulse, and hit testing follows the pose. Large canvases use conservative bounds to narrow ray queries. `OpenScreenBudgeted` spreads screen loading and tree building across multiple frames and supports cancellation before handover; on supported RHI, DreamGUI submits graphics pipelines to the engine's PSO cache according to target format and sample count.
- **HDR and anti-aliasing**: HDR output composites UI in linear light against paper white before PQ or scRGB encoding; edge anti-aliasing smooths mesh contours on screen and in render targets, including rotated images, and can be overridden at project and per-visual level.
- **Masks and blending**: clip masks accept shapes, textures and procedural patterns, can be inverted, played in reverse, animate a subtree reveal, or clip a widget to the outline of a sibling below; 27 blend modes are available; `UDreamLayerGroup` composites a subtree with one opacity, mask and blend mode, and a retainer box's retained texture can also participate in blending.
- **Backdrop and layer styles**: adjustment layers, texture-driven blur, glass and stylized effects; rectangles merge smoothly by union, difference or intersection, and the resulting outline can feed glass or animate stylized parameters by name. Layer styles cover shadows, glows, strokes and overlays, and add pointer light, card tilt and holographic foil.
- **Meshes, particles and gradients**: mesh modifiers support fifteen warp styles, spring-driven deformation and text on path, and split character transforms, mesh deformation and subsequent effects into stages; Niagara visuals draw supported CPU particle emitters on DreamGUI canvases; rect blocks and borders support multi-stop gradients, and text and rectangles also support `reflected-gradient(…)`.

For defaults, limits and support scope of these capabilities see [Rendering, blending, masks, gradients and effects](../features/rendering.md) and the [API reference](../Reference/index.md).

<a id="designer-diagnostics-tools"></a>

## Designer, diagnostics and tools

- **Designer**: rotate widgets in the viewport; edit gradients, masks, glass, shadows and lights; register custom property handles through providers or `DreamGUI_Handle` metadata; scripts can read and set the design canvas size. The eyedropper samples colours, and project palettes and reusable presets can be saved; the Layer Style dialog previews edits, supports copy and paste, and writes a group of effect settings back to `.dui`.
- **Components and the Details panel**: **Add Component** filters components by the selected widget's capabilities; components the widget cannot use are hidden from the picker, and paste and drop are refused as well; the Details panel groups layer widgets, places properties by metadata, and previews blend modes on hover before committing.
- **Profiler and Runtime Inspector**: Profiler records a world's frame history, binding cost, dirty properties and batch decisions, can freeze on a slow frame and export JSON; Runtime Inspector traces a hit to the widget, event, focus, capture and source file.
- **DreamMCP and diagnostics**: DreamMCP can check, compile, lay out and preview `.dui`; `DUI8001`–`DUI8010` cover placement and readability, including labels across shape boundaries and on tilted panels. `DreamUICompileWidgets` builds manifests, `.skill/dui.ps1` checks a single file or a group of files, and authoring assistants ship with the plugin; `Tools/Get-DreamGUIEnvironment.ps1` collects the version and environment information needed for problem reports.
- **Platform notes**: the docs add history for Win64 and Android arm64; compatibility headers isolate differences across old engine branches, and bundled assets are saved with UE 5.8. For diagnostics codes and logs see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md); for tool entry points see [Using the editor debugging tools](../tools/editor-debugging.md) and [DreamMCP, scripting and the VS Code workflow](../tools/mcp-scripting.md).

<a id="behavior-changes-and-upgrade-impact"></a>

## Behaviour changes and upgrade impact

<a id="source-directory-and-artifacts"></a>

### Source directory, symbols and generated artifacts

- The default source directory is now `DreamSource/UI/`. Projects with only `DUI/` can still be used; when both exist, `DreamSource/UI/` is read. Shader and Niagara definitions move to `DreamSource/Shader/` and `DreamSource/FX/`, while generated asset paths stay the same. For details see [Source directories and legacy DUI folders](../start/source-directory.md).
- When source files have not changed, `.dui`-backed widget Blueprints can load their saved hierarchy; editor symbols and diagnostics move to `Intermediate/DreamSource/ui.db`, the bridge directory moves to `Intermediate/DreamSource/UI/Bridge/`, and the old `DUI/.dui-symbols.json`, `DUI/.dui-diagnostics.json` and `Saved/DreamGUI/Bridge/` are no longer written or read.

<a id="bindings-controls-input"></a>

### Bindings, controls and player input

- After recompiling, bindings driven entirely by FieldNotify variables subscribe to changes; C++ setters must broadcast (`DREAM_VM_SET` / `BroadcastFieldValueChanged`). Use `DreamUI.Binding.Dump` to see how each binding is driven, and `DreamUI.Binding.ForcePoll 1` to restore polling for comparison.
- **Create Dream Widget** replaces **Create Dream Widget Of Class** in the Blueprint menu; existing graphs still compile, and Python scripts replace `create_dream_widget_of_class` with `add_widget_of_class_to_viewport` or similar calls, or expose their own from C++. Palette category names are read from `DreamUIPaletteCategory`, while registry keys stay the same; **Add Component** refuses components a widget cannot use, and project rules are registered with `FDreamUIComponentSupport`.
- Multi-select lists, tiles and trees: a normal click selects one row, Ctrl/Cmd toggles, Shift selects a range; finger dragging scrolls the list by default (`FingerDrag = PickUpRow` drags rows instead). Outside clicks on menus and dropdowns pass through to widgets below, and `bMenusConsumeOutsideClick` can consume them again; popups opened from a world panel stay on the panel.
- Each local player's screen uses its portion of the split-screen viewport; new text is not a pointer target by default (`bRaycastTarget = true` to receive pointer input); arrow keys step the focused spin box; rich-text links take part in keyboard and gamepad navigation; action bindings on action triggers take effect immediately; touch sliders change value only after dragging along the track; presses on disabled widgets reach the parent; touch skips tooltips, while mouse hover can show tooltips for disabled widgets; ring menu sector templates now centre on the sector content.

<a id="tween-gradients-and-text"></a>

### Tween, gradients and text

- Property tweens replace earlier tweens on the same property by default; call `SetReplacesEarlierTweens(false)` when they need to coexist, and `UDreamTweenerSequence` keeps its own timing; card tilt combines with author-set transforms; `.dui` timelines can key `RenderOpacity`.
- Rect gradient colour stops are now expressed with `BodyGradient` / `BorderGradient`; the old two-colour setters are deprecated but still work; radial gradient ellipses rotate with `Angle`; the gradient inspector shows type, stops and presets together.
- `.dui` bindings can now compare and concatenate strings. For the first paint of text see Immediate Glyph Preview in the next section.

<a id="performance-and-editor-workflow"></a>

### Performance and editor workflow

- Large screens use indexes for registration, selection, layout requests and pending starts; loaded settings assets are reused; the editor's hit index reads individual visual slots and preserves hit order.
- Virtual lists keep valid bindings while the visible window does not move; fixed-size recycling views skip intermediate items that were never visible on large jumps (`DreamGUI.Scroll.SkipUnseenLines 0` keeps per-row callbacks, and looping views still visit every row). Number changes can reuse single-row layout and cursor position, but the shaper still processes the whole string; advance, offset, font override or atlas state changes trigger a relayout.
- Rect tint updates are separated from shape updates; shape records within the same world share uploads, unclipped canvases share an empty texture, and stable world root movement preserves draw calls. Android has its own `AndroidAsyncGlyphSyncBudgetPerFrame` to control the full outline field sync budget (default 0).
- The Content Browser Add menu shows DreamGUI Widget at the top level; the designer groups the palette by purpose, puts layout settings before appearance settings, and Tab switches handle sets; `DUI4005` gives the correct alignment name. Small widgets can use the root size as the design canvas; automatic compile errors open in the Compiler Results panel; selection can pass through inactive full-screen effects; post-process overrides on sampled isolation groups and material overrides that bypass `MF_DreamUI_Shade` produce warnings.

<a id="fixed-and-packaging"></a>

## Fixes and packaging

**Text, rendering and packaging**: visible text lays glyphs immediately on its first pass (`Immediate Glyph Preview` is on by default), while the background refines the same atlas cell; `AsyncGlyphSyncBudgetMs` limits synchronous outline work when new glyphs arrive in bursts. Shadows sit below the entire text run; font diagnostics report overlapping contours that can cause glyph seams. Requested render targets are cleared once they vanish from the last primitive, while manual targets keep the previous image until requested again; Component Studio can redraw consecutive state changes and manual steps within the same editor frame. Packaged games retain default sprite assets across GC and can recover when an atlas page or material fallback is missing; the plugin package still carries four UI preset libraries after the source directory migration; Profiler header dependencies are complete, and game targets are no longer affected by include order.

**Lifecycle, input and layout**: screen markers hand compatible targets to viewmodels before bindings run; split-screen widgets and popups resolve their owning player correctly. Widgets that change size keep their size; scroll boxes recalculate range after layout or viewport changes and measure wrapping children on the cross axis; expandable areas report height during animation. Disabling tick in `NativeOnDisable` removes pending access; changing parent releases a held press; widgets moved to a live parent during destruction can register and work there. Edit menus respond to pointer input; buttons show the focus ring; scrolling on a drop target no longer loses rows; reopening a fading-out menu cleanly replays its entrance animation. Abstract widget classes fail creation with a diagnostic; registering UI in a dedicated server world only warns once.

**Designer, compiler and tools**: designer drag and 3D transform gizmos still respond when Slate is throttling; undo restores geometry, Zoom to Fit boxes the selection, and palette drag and drop lands under the pointer. Widget Blueprints show their screen in thumbnails; clipboard commands act on the designer selection; Details shows authored events and missing properties; saved wireframe thumbnails still wait for the next change and save to update. `.dui` bindings can compare and concatenate strings; library errors point to the imported file; rootless libraries pass validation; missing component packages no longer leave placeholders; write-back respects single-line blocks; builder errors no longer emit an extra `DUI6002`; previews refresh after source changes; `DUI8005` recognises small icons made of shapes; `CornerRadius` order matches the docs. Test runs and commandlets keep the editor's live diagnostics; deleting or renaming source files clears stale entries; the generated workspace recommends the current extension; test tools can detect the editor even when CIM is unavailable.

<a id="test-counts-and-benchmarks"></a>

## Test counts and performance data

`Tools/Tests/presets.json` in 1.1.0 sets the minimum test counts to **2986** for `Quick` and **3303** for `All`; below the floor the runner cannot judge the result. For test entry points and the 12 presets see [Running automated tests and pre-commit checks](../tools/automation-tests.md).

The release notes cite Gallery benchmark comparisons of two snapshots during 1.1.0 development (Windows, UE 5.8.4 Development, D3D12, 1920 × 1080, Core Ultra 7 270K Plus and RTX 4070 Ti SUPER, median of six paired runs):

| Scenario | Earlier snapshot | Later snapshot | Time reduction |
| --- | ---: | ---: | ---: |
| Creating a widget tree of 10,000 buttons | 487.630 ms | 210.341 ms | 56.9% |
| First verified draw submission (including creation) | 580.952 ms | 281.144 ms | 51.6% |
| P50 frame time updating 1,000 five-digit labels per frame | 11.207 ms | 8.759 ms | 21.8% |
| Reusing 32 rows for 100,000 items and rebinding | 2.107 ms | 1.540 ms | 26.9% |

These numbers come from the release notes' citation of the Gallery benchmark, not from measurements made again for this page; the same benchmark also recorded the 10,000-button idle test's P99 frame time rising from 2.397 ms to 2.529 ms, showing that not every metric improved. In another native list test, jumping to index 15,017 reduced row assignments from 15,012 to 12.

<a id="validation-scope"></a>

## Validation scope

The release and validation target for 1.1.0 is **Win64 on UE 5.8**; bundled assets are saved with UE 5.8, and compile records from older engine versions do not prove those assets load there. Win64 compiles Editor, Development and Shipping, and compares the packaged Development text smoke test with the same build on uncooked content; Mac, Linux and iOS have never been compiled or run; Android arm64 and Quest 3 only got Development smoke tests (Shipping and the full automation suite are unverified); consoles are not in any module's allow list; dedicated servers have never built a UI manager. For platform scope see [Packaging, platforms and known limits](../troubleshooting/platforms.md).

Related pages: [Upgrading old versions and assets, and migrating source directories](../upgrade/migration.md), [Uninstalling, cleanup and leftovers](../upgrade/uninstall.md), [Changelog](index.md), [API reference](../Reference/index.md), [Spatial UI, world space and screen markers](../spatial/world-space.md), [XR panels, pointers and interaction](../spatial/xr.md).
