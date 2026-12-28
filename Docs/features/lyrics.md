---
title: "Lyrics"
description: "Building an LRC or TTML karaoke view with UDreamLyricsView: word-by-word fill, spring-driven motion, where to attach the component, driving it from an audio clock, the parsing library and data structures, the tiered parameter defaults, and the 1.1.0 boundaries."
---

`UDreamLyricsView` is a behavior component in `DreamGUIExtensions`. The plugin calls it an Apple Music-style lyrics view: each lyrics line is a `UDreamText`, the current line stays at a fixed height in the view, and other lines slide up and down on springs; the word being sung lights up one by one through the text's fill channel, and lines farther from the current line are softer and fainter.

Add the component to the "lyrics box" control: the control's width narrows to the width of a lyrics line, and its height is the visible area. Lyrics lines and translation lines are created and destroyed by the component itself; there is no need to place texts in the hierarchy in advance.

It is not a visual itself and has no `.dui` visual tag. Add this component in Blueprint, or call `AddComponent<UDreamLyricsView>()` in C++.

<a id="look-and-draw"></a>

## Appearance and drawing

- **One text control per line**: each lyrics line creates a `UDreamText` child control, stretched horizontally to the lyrics box width minus `HorizontalPadding` on both sides, with its vertical height set to that line's desired height; when there is a translation and `bShowTranslation` is on, the translation gets its own text control placed below the line.
- **Current line fixed**: the top of the current line is placed at `ActiveLineAnchor` (a fraction of the view height), and the other lines are arranged above and below it by line height and `LineSpacing`. When the current line changes, all lines recompute their target positions.
- **Spring motion**: position and scale each use their own `FDreamSpringParams` (`Mass`, `Stiffness`, `Damping`). Changing the target mid-flight preserves velocity, so when switching the current line the lyrics lines continue sliding at their existing velocity rather than starting from rest. For spring advancement and rest detection see [Animation: tweens, timelines, motion and visual states](animation.md).
- **Fill lighting**: the word being sung uses the fill channel of `UDreamText` (`SetFillProgress`, `SetFillSegments`, `ClearFillSegments`) to distinguish the lit part from the unlit part. This effect is drawn by the built-in shader of `TextStyle` (`FDreamTextStyle`), requiring a distance-field font and *Use Built-in UI Shader*; after switching to a custom material that does not go through the built-in shader, neither fill nor glow appears; see [Text layout, fonts and rich text](text.md) for details.
- **Depth by distance**: non-current lines scale to `InactiveScale`; the current line is fully opaque, lines already sung use `SungAlpha`, unsung lines use `InactiveAlpha`; each line farther from the current line adds `BlurPerLine` em to `TextStyle.FaceSoftness`, up to `BlurMaxLines` lines.
- **Second voice (duet)**: lines with `bSecondary` are right-aligned and the line control's pivot moves to the right; harmony lines (`bBackground`) scale down by `BackgroundLineScale`.

<a id="entry-points"></a>

## Entry points

<a id="view-members"></a>

### Members on the view

| Member | Effect |
| --- | --- |
| `SetLyrics(const FDreamLyrics&)` | Replace the lyrics. Only stores the data and resets lines and the current line; line controls are rebuilt on the next `Tick`. |
| `LoadLRC(const FString&)` / `LoadTTML(const FString&)` | Convenience entry points that parse and replace the lyrics, returning whether parsing succeeded. On failure the old lyrics are kept; `LoadTTML` writes the parser error as a Warning to the `DreamGUI` log category, while `LoadLRC` provides no error text. |
| `RebuildLines()` | Immediately destroys and rebuilds line controls for the current `Lyrics`. It is called automatically by `Tick` after `SetLyrics`, and can also be called manually. |
| `SetTime(float)` / `GetTime()` | The audio clock entry point. Time is in seconds; negative values are treated as 0; the playback position is determined by this and the self-running mode together. |
| `Seek(float)` | Sets the time and makes the next frame snap layout and opacity directly, without slide animation; suitable for dragging a progress bar or clicking a lyric to jump. |
| `Play()` / `Pause()` / `bPlaying` / `PlaybackRate` | Self-running mode. `bPlaying` defaults to `false`, that is, driven by an external clock by default; `Play()` only sets `bPlaying` to `true`, after which each frame advances by `DeltaTime * PlaybackRate`. |
| `OnActiveLineChanged` | Delegate broadcast when the current line changes (`FDreamLyricsLineChangedEvent`), with the new line number as the argument; when jumping back before the first line it receives `INDEX_NONE`, i.e. `-1`. |
| `GetActiveLineIndex()` / `GetLineCount()` / `GetLineText(int32)` | Query the current line, line count, and the `UDreamText*` corresponding to a line; `GetLineText` returns `nullptr` for an invalid line number. |

`Seek` and `SetTime` only handle time; to change the lyrics text, font, font size or translation switch, call `SetLyrics` / `RebuildLines` again (see the limits below).

<a id="parsing-library"></a>

### Parsing library and data structures

The parsing functions are on `UDreamLyricsLibrary` (a `UBlueprintFunctionLibrary`), not on the view; the view's two `Load*` methods only do "parse + `SetLyrics`".

| Function | Notes |
| --- | --- |
| `ParseLRC(Text, OutLyrics)` | Parses LRC / enhanced LRC; returns `true` when at least one line is obtained; there is no error output parameter. |
| `ParseTTML(Xml, OutLyrics, OutError)` | Parses Apple Music / AMLL-style TTML; on failure writes the reason into `OutError` and returns `false`. |
| `ParseTime(Text, OutSeconds)` | A C++ helper function, not a Blueprint node. Accepts forms such as `hh:mm:ss.mmm`, `mm:ss.mmm`, `ss.mmm`, `123ms`, `1.5s`. |

The parse result is the following three structs, which can be read and written directly in C++ or Blueprint and then passed to `SetLyrics`:

| Type | Fields | Notes |
| --- | --- | --- |
| `FDreamLyrics` | `Lines` | All lines; `FindLineAtTime(Time)` returns the last line that has started, or `INDEX_NONE` if none (it does not skip background lines). |
| `FDreamLyricLine` | `Words`, `StartTime`, `EndTime`, `Translation`, `Roman`, `bSecondary`, `bBackground` | `GetText()` concatenates the words' text in order; `Duration()` is the difference between start and end. `Translation` / `Roman` are the translation and romanization; `bSecondary` is the second voice; `bBackground` is a harmony line. |
| `FDreamLyricWord` | `Text`, `StartTime`, `EndTime` | A word or syllable; `Duration()` is the difference between start and end. |

<a id="input-formats"></a>

## The two input formats

<a id="lrc"></a>

### LRC and enhanced LRC

- A line starts with `[mm:ss.xx]` followed by the body text; several time tags can precede the same body text, for example `[00:12.00][00:40.00]chorus`, parsed into two lines.
- Other square-bracket tags (`[ar:...]`, `[ti:...]`, etc.) are skipped as metadata; text lines with no valid time tag are ignored.
- Enhanced LRC marks word start times inside the body with `<mm:ss.xx>`, for example `[00:14.20]<00:14.20>Hel<00:14.60>lo`; a lyric line without in-line word time tags counts as one word covering the whole line.
- A line's end time is the next line's start time, and the last line is its start time plus 5 seconds; a word without an end time takes the next word's start time, and the last word takes the line end time.
- LRC carries no translation, romanization, second voice or harmony information; the corresponding fields stay empty or `false`.

```text
[00:12.00]Hello
[00:14.20]<00:14.20>Hel<00:14.60>lo
```

<a id="ttml"></a>

### TTML

- The input must be TTML containing `<body>`; without `<body>`, `OutError` is `no <body>`. XML errors such as comments, processing instructions, declarations or unclosed tags are also returned through `OutError`.
- `<p begin end>` is a line and `<span begin end>` is a word. When no timed word is found inside a `<p>`, its text becomes a single word covering the line's start and end times.
- The primary voice is determined by the `xml:id` of the first `<agent>` in `<head>`; when a `<p>`'s `ttm:agent` differs from it, that line gets `bSecondary=true`.
- Harmony uses `<span ttm:role="x-bg">`. It does not mix into the current line; instead it generates a separate `bBackground=true` line after the parent line, reading its time from its own `begin` / `end`, and using the parent line's start/end or the first/last word's time when omitted.
- Spans with `ttm:role="x-translation"` write into `Translation`, and `ttm:role="x-roman"` writes into `Roman`; neither participates in lighting as a lyrics word.
- When a word lacks `begin` / `end`, the line's start/end time is used as fallback; after parsing, lines are stably sorted by `StartTime`; returns `true` when at least one line is obtained.
- Nesting depth is limited to 256 levels; deeper structures fail to parse with an error instead of exhausting the call stack.

```xml
<p begin="00:00:12.000" end="00:00:16.000">
  <span begin="00:00:12.000" end="00:00:12.500">Hel</span>
  <span begin="00:00:12.500" end="00:00:13.000">lo</span>
  <span ttm:role="x-translation">你好</span>
</p>
```

<a id="timing-and-fill"></a>

## Time, the current line and fill

<a id="active-line"></a>

### The current line and layout

- The current line is the **last non-harmony line that has started (`StartTime <= CurrentTime`)**; before the first line starts it is `INDEX_NONE`. Harmony lines never become the current line, but they still take part in layout, staggering and fill.
- Line height is determined by the text's desired height, plus the translation's desired height when there is a translation; adjacent lines are separated by `LineSpacing`. All line positions are calculated relative to the current line, so that the current line's top lands exactly at `ActiveLineAnchor`.
- Targets after the current line changes: the current line scales to 1 and other lines scale to `InactiveScale`; lines whose position target changes start after a delay based on distance from the current line, the delay being `StaggerSeconds * min(distance, StaggerMaxLines)`.
- Opacity is smoothed by `AlphaSmoothing`: the interpolation factor on normal frames is about `DeltaTime / AlphaSmoothing * 3` (clamped to 0..1); the current line targets 1, already-sung lines target `SungAlpha`, unsung lines target `InactiveAlpha`.
- Softness is tiered by distance from the current line; when the tier changes, `TextStyle.FaceSoftness` is reset to `original value + BlurPerLine * min(distance, BlurMaxLines)` and also written to the translation text.

<a id="fill"></a>

### Word-by-word fill and emphasis

- When a line is within its own time window `[StartTime, EndTime)` and has words, each word gets a fill interval: the word's start and end code points are located by "character index" (a surrogate pair counts as one character), and progress within the word is `(CurrentTime - word start) / word duration`, clamped to 0..1; words with progress 0 or 1 are still kept in the interval.
- When the line is outside its time window, the whole line uses `SetFillProgress`: 0 before the line's end has been reached, 1 when sung to or past the line's end; intervals used earlier are cleared first.
- Words with a duration (`Duration >= EmphasisMinDuration`, default 1 second) get extra glow at the midpoint of singing: `GlowBoost = EmphasisGlowBoost * sin(progress * π)`, returning to 0 at progress 0 and 1 and peaking at 0.5. `GlowBoost` is added proportionally to `TextStyle.GlowWidth` (1 means double width); the default `EmphasisGlowBoost = 3`, so the glow width at the peak is about 4 times the original.
- The component sets a faint permanent glow on `TextStyle` by default: `GlowColor = (255, 255, 255, 110)`, `GlowWidth = 0.05`, `GlowPower = 2.0`; the unlit fill part is controlled by `FillDimAlpha = 0.35`, `FillFadeWidth = 0.25`. All of these can be changed in the component's `TextStyle`.

<a id="idle-settle"></a>

### Settling after pause

Once self-running or external time stops and the layout has snapped, nothing changes per frame: after more than `AlphaSmoothing * 4 + 0.25` seconds (default 1.25 seconds) since the last changing frame, the component skips the entire update and keeps only an idle Tick. Calling `SetTime`, `Seek`, `Play` or rebuilding lines wakes it again; dragging the timeline while paused therefore still takes effect immediately.

<a id="parameters"></a>

## Tiered parameters

The following are the 1.1.0 header defaults; values with ranges are editor Clamps.

| Group | Property | Default | Effect |
| --- | --- | --- | --- |
| Content | `Lyrics` | empty | Current lyrics data, usually written by `LoadLRC` / `LoadTTML` / `SetLyrics`. |
| Content | `Font` | empty | Lyrics font; when empty, the text's default font (the default font in Project Settings) is used. |
| Content | `FontSize` | `36` | Main lyrics font size, minimum 1; background and translation multiply further scale on top. |
| Content | `BackgroundLineScale` | `0.7` | Ratio of the background line font size to `FontSize` (0.1–1). |
| Content | `TextColor` | white | Line text color. |
| Content | `TextStyle` | see above | Fill, outline, drop shadow, glow and other styles; the component writes the lyrics fill and permanent glow defaults at construction. |
| Content | `EmphasisGlowBoost` | `3` | Ratio added to glow width as extra emphasis for long words, minimum 0. |
| Content | `EmphasisMinDuration` | `1` second | A word gets emphasis glow only when its duration reaches this, minimum 0. |
| Content | `bShowTranslation` | `true` | Whether to create a translation text control for lines that have a translation. |
| Content | `TranslationScale` | `0.6` | Ratio of the translation font size to `FontSize` (0.1–1). |
| Layout | `ActiveLineAnchor` | `0.25` | Position of the current line's top within the view height, measured down from the top (0–1). |
| Layout | `LineSpacing` | `24` | Spacing between adjacent lines, minimum 0. |
| Layout | `HorizontalPadding` | `16` | Margin left on each side of the line text, minimum 0; line width is view width minus twice this value. |
| Motion | `PositionSpring` | `(1, 120, 18)` | `Mass / Stiffness / Damping` of the line position spring. |
| Motion | `ScaleSpring` | `(1, 150, 20)` | `Mass / Stiffness / Damping` of the line scale spring. |
| Motion | `StaggerSeconds` | `0.04` | Start delay for each additional line away from the current line, minimum 0. |
| Motion | `StaggerMaxLines` | `8` | Number of lines after which the accumulated delay stops increasing, minimum 0. |
| Motion | `InactiveScale` | `0.92` | Scale of non-current lines (0.1–1). |
| Motion | `InactiveAlpha` | `0.55` | Opacity of unsung non-current lines (0–1). |
| Motion | `SungAlpha` | `0.35` | Opacity of already-sung non-current lines (0–1). |
| Motion | `BlurPerLine` | `0.04` em | `FaceSoftness` added per line farther away, minimum 0; 0 turns softness off. |
| Motion | `BlurMaxLines` | `4` | Maximum number of lines the softness accumulates over, minimum 0. |
| Motion | `AlphaSmoothing` | `0.25` seconds | Opacity roughly converges over this time, minimum 0.01 seconds. |
| Playback | `bPlaying` | `false` | Whether it self-runs; off by default, driven by `SetTime`. |
| Playback | `PlaybackRate` | `1` | Playback rate while self-running, minimum 0. |

<a id="setup"></a>

## Wiring it up

1. In the widget Blueprint you built, choose a control as the lyrics box; give it a definite width and height, where width determines the wrapping width of the lyrics lines and height the visible range. Add the `UDreamLyricsView` component in Blueprint, or use `AddComponent<UDreamLyricsView>()` in C++.
2. Set the font, font size, `TextStyle`, current line anchor and motion parameters as needed; load the lyrics text with `LoadLRC` / `LoadTTML` (the text comes from your resources or the network, and the component only accepts strings), or call `UDreamLyricsLibrary::Parse*` first, adjust word timings, then `SetLyrics`.
3. Keep `bPlaying = false` and call `SetTime(current playback seconds)` when the audio clock updates each frame; do not both `Play()` and call `SetTime` every frame, because the two would add up.
4. For preview or when there is no audio system, call `Play()`, adjust speed with `PlaybackRate`, and pause with `Pause()`; to click a lyric to jump use `Seek(seconds)`, not `SetTime`, if you expect it to skip animation.
5. To drive external effects that follow the current line, bind `OnActiveLineChanged` (for event binding syntax see [Event routes, bindings and viewmodels](../authoring/bindings.md)); to modify a particular line's text or style separately, use `GetLineText(line number)` to get the `UDreamText*`.

```cpp
// 给歌词框控件加组件（蓝图里用 Add Component 也可以）
UDreamLyricsView* View = Frame->AddComponent<UDreamLyricsView>();
View->LoadLRC(LrcText);          // 或 View->LoadTTML(TtmlXml);

// 音频时钟每帧更新；默认 bPlaying=false，不需要调用 Play
View->SetTime(AudioSeconds);
```

<a id="limits"></a>

## Limits and troubleshooting

- **Failed parsing keeps the old lyrics**: `LoadLRC` has no error text to read on failure; `LoadTTML` prints a Warning in the `DreamGUI` log category with content from `OutError` (for example `no <body>` or an XML reader error). Both parse results require at least one line; TTML nesting deeper than 256 levels fails.
- **Romanization is not displayed**: `FDreamLyricLine::Roman` is parsed by TTML, but the view only creates a translation text control for `Translation` and does not display `Roman`; when `bShowTranslation` is off or the translation is empty, the translation control is not created at all.
- **Appearance properties changed at runtime require a rebuild**: changing component properties in the editor marks it dirty and rebuilds on the next Tick; changing `Font`, `FontSize`, `BackgroundLineScale`, `TextColor` or `bShowTranslation` directly at runtime does not rebuild automatically, so call `RebuildLines()` once after changing them. `SetTime` / `Seek` only change the time.
- **Fill and glow depend on the built-in text shader**: they need a distance-field font and valid built-in drawing for `TextStyle`; after switching to a custom material the lyrics still switch lines and move with time, but there is no word-by-word lighting or emphasis glow. See also [Text layout, fonts and rich text](text.md).
- **CJK line breaking**: line text always uses `CJKDictionary` phrase wrapping and allows vertical overflow; the packaged ICU must include the CJK dictionary, otherwise it silently falls back to per-glyph wrapping, and the result may not be the word-segmented wrapping you want.
- **No virtualization**: every line (and every translation) is an independent `UDreamText` child control; reflow and fill traverse all lines every frame. With many lyrics lines the control count and draw calls rise accordingly; do not rebuild every frame.
- **Boundaries of manual child controls**: the component only destroys and rebuilds the line controls it created itself; do not rely on adding your own lines into the same lyrics box for layout, since the component's line height, spacing and current-line positioning only account for its own lines.
- **`OnActiveLineChanged` is broadcast only on change**: `SetLyrics` resetting the current line does not broadcast proactively; when the lyrics are empty or the first line has not started, the index is `INDEX_NONE`, so check before use; `GetLineText` returns null for an invalid line number, so check that too.
- **Module origin**: the copyright header of this component and parsing library is `2026-Present TypeDreamMoon`; it is one of the few modules in the plugin that do not come from upstream LexUI, not a port of an old upstream control; this page and the [API reference](../Reference/index.md) are authoritative.
