---
title: "Packaging, platforms and known limits"
description: "Understand DreamGUI 1.1.0's Win64 and Unreal Engine 5.8 release targets, verification boundaries per platform, SupportedTargetPlatforms and PlatformAllowList, the cook and font/ICU/emoji packaging contracts, and the officially listed known gaps."
---

DreamGUI 1.1.0's release target is **Win64 on Unreal Engine 5.8**. The records for Android phones and Quest 3 come from Development smoke tests of earlier builds; Mac, Linux, iOS, consoles and dedicated servers have no comparable build results. This page brings together the verification scope, the platform allow lists, the packaging contract, font/ICU/emoji packaging and the known gaps; for diagnostics and the class reference see [Diagnostics](../diagnostics/index.md) and the [API reference](../Reference/index.md) respectively.

<a id="release-target-and-validation"></a>

## Release target and verification scope

| | Compiled | Run |
| --- | --- | --- |
| **Win64** | Editor, Development and Shipping game targets | Editor automation tests and the [packaged Development text smoke test](../tools/automation-tests.md) |
| **Mac, Linux** | Never | Never — there is no machine or toolchain for them |
| **Android arm64** | UE 5.8.4 Development game; ETC2 handset package and ASTC Quest package | The demo ran on one handset; the [Quest 3 smoke test](#mobile-and-quest-history) exercised OpenXR input. Shipping and the full automation suite remain unverified on both |
| **iOS** | Never | Never |
| **Consoles** | No | Not in any module's `PlatformAllowList` |
| **Dedicated server** | Never — no server target has been built | No |

<a id="the-release-gate"></a>

### The release gate

Before tagging a version, complete two checks on Win64:

1. **BuildPlugin** compiles the plugin for the editor and for the Development and Shipping game configurations.
2. **The test host's packaged text smoke test** runs a Development game with cooked content and compares the same interface's rendered results and text diagnostics field by field between the packaged and uncooked states.

A successful Shipping build only means compilation succeeded; the packaged comparison uses the Development configuration. Android and Quest smoke tests are separate and not part of this release gate. For test host setup and the smoke flow see [Running automated tests and pre-commit checks](../tools/automation-tests.md).

<a id="engine-versions"></a>

### Engine versions

So far runtime tests have only been done on **5.8**; compile records for earlier versions apply only to the code tested at the time.

| Engine | Compiled | Run |
| --- | --- | --- |
| **5.8** | Editor, Development and Shipping game targets | Editor automation tests and packaged Development text comparison |
| 5.7 | Source reviewed only | Not run |
| 5.6 | Earlier editor and Development game target builds on Win64 | Not run |
| 5.5 | Earlier editor and Development game target builds on Win64 | Not run |
| 5.4 and earlier | No | No — binding widgets in Sequencer is built on the custom bindings added in 5.5 |

On 5.5–5.7, two things still stand between "compiles" and "works":

- **The content is saved by 5.8.** The default fonts, materials, Niagara systems and Blueprints under the plugin's `Content` are packages an older engine refuses to load, so the plugin starts on those engines without them. They have to be remade in the oldest supported engine — materials and systems rebuilt from the `DreamSource/Shader` and `DreamSource/FX` sources — and that has not been done yet.
- **Nothing has been run.** The automation test suite needs that content, so it has not run on those engines either.

The code is written for the latest engine; where an older engine spells an API differently or lacks it entirely, the difference is handled once in `Source/DreamGUIRenderer/Public/DreamGUIEngineCompat.h`, with each conditional compilation guard naming the engine that introduced the newer form. Known visible differences include: 5.8's Content Browser Add menu files DreamGUI assets under submenus rather than sections, localized text carries no translator notes, an HDR target's paper white is decided by `r.HDR.UI.Luminance`, the gamepad model comes from the device being polled, and the gradient editor has no alpha row; on 5.7 a frame's render commands are enqueued one by one, the UI manager learns about end of play from the world cleanup flow, and ray-traced render-target surfaces are collected for a single reference view; on 5.6 variables declared in `.dui` are saved on the widget Blueprint itself and turned into properties by the plugin compiler; and 5.5 Blueprints have no generated variable list. For installation and engine compatibility requirements see [Installing the plugin and configuring your project](../start/install.md).

<a id="platform-allow-lists"></a>

## The platform allow lists and what they mean

The descriptor's `SupportedTargetPlatforms` and each module's `PlatformAllowList` name the five platforms the code targets — Win64, Mac, Linux, IOS and Android:

- The 9 runtime modules (`DreamGUIRenderer`, `DreamGUI`, `DreamGUIInput`, `DreamGUIControls`, `DreamGUIExtensions`, `DreamGUISamples`, `DreamGUIXR`, `DreamTween`, `DreamGUINiagara`) allow these five platforms;
- `DreamGUIEditor`, `DreamGUIK2Nodes`, `DreamGUIPsd` and `DreamGUINiagaraEditor` list only Win64, Mac and Linux;
- `DreamGUITests` is of type Editor and declares no `PlatformAllowList`;
- Consoles are not in any module's allow list.

A test keeps the descriptor in sync with each module's platform list. These lists state **what build tools will try to compile and what the cooker will cook**; they do not mean it has been verified: the builds and runs actually checked are those in the tables above. Although console builds may be treated as attemptable by some toolchains, DreamGUI has never been built for or run on consoles.

<a id="packaging-contract"></a>

## The packaging contract

<a id="always-cook-dreamgui"></a>

### Always cook `/DreamGUI`

The plugin's `Config/Game.ini` writes under `[/Script/UnrealEd.ProjectPackagingSettings]`:

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysCook=(Path="/DreamGUI")
```

A soft path on a native CDO does not create a cook dependency; if a project cooks with an explicit package list (`-map=`, chunks), assets under `/DreamGUI` such as the default font and materials are left out, and the whole UI draws blank as a result. Putting `/DreamGUI` into `DirectoriesToAlwaysCook` makes cooks with explicit package lists include it too. The file name must be `Game.ini` to enter the Game configuration branch — other names in the plugin's Config (such as `DefaultGame.ini`) are not layered in this way.

<a id="filterplugin-and-release-contents"></a>

### FilterPlugin.ini and release package contents

By default BuildPlugin collects only `/Source`, `/Content`, `/Resources`, `/Shaders` and `/Binaries/ThirdParty`; the plugin uses `Config/FilterPlugin.ini` to add the remaining content that has to ship with the plugin: `/Config/Game.ini`, `README.md` / `README.zh-CN.md`, `/Images/...`, `/CHANGELOG.md`, `/Docs/...`, `/.skill/...`, `/DreamSource/UI/...`, `/DreamSource/Shader/...`, `/DreamSource/FX/...`, `/ThirdParty/msdfgen-single-file/...` and `/LICENSE`. After 1.1.0 moved the `Shader` and `Niagara` definitions to `DreamSource/Shader/` and `DreamSource/FX/`, the generated asset paths are unchanged; the plugin release package still includes the four sets of UI starter libraries after the source directory migration.

<a id="runtime-in-the-package"></a>

### Runtime in the package

- **The screen UI root** is created on demand the first time a widget is put on the viewport; world-space UI does not depend on it.
- **A dedicated server** creates no UI manager and no renderers, paint rows or draw data; this is expanded in [Dedicated servers](#dedicated-server).
- **UI is not replicated**: each client builds its own interface; create widgets only where local players are. In PIE's Play As Client, `UEDPIE_0` is the dedicated server.
- **Cooking of default assets**: default fonts, default materials and so on are guaranteed by `/DreamGUI` always being cooked; the test host also checks text consistency between packaged and uncooked runs.

<a id="fonts-icu-and-emoji"></a>

## Packaging fonts, ICU and emoji

<a id="default-font-and-language-fallbacks"></a>

### The default font and language fallbacks

`/DreamGUI/DefaultFont_DistanceField` is Roboto in four true faces (regular, bold, italic, bold italic), followed by DroidSansFallback for Chinese, Japanese and Korean; each face is on an outline multi-channel field (`SdfSource = OutlineMultiChannel`) and names an engine font face (`FontType = EngineFont`).

- At cook time `BeginCacheForCookedPlatformData` copies each face's bytes into the asset; outside the editor only those bytes are read, needing no extra staging.
- `/DreamGUI` is always cooked (see the section above), so the default font and materials are included even with an explicit package list.
- DroidSansFallback adds about **3.9 MB** to the package.
- When a character is missing from the font and all its fallbacks, each font logs one warning with the code point (such as `has no glyph for U+4E2D`) and then draws a box or blank. A custom font without Chinese, Japanese or Korean fallbacks triggers one warning for each such run of text.

A font's `Fallbacks` entries can carry `Cultures` (such as `zh-Hans`, `ja`), so text in that language (given by the text's `Language` or rich text `<lang=xx>`) tries the corresponding face first; an entry with `bPreferOverPrimary` is tried even before the font's own faces. Prefer these language-specific fallbacks over `bCultureFont` and `CultureFontMap`: the latter replace the font's own faces when the game culture changes, but only work for engine font faces using the Inline loading policy; already-cooked Lazy Load / Stream faces have no face data to replace, so the font logs a warning and keeps the face used at cook time. For text layout and fallback details see [Text layout, fonts and rich text](../features/text.md).

<a id="color-emoji"></a>

### Color emoji

The default font **deliberately does not include** color emoji faces. The engine's `NotoColorEmoji.ttf` is under `Engine/Content/Editor/Slate/Fonts`, which a packaged game cannot access; embedding it in the plugin font would add 7.8 MB to every project using DreamGUI. Without a color face, an emoji is drawn with the matching `EmojiData` image when the text has one (one image per emoji), otherwise from a monochrome face that has the code point, and otherwise as a missing-glyph box.

DreamGUI supports color drawing from CBDT/CBLC and sbix bitmap strikes (which Noto Color Emoji belongs to) and COLRv0 layers; glyphs with only COLRv1 or SVG data are treated as missing, and WOFF2 fonts cannot load (the engine's FreeType has no Brotli). Licenses differ: Noto Color Emoji is OFL (ship its license with the game), Twemoji artwork is CC-BY, and Segoe UI Emoji must not be redistributed.

To bring in a color font, first copy it into the project and create a distance-field font asset (in the Content Browser, *DreamUI FontData DistanceField*), then add it to the text font's `Fallbacks`. Its own settings hardly matter: the fallback font's glyphs are drawn into the atlas of the font the text uses, and color glyphs are drawn at their own pixel size rather than as fields. Keep the fallback range to emoji only, so digits, spaces and symbols do not displace the text font's own characters:

| Range | Content |
| --- | --- |
| `0x23`, `0x2A`, `0x30`–`0x39` | Keycap base characters (`#`, `*`, digits), used for sequences such as `1` U+FE0F U+20E3 |
| `0xA9`, `0xAE` | © and ® |
| `0x203C`–`0x3299` | Emoji among symbols, arrows, dingbats and enclosed ideographs |
| `0x1F000`–`0x1FAFF` | Emoji blocks, including flags |

Ranges match the first code point of a grapheme cluster; joiners, variation selectors, skin tones and tags that follow need no separate ranges. Leave `Cultures` empty and set `Scale` to 1.

**The text font must be able to carry color**: it must be an outline multi-channel field (`SdfSource = OutlineMultiChannel`, the default) or a bitmap font. A single-channel field keeps the atlas as R8, keeps only one channel, draws no color glyphs at all, and emoji fall back to `EmojiData` or a monochrome face. Grapheme clusters that need emoji presentation (pictographs that present as emoji by default, characters followed by U+FE0F, flags, keycaps, skin tones, ZWJ sequences) try color faces first (`bPreferColorEmoji` is on by default); other text runs try monochrome faces first, so digits and symbols in these ranges still come from the text font whenever it has them. `EmojiData` entries for an exact sequence still take precedence over color faces.

**Materials you provide yourself**: color glyphs, like small-text coverage glyphs and gradient drawing, are decoded by DreamGUI's own shading function (`MF_DreamUI_Shade`); a material with the `DreamUI_ShadeMarker` parameter is shaded through it (DreamGUI's own materials have it). Text whose material lacks that parameter lays out emoji as if the font had no color faces, rather than drawing the color bitmap as a distance field; it also gets no coverage glyphs and draws gradients through vertex colors.

The cost: Noto Color Emoji's bytes take about 7.8 MB of memory, held by the font asset; the color glyphs themselves live in the text font's atlas, one per emoji and font size bucket. One atlas slice is 2048 × 2048 BGRA by default: 16 MiB on the GPU, and the CPU font copy takes the same again; each font has at most `MaxFontAtlasSlices` (8) slices. `DreamGUI.Memory` prints what each font atlas contains, and `DreamGUI.Memory Json` prints the same as JSON.

<a id="three-ways-to-make-a-font-asset"></a>

### Three ways to create a font asset

1. **Custom font file, embedded** (`FontType = CustomFontFile`, `bUseExternalFileOrEmbedInToUAsset` off, default): the editor reads the file and saves its bytes into the asset; at cook time it reads the file again if it still exists, so an asset saved before the file changed does not pack stale bytes; a cook that finds nothing to embed errors out rather than producing a font silently without faces.
2. **Engine font face** (`FontType = EngineFont`): import the font file as a Font Face and specify it in `EngineFont`; at cook time the bytes are copied just like the default font. The most robust of the three.
3. **External file** (`bUseExternalFileOrEmbedInToUAsset` on): the game reads the file at runtime, so it must be staged — for example a file in `Content/Fonts` with `+DirectoriesToAlwaysStageAsUFS=(Path="Fonts")` added under `[/Script/UnrealEd.ProjectPackagingSettings]` in `Config/DefaultGame.ini` — and `FontFilePath` must be relative to the project directory (`bUseRelativeFilePath`); absolute paths never work in a packaged game.

A glyph pack (a `.dgp` generated by `DreamGlyphBake`) is another way to package pre-baked glyphs; for installation and warm-up see [Glyph packs, font diagnostics and packaging](../features/glyph-packs.md).

<a id="cooked-libraries-and-icu-presets"></a>

### Cooked libraries and ICU presets

A packaged game links the same libraries as the editor: **FreeType 2.14.1** (the engine's Win64 Release library), supporting PNG bitmaps (CBDT, sbix) and COLRv0 layers, with no Brotli, so WOFF2 cannot load, SVG glyphs are skipped, and only COLRv1 glyphs count as missing; **HarfBuzz 2.4.0** shapes glyphs on every target except dedicated servers; **ICU 64** handles line breaking, word breaking and culture fallback; `Emoji_Presentation` and `Extended_Pictographic` are compiled into the library, so emoji detection works under any preset, and newer emoji come from the plugin's own tables. These libraries have only been linked in Win64 builds; builds for other platforms have never linked them. Packaged behavior on Win64 is checked by the packaged text smoke test.

How much ICU data a game carries is decided by **Project Settings ▸ Packaging ▸ Internationalization Support** (`InternationalizationPreset`), default **English**; `-I18NPreset=` can override it on `BuildCookRun`. **The editor always carries all the data**, so text may lay out one way in the editor and another in the package.

- Any game containing **Chinese, Japanese or Korean** must package with **`EFIGSCJK`**; one containing **Thai, Lao, Khmer or Burmese** uses **`All`**.
- Under the `English` preset, the game cannot switch culture to Chinese or Japanese; line breaking loses its dictionaries, CJK text breaks between any two characters, there is no phrase dictionary (`PhraseWrap` falls back to breaking per character), and there are no Japanese or Chinese line-break trimming rules; Thai, Lao, Khmer and Burmese only break at spaces.
- **Chinese falls back by writing system**: the engine uses ICU's likely subtags to determine the writing system a culture uses, and neither English nor EFIGSCJK data carries them; in packaged games `zh-CN` originally fell back only to `zh-CN, zh`. DreamGUI restores writing systems for Chinese names — `Hans` for `zh-CN`, `zh-SG` and `zh`, and `Hant` for `zh-TW`, `zh-HK` and `zh-MO` — so fallback entries targeting `zh-Hans` and `zh-Hant` match in the package as they do in the editor; other languages match by language and region, which every preset has.
- Line breaking follows the **game's current culture** (`FInternationalization`'s current culture) to create its word/line iterators, and is rebuilt when the culture changes, not following the operating system language.

<a id="cold-text-on-android"></a>

### Cold text on Android

By default, Android and Meta Quest send full outline fields to worker threads. On first use, `UDreamText` first draws a temporary field in the final atlas cell, so a newly opened label already has letters; the high-quality pixels replace it in place later. The first draw pass and visible color emoji still consume game thread time; if a cold page contains many distinct characters, measure on the target device. Default configuration (project Engine configuration):

```ini
[/Script/DreamGUI.DreamUISettings]
bAsyncGlyphRasterization=True
bImmediateGlyphPreview=True
AndroidAsyncGlyphSyncBudgetPerFrame=0
```

Set `bImmediateGlyphPreview=False` to go back to the cheaper deferred first draw. On desktop the sync count `AsyncGlyphSyncBudgetPerFrame` defaults to 24. For more glyph behavior see [Text layout, fonts and rich text](../features/text.md).

<a id="checking-a-package"></a>

### Checking a package

- In the console of a packaged Development game, run `DreamGUI.Memory` to see font, sprite atlas and canvas usage; `DreamGUI.Memory File=<path>` writes JSON (relative paths land under `Saved/`); `DreamGUI.Memory Json` prints JSON directly.
- Run the test host's packaged text smoke test, comparing field by field between packaged and uncooked runs; the release gate runs it before tagging. For details see [Running automated tests and pre-commit checks](../tools/automation-tests.md).
- Confirm the ICU preset, the emoji fallback font and its license, UFS staging of external fonts, and the `/DreamGUI` entry in `Config/Game.ini` are all in the build.

<a id="mobile-and-quest-history"></a>

## Historical smoke tests for mobile and Quest

These results apply only to the **Development** builds tested on the devices at the time; Shipping builds and the full automation suite remain unverified on Android and Quest. DreamGUI 1.1.0's release target is Win64. For using the XR module itself see [XR panels, pointers and interaction](../spatial/xr.md).

<a id="quest-3-record"></a>

### The Quest 3 record

On 2026-12-24, the Development build of the test panel ran on a standalone Quest 3 (Android API 34, arm64). UE 5.8.4 reported Meta Mobile OpenXR, Vulkan ES 3.1 and Mobile Multi-View enabled. During the first 95 seconds recorded, the scene recorded 15 left-controller clicks, 12 right-controller clicks and 9 head-gaze clicks; these are dispatched click events, with head gaze using the headset's forward direction. Finger contact, haptic feedback, independent compositor layers, PC Link and per-eye visual quality still need device-specific checks.

Cold start **is not clean**: at frame 1 the runtime returned an error from `xrWaitFrame`, then there were invalid times in the view and hand queries, and a call-order error appeared before frame 5; stereo rendering and head tracking recovered afterwards. Over the 42 report windows after that until capture ended, 6012 frames were reported in total; the median of window averages is 13.89 ms, and the slowest window averages 16.32 ms. The two startup windows (1085.06 ms and 5811.29 ms per frame) are excluded from steady-state figures; those application intervals include the compositor beat and all other work, so UI-only GPU cost or single-frame percentiles cannot be determined from them.

<a id="mobile-support-surface"></a>

### The known mobile support surface

- Touch is wired end to end (`BindTouch` → standalone input module).
- The virtual keyboard is implemented (`FPlatformApplicationMisc::RequiresVirtualKeyboard` → `ShowVirtualKeyboard`).
- The only platform branch in the renderer that actually takes effect flips the culling setting for Android GLES.
- No MSAA on GLES; the renderer falls back rather than pretending to support it; see `AntiAliasingMethod` in *Project Settings ▸ Plugins ▸ DreamUI*.

<a id="pipeline-compiles-and-pso-precache"></a>

### Pipeline compilation and PSO precaching

A graphics pipeline that no one has compiled yet is compiled by the first drawing frame that uses it. On a desktop GPU that is a few milliseconds; on a phone Vulkan driver it can take seconds, and the engine only writes it to disk when pipelines compiled at draw time fill their cache chunk (`r.Vulkan.ChunkedPSOCache.MaxSingleCachePSOCount`), so the same frame may hitch on every launch.

DreamGUI hands its own pipelines to the engine's PSO precaching. On the first draw to a target of a given format and sample count, it gathers every pipeline the shaders can use to draw to that target — batching, compositing, post-processing, background effects, background blur, pixel sorting and layer styles each drawing to the target itself, as well as drawing at one sample to a work texture, and HDR encoding when the output is HDR — and requests them all at once; precache worker threads compile them while the frame continues. It does this on the first draw rather than at startup because only then is the target known: on a phone without mobile HDR that is the backbuffer's format and sample count, and nothing at startup could tell. The engine only precaches global shader pipelines through registered collectors, and never calls them on Android or iOS (`GlobalShaderMode=0` in `BaseEngine.ini`), so DreamGUI requests them itself on all platforms.

| Setting | Effect |
| --- | --- |
| `dreamgui.PSOPrecache` | `1` (default) on; `0` off, each pipeline compiles on the first draw frame that uses it; `2` on and logs the pipelines precached per target |
| `r.PSOPrecaching` | Engine switch; at `0` nothing is precached, likewise on RHIs that do not support PSO precaching |

Each request writes a line under `LogDreamGUIRenderer`, for example `Precaching 169 DreamGUI graphics pipelines (4 first) for a target of PF_R8G8B8A8, 4 sample(s), gathered in 25.52 ms.`. It does not cover: pipelines of materials used for canvas drawing (they belong to the material, not DreamGUI); and pipelines needed by the first draw to a target itself (they are only requested that frame, too late to finish — a phone's first launch may hitch for seconds because of this, to be covered by the engine pipeline cache `PipelineFileCache` packaged with the game). Measured in a demo project, outside the release gate, on an Android phone (Vulkan, 4 samples): warm launches had no pipeline compilation in the frame when opening each interface, while the first launch took 3.2 seconds. For the renderer as a whole see [Rendering, blending, masks, gradients and effects](../features/rendering.md).

<a id="dedicated-server"></a>

## Dedicated servers

The repository has no server target, and server configurations have never been compiled. What has been done is what can be checked by reading: `#if !UE_SERVER` blocks are balanced; the issue that would actually break a server build — a member or function referenced outside a server guard but declared inside it — does not exist; `UDreamUMGWidget` is the only class with a `UE_SERVER` block, and the fields it touches (`SlateWindow`, `SlateWidget`, `WidgetRenderer`) are declared unconditionally; under `WITH_FREETYPE=0` / `WITH_HARFBUZZ=0` the functions exposed by the text path are defined unconditionally, with only the bodies guarded, so no undefined symbols at link time.

At runtime a dedicated server draws nothing: the UI manager does not start in its world (`UDreamUIManagerWorldSubsystem::ShouldRunForNetMode`), including PIE servers; no canvas is drawn, and no renderers or paint rows are created. The six interaction subsystems already refuse to exist in a server process (`ShouldCreateSubsystem` → `!IsRunningDedicatedServer()`); in PIE server worlds they cannot find a manager and step aside automatically. Widgets registered in a dedicated server world log one warning per world, naming the first widget; this is a warning, not an error — the widget there is harmless but useless. Worlds that should have a manager but do not (client, standalone, editor worlds) still trigger an ensure. For where to create UI and PIE net modes see [Multiplayer and local UI](../features/multiplayer.md).

<a id="known-gaps"></a>

## Known gaps

- **Line height and wrap font tests**: `LineHeightPercentage` and `WrapTextAt` are only reachable through real font assets, so tests do not cover them.
- **Panel measurement**: a panel that provides width to wrapped text — a horizontal box measuring along its own axis — gets the paragraph's single-line width; text wraps only when set narrower than that. When a width is provided (as a vertical box provides its own width), wrapped text answers with the height at that width. Wrapped text in a horizontal layout should set `WrapTextAt` explicitly and check its height itself.
- **Content assets with `Lex` names**: `Content/Blueprints/LexEventSystemActor_EnhancedInput` still has `Lex` in its name. Renaming the `.uasset` file does not rename the object inside; only an editor-side rename can change it; code points to the content that actually exists on disk.
- **The editor is verified by tests**: editor-side work is verified by automated tests rather than eyeballed spot by spot; the designer and other tools may be rough — report problems when you find them.
- **Platform verification scope**: Mac, Linux and iOS have never been compiled or run; consoles are not in any allow list; dedicated servers are unbuilt; Android and Quest have only Development smoke tests, with no full automation or Shipping verification.
- **Old engine content**: bundled content is saved by 5.8 and 5.5–5.7 cannot load it directly; materials, Niagara systems and the like have not yet been remade in the oldest supported engine.

<a id="package-checklist"></a>

## Packaging checklist

1. **Before release**: on Win64 run BuildPlugin (Editor, Development, Shipping) and the test host's packaged Development text smoke test; both are release gates. For commands and steps see [Running automated tests and pre-commit checks](../tools/automation-tests.md).
2. **Cook**: confirm the plugin's `Config/Game.ini` takes effect (`/DreamGUI` in `DirectoriesToAlwaysCook`); for cooks with an explicit package list, verify the default font and materials really reach the package.
3. **Languages**: choose `EFIGSCJK`/`All` via `InternationalizationPreset` or `-I18NPreset=`; for a font with emoji fallback, confirm the text font is a color-capable type and ship the font license with the package; external font files use UFS staging and a relative path.
4. **Run**: in the packaged Development game run `DreamGUI.Memory` and `DreamGUI.Memory Json` to see font atlas and canvas usage; compare with the uncooked run using the packaged text smoke test's `TextSmoke.json`.
5. **Troubleshooting**: for text, glyph and rendering problems start with [Diagnostics, logs and troubleshooting entry points](diagnostics.md) and [Diagnostics](../diagnostics/index.md); for class and property signatures check the [API reference](../Reference/index.md); for version changes see [What changed from 1.0.0 to 1.1.0](../changelog/release-1-1-0.md).
