---
title: "Glyph packs, font diagnostics and packaging"
description: "Getting fonts and glyphs correctly into a packaged game: the default font and bundled fonts, color emoji fallback, ICU data, and producing .dgp glyph packs with DreamGlyphBake, installing and warming them with UDreamGlyphLibrary."
---

Text layout, font types and rich-text semantics are in [Text layout, fonts and rich text](text.md); this page covers only the "get the text into the packaged game" operations: which fonts the plugin already ships, how project fonts are embedded or shipped with the package, which ICU data to choose, how glyph packs are generated and loaded, and which numbers to check after installation to confirm success.

<a id="font-delivery"></a>

## The default font and project fonts

The default font is `/DreamGUI/DefaultFont_DistanceField`: Roboto's regular, bold, italic and bold italic faces, followed by DroidSansFallback for Chinese, Japanese and Korean, all in outline multi-channel distance fields. All five faces are referenced as Engine Font, and at bake time `BeginCacheForCookedPlatformData` copies the face bytes into the asset; the plugin's `Config/Game.ini` also adds `/DreamGUI` to `DirectoriesToAlwaysCook`, so even when cooking with `-map=`, chunking or an explicit package list, the default font and default materials are included without the project staging them manually. The price is that the default font's fallback font adds about 3.9 MB to the package.

A project's own fonts are `UDreamUIFontData_DistanceField` or `UDreamUIFontData_FreeTypeRender` assets. They fall into three kinds by how the font file is delivered:

| Method | Settings | Packaging behavior |
| --- | --- | --- |
| Embedded in the asset (default) | `FontType=CustomFontFile`, `bUseExternalFileOrEmbedInToUAsset=false` | The editor reads the file bytes into the asset; at cook time, if the original font file still exists, it is re-read and newer bytes are used. When the file is missing and the asset has no bytes either, the log reports an Error and explains that the font will be cooked without font data and draw no text |
| Engine Font Face | `FontType=EngineFont`, and set `EngineFont` | Most robust. Import the font as a Font Face and point to it; at cook time that face's bytes are copied, the same path as the default font |
| External file | `bUseExternalFileOrEmbedInToUAsset=true` | The game reads the file at runtime; the asset stores no bytes. The file must be staged with the package, and the path in the font asset must be relative to the project directory (`bUseRelativeFilePath=true`, which is the default); absolute paths do not work in a packaged game |

When using an external file, put the file in `Content/Fonts` and add this to the packaging section of the project's `Config/DefaultGame.ini`:

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsUFS=(Path="Fonts")
```

If your own font covers only Latin characters, Chinese, Japanese and Korean are treated as missing glyphs. Add a font carrying those glyphs to that font's `Fallbacks`, and fill in `Cultures` (for example `zh-Hans`, `ja`), `Ranges` and `Scale` for the entry; for fallback entry matching rules see [Text layout, fonts and rich text](text.md). The default font already has CJK fallback built in, so there is no need to attach DroidSansFallback manually. `bCultureFont` is the old approach, off by default, and only works for Engine Font faces using the Inline loading policy; new assets should prefer `Fallbacks`.

<a id="color-emoji"></a>

## Color emoji fonts

The default font **deliberately does not include** color emoji faces: the engine's `NotoColorEmoji.ttf` lives in the editor-only Slate font directory and is not available to packaged games; embedding it in the plugin's default font would add about 7.8 MB to every project. Without a color face, emoji first look up the text's `EmojiData` (one image per emoji), otherwise use the monochrome face or show a missing-glyph box.

To display color emoji, provide your own font file and create it as a `DreamUI FontData DistanceField` asset, then add it as a fallback to the `Fallbacks` of the font the text uses. Fill only the code points emoji need into the fallback entry's `Ranges`, so its digits, spaces and symbols do not steal the body text's glyphs:

| Range | Coverage |
| --- | --- |
| `0x23`, `0x2A`, `0x30`–`0x39` | Keycap base characters `#`, `*` and digits, for sequences such as `1` + U+FE0F + U+20E3 |
| `0xA9`, `0xAE` | `©` and `®` |
| `0x203C`–`0x3299` | Emoji among symbols, arrows, dingbats and enclosed ideographs |
| `0x1F000`–`0x1FAFF` | Emoji blocks, including flags |

Leave `Cultures` empty and keep `Scale` at `1`. Ranges match the first code point of the cluster; the following joiners, variation selectors, skin-tone modifiers and tags do not need separate entries. The font used by the text must be able to carry color: an `OutlineMultiChannel` distance field or a bitmap font; a single-channel distance-field atlas is R8 and falls straight back to `EmojiData` or the monochrome face. `bPreferColorEmoji` is on by default; if the text uses a custom material that does not go through `MF_DreamUI_Shade`, color glyphs will not be laid out correctly, so switch back to the built-in shading or go through that function as described in [Text layout, fonts and rich text](text.md). Check the license when choosing a font: Noto Color Emoji is OFL (ship the license with the package), Twemoji artwork is CC-BY, and Segoe UI Emoji may not be redistributed.

**Memory cost:** Noto Color Emoji's font file is about 7.8 MB; color glyphs themselves live in the atlas of the font the body text uses, each emoji and each size bucket takes one cell, and one 2048×2048 BGRA atlas slice occupies 16 MiB on the GPU; the font also keeps a copy on the CPU, with at most `MaxFontAtlasSlices=8` slices per font.

<a id="icu-data"></a>

## Choosing ICU data

ICU data determines line breaking, word segmentation and culture fallback names. It is controlled by the packaging preset, not by the font: *Project Settings ▸ Packaging ▸ Internationalization Support* maps to `InternationalizationPreset`, which defaults to `English`; `-I18NPreset=` on `BuildCookRun` can override it.

| Game text | Needed preset |
| --- | --- |
| Chinese, Japanese, Korean | `EFIGSCJK` |
| Thai, Lao, Khmer, Burmese | `All` |
| None of the above | `English` can be kept |

Under `English`, the game cannot switch culture to Chinese or Japanese; line breaking gets only the most basic character, word and line rules, CJK breaks between any two Han characters, there is no phrase dictionary, `PhraseWrap=CJKDictionary` quietly falls back to per-glyph breaking, and Thai, Lao, Khmer and Burmese can only break at spaces. The editor always loads all ICU data, so "it lays out well in the editor but breaks differently in the package" usually means the preset is wrong.

Chinese cultures also involve script fallback: when packaged ICU has no likely subtags, `zh-CN` can only fall back to `zh-CN, zh`; DreamGUI adds `Hans` for `zh-CN`, `zh-SG`, `zh`, and adds `Hant` for `zh-TW`, `zh-HK`, `zh-MO`, so `zh-Hans` / `zh-Hant` fallback entries match in the package too. Other languages match by language and region, and every preset carries that data. For the relationship between `Language`, `<lang=xx>` and line-breaking rules see [Text layout, fonts and rich text](text.md).

<a id="dreamglyphbake"></a>

## Producing glyph packs: DreamGlyphBake

A glyph pack is a pre-bake of the common glyphs of a **language** for an **MTSDF font family** (including that font's fallback faces and true style faces). It suits screens with many static labels, multilingual pages, and relatively cold first frames: bake common glyphs into a `.dgp` first, install it at load time, and avoid generating a large number of distance fields at once when they first appear. Player names, chat, later translations and any text unknown at warm-up time are still generated dynamically, so font files and fallbacks still must ship with the package.

Run it once for each game language and each MTSDF font family in use, as a build step before packaging. The following PowerShell example assumes `$Editor`, `$Project` and `$Root` are the command-line editor, the `.uproject` and the project directory respectively:

```powershell
foreach ($Language in 'en', 'ja', 'zh-Hans') {
    & $Editor $Project -run=DreamGlyphBake "-culture=$Language" -unattended -NullRHI `
        "-Dui=$Root/DreamSource/UI" "-Rows=$Root/Build/Labels.tsv" `
        "-Table=/Game/UI/ST_Menu.ST_Menu" "-Blueprint=/Game/UI/WBP_Menu.WBP_Menu" `
        "-Out=$Root/Content/Glyphs/$Language.dgp" -Limit=256 -Strict
    if ($LASTEXITCODE -ne 0) { throw "Text checks failed for $Language" }
}
```

`-Font=/Game/UI/F_Menu.F_Menu` specifies the font asset; when omitted, the project's default font is used. `-Out` is required and must end with `.dgp`; `-Limit=N` keeps the N most frequent shaped fields, and `0` or omission means all of them. `-culture` specifies the language for this run; production and loading must use the same language name.

| Source parameter | What it reads |
| --- | --- |
| `-Dui=` | One `.dui` file or a directory searched recursively. Style libraries and asset libraries may omit the root node; control classes with a root node still need the full hierarchy. Parses strings in literal properties, components, styles and resources; bindings are not executed; localized values should use compiled assets or row data |
| `-Rows=` | UTF-8 tab-separated measurement corpus, used to check fit; columns are described below |
| `-Table=` | String Table assets. Each key looks up a localized `FText` for the current process culture; missing translations may fall back to the source string |
| `-Blueprint=` | Direct `FText` on widget templates and class defaults, saved `UDreamText` visual objects (font size, language, font style, rich text, ruby) and their settings in that font family; does not generate images, run Blueprints, or resolve parent constraints |

All four source parameters accept comma-separated lists, but at least one non-empty source must be provided. `-Dui` deliberately reads some non-display strings; if a source would appear repeatedly in the ranking, deduplicate it first, or the "most used" ordering of `-Limit` will be affected.

`-Rows` has seven columns: `language`, `source id`, `size`, `width`, `height`, `flags`, `content`:

```text
#culture	id	size	width	height	flags	text
en	Menu.Start	24	144	44	plain	Start
ja	Menu.Start	24	144	44	plain	はじめる
zh-Hans	Intro	28	180	110	vertical+wrap	风吹过夏天
*	Shop	22	240	64	rich+wrap	<b>24</b> / 100
```

A width or height of `0` means that direction is not limited for fit; `flags` can use `plain`, `wrap`, `rich`, `vertical` and combinations such as `rich+wrap`; write line breaks inside strings as `\n`; `#` starts a comment; the table must use real tabs.

Every successful baking run writes `<Out>.dgp.tsv`; even when `-Strict` hits problems, the report is written first. Look at the language column first, then each source's `lines`, measured width and height, `overflow` and the distinct missing-glyph code points; the report measures the layout box, without drawing effects. `-Strict` returns `2` after writing the report if any row overflows or misses glyphs, **and does not overwrite an existing `.dgp`**; input, rasterization or file errors return `1`; success returns `0`. CI should treat any nonzero return as failure.

The pack size limit is 256 MiB, and a single glyph bitmap's side is at most 2048. Color emoji and hinted coverage that depends on font size do not go into the pack and are still generated dynamically on demand. Check font licenses before distribution.

<a id="install-and-warm"></a>

## Installing, warming and load order

First stage the glyph pack directory as UFS in the packaging configuration. Add this to the existing packaging section of the project's `Config/DefaultGame.ini`:

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsUFS=(Path="Glyphs")
```

The path passed to `LoadGlyphPack` must be relative to `Content/`, so the pack in the example above goes to `Content/Glyphs/ja.dgp` and is loaded with `Glyphs/ja.dgp`. In C++ include `Core/Text/DreamGlyphPack.h` and call on the game thread:

```cpp
int32 Inserted = 0;
const bool bLoaded = UDreamGlyphLibrary::LoadGlyphPack(
    Font, TEXT("Glyphs/ja.dgp"), TEXT("ja"), Inserted);

const int32 Misses = UDreamGlyphLibrary::WarmText(
    Font, PlayerTitle, TEXT("ja"), 32.f, /*bRichText=*/false);
```

Switch to the target language before installing; when `Language` is empty, the current language is used. The installer first validates the format, checksum, language, raster settings and the bytes of the faces in use, then inserts into the atlas; fields that already exist or are still being generated keep their cells. If insertion exhausts the atlas space, the cells inserted earlier are still usable and the function returns `false`; `Inserted` is the number actually inserted. Installation is synchronous and reads the whole pack at once, so put it in a loading screen, not on the frame that opens a menu.

`WarmText(Font, Text, Language, FontSize=24, bRichText=false)` hands the string to normal shaping and the project's worker-thread budget, and returns the number of fields not hit in this query. On return, misses may still be queued; visible text still relies on the first-frame preview, so do not wait on the worker threads on the frame where a label is shown. `WarmText` does not replace font files; it only warms known strings.

<a id="verify-and-troubleshoot"></a>

## Verification and troubleshooting

<a id="verify-numbers"></a>

### Trust numbers, not your eyes

Run `DreamGUI.Memory Json` once before and once after opening the page, and compare the delta for the same font within this interaction:

| Field | Meaning |
| --- | --- |
| `fieldHits` | Field lookups served from the cache over the lifetime (including preview) |
| `fieldMisses` | Requests that were not cached |
| `bakedGlyphs` | Number of baked glyphs successfully imported |
| `pendingGlyphs` | Glyph jobs still on worker threads (including color and coverage) |
| `fieldGlyphs` | Number of distance-field glyphs currently resident |

Also check whether the atlas's CPU and GPU bytes are within the device budget. `DreamGUI.Memory` also reports memory used by sprite atlases, canvas meshes and canvases; `DreamGUI.Memory File=<path>` writes the same JSON to a relative path under `Saved/`.

For automated verification, run the text test groups `DreamGUI.Text.GlyphPack`, `DreamGUI.Text.Production`, `DreamGUI.Text.FirstFrame`, and the input/rich-text tests `DreamGUI.TextInput`, `DreamGUI.RichText`. Before release, with ICU and font files present in the target package, compare a "cold open" and a "warmed open": whether glyphs exist on the first frame, whether they are refined in place afterward, and whether warming reduces first-frame cost. The packaged text smoke test compares small text, mixed scripts, culture fallback, color emoji, justification and Japanese paragraphs field by field between a packaged Development build and uncooked content; see [Platforms and known limits](../troubleshooting/platforms.md).

<a id="failures"></a>

### Common failures

- **The log shows `has no glyph for U+XXXX` and the UI shows boxes or blanks**: neither that font nor any of its fallbacks has the glyph, and each font warns only once. Specify a font that covers it for the text, or add a fallback entry with `Cultures` / `Ranges` to the font asset; the default font already includes DroidSansFallback, and your own Latin fonts are the most likely to trigger this. The `/DreamGUI/DefaultFont_DistanceField_CJK` mentioned in the warning is the plugin's bundled CJK fallback asset and can be used directly as a fallback source.
- **`LoadGlyphPack` returns `false`**: look at `Inserted` first. A path not relative to `Content/`, a file over 256 MiB, a pack language that does not match the current language, a format version other than `0x44475001`, a bad checksum, and raster settings or face bytes that do not match the target font are all rejected before insertion; when the atlas runs out of space it fails after a partial insertion. Check whether the `.dgp.tsv` was really generated for this font and this language.
- **The pack was used but glyphs are still missing**: `-Limit` cut off low-frequency fields, or the pack contains only `-Dui` literals and not dynamic content from `-Rows` / `-Blueprint`; text not in the pack still needs font files and is generated on demand.
- **Chinese/Japanese line breaking differs from the editor, or culture cannot switch to CJK**: the ICU preset is still `English`; change it to `EFIGSCJK` as described above. With Thai, Lao, Khmer or Burmese text, use `All`.
- **Color emoji are still monochrome**: the primary font is not an `OutlineMultiChannel` distance field/bitmap, or a custom material that does not go through `MF_DreamUI_Shade` is used; also confirm the fallback range contains only emoji, and the font format is CBDT/CBLC, sbix, COLRv0 rather than COLRv1/SVG. The default font itself has no color emoji face.
- **Raster font sizes are wrong**: `FreeTypeRender` / `Bitmap` lay out with a font size cap of 200; switch to a distance-field font for larger sizes.

<a id="version-limits"></a>

### Version and platform boundaries

The glyph pack format version is `0x44475001`, and the loader accepts only that format; moving across incompatible format versions requires re-baking. The pack size limit of 256 MiB, a side of 2048, and a default atlas of 8 2048×2048 BGRA slices are the 1.1.0 compile-time/runtime limits. Glyph packs accept only `UDreamUIFontData_DistanceField`; bitmap fonts are not supported as a baking target.

1.1.0's text-related libraries are used and verified only on Win64; Android phones and Quest 3 have Development-build smoke records, while the font libraries on Mac, Linux and iOS have never been compiled or run. Cold-glyph timings and atlas memory on different platforms and graphics backends need to be reconfirmed using the verification scope in [Platforms and known limits](../troubleshooting/platforms.md). For diagnostic codes and log entry points see [Diagnostics and logs](../troubleshooting/diagnostics.md).
