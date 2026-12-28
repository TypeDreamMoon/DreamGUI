---
title: "Text layout, fonts and rich text"
description: "DreamGUI's text system reference: the box model and overflow policies, wrapping and Best Fit, rich text tags and filtering, font asset types, and fallback, color emoji, ICU line breaking and the 1.1.0 hit-testing change."
---

`UDreamText` is the text visual; both the `Text` node in `.dui` and the control library's `UDreamRichTextBlock` are built on it. Its biggest difference from UMG's `TextBlock` is that the **box model comes first**: the rectangle is written first, and text is then laid into the box according to alignment; when it does not fit, the overflow policy decides what happens instead of letting the box grow with the text. For fonts, glyph packs and packaging, see [Glyph packs, font diagnostics and packaging](glyph-packs.md).

<a id="box-model"></a>

## Box model: a rectangle first, then the text

A text's rectangle, anchor and pivot are determined by the widget tree; text is aligned and wrapped only in the content box left after subtracting `Margin` from the rectangle. Text properties can be written on the `.dui` `Text` node or edited in the Details panel; `UDreamRichTextBlock` uses the same box model and font capabilities.

<a id="defaults"></a>

### Key defaults

| Property | Default | Notes |
| --- | --- | --- |
| `FontSize` | `16` | Editor Clamp is `2..500`; raster fonts are still limited by the size cap of 200 |
| `HAlign` / `VAlign` | `Center` / `Middle` | Horizontal values are `Left`, `Center`, `Right`, `Justify`; vertical values are `Top`, `Middle`, `Bottom` |
| `OverflowType` | `VerticalOverflow` | See the table below |
| `Margin` | `0` | `FMargin`, leaves space on all four sides inside the rectangle |
| `LineHeightPercentage` | `1.0` | Scales line spacing only, not glyphs |
| `WrapTextAt` | `0.0` | Uses the content box width when less than or equal to 0 |
| `bAutoWrapText` | `false` | Makes overflow policies other than `VerticalOverflow` wrap too |
| `bBestFit` | `false` | Shrinks the font size to fit the content box |
| `BestFitMinSize` | `8.0` | Smallest size it can shrink to, ClampMin `1.0` |
| `MinDesiredWidth` | `0.0` | Minimum width reported to content-sized parents |
| `bRaycastTarget` | `false` | Since 1.1.0 text does not receive pointer hits by default |
| `bUseKerning` / `bLigatures` | `true` / `true` | Kerning and standard/contextual ligatures |
| `FontSpace` | `(0, 0)` | X is the letter-spacing addition; Y is fixed line spacing added on top of the line-height percentage |
| `TabSize` | `8.0` | Tab stop measured in spaces at the current font size; `0` makes Tab take no space |
| `bUnderline` / `bStrikethrough` | `false` / `false` | Underline/strikethrough for the whole run; rich-text `<u>`, `<s>` add on top of them |

<a id="overflow"></a>

### Overflow policies

| `OverflowType` | Behavior when it does not fit |
| --- | --- |
| `HorizontalOverflow` | Characters run horizontally out of the rectangle without wrapping automatically (unless `bAutoWrapText=true`) |
| `VerticalOverflow` | Wraps automatically and overflows the rectangle vertically (default) |
| `Truncate` | Drops characters that do not fit on the right, truncating at the bottom if needed |
| `Ellipsis` | Replaces the part that does not fit with `...` |
| `MiddleEllipsis` | On each line that does not fit, replaces the middle with `...`, keeping the beginning and end; with wrapping, switches to end ellipsis on the last line. Decided per hard line break, measurement still uses the box |

With `bAutoWrapText=true`: `Ellipsis` becomes a multi-line paragraph and only omits the last visible line, and `Truncate` becomes a paragraph truncated at the bottom of the box; `VerticalOverflow` already wraps, so it is unaffected.

<a id="layout-controls"></a>

### Spacing, wrapping and alignment

- **`Margin`**: A text's wrap width, alignment origin and overflow tests all target the content box **after** subtracting margins, not merely shifting the result as a whole; it also counts toward desired size, so content-sized parents leave space for it.
- **`LineHeightPercentage`**: `1.0` is the font's own line height; it changes only the distance between lines, not glyph size. `FontSpace.Y` adds a fixed distance on top: one scales with the font, the other does not.
- **`WrapTextAt`**: Changes the wrap width to this value; the box still handles alignment, so you can lay out a narrow column of text and center the whole column on the control. It does not truncate text; `Truncate` / `Ellipsis` still measure against the box. When the value is less than or equal to 0, the content box is used again.
- **`bBestFit`**: Keeps shrinking the font size until the text fits the content box. `FontSize` becomes the maximum size the text may reach, and `BestFitMinSize` is the smallest it can shrink to; if it still does not fit, overflow is allowed. `GetRenderedFontSize()` returns the font size the layout actually selected.
- **`MinDesiredWidth`**: Only gives content-sized parents a minimum width, preventing countdown digits or not-yet-arrived names from collapsing the whole row; it neither clips nor stretches glyphs.

In addition, `TextTransform` only changes the case at draw time (`None`, `ToLower`, `ToUpper`), leaving the source string unchanged; `FlowDirection` defaults to `Auto`, left to the bidirectional algorithm; `TextJustify` decides whether extra space from `Justify` goes between words or between characters, and `LastLineAlign` decides the alignment of a paragraph's last line. `bLigatures` automatically turns off ligatures when `FontSpace.X` is nonzero or per-character animation is present, because one ligature draws several characters as one glyph.

```dui
Widget Panel {
    Text Body {
        AnchorData.SizeDelta = (360, 120)
        Text = "The box is authored: the text is aligned in it, and what does not fit is handled by OverflowType."
        FontSize = 16
        OverflowType = Ellipsis
        bAutoWrapText = true
        Margin = (12, 8, 12, 8)
        LineHeightPercentage = 1.2
    }

    Text Price {
        AnchorData.SizeDelta = (120, 40)
        Text = "1,234,567"
        FontSize = 32
        bBestFit = true
        BestFitMinSize = 12
    }
}
```

**Measurement pitfall:** In a horizontal box, the parent gives text no available width when measuring along its own axis, so wrapped text first reports its single-line width and wraps only after being narrowed, making height and overflow differ from the design. Wrapped text in horizontal layouts should set `WrapTextAt` explicitly so it wraps and measures at that width; for layout details see [Layout containers, anchors and pivots](../authoring/layout.md).

<a id="rich-text"></a>

## Rich text and tag filtering

`bRichText` defaults to `false`; tags are parsed only when it is on. `RichTextTagFilterFlags` defaults to `0xffffffff`, meaning all tag classes are enabled. The filter bits include `Bold`, `Italic`, `Underline`, `Strikethrough`, `Size`, `Color`, `Superscript`, `Subscript`, `CustomTag`, `Image`, `Hyperlink`, `Language`, `Gradient`. **Filtered tags do not report an error; they are displayed as ordinary text**: for example, with `Language` off, `<lang=ja>` is drawn literally.

| Tag | Example and effect |
| --- | --- |
| `<b>`, `<i>`, `<u>`, `<s>` | Bold, italic, underline, strikethrough |
| `<size=...>` | Absolute size such as `<size=40>`, or relative size such as `<size=+18>`, `<size=-18>` |
| `<color=...>` | Color names, short/long hex (with optional alpha), `rgb(...)` / `rgba(...)` |
| `<sup>`, `<sub>` | Superscript, subscript |
| `<img=...>` | Inline image, e.g. `<img=smile,24/>`, `<img=smile,24,baseline/>`; size and alignment words can be omitted |
| `<a=Id>` | Clickable link; when the text is hit by a click it broadcasts `OnHyperlinkClicked` with `Id` as the argument |
| `<lang=ja>` | Makes the inner text choose fallback fonts and HarfBuzz glyphs for that language |
| `<gradient=Name>` | Draws a run of text with a custom style entry, project gradient preset, or CSS gradient with spaces removed |
| Any custom tag | e.g. `<City>Tokyo</City>`; used for custom styles, ruby text or character reveal |

A literal `<` is written as `&lt;` in this mode; entities take effect only in rich-text parsing, and plain text is not unescaped. Custom tag styles come from `RichTextCustomStyleData` (`UDreamUIRichTextCustomStyleData`), and inline images come from `RichTextImageData` (`UDreamUIRichTextImageData_BaseObject`). `UDreamRichTextBlock` is the corresponding control in the control library; see [The DreamUI control library](../authoring/controls.md) for its appearance and behavior entry points.

For link and custom tag regions to receive pointer hits, the text itself must have `bRaycastTarget=true`; text created in 1.1.0 does not receive hits by default, see the next section. `<gradient>` color is gated by both the style and the `Gradient` bit of `RichTextTagFilterFlags`; don't check only the style sheet.

<a id="font-types"></a>

## Font types and the default font

A font is an asset, not a direct reference to a `UFont`. The inheritance chain is:

```text
UDreamUIFontData_BaseObject           抽象基类，定义字形、整形、行高和回退接口
└─ UDreamUIFontData_FreeTypeRender     抽象，FreeType 读字体文件
   ├─ UDreamUIFontData_DistanceField   距离场字体，默认类型
   └─ UDreamUIFontData_Bitmap          位图字体，源码注明已不再维护
```

| Type | Features and limits |
| --- | --- |
| `UDreamUIFontData_DistanceField` | Default font type. `SdfSource` defaults to `OutlineMultiChannel` (MTSDF, multi-channel BGRA atlas); glyphs are scalable and support built-in effects such as outline, glow and drop shadow; `GetFontSizeLimit()` has no limit |
| `UDreamUIFontData_Bitmap` | Generates bitmap fonts from a font file; raster font size is capped at 200, and oversized text generates very large textures; source comments say new features are no longer implemented for it, and new projects should use distance-field fonts |
| `UDreamUIFontData_FreeTypeRender` | Abstract base class, handles FreeType loading, HarfBuzz shaping and dynamic font caching; `FontType` defaults to `CustomFontFile`, and the external-file switch `bUseExternalFileOrEmbedInToUAsset` defaults to `false` |

`UDreamGUISettings::DefaultFont` points to `/DreamGUI/DefaultFont_DistanceField` by default. It contains Roboto's regular, bold, italic and bold italic faces, with DroidSansFallback behind them for Chinese, Japanese and Korean; all use outline multi-channel distance fields. The default font itself has no color emoji face; for the reason and how to add one, see [Glyph packs, font diagnostics and packaging](glyph-packs.md).

Text `TextStyle` (outline, underlay/drop shadow, glow, lyric-style fill) is drawn by the built-in shader and requires the text to use an `OutlineMultiChannel` distance-field font and the project to have *Use Built-in UI Shader* enabled (`bUseBuiltInUIShader` defaults to `true`); after switching to a custom material that does not go through `MF_DreamUI_Shade`, these effects and color emoji no longer work. A font's true bold, italic and bold italic faces are referenced by its `BoldFont`, `ItalicFont`, `BoldItalicFont`; only when absent are they synthesized. Raster fonts (`Bitmap` and the `FreeTypeRender` base class) are capped at 200 by `GetFontSizeLimit()` during layout; distance-field fonts are not subject to this cap.

<a id="fallback-emoji-language"></a>

## Fallback, color emoji, language and ICU

<a id="fallbacks"></a>

### Fallback lists

A font's `Fallbacks` is an `FDreamUIFontFallback` array; each entry has `Font`, `Ranges` (code point ranges), `Cultures` (applicable languages, such as `zh-Hans`, `ja`), `Scale` and `bPreferOverPrimary`. A glyph is chosen in the order of the primary face, fallbacks matching language/range, then the remaining fallbacks; `bPreferOverPrimary` allows a fallback to come before the primary face. The legacy `FallbackFontArray` is converted automatically at asset load into `Fallbacks` with default settings. The legacy `bCultureFont` defaults to `false` and only works for Engine Font faces using the Inline loading policy; after packaging, Lazy Load / Stream faces cannot switch and will warn; new assets should use `Fallbacks.Cultures` directly.

For characters absent from the primary face and all fallbacks, DreamGUI **warns only once** per font and reports the code point (for example `has no glyph for U+4E2D`); the text shows a box or blank at that position. A Latin font you supply yourself with no Chinese, Japanese or Korean fallback is the most common trigger; the default font already carries `DroidSansFallback`. For diagnosing and fixing missing glyphs, see [Glyph packs, font diagnostics and packaging](glyph-packs.md).

<a id="language-and-icu"></a>

### Language, line breaking and phrase wrapping

`Language` defaults to an empty string, meaning the game's current language. It is the text's writing language: it affects language matching for fallback faces and HarfBuzz's `locl` glyph selection; rich-text `<lang=xx>` overrides it. **Line breaking always follows the game's current culture, not `Language`**.

`PhraseWrap` defaults to `Off`, in which case CJK text breaks per glyph rules. With `CJKDictionary`, wrapping uses ICU's CJK dictionary to keep words together (like CSS's `word-break: auto-phrase`). It is meaningful only under `VerticalOverflow` and requires the packaged ICU data to include the CJK dictionary; without the dictionary it quietly falls back to per-glyph breaking. `PhraseWrap` needs the ICU data that is actually shipped with the package; the editor always has all the data, so correct line breaking in the editor does not mean it will be correct after packaging; for ICU presets and packaging see [Glyph packs, font diagnostics and packaging](glyph-packs.md).

<a id="color-emoji"></a>

### Color emoji

`bPreferColorEmoji` defaults to `true`. For character clusters that request emoji presentation (pictographs that are emoji by default, characters with U+FE0F, flags, keycaps, skin tones, ZWJ sequences), DreamGUI first tries the color face; for ordinary text presentation it first tries the monochrome face. Color glyphs support CBDT/CBLC, sbix bitmap strikes and COLRv0 layers; glyphs with only COLRv1 or SVG data count as missing, and WOFF2 fonts cannot be loaded at all. Entries in `EmojiData` for exact sequences still take priority over color faces.

The primary font carrying color glyphs must be an `OutlineMultiChannel` distance-field font (or a bitmap font); single-channel distance-field atlases are R8 and do not retain color, so emoji fall back to `EmojiData` or the monochrome face. Color glyphs, coverage glyphs and gradient drawing all rely on DreamGUI's own shading: only when the material has the `DreamUI_ShadeMarker` parameter of `MF_DreamUI_Shade` does it go through it, and then color glyphs and coverage glyphs are obtained. The default font deliberately has no color emoji, so to display color emoji you need to add your own fallback font; for authoring and packaging steps see [Glyph packs, font diagnostics and packaging](glyph-packs.md).

<a id="raycast-target"></a>

## The 1.1.0 hit-testing change: text no longer receives pointers by default

When 1.1.0 constructs `UDreamText`, it sets `bRaycastTarget` to `false`: text is a label by default, letting pointer hits pass through it, consistent with UMG's `TextBlock` behavior. Old assets saved before `TextNotRaycastTargetByDefault` are restored to `true` during deserialization if upgraded; but `.dui` rebuilds text on every compile, and newly generated text uses `false`.

Therefore, for the whole text or its links to receive clicks, explicitly write on the `.dui`:

```dui
Text Link {
    Text = "<a=Details>Open details</a>"
    bRichText = true
    bRaycastTarget = true
}
```

The general `UDreamVisual`'s `bRaycastTarget` still defaults to `true`; this change applies only to `UDreamText`. If the text is wrapped by a button or a parent control with click behavior and only the parent needs the hit, keep `false`.

<a id="small-text-and-raster"></a>

## Small text, raster budget and performance switches

Text smaller than about 20 device pixels can be drawn from coverage glyphs with hinting instead of sampling the distance field directly:

- `UDreamGUISettings::bSmallTextCoverage` is on by default, `SmallTextMaxPixelSize` defaults to `20`; a font's own `SmallTextCoverage` can be set to `Inherit`, on or off, and a `SmallTextMaxPixelSize` greater than 0 overrides the project value. Text can use `SmallTextRaster=Off` to force all sizes to stay in the distance field.
- Effects (outline, glow, drop shadow) are drawn by the distance field while the face can be drawn by a coverage glyph; `SmallTextEffectFace` defaults to `Auto`, and `Field` keeps such text wholly in the distance field. Only `OutlineMultiChannel` distance-field fonts with coverage enabled support coverage glyphs.
- World-space canvases, custom materials that do not go through `MF_DreamUI_Shade`, transforms or clipping that coverage glyphs do not support, and text whose render layer is still moving use the distance field in those cases. `MaxCoverageCells` defaults to `4`; when coverage glyphs exceed the quota they are recycled and redrawn at a frame boundary; `SmallTextRepaintBudgetPerFrame` defaults to `512`.

| Project setting | Default | Effect |
| --- | --- | --- |
| `bAsyncGlyphRasterization` | `true` | Full distance fields are handed to worker threads once the budget is used up |
| `bImmediateGlyphPreview` | `true` | A cold glyph's final atlas cell first draws a fast single-channel preview, and the worker thread replaces the pixels in place, so a glyph exists on the first frame |
| `AsyncGlyphSyncBudgetPerFrame` | `24` | Desktop limit on full distance fields generated synchronously on the game thread per frame |
| `AsyncGlyphSyncBudgetMs` | `2.0` | Time limit for the same budget; `0` limits by count only |
| `AndroidAsyncGlyphSyncBudgetPerFrame` | `0` | Sync budget for Android and Quest; by default everything is handed to threads |
| `CoverageGlyphSyncBudgetPerFrame` | `48` | Separate per-frame sync budget for coverage glyphs |
| `MaxFontAtlasSlices` | `8` | At most 8 atlas slices per font; when exhausted the whole cache is refreshed, and text using that font is re-laid out on the refresh frame |

`DreamGUI.Text.SmallTextCoverage` defaults to `-1` (follow the project setting), `0` forces all fonts off, `1` turns on for fonts the project allows; `DreamGUI.Text.SmallTextMaxPixelSize` defaults to `0`, and greater than 0 overrides all fonts without their own cap. `DreamGUI.Text.SmallTextOnMove` defaults to `0` and controls when small text that moves off the pixel grid returns to the distance field. The incremental layout switches `DreamGUI.Text.IncrementalLayout`, `IncrementalParse`, `IncrementalMeasure`, `InPlaceDisplayList` all default to `1`; `DreamGUI.Text.VerifyIncremental` defaults to `0` and is only available in non-Shipping builds. `DreamGUI.Memory` / `DreamGUI.Memory Json` reports each font's atlas slices, GPU/CPU bytes and various glyph counts.

<a id="troubleshooting"></a>

## Text troubleshooting checklist

- **Text is clipped or overflows unexpectedly**: check `OverflowType`, `bAutoWrapText`, `WrapTextAt` and `Margin` first; wrapped text in a horizontal layout without an explicit `WrapTextAt` is first measured at single-line width. `bBestFit` allows overflow to continue below `BestFitMinSize`; it does not shrink indefinitely.
- **The button text's click area disappears after setting `bRaycastTarget` to `false`**: put the click behavior on the parent control, or restore `true` for the text that actually needs to receive pointers.
- **Chinese or Japanese shows up as boxes**: neither the primary font nor the fallbacks has that glyph; check `Fallbacks` and `Language`, and look at the once-per-font missing-glyph warning.
- **Emoji is black-and-white or has no color**: make sure the font is an `OutlineMultiChannel` distance field, the material goes through `MF_DreamUI_Shade`, and the fallback font is CBDT/CBLC, sbix or COLRv0; COLRv1/SVG and WOFF2 are not supported.
- **Small text looks blurry or thick**: check `bSmallTextCoverage`, the font's coverage settings, `SmallTextEffectFace`, and whether a custom material or world-space canvas keeps it in the distance field; use `DreamGUI.Memory` to see whether coverage glyphs are being refreshed repeatedly.
- **Line breaking changes after packaging**: the ICU packaging presets are inconsistent. CJK needs `EFIGSCJK`; Thai/Lao/Khmer/Burmese need `All`; see [Glyph packs, font diagnostics and packaging](glyph-packs.md).

For compiler diagnostic codes, logs and runtime viewing entry points see [Diagnostics and logs](../troubleshooting/diagnostics.md); for the full list of class properties and editable items, see [Reference](../Reference/index.md).
