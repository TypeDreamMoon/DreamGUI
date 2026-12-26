---
title: Shipping multilingual text
description: Collect static labels, pre-bake frequently used distance fields, test translated boxes, and author upright columns, readings, inline controls and explicit character reveals.
---

A label draws immediately under the default [font settings](fonts-and-packaging.md#cold-text-on-android).
Start with that behaviour. If a large page introduces many new glyphs at once, pre-bake the frequent
ones before cooking and install them during a loading screen. Keep the font files and their fallback
faces in the build. Player names, chat, later translations and any other uncached text still need them.

## Collect and measure

Run `DreamGlyphBake` once per game language and MTSDF family in the build step before cooking. Use
absolute file paths and the object paths of saved Unreal assets. This PowerShell example assumes
`$Editor`, `$Project` and `$Root` identify the command-line editor, project file and project directory.

```powershell
foreach ($Language in 'en', 'ja', 'zh-Hans') {
    & $Editor $Project -run=DreamGlyphBake "-culture=$Language" -unattended -NullRHI `
        "-Dui=$Root/DreamSource/UI" "-Rows=$Root/Build/Labels.tsv" `
        "-Table=/Game/UI/ST_Menu.ST_Menu" "-Blueprint=/Game/UI/WBP_Menu.WBP_Menu" `
        "-Out=$Root/Content/Glyphs/$Language.dgp" -Limit=256 -Strict
    if ($LASTEXITCODE -ne 0) { throw "Text checks failed for $Language" }
}
```

All source switches are optional individually. Supply at least one nonempty source. Each accepts a
comma-separated list. Run separate jobs for different fonts with `-Font=/Game/UI/F_Menu.F_Menu`.
Omitting it uses the project's default font.

| Source | What the commandlet reads |
| --- | --- |
| `-Dui=` | A file or a directory searched recursively. Style and resource libraries can omit the root. A widget class still requires its hierarchy. The parser reads literal property strings, including lists and map values, components, styles and resource values. This deliberately includes some non-display strings. Bindings do not execute. Use compiled assets or translated rows for localized values. |
| `-Table=` | A String Table asset. Each key is looked up as localized `FText` in the process culture. Load the game's localization resources before collecting. Missing translations can fall back to source strings. |
| `-Blueprint=` | Direct `FText` fields on widget templates and the generated class default, plus saved `UDreamText` visuals with their size, language, font style, rich text data and readings in the chosen family. It does not spawn the screen, execute a graph or resolve parent constraints. |
| `-Rows=` | UTF-8 tab-separated measurements for the actual available content area, with margins already removed. Use these for fit checks. |

The seven columns are language, source id, size, width, height, flags and content. Use the exact
language the engine resolves, or `*` for every language. A zero dimension has no fit limit.
Use `plain`, `wrap`, `rich`, `vertical` or a combination such as `rich+wrap`. Spell an embedded line break
as `\n`. Start comments with `#`. The example contains real tabs.

```text
#culture	id	size	width	height	flags	text
en	Menu.Start	24	144	44	plain	Start
ja	Menu.Start	24	144	44	plain	はじめる
zh-Hans	Intro	28	180	110	vertical+wrap	风吹过夏天
*	Shop	22	240	64	rich+wrap	<b>24</b> / 100
```

Check the language column of `<output>.dgp.tsv` first. For each source the report gives line or column
count, measured width and height, overflow and distinct missing code points. It measures the layout
boxes, excluding paint effects. A glyph index of zero is reported against its input element. For
a multi-code-point cluster, inspect the original sequence too. `-Strict` returns 2 after writing the
report when any row overflows or lacks a glyph. An existing pack remains in place. Stop the build on
any nonzero result. Input, raster and file errors return 1.

`-Limit=N` keeps the N most frequent shaped fields. Zero or omitted includes all. The pass counts
occurrences across the supplied sources, so avoid feeding a source twice when ranking matters.
Full strings retain contextual forms, ligatures and culture-specific fallback choices. A pack
contains the original four-channel pixels and metrics for each included face and glyph. It has a
256 MiB size limit. Colour emoji and size-dependent hinted coverage remain dynamic. Check your
font licence before distributing a pack.

## Install, warm and inspect

Stage the pack directory as UFS. In the project's `Config/DefaultGame.ini` add this entry to the
existing packaging section.

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsUFS=(Path="Glyphs")
```

Call the Blueprint functions **Load Glyph Pack** and **Warm Text** on the game thread. C++ includes
`Core/Text/DreamGlyphPack.h`. Pass the same distance-field font asset the label uses.

```cpp
int32 Inserted = 0;
const bool bLoaded = UDreamGlyphLibrary::LoadGlyphPack(
    Font, TEXT("Glyphs/ja.dgp"), TEXT("ja"), Inserted);
const int32 Misses = UDreamGlyphLibrary::WarmText(Font, PlayerTitle, TEXT("ja"), 32.f);
```

An empty language uses the current language. Switch the culture before installing its pack.
The loader checks format, checksum, language, raster settings and bytes of the used faces before
insertion. Existing and pending fields keep their cells. If insertion exhausts atlas space, earlier
inserts remain usable and the function returns false. `Inserted` gives the actual count. Installation
is synchronous and reads the entire pack. Keep it off the frame that opens the menu. The regular
atlas budget and flush policy still apply. Fields evicted later can regenerate normally.

`WarmText` submits a string through normal shaping and the project's worker budgets. A miss may still
be pending when it returns. Visible text keeps its first-frame preview. Never wait for a worker on
the frame displaying a label.

Run `DreamGUI.Memory Json` before and after opening the page. Each font reports lifetime field
lookups served from cache (`fieldHits`, including previews), uncached requests (`fieldMisses`),
successful imported cells (`bakedGlyphs`) and current worker jobs (`pendingGlyphs`, including
colour and coverage). `fieldGlyphs` counts resident fields. Compare counter deltas across the same
interaction and check the atlas CPU and GPU bytes against the device budget.

## Author labels

- **Ruby.** Enable rich text and give the label `<City>東京</City>`. Set the `RubyReadings` map
  entry `City` to `とうきょう` or use `SetRubyReadings`. The plain reading uses the same font and
  label language at 45% size and shrinks to the span. It sits above horizontal text and to the
  right of a column. A nonempty map reserves 0.65 em per line. A span crossing lines gets its
  reading over the first piece. Use short, non-overlapping tags. Reading glyphs add no body
  character events or caret stops.
- **Upright columns.** Set `VerticalText` with `SetVerticalText(true)`. A column runs down the
  available height and wraps to its left. Latin stays upright as well. This display mode uses
  horizontal font forms. Vertical OpenType alternates, vertical underline and strike, vertical
  editable fields and rotated Latin runs are outside its scope. Columns and annotations perform
  a full layout on changes. Ordinary horizontal labels retain the incremental path.
- **Inline controls.** In the rich text image data set the `Action` entry's `WidgetClass` to a
  Dream button or a custom Dream user widget. Give `WidgetSize` its desired aspect ratio. Use
  `<img=Action,30/>` to allocate a 30-unit-high slot. The child handles input and focus through
  the regular hierarchy. The same slot, class and name retain the instance on reflow. Removing
  the slot destroys the child. Avoid recursive widget classes. Entries without a widget class
  still use sprite frames.
- **Explicit reveal.** Use `A<Word>BC</Word>D` and call `SetCharacterReveal("Word", 0, 4)` on
  the attached label before its first paint. Advance the second argument from 0 to 2 to fade
  and raise B and C while A and D stay visible. `None` targets the whole label. A name selects
  the first matching tag. No clock starts automatically. `OnCharacterShownBP` and the native
  `OnCharacterShown` report each newly completed visible element in visual order, with its
  zero-based visible index and layout source offset. Seeking backwards is silent and replay
  fires events again. Whitespace, inline children and ruby readings are independent of the
  reveal. This is a visual effect. Disable interaction separately if hidden links must be
  inaccessible. `ClearCharacterReveal` and replacing the text restore standard rendering.

## Input and release checks

Keep editable fields horizontal. `UUITextInput` registers a Slate input method context and projects
caret bounds to desktop pixels. The marked composition has its own underline and undo step. On
platforms requiring a virtual keyboard, choose the focus trigger and dismissal policy on the field.
The pad's configured accept key submits an edit. A repeat of the key that started editing is ignored.
A controller alone does not provide a desktop character-entry keyboard.

Run `DreamGUI.Text.GlyphPack`, `DreamGUI.Text.Production` and `DreamGUI.Text.FirstFrame`.
Also exercise `DreamGUI.TextInput` and `DreamGUI.RichText` for composition, Tab, D-pad, disabled
controls and scaled hit targets. Device checks still matter. On a scaled display compose a mixed
CJK and Latin string, move and cancel a candidate, commit and undo once. On a controller enter and
leave an edit, navigate to the inline control and confirm once after reflow. Verify the target
package contains the [ICU data and font files](fonts-and-packaging.md) and compare a cold open
and a warmed open on the actual target.
