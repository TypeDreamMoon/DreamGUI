---
title: "Upgrading old versions and assets, and migrating source directories"
description: "Upgrade step by step according to the version that saved each asset: rebuild and behaviour checks from 1.0.0 to 1.1.0, temporary CoreRedirects and resave from 2.x to 1.0.0, migration from LGUI or LexUI, and the steps and verification for moving an old DUI/ to DreamSource/UI/."
---

The first step of upgrading is to confirm which version saved the assets, rather than simply replacing the plugin. **1.0.0 is the first public release**; the earlier 2.0.0, 2.1.0 and single-module 1.x builds are development builds. The plugin descriptor's integer `Version` is 3 in 2.1.0, 100 in 1.0.0 and 110 in 1.1.0. The current release is 1.1.0, targeting Unreal Engine 5.8.

| Version that last saved the assets | Reading order |
| --- | --- |
| 1.0.0 | First do [Upgrading from 1.0.0 to 1.1.0](#from-1-0-0-to-1-1-0) |
| 2.1.0 | First do the temporary CoreRedirects and resave of [From 2.x to 1.0.0](#from-2-x-to-1-0-0), then 1.0.0 → 1.1.0 |
| 2.0.0 | First read [Upgrading from 2.0](#from-2-0), reach 2.1.0, then do 2.1.0 → 1.0.0 and 1.0.0 → 1.1.0 in order |
| LGUI, LexUI or single-module 1.x development builds | First do [Migrating from LGUI or LexUI](#from-lgui-lexui), then continue with the steps below |

Before starting, commit the project to version control or make a copy. An upgrade does not roll back automatically: after opening with the new plugin, the first save writes the new type names into assets, and assets saved by the new version cannot be read by the old version. Put the source directory, field positions and `.dui` text under version control together with the widget Blueprints, so any step below can be rolled back and redone.

<a id="from-1-0-0-to-1-1-0"></a>

## Upgrading from 1.0.0 to 1.1.0

<a id="rebuild-and-recompile"></a>

### Rebuild and recompile

1. Put each widget Blueprint and its `.dui` source file under version control together. Close the editor, update the plugin to `v1.1.0`, regenerate project files, and rebuild the editor target.
2. Assets saved with 1.0.0 keep their original type names and need no redirect table; open the project and recompile the affected widget Blueprints.
3. Check the source directory: the default has changed to `DreamSource/UI/`. Projects with only `DUI/` still work; when both exist, only `DreamSource/UI/` is read, so merge and then delete the old directory (see [Source directory migration](#source-directory-migration)).
4. Test the same screen with every input device the project supports (mouse, keyboard, touch, gamepad; test each player separately if split screen is supported). The new `viewmodels` block, member paths and `+=` and `=` event routes can coexist with the old syntax.

**Recompiling alone is not enough.** Changes to binding-driven updates, text hit testing, list selection, and outside clicks passing through menus happen at runtime or after recompiling; confirm each one using the next section. The full change list is in [What changed from 1.0.0 to 1.1.0](../changelog/release-1-1-0.md).

<a id="behavior-checks-1-0-0-to-1-1-0"></a>

### Behaviour changes to check item by item

| Topic | 1.1.0 behaviour | What to do |
| --- | --- | --- |
| FieldNotify bindings | Bindings driven entirely by FieldNotify variables switch to subscribing to notifications after recompiling, instead of evaluating every frame; C++ setters that assign these variables without broadcasting no longer update the UI | Broadcast with `DREAM_VM_SET` or `BroadcastFieldValueChanged`; use `DreamUI.Binding.Dump` to see how each binding is driven, and `DreamUI.Binding.ForcePoll 1` to temporarily put polling back for comparison |
| Text hit testing | New text defaults to `bRaycastTarget = false`, letting pointers pass through like UMG text; text saved by older versions keeps `true` according to object version; `.dui` recompilation rebuilds text, so it loses the old default too | Labels, links and row titles that themselves handle presses must write `bRaycastTarget = true` explicitly in `.dui` |
| Outside clicks on menus and dropdowns | A press outside a menu or dropdown closes it first, then continues to the widget below (a button gets clicked, a text field starts editing); `UUIDropdown::bUseInteractionBlock` now defaults to off and leaves the decision to project settings | To get the old behaviour, enable `bMenusConsumeOutsideClick` in **Project Settings ▸ Plugins ▸ Dream GUI**; for individual dropdowns that should keep the press, enable `bUseInteractionBlock` separately |
| Multi-select lists/tiles/trees | A normal click selects one row; Ctrl (Cmd on Mac) toggles a row; Shift selects a range; a finger tap only adds to the selection and does not deselect other rows; gamepad confirm is the same as a normal click | Screens that accumulate multi-selection by confirming items one at a time with a gamepad must maintain the set themselves (toggle in `OnItemClicked`, restore with `SetSelectedIndices`) |
| Touch dragging | Lists, tiles and trees use `FingerDrag = ScrollList` by default under `bAllowDragging`, so dragging with a finger scrolls the list; a slider track must be dragged some distance before its value changes; touch shows no tooltips | To drag rows, set `FingerDrag = PickUpRow`; on touch screens, let players drag the slider handle; touch games that want long-press tooltips should call `UDreamUITooltipSubsystem::ShowTooltipFor` in the long-press handler |
| Spin box | A focused `UDreamSpinBox` keeps the arrow keys, with up/right increasing and down/left decreasing, committing once per press | Screens that used arrow keys to leave the spin box should switch to Tab, the D-pad or the stick; C++ subclasses of `NativeOnKeyDown` should call `Super` |
| Disabled widgets and links | A press on a disabled widget is passed to the nearest usable widget around it; each link in text with `UUITextHyperlink` is a focus stop | If a panel relies on disabled widgets swallowing presses, add a check to the panel handler or wrap it in `UUIEventBlocker`; to restore the old order, turn off `bLinksAreFocusStops` on that text |
| Split screen | Each local player's screen occupies only its own part of the viewport, and anchors and scalers are based on that size; it no longer fills the whole viewport and then compresses into each rectangle | Pixel-positioned layouts designed for the whole viewport will land inside the player's area; switch to anchoring relative to the screen and setting sizes, or check whether you need `UDreamCanvas::SetViewportPlayerIndex` |
| Popups | Menus/dropdowns opened from a world panel or render-target canvas stay above that panel's root canvas, draw clipped and in perspective to the panel, and close on an outside press | Games that relied on lists or tiles laid out on the HUD should open them from a screen-space widget; there is no need to search for them under the screen root anymore |
| Tweens | Property tweens replace earlier tweens on the same object and property by default (`bReplacesEarlierTweens = true`); tweens inside `UDreamTweenerSequence` are unaffected | Call `SetReplacesEarlierTweens(false)` where they need to coexist (for example a hover breathing loop) |
| Scrolling and list recycling | Fixed-size recycling views skip intermediate items that were never visible during large jumps; looping views still iterate row by row | If you depend on every intermediate item running its assignment callback, set `DreamGUI.Scroll.SkipUnseenLines 0`, or move the work out of the row callback |
| Gradients | Rect gradient colour stops are now expressed with `BodyGradient` / `BorderGradient`; old two-colour setters such as `SetBodyGradientColor` are deprecated but still work; radial gradient ellipses rotate with `Angle` | New code should use `SetBodyGradient` / `SetBorderGradient`; check screens that rely on old radial angles or two-colour compensation |
| First text paint | Visible text lays ink immediately on its first pass, then refines the same atlas cell in the background; **Immediate Glyph Preview** is on by default | For character-by-character reveal, write animation explicitly; check settings related to the synchronous glyph budget |
| Blueprints and scripting | `Create Dream Widget Of Class` is removed from the Blueprint menu and Python, while old graphs still compile; palette category names read `DreamUIPaletteCategory`; Add Component refuses components that are not allowed; wireframe thumbnails update only at the next save | New graphs use **Create Dream Widget**; in Python replace `create_dream_widget_of_class` with `add_widget_of_class_to_viewport` or a function you expose from C++; extension code should read the new category names, and special components register with `FDreamUIComponentSupport` |

`DUI4005` now gives the correct alignment name for text and slots; the designer palette is grouped by purpose, with layout settings before appearance settings. For remaining details and fixes see the [changelog](../changelog/index.md). For property binding syntax and driving rules see [Event routes, bindings and viewmodels](../authoring/bindings.md), and for input see [Input, focus navigation, drag and drop and popups](../features/input.md).

<a id="verify-1-1-0"></a>

### Verifying an upgrade to 1.1.0

1. The editor target rebuilds successfully, the project opens, and the affected widget Blueprints compile without errors.
2. Every path that assigns C++ FieldNotify members sends a notification; key bindings show as subscribing in `DreamUI.Binding.Dump`; with `ForcePoll 1` on, the displayed values match those with it off.
3. Every `.dui` text that receives presses itself writes `bRaycastTarget = true`; decorative labels on buttons no longer intercept hover and clicks.
4. Menus, dropdowns, multi-select lists, touch dragging, spin boxes and split screen have been tested item by item on the devices you support; project switches or widget properties are set where the old behaviour is needed.
5. Tweens running at the same time coexist or replace as expected; gradients and first text paint show no visual regressions.
6. Blueprints/scripts no longer depend on `Create Dream Widget Of Class`; source directory notices match expectations.

<a id="from-2-x-to-1-0-0"></a>

## From 2.x to 1.0.0: temporary CoreRedirects and resave

From 2.1.0 to 1.0.0 no types were renamed, so assets saved by 2.1.0 with current type names load directly; the `.dui` capabilities added in 1.0.0 are new syntax coexisting with the old syntax too. The only thing that must be handled is that **from 1.0.0 the plugin no longer carries CoreRedirects**: 2.1.0 had 763 entries in `Config/DefaultDreamGUI.ini`, 1.0.0 carries none, and that file has been removed.

<a id="assets-needing-resave"></a>

### Which assets need to be resaved

Assets that can only load through one of those redirects need to be resaved, for example:

- assets saved under LGUI or LexUI type names;
- assets saved by early single-module 1.x builds;
- assets saved before the module split;
- assets saved before a widget or event was renamed.

If these assets are opened directly with 1.0.0, the parts referencing old types are lost. Nothing was renamed after 2.1.0, so the 2.1.0 redirect block can be borrowed unchanged by 1.0.0 and deleted afterwards.

<a id="resave-steps"></a>

### Resave steps

1. Copy the `[CoreRedirects]` section from 2.1.0's `Config/DefaultDreamGUI.ini` (commit `3049561a`) and paste it into the project's `Config/DefaultEngine.ini`. If the project already has an older copy, delete it before adding this one, so the same old name does not point to two different new names.
2. Open the project with 1.0.0 and resave every asset that uses DreamGUI: open them in the editor and use *File ▸ Save All*, or run the `ResavePackages` commandlet over the content. Resaving writes the current type names into the assets.
3. Delete the section from `Config/DefaultEngine.ini`, restart the editor, and confirm the assets still load. If there are no assets to resave (the project started on 2.1, or has already been resaved), all three steps can be skipped.

> Do not leave this redirect section in the project as a compatibility layer; from 1.0.0 the plugin does not keep its own copy, and keeping it will turn into stale mappings at the next version change.

<a id="visible-differences-2-1-to-1-0-0"></a>

### Visible differences from 2.1.0 to 1.0.0

These are not renames, but the visuals or behaviour change after upgrading, and each corresponds to a fixed bug:

- If the only canvas parameter a brush material uses is `DreamUI_IsRenderByDreamUIRenderer`, it is now told the renderer. Previously it was premultiplied twice and edges looked dark; materials that compensated now look too bright and need the compensation removed.
- Material instances assigned to an image now reflect parameter changes after their first draw. Code that rebuilt the instance every frame to work around this can be kept or changed to setting parameters directly.
- On screen and render-target canvases, text and blocks after a material-drawn image draw correctly again; layouts that moved them out of the batch can be changed back.
- The focus ring now fits the widget it marks and can be refused per widget (`UUISelectable::bUseFocusRing`, on by default, `SetUseFocusRing` at runtime); when `NavigationSelectionClass` is not set there is no focus ring globally, and there is no warning on every focus change anymore.
- Added `DreamTween.MaxStepSeconds`, default 0 (off): when a frame exceeds it, world-driven tweens advance by at most this cap; manual ticks are not limited.

<a id="from-2-0"></a>

### Upgrading from 2.0

2.0.0 first goes to 2.1.0, then to 1.0.0. 2.0 → 2.1 has no renames and adds no redirects, so every name saved by 2.0 loads, but several things change:

- Assets resaved by 2.1 cannot be opened in 2.0 (the package's `FDreamGUIObjectVersion` was updated); keep version control before upgrading.
- `UDreamDialog::DimmerBehaviour` was removed with no redirect; Blueprints that read it fail to compile. Configure the dimmer with `bShowDimmer` and `bCloseOnDimmerClick` instead.
- Assets that change when loaded: font `FallbackFontArray` moves into `Fallbacks`; emoji data keys gain complete sequences; distance-field fonts saved before `SdfSource` existed load into the outline multi-channel field (sharper corners, BGRA atlas, about four times the atlas memory; set `SdfSource` back to keep the old look); Border visuals whose colour equals their own `BrushColor` are reset to white when registered; `UDreamMeshModifierPositionAsUV`'s UV channel default has changed to 0, and channel 1 is refused with a warning.
- Defaults that change: the default font becomes Roboto plus DroidSansFallback's multi-channel distance field (all text using it lays out again); small text switches to hinted coverage glyphs; ligatures, `TabSize 8`, colour emoji, `RenderLayer Auto`, disabled Border backgrounds drawn at 45%; scrollbars are no longer focus targets; lists/tiles/trees are a single Tab stop; player index defaults to the widget's owning player; a group of Tab and focus defaults and the key table are updated too. These defaults take effect from 2.1.0; before upgrading, check them item by item against the official 2.1.0 upgrade notes.

Process 2.0 assets in the order 2.0 → 2.1 → 1.0.0 → 1.1.0.

<a id="from-lgui-lexui"></a>

## Migrating from LGUI or LexUI

Single-module 1.x development builds also fall under this section: their saved assets likewise depend on redirects for old type names, and need the temporary redirect block and a resave.

<a id="before-opening"></a>

### Before opening the project

1. Confirm the engine is 5.8. The plugin is only built for 5.8; there is no 5.7 branch.
2. Put the project under version control first, or make a copy. Opening with the new plugin does not rewrite the disk immediately, but once assets are saved you cannot go back to the old plugin.
3. Remove the old LGUI or LexUI plugin under `Plugins/`. While the old class names can still be resolved, redirects never take effect; **the old plugin must be removed first**.
4. Copy the `[CoreRedirects]` section from 2.1.0 into the project's `Config/DefaultEngine.ini`, only once. If an old block is already there, remove it first; the same old name pointing to two different new names is an error, and the first one registered wins.
5. Clone DreamGUI into `Plugins/DreamGUI`, regenerate project files and build the editor target. The plugin enables `EnhancedInput`, `Niagara` and `SQLiteCore`, with `DreamLoc` optional.

<a id="what-redirects-carry"></a>

### What the redirect block covers

The 2.1.0 block is applied by the engine before the first package loads, with 763 entries in total:

| Kind | Entries | Coverage |
| --- | ---: | --- |
| Package | 4 | The `/LGUI/` content mount point to `/DreamGUI/`, and module names `/Script/LGUI`, `/Script/LGUIEditor`, `/Script/LTween` to DreamGUI's |
| Class | 395 | Every LGUI/LexUI class; prefab vocabulary replaced by the class model; widget renames (such as `UIButtonComponent` → `UIButton` and its thirteen siblings); classes moved out of core after the module split |
| Struct / Enum | 96 / 124 | Data with the same names as classes |
| Function | 74 | Functions that were renamed or moved, for example `UDreamUIBehaviour::Update` → `Tick`, and `UDreamUINavigationScope`'s events |
| Object | 70 | Delegate signatures moved with their classes in the module split |

<a id="resave-and-remove"></a>

### Resave and remove the temporary block

Once the project opens and the UI looks right, resave the assets that use DreamGUI (*File ▸ Save All*, or the `ResavePackages` commandlet over the content) so they are named with current types; then delete the `[CoreRedirects]` section from `Config/DefaultEngine.ini` and restart to verify. Redirects are applied every time an asset that needs them loads, so always finish resaving before deleting the section. After that the section is no longer needed, and plugins from 1.0.0 on do not keep their own copy.

<a id="what-no-longer-exists"></a>

### What no longer exists and cannot be redirected

These objects have no new target to point to; assets still referencing them lose the corresponding parts on load, and the engine logs a warning naming them:

- Root Blueprints `WorldSpaceRoot_DreamRenderer`, `WorldSpaceRoot_UERenderer`, `ScreenSpaceRoot` and `DreamWorldSpaceRaycasterSource_Mouse`. Levels containing them drop those Actors; drag widget Blueprints back into the level, or reattach them through `UDreamWorldWidgetComponent` on your own Actor.
- `UDreamWidgetPresenterComponent`; the abstract base `UDreamWidgetPresenterComponentBase` remains, and what is actually placed is `UDreamWorldWidgetComponent`.
- The `UDreamWorldSpaceRaycasterBase` / `ForWorldTrigger` / `Source` family, absorbed into `UDreamWorldSpaceRaycaster`.
- Plugin setting `ScreenSpaceRootClass`, `WorldSpaceRootClass`, `WorldSpaceUERendererRootClass`, `WorldSpaceRaycasterSourceClass`, `bLegacyTouchPointerIds`.
- The Lex layout family `ULexLayoutContainerFlexBox`, `ULexLayoutContainerGrid`, `ULexLayoutSelfFlexBox`, `ULexLayoutSelfGrid` and `ELexUILayoutMode`. They are replaced by panels shaped like UMG's; trees using these layouts must be rearranged by hand.
- The prefab mechanism and its types, replaced by the widget class model.
- Console variables `r.DreamUI.MaterialWrappers`, `r.DreamUI.RTDrawer` and the old behaviour they restored.

<a id="behaviour-and-cpp"></a>

### Behaviour and C++ to review

**Input and focus:**

- Pointer IDs now have ranges: mouse is 0, fingers are 100 plus index, script-created pointers start at 1000. Previously the first finger shared 0 with the mouse and competed for hover and selection; code reading touch pointers by finger index should use `DreamUIPointerIds::ForTouch`, and the old setting has been removed.
- Enhanced Input presets bind the action they get as-is, and no longer rewrite the action copy's `bTriggerWhenPaused` every frame. When the game is paused and `UDreamUISettings::bScreenSpaceUIAffectByGamePause` is on, the preset drops incoming input; if your own action must trigger even on the paused frame, set `bTriggerWhenPaused` (the plugin's own `IA_*` actions already do).
- Focus and text input belong to a specific player (`UUITextInput::GetActiveTextInputForPlayer` / `GetActiveTextInput`); the second player in split screen focuses and types independently.
- Characters reach text fields through the game viewport client: use `UDreamGameViewportClient`, or call `DreamUITextInputRouter::RouteViewportCharacter` in your own viewport client's `InputChar` after the console and before the base class; without it, input falls back to a key table that is only correct for US QWERTY, with a one-time warning. For settings see [Keyboard character input and input modes](../start/keyboard-input.md).
- The Slate input source is off by default and enabled on demand: it listens to every pointer, key and stick before the viewport and lets the UI work in the engine's UI-only input mode; when on, the preset Actor steps aside, and `SlateInputConsumePolicy` decides which input it keeps from the game.

**Rendering:**

- The canvas no longer creates material instances itself. It answers main-texture, font-texture and data-texture parameters through the material's proxy on the render thread; material instances you give widgets answer the same way and are not written to, so setting parameters always stays yours. The object a canvas draws with is no longer a level object, and is not duplicated into play sessions or pasted.
- Render-target canvases draw whether or not a world is rendering them, through their own render command and render graph, independent of a particular view.
- Two fixes for backdrop blur, pixelation and pixel sorting: full-size blur on multisampled canvases now displays, and full-size blur output to a target now blurs the screen instead of an empty texture.

**C++:** the runtime is now split into multiple modules; add the module for each type you use to `Build.cs`:

| Module | What it holds |
| --- | --- |
| `DreamGUIRenderer` | Rendering proxies for drawing and effects |
| `DreamGUI` | Widgets, visuals, canvas, layout, text and `.dui`, animation, `UDreamUIBPLibrary` |
| `DreamGUIInput` | Event system, raycasters, navigation, viewport client, text input routing |
| `DreamGUIControls` | `Dream*` widgets and `UI*` behaviours |
| `DreamGUIExtensions` | Spatial components, lines/rings/effects, render-target helpers, Smart World, WorldBatch |
| `DreamGUIXR` | XR panels, pointers and surfaces |
| `DreamTween` | Standalone tweens |
| `DreamGUINiagara` | Niagara visuals |
| `DreamGUISamples` | Samples |
| `DreamGUIEditor`, `DreamGUIK2Nodes`, `DreamGUIPsd`, `DreamGUINiagaraEditor` | Editor, Blueprint nodes, PSD import, Niagara editor (editor only) |

Calls moved or renamed with the module split:

| Before | Now |
| --- | --- |
| `UDreamVisual::OnMaterialInstanceDynamicCreated(UMaterialInstanceDynamic*)` | `UDreamVisual::AddMaterialParameters(FDreamUIMaterialParameters&)`, with the canvas answering material parameters through the proxy on its behalf |
| `DreamUITextInputRouter::RouteCharacter(TCHAR)` | Use `RouteViewportCharacter` in the viewport client, or `RouteCharacter(WorldContext, UserIndex, Character)` |
| `UDreamGUISettings::bLegacyTouchPointerIds` | Removed; use `DreamUIPointerIds::ForTouch` |
| `ADreamEnhancedInputEventSystemActor::GetOriginalAction` | Removed; the action the Actor holds is the action it was given |
| `FDreamUIRenderer::IsRenderTargetDrawerEnabled` | Removed; render-target canvases are always drawn by `DrawRenderTarget_GameThread` |
| `UDreamUIMeshComponent::OnSceneProxyCreated` | `OnRenderRootCreated`, with the render root holding the saved canvas segments |
| `FDreamVisualPostProcessRenderProxy::RenderMeshOnScreen_RenderThread` taking an RHI texture | Now takes a render-graph texture (`FRDGTextureRef`); read and write with `ReadScreen_RenderThread`, `GrabRegion_RenderThread`, `CreateWorkTexture`, `WriteBack_RenderThread` |

For the full list of widgets and APIs see the [API reference](../Reference/index.md). If the game module uses `DreamGUI`, `DreamGUIInput` and `DreamGUIControls` together, start with `PublicDependencyModuleNames.AddRange(new string[] { "DreamGUI", "DreamGUIInput", "DreamGUIControls" })`, then add `DreamGUIExtensions` and `DreamGUIXR` according to the spatial or XR types you use.

<a id="verify-lgui"></a>

### Verifying the LGUI/LexUI migration

- The project opens, all assets using DreamGUI load successfully and have been resaved; `Config/DefaultEngine.ini` no longer contains the temporary `[CoreRedirects]` section.
- Levels that contained deleted root Blueprints or presenter components leave warnings naming them in the load log; drag the widget Blueprint back in and check.
- The plugin's own automated tests load assets saved by the plugin and compare them with what was saved (`DreamGUI.Compatibility.*`, `DreamGUI.Assets.*`); the redirect section was once checked by 2.1.0's tests to ensure every entry reaches the engine and no old name is still a live type. If an asset still fails to load while the block is present, keep the engine warning and report it — DreamGUI renamed something without providing a redirect is a plugin bug.
- Compare the UI before and after migration: `DreamUI.Capture` writes the viewport and each render-target canvas as PNG, and `DreamUI.Stats` prints costs phase by phase; if something draws wrong or not at all, run once with `r.DreamUI.VerifyPartialPrepare 1` and include any ensures that fire.

<a id="source-directory-migration"></a>

## Source directory migration and the legacy `DUI/` directory

In 1.1.0 the default source directory is `DreamSource/UI/`, editable in **Project Settings ▸ Dream Source ▸ UI ▸ Source Directory**; the value is written to `Config/DefaultDreamSource.ini`. Projects with only `DUI/` remain valid (there is no end date) but deprecated; when both directories exist, **only `DreamSource/UI/` is read**.

Migration steps:

1. Close the editor. Move files under `DUI/` to `DreamSource/UI/` **keeping relative paths unchanged**; for example `DUI/Panels/Settings.dui` → `DreamSource/UI/Panels/Settings.dui`. When both directories have content, first merge files that the new directory lacks from the old one, then delete the old directory.
2. You can also use **Migrate** in the editor notification (moves `DUI/` to the configured directory; refuses if the target directory already exists), or the VS Code extension command **DreamUI: Migrate DUI/ to DreamSource**. The notification's **Don't show again** only turns off the notification on this machine; the warning in the Output Log remains; **Later** asks again next session. The plugin's own legacy `<Plugin>/DUI/` only logs, without a notification.
3. Clean up old generated files: `DUI/.dui-symbols.json` and `DUI/.dui-diagnostics.json` (Migrate deletes both json files automatically), and the no longer used `Saved/DreamGUI/Bridge/`. New symbols and diagnostics are written to `Intermediate/DreamSource/ui.db`, and the bridge directory is `Intermediate/DreamSource/UI/Bridge/`.
4. Reopen the project, confirm the session's deprecation/ignore warnings are gone, open a few text-backed widget Blueprints and recompile them; the hierarchy should be normal.

Moving does not change file contents or asset references: the Blueprint's `SourceFile` and `use` store paths relative to the source root, so they resolve to the same result in the new directory. The plugin's source root is not configurable and is fixed at `<Plugin>/DreamSource/UI/`. For the three ways of writing paths, portable paths when choosing files in the designer, and more details see [Source directories and legacy DUI folders](../start/source-directory.md).

<a id="final-checklist"></a>

## Final checklist after upgrading

| Check | Applies to |
| --- | --- |
| Editor rebuilds successfully, project and widget Blueprints compile without errors | All origins |
| Affected 1.0.0 assets are recompiled under 1.1.0 and runtime behaviour is checked item by item | 1.0.0 → 1.1.0 |
| Temporary `[CoreRedirects]` was copied, all assets were resaved, and the section was removed from `DefaultEngine.ini` | 2.1.0 → 1.0.0 |
| Old-name assets load without redirects; deleted root Blueprints/presenters have been replaced | LGUI, LexUI, 2.x |
| `.dui` files are all in `DreamSource/UI/` or the configured directory; old `DUI/`, old json and old Bridge have been cleaned up | All projects using text sources |
| The UI has been tested separately with keyboard/mouse/touch/gamepad (and split screen) | All origins |
| No dependency on `Create Dream Widget Of Class` or old C++ calls remains; module dependencies are complete | 1.0.0 → 1.1.0 and migrated projects |

If you are removing the plugin next, see [Uninstalling, cleanup and leftovers](uninstall.md) for the cleanup checklist and the official position. For release change details see [What changed from 1.0.0 to 1.1.0](../changelog/release-1-1-0.md) and the [changelog](../changelog/index.md); for installation and modules see [Installing the plugin and configuring your project](../start/install.md).
