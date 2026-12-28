---
title: "Project Settings and default assets"
description: "This page explains what each of the four settings pages is responsible for, which config files they write and their main defaults, and how to adjust and verify default assets, input navigation, text and rendering options."
---

DreamGUI's settings are spread across four project settings pages. All are `UObject` settings classes, and their values are saved under the project's `Config/`, but in different ini files. First make clear "which switch is on which page and which file it writes to"; then when adjusting default assets, input or rendering later you will not look in the wrong place.

<a id="four-pages"></a>

## The four settings pages at a glance

| Project Settings location | Settings class | File written | ini section |
| --- | --- | --- | --- |
| Plugins ▸ Dream GUI | `UDreamGUISettings` | `Config/DefaultDreamGUI.ini` | `[/Script/DreamGUI.DreamGUISettings]` |
| Plugins ▸ DreamUI | `UDreamUISettings` | `Config/DefaultEngine.ini` (`config=Engine`) | `[/Script/DreamGUI.DreamUISettings]` |
| Plugins ▸ DreamGUI Editor | `UDreamUIEditorSettings` | `Config/DefaultEditor.ini` (`config=Editor`) | `[/Script/DreamGUI.DreamUIEditorSettings]` |
| Dream Source ▸ UI | `UDreamUISourceSettings` | `Config/DefaultDreamSource.ini` | `[/Script/DreamGUI.DreamUISourceSettings]` |

A few usage rules:

- **Dream GUI and DreamUI are runtime settings.** They are read where they are used, and runtime changes take effect from the next frame (except editor items marked `ConfigRestartRequired`). But they are the fallback "when nobody specifies anything": when a canvas has its own `DefaultMaterial`, or a widget has its own font or style, these are not read.
- **DreamGUI Editor only affects the editor.** The settings class is declared `IsEditorOnly` and saved to `DefaultEditor.ini`; it has no effect on the packaged game.
- **Dream Source's page is named `UI` and its category is `Dream Source`.** It has only one item, `SourceDirectory`, which stores the location of the project's `.dui` source. This page only covers the entry point; directory resolution, the old `DUI/` and migration are covered in full in [Source directories and legacy DUI folders](source-directory.md).
- **Editing the ini directly is supported too.** When editing by hand, use the section and property names in the table above; default asset paths are written as `(Path="...")` or an equivalent soft object path string. Changing `bEnableDreamMCPEndpoint` requires restarting the editor.

<a id="dream-gui-settings"></a>

## Dream GUI settings page

This page covers the default materials and assets, the event system Actor, the screen creation budget, small text options, input and navigation, tooltips and modality, and some preset libraries in the editor.

<a id="default-materials"></a>

### Default materials

| Setting | Default | Purpose |
| --- | --- | --- |
| `DefaultUIMaterial` | `/DreamGUI/Materials/DreamUI_ImageAndFont.DreamUI_ImageAndFont` | Default material for images, bitmap fonts and SDF text |
| `DefaultRectBlockMaterial` | `/DreamGUI/Materials/DreamUI_RectBlock.DreamUI_RectBlock` | Default material for `UDreamRectBlock` |
| `RenderTargetMaterial` | `/DreamGUI/Materials/DreamUI_RenderTargetMaterial.DreamUI_RenderTargetMaterial` | Material used when a widget draws through a render target |
| `TextEffectPresetMaterials` | Empty | Preset materials listed in the distance field font material picker, shown in array order |

These values are used only when the canvas or widget does not specify a material itself. `TextEffectPresetMaterials` is an empty array by default; to get your project's own text effect presets, add materials directly to this array.

<a id="default-assets"></a>

### Default assets

| Setting | Default | Purpose |
| --- | --- | --- |
| `DefaultFont` | `/DreamGUI/DefaultFont_DistanceField.DefaultFont_DistanceField` | Font used by `UDreamText` when no font is specified separately |
| `DefaultWhiteSolidSprite` | `/DreamGUI/DreamUIPreset_WhiteSolid.DreamUIPreset_WhiteSolid` | Solid white fill sprite, the default appearance of `UDreamSprite` |
| `DefaultFrameRectSprite` | `/DreamGUI/DreamUIPreset_Rect_Sprite.DreamUIPreset_Rect_Sprite` | Nine-slice frame sprite |
| `DefaultWhiteSolidTexture` | `/DreamGUI/Textures/DreamUIPreset_WhiteSolid.DreamUIPreset_WhiteSolid` | Texture behind the solid white fill sprite, also used where a single white pixel is needed |
| `DefaultRectBlockData` | `/DreamGUI/DefaultRectBlockData.DefaultRectBlockData` | Default data asset for `UDreamRectBlock` |
| `NavigationSelectionClass` | `/DreamGUI/Controls/BP_NavigationSelectionInputHandler.BP_NavigationSelectionInputHandler_C` | Widget class used to show the currently selected widget for navigation input |
| `DefaultStyleSheet` | Not set | The project's widget style sheet; leaving it empty is a supported state, and widgets fall back to the C++ defaults of their own style structs (the built-in theme) |

These assets hang off native CDO soft paths and create no cook dependency; the plugin's own `Config/Game.ini` adds `/DreamGUI` to `DirectoriesToAlwaysCook`, so a cook with an explicit package list pulls them in too. If a path is wrong, loading names the setting and path in the log through `LoadSetting` (`failed to load`); if left empty it logs an `is not set` warning.

<a id="event-system-actor"></a>

### Event system Actor

`EventSystemActorClass` determines the Actor spawned automatically when an event system is needed and the level does not have one. The default is `/Script/DreamGUIInput.DreamStandaloneInputEventSystemActor` (the native preset for standalone input, with AutoReceiveInput and direct key bindings, working out of the box).

When your project uses EnhancedInput, point it at the plugin's bundled **`/DreamGUI/Blueprints/DreamEventSystemActor_EnhancedInput`** rather than the native class. The native EnhancedInput Actor intentionally leaves its mapping context and mouse actions empty; pointing straight at it spawns an event system that receives no clicks, and screen input immediately stops working. That Blueprint is a data subclass of the native class, with `IMC_DreamUIInputContext` and the four `IA_*` actions filled in. When using the Slate input source instead, the preset Actor steps aside automatically and does not receive input twice.

<a id="screen-creation-budget"></a>

### Screen creation budget

| Setting | Default | Range and meaning |
| --- | --- | --- |
| `CreationBudgetMs` | `2.0` | `0.1`–`16`; the minimum game-thread time (milliseconds) shared per frame by a world's screen creation requests |
| `CreationFrameTargetMs` | `33.3` | `0`–`100`; how much of a frame to fill at most; `0` turns it off and uses only the fixed budget above |

The two values work together: when there is a frame target, creation requests spend the previous frame's remaining game-thread time (leaving a little headroom), but no less than `CreationBudgetMs` and no more than half the target; `33.3` roughly corresponds to opening a screen at 30+ fps. To turn off time-slicing entirely, set only `CreationFrameTargetMs` to `0`.

<a id="text"></a>

### Text

This group controls the clarity of small distance field text on screen and is a global fallback; fonts or text can each override it.

| Setting | Default | Meaning |
| --- | --- | --- |
| `bSmallTextCorrection` | `true` | Applies stem darkening and contrast compensation to small distance field text below 24 px/em (similar to FreeType's stem darkening) |
| `bSmallTextCoverage` | `true` | Draws small on-screen text with hinted coverage glyphs instead of distance fields |
| `SmallTextMaxPixelSize` | `20.0` | Upper limit in px/em for using coverage glyphs; fonts or text can override it |
| `SmallTextContrast` | `1.0` | Contrast factor for coverage glyphs (`0`–`8`, close to Skia's text contrast) |
| `SmallTextEffectFace` | `Auto` | Which face to draw small text with when it has a stroke, glow or backing |
| `SmallTextRepaintBudgetPerFrame` | `512` | How many texts may be repainted to coverage glyphs per frame (`1`–`4096`) |
| `bFieldTextCorrection` | `false` | Applies the same compensation to distance field text above `SmallTextMaxPixelSize` too |

The console variable `DreamGUI.Text.SmallTextCoverage` can temporarily override the project setting: `-1` follows the project setting, `0` forces it off, and `1` forces the font's original choice. For text layout, fonts and fallback details see [Text layout, fonts and rich text](../features/text.md).

<a id="input"></a>

### Input

| Setting | Default | Meaning |
| --- | --- | --- |
| `bUseSlateInputSource` | `false` | Listen for input from the Slate input preprocessor instead of the preset Actor's controller bindings; works in any input mode |
| `SlateInputConsumePolicy` | `Never` | What the UI keeps from the game when the Slate input source is on: `Never`, `WhenOverUI`, `WhenHandled` |
| `SlateInputStickScrollSpeed` | `1500.0` | Speed at which focused content scrolls with the right stick fully pushed (canvas units/second) |
| `bMenusConsumeOutsideClick` | `false` | When clicking outside an open menu or dropdown closes it, whether that press is swallowed; `false` means it continues through to widgets below |
| `InputModeWithoutScope` | `All` | What keys and gamepad input can do when the player has no active navigation scope |
| `bHideCursorOnGamepad` | `true` | Hide the cursor when the player uses a gamepad and restore it on return to the mouse (only in DreamGUI's own UI-only mode that shows the cursor) |
| `bFocusVisibleOnlyFromKeys` | `true` | Draw the focus appearance only when focus arrives via keys or gamepad, not on mouse clicks (similar to `:focus-visible`) |
| `bUsePlatformAcceptBack` | `true` | Merge the platform's own Accept/Back keys into `ConfirmKeys` / `BackKeys` (for platforms such as Switch that swap them) |
| `bAutoVirtualCursorOnGamepad` | `false` | Automatically show the virtual cursor when the physical device is a gamepad |
| `VirtualCursorSpeed` | `1200.0` | Speed of the virtual cursor with the stick fully pushed (viewport pixels/second) |
| `VirtualCursorClass` | Empty | Widget class drawn for the virtual cursor; when empty, a built-in box is drawn |

`SlateInputConsumePolicy` and `SlateInputStickScrollSpeed` only matter when `bUseSlateInputSource` is on. `bMenusConsumeOutsideClick` is a 1.1.0 change: it defaults to `false`, so after a click outside closes a menu or dropdown, that press continues to the widgets below; setting it to `true` restores the old "only close the menu, swallow the click" behavior. A single dropdown can still force the press to be kept with `UUIDropdown::bUseInteractionBlock`. For the full explanation of the Slate input source and input modes see [Keyboard character input and input modes](keyboard-input.md) and [Input, focus navigation, drag and drop and popups](../features/input.md).

<a id="navigation"></a>

### Navigation and keys

| Setting | Default | Meaning |
| --- | --- | --- |
| `bTabNavigation` | `true` | Tab / Shift+Tab move focus between widgets |
| `TabOrder` | `Hierarchy` | What determines Tab traversal order |
| `bTabWrapsAtScreenEnd` | `true` | Wrap to the first widget after the last on screen (popups and dialogs always wrap) |
| `bTabStartsTextEdit` | `true` | Tab landing on a text box starts editing and selects its text immediately |
| `ConfirmKeys` | `Enter`, `SpaceBar`, `Gamepad_FaceButton_Bottom` | Confirm the current focus |
| `BackKeys` | `Escape`, `Gamepad_FaceButton_Right` | Mean "Back" when no action is bound |
| `DirectionKeys` | Arrow keys, Tab, D-pad, left stick | Move focus in a direction |
| `PageKeys` | `PageUp` / `PageDown`, triggers | Scroll the focused container by a full page |
| `ExtentKeys` | `Home` / `End` | Scroll the focused container to the start or end |
| `PreviousTabKeys` / `NextTabKeys` | Left shoulder / right shoulder | Switch the current TabView's tabs |

These arrays can be added to and removed from directly in the settings page. Confirm and Back keys also merge the platform's own keys at runtime (controlled by `bUsePlatformAcceptBack`).

<a id="tooltip-modal-cursor"></a>

### Tooltips, modality and the virtual cursor

Tooltips belong to `UDreamGUISettings`'s `Tooltip` category: `TooltipDelaySeconds` defaults to `0.5` seconds, `TooltipOffset` to `(18, -22)` (relative to the pointer, X right, Y up), `TooltipMaxWidth` to `420`, and `TooltipFontSize` to `14`.

The modal scrim color `ModalScrimColor` defaults to `FColor(0, 0, 0, 160)`. The three virtual cursor settings are in the input table in the previous section; it is only used in navigation scenarios where the user has no pointer, and can also be enabled manually with `ActivateVirtualCursor` when needed.

<a id="dream-gui-editor-switches"></a>

### Editor-related switches

- **`bEnableDreamMCPEndpoint`** defaults to `true` and exists only in editor builds, marked `ConfigRestartRequired`: on editor startup it decides whether to expose the local DreamMCP endpoint (bound to `127.0.0.1` only, with a token). Changes need an editor restart; a host launched by DreamMCP itself does not read this item. For the entry point and authentication see [DreamMCP, scripting and the VS Code workflow](../tools/mcp-scripting.md).
- **`PresetControlFolder`** defaults to `/DreamGUI/Controls/`: the Content directory of the plugin's bundled control classes, used by the preset menu and palette to avoid duplicate presets.
- **`ProjectSwatches`**: the designer's project palette swatches; all authors share the same set of colors.
- **`StylePresets`** / **`EffectPresets`**: layer style presets and effect presets stored as text (key is the name, value is a `.dui` line); the designer's preset library shows them side by side with style preset assets.
- **`GradientPresets`**: CSS gradient definitions looked up by name for rich text `<gradient=Name>`.

These text presets count as "editor presets" but live in `DefaultDreamGUI.ini`, alongside this batch of settings.

<a id="dreamui-settings"></a>

## DreamUI settings page

This page covers runtime, atlases, rendering, glyphs, and pause and time dilation.

<a id="runtime-and-atlases"></a>

### Runtime and atlases

- **`ParkedWidgetLifetimeSeconds`** defaults to `0.0`: a widget that was created and never added to a viewport is reported and destroyed after this many seconds. `0` turns off this development-time leak check; turn it on when investigating leaks and keep it `0` for releases.
- **`DefaultAtlasSetting`**: default atlas settings for sprite/font atlases; defaults are `AtlasTextureMaxSize = 2048x2048`, `AtlasTextureUseSRGB = true`, `AtlasTextureFilter = TF_Trilinear`, `SpaceBetweenSprites = 2`.
- **`AtlasSettingForSpecificPackingTag`**: overrides the default atlas settings per `PackingTag`.

<a id="rendering"></a>

### Rendering

| Setting | Default | Description |
| --- | --- | --- |
| `PriorityInSceneViewExtension` | `0` | Sort order of the DreamUI renderer's scene view extension; higher values come first |
| `AutoBatchThreshold` | `0.01` | Threshold for deciding whether an element is 2D (batchable) in canvas-relative space |
| `bFrustumCulling` | `false` | Frustum culling for the DreamGUI renderer |
| `bUseBuiltInUIShader` | `true` | Widgets without a custom material draw with the built-in shader; applies only to DreamUI renderer canvases (ScreenSpaceOverlay, RenderTarget, WorldSpace-DreamUI), and text effects (stroke, backing, glow, MTSDF) need it |
| `AntiAliasingMethod` | `None` | Anti-aliasing method for the DreamUI renderer: `None` or `MSAA` |
| `MSAASampleCount` | `Four` | MSAA sample count (`1`/`2`/`4`/`8`); falls back automatically with one warning when the current RHI does not support MSAA |
| `bEdgeAntiAliasing` | `true` | Geometric edge anti-aliasing for non-text elements (polygons, rings, rounded or rotated images, etc.); steps aside automatically when MSAA is on |

`AutoBatchThreshold` only affects the batching decision for 2D elements — 3D elements can hardly be overlap-tested and can at most batch with the last draw call in the draw list. When `bUseBuiltInUIShader` is off, all canvases go through materials; UE renderer world space canvases always use materials.

<a id="text-and-glyphs"></a>

### Text and glyphs

| Setting | Default | Description |
| --- | --- | --- |
| `bAsyncGlyphRasterization` | `true` | After the in-frame full-quality budget is used up, generate outline distance fields on worker threads |
| `bImmediateGlyphPreview` | `true` | First draw of visible text puts ink on screen immediately: cold outlines use a temporary scalar distance field in the final atlas cell, then get refined in place by worker threads |
| `AsyncGlyphSyncBudgetPerFrame` | `24` | Maximum new glyphs generated on the game thread per frame; the rest go to worker threads |
| `AsyncGlyphSyncBudgetMs` | `2.0` | Upper limit on game-thread time spent on full glyph generation per frame (milliseconds); `0` limits by count only |
| `AndroidAsyncGlyphSyncBudgetPerFrame` | `0` | Sync glyph quota on Android (including Quest); `0` means everything goes to worker threads |
| `CoverageGlyphSyncBudgetPerFrame` | `48` | Maximum small-text coverage glyphs rasterized on the game thread per frame |
| `MaxFontAtlasSlices` | `8` | Maximum number of Texture2DArray slices a font's glyph atlas can grow to (`1`–`64`, clamped by the RHI limit) |
| `MaxCoverageCells` | `4` | Upper limit on atlas cells a font's coverage glyphs may borrow (`1`–`32`), sharing the cell pool with distance field glyphs |

Atlases only grow (rect-packed atlases cannot reclaim individual cells without loss); once `MaxFontAtlasSlices` is reached the whole cache is discarded and rebuilt on demand. If you see repeated flushing, raise this value, enlarge the atlas texture, or reduce the number of distinct font sizes. For glyph packs, default fonts and packaging notes see [Glyph packs, font diagnostics and packaging](../features/glyph-packs.md).

<a id="game-pause-and-time-dilation"></a>

### Pause and time dilation

| Setting | Default | Description |
| --- | --- | --- |
| `bScreenSpaceUIAffectByGamePause` | `false` | Whether screen space UI is affected by game pause |
| `bScreenSpaceUIAffectByTimeDilation` | `false` | Whether screen space UI is affected by time dilation |
| `bWorldSpaceUIAffectByGamePause` | `true` | Whether world space UI is affected by game pause |
| `bWorldSpaceUIAffectByTimeDilation` | `true` | Whether world space UI is affected by time dilation |

By default screen space UI is treated as an interface layer unaffected by pause and slow motion, while world space UI follows the scene; change these when you need the opposite.

<a id="dreamgui-editor-settings"></a>

## DreamGUI Editor settings page

Affects only the designer and writes to `Config/DefaultEditor.ini`:

| Setting | Default | Description |
| --- | --- | --- |
| `bDrawHelperFrame` | `true` | Draw a helper frame around the selected UI element |
| `bShowLayoutDebugVisualization` | `false` | Show measure, arrange, slot, ownership and clipping diagnostics for the selected widget |
| `bShowDesignResolutionGuides` | `false` | Overlay common device resolution guides on the designer canvas |
| `bDrawSelectableNavigationVisualizer` | Transient, not saved | Draw navigation visualization helpers |

The first three correspond to the selected element's helper frame, layout debug visualization and resolution guides; `bDrawSelectableNavigationVisualizer` is a temporary visualization state in the editor and is not written to the ini.

<a id="dream-source-settings"></a>

## Dream Source settings page

There is only one item: `SourceDirectory`, default `DreamSource/UI`, relative to the project directory. The entry point is **Project Settings ▸ Dream Source ▸ UI**, and it is written to the `[/Script/DreamGUI.DreamUISourceSettings]` section of `Config/DefaultDreamSource.ini` (`SourceDirectory=(Path="DreamSource/UI")`). Empty values or absolute paths are treated as the default `DreamSource/UI`.

This item controls the project's `.dui` source root; the plugin's source root is not configurable. For directory resolution order, old `DUI/` fallback, migration notification and generated files, see [Source directories and legacy DUI folders](source-directory.md).

<a id="edit-and-verify"></a>

## Editing and verification

To change settings in the editor, open the corresponding project settings page, change the values and save; runtime settings take effect the next time they are used, and editor settings refresh with the designer. To edit the ini directly, close the editor first and edit the corresponding file; the two runtime settings classes are read when used, and `bEnableDreamMCPEndpoint` needs a restart.

For verification, pick one suggestion per purpose:

- **Default assets**: create a new screen with no custom material or font and confirm it draws properly; if the UI is blank, first check the log for `failed to load` or `is not set` from `LoadSetting`.
- **Event system Actor**: in an empty level, use Blueprint `Create Dream Widget` + `Add to Viewport` to create a screen with a button, and click the button in PIE to confirm it responds. If a project using EnhancedInput does not respond to clicks, check whether `EventSystemActorClass` points at `DreamEventSystemActor_EnhancedInput`.
- **Input and navigation**: in PIE, press Tab and see whether focus moves, and check `bTabNavigation`, `ConfirmKeys`, `BackKeys`; outside-click pass-through for menus is controlled by `bMenusConsumeOutsideClick`.
- **Text**: put a screen of 16 px Chinese and English text on screen and observe whether text appears on the first frame and whether strokes are clear; `bImmediateGlyphPreview` and `bSmallTextCoverage` determine the look.
- **Source directory**: confirm the path in the Dream Source page, then check that the value in `DefaultDreamSource.ini` matches the directory the editor actually reads.
