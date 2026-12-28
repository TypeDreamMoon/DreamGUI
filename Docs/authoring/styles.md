---
title: "Control styles and style sheets"
description: "This page explains the controls' `F*Style` structs, `StyleSource` and style sheet variants, per-field override bits, face brushes and image brushes, and what these appearance items correspond to in UMG."
---

A `Dream*` control's tree is built by code, and nobody can open it and change colours in the hierarchy, so every appearance decision has to be a knob — these knobs are gathered in each control's **`F*Style` struct**, shaped after Slate's `FButtonStyle`. The division is fixed:

- **Appearance in the style**: a button's colours, corner radius, padding and state images are fields of `FDreamButtonStyle`;
- **Behaviour on the control**: when it counts as a click (`ClickMethod`) and which mouse buttons it accepts (`AcceptedMouseButtons`) are properties of `UDreamButton` itself.

For the control library itself see [The DreamUI control library](controls.md). **First keep three identically named concepts apart**: `.dui`'s `style Name { … }` is the language's named property lines (see [Writing interfaces in .dui text](dui.md#styles)); what this page talks about is the control's `Style` property; `UDreamUIStyleSheet` is the project-level style sheet asset.

<a id="style-structs"></a>

## Style structs

Every control has a `Style` property typed as its family's struct; the project style sheet has a default value and a named variant table for each family.

| Control | Style struct | Fields in the style sheet |
|---|---|---|
| `UDreamButton` | [`FDreamButtonStyle`](../Reference/DreamButtonStyle.md) | `Button`, `ButtonVariants` |
| `UDreamToggle` | [`FDreamToggleStyle`](../Reference/DreamToggleStyle.md) | `Toggle`, `ToggleVariants` |
| `UDreamRadioButton` | [`FDreamRadioButtonStyle`](../Reference/DreamRadioButtonStyle.md) | `RadioButton`, `RadioButtonVariants` |
| `UDreamInputKeySelector` | [`FDreamInputKeySelectorStyle`](../Reference/DreamInputKeySelectorStyle.md) | `InputKeySelector`, `InputKeySelectorVariants` |
| `UDreamSlider` | [`FDreamSliderStyle`](../Reference/DreamSliderStyle.md) | `Slider`, `SliderVariants` |
| `UDreamSpinBox` | [`FDreamSpinBoxStyle`](../Reference/DreamSpinBoxStyle.md) | `SpinBox`, `SpinBoxVariants` |
| `UDreamProgressBar` | [`FDreamProgressBarStyle`](../Reference/DreamProgressBarStyle.md) | `ProgressBar`, `ProgressBarVariants` |
| `UDreamThrobber` | [`FDreamThrobberStyle`](../Reference/DreamThrobberStyle.md) | `Throbber`, `ThrobberVariants` |
| `UDreamTextInput`, `UDreamEditableText`, `UDreamMultiLineEditableText` | [`FDreamTextInputStyle`](../Reference/DreamTextInputStyle.md) | `TextInput`, `TextInputVariants` |
| `UDreamRichTextBlock` | [`FDreamRichTextStyle`](../Reference/DreamRichTextStyle.md) | `RichText`, `RichTextVariants` |
| `UDreamListView` | [`FDreamListStyle`](../Reference/DreamListStyle.md) | `List`, `ListVariants` |
| `UDreamTileView` | [`FDreamTileViewStyle`](../Reference/DreamTileViewStyle.md) | `TileView`, `TileViewVariants` |
| `UDreamTreeView` | [`FDreamTreeViewStyle`](../Reference/DreamTreeViewStyle.md) | `TreeView`, `TreeViewVariants` |
| `UDreamScrollBox` | [`FDreamScrollBoxStyle`](../Reference/DreamScrollBoxStyle.md) | `ScrollBox`, `ScrollBoxVariants` |
| `UDreamScrollBar` | [`FDreamScrollBarStyle`](../Reference/DreamScrollBarStyle.md) | `ScrollBar`, `ScrollBarVariants` |
| `UDreamBorder` | [`FDreamBorderStyle`](../Reference/DreamBorderStyle.md) | `Border`, `BorderVariants` |
| `UDreamExpandableArea` | [`FDreamExpandableAreaStyle`](../Reference/DreamExpandableAreaStyle.md) | `ExpandableArea`, `ExpandableAreaVariants` |
| `UDreamTabView` | [`FDreamTabViewStyle`](../Reference/DreamTabViewStyle.md) | `TabView`, `TabViewVariants` |
| `UDreamDialog` | [`FDreamDialogStyle`](../Reference/DreamDialogStyle.md) | `Dialog`, `DialogVariants` |
| `UDreamMenuAnchor` | [`FDreamMenuAnchorStyle`](../Reference/DreamMenuAnchorStyle.md) | `MenuAnchor`, `MenuAnchorVariants` |
| `UDreamDropdown` | [`FDreamDropdownStyle`](../Reference/DreamDropdownStyle.md) | `Dropdown`, `DropdownVariants` |
| `UDreamRingMenu` | [`FDreamRingMenuStyle`](../Reference/DreamRingMenuStyle.md) | `RingMenu`, `RingMenuVariants` |

`UDreamNativeWidgetHost` has no style: its only knob, `ResolutionScale`, is a fidelity-versus-memory trade-off for a hosted UMG widget, and a style sheet means nothing for it.

A few conventions that run through all styles:

- **Colours are `FColor`**, across the whole style family.
- **Fonts are `Font`**: a font data asset next to `FontSize`, used by the styles of controls that draw text themselves — text input, spin box, rich text, expandable area (header) and ring menu (entries and centre title). When `Null`, the project default font is used.
- **Buttons have no text style.** Buttons do not draw text themselves; the label is content the host puts into the hole, so `FDreamButtonStyle` has no `LabelColor` or `FontSize`. Where a control supplies the label itself, that control's own style says so, for example `FDreamDialogStyle::ButtonLabelColor`.
- **Disabled and focused colours are style states too**: pushing a focused colour turns on the selectable's focus visuals, so gamepad navigation always lands on something that responds.

<a id="style-source-and-variants"></a>

## Where appearance comes from: `StyleSource`

Every control has two properties deciding which style to use:

| Property | Meaning |
|---|---|
| `StyleSource` | `ProjectStyleSheet` (default): resolve from the project style sheet; `ProjectStyleSheetOverride`: the style sheet's values plus the fields this instance has **ticked**; `Inline`: use this instance's own `Style` entirely. |
| `StyleVariant` | A named entry in the style sheet (such as `"Danger"`, `"Compact"`); empty means the family default. Only meaningful when resolving from the style sheet. |

The project style sheet is the default: a code-built control has no tree to open and recolour, and without a project-level answer every instance would become a hand-tuned fork.

**When the project has no style sheet**, the instance's own `Style` is the effective appearance — whatever `StyleSource` says. This is also why `Style` stays editable and is not greyed out by `StyleSource`.

<a id="per-field-override-bits"></a>

### Per-field override bits

Every field of every style struct has a `bOverride_<Field>` bit next to it, following the `FPostProcessSettings` convention: in the details panel it is a tick beside the value, and unticked values show greyed out (but still shown — it is what this instance would push if ticked). Merging respects only these bits:

- **Variants**: the family default, plus the fields the variant has ticked. An unticked field means "follow the family default"; there is no Parent pointer and no inheritance with cycles to check.
- **`ProjectStyleSheetOverride`**: the style resolved from the style sheet, plus the fields this instance has ticked.

All bits are **ticked by default**. That keeps existing content byte-for-byte unchanged: a variant with every bit ticked is the full fork it has always been. Conversely, switching to `ProjectStyleSheetOverride` without unticking anything is the same as `Inline`; to follow a style sheet field you must untick it. In `.dui`, use `Style.bOverride_Y = false` to turn a bit off.

<a id="in-dui-and-at-runtime"></a>

### In `.dui` and at runtime

```dui
class /Game/UI/WBP_DeleteSave

HorizontalBox Root {
    Spacing = 16

    Native.Button Delete {
        StyleVariant = "Danger"
        Text { Text = "Delete" }
        OnClicked -> HandleDelete
    }
    Native.Toggle AutoSave {
        StyleSource = Inline
        Style.TickChecked = #FF3355
    }
}
```

`Style.TickChecked = #FF3355` writes only that one field of the instance's own `Style` and changes nothing else. `.dui` never changes `bOverride_` bits, so `Style.X = v` does not turn `bOverride_X` on; fortunately every bit starts ticked. Whether a value is used depends on `StyleSource`:

- **`Inline`**, or no style sheet in the project: the instance's `Style` applies as a whole, without reading the bits. So when the project has a style sheet, the example above must write `StyleSource = Inline`.
- **`ProjectStyleSheet`** (the default) with a style sheet in the project: the instance's `Style` is **ignored**. `Style.X` lines in the file compile but change nothing; write `StyleSource = Inline` or pick a style sheet entry with `StyleVariant`.
- **`ProjectStyleSheetOverride`**: the style sheet as a base, with the instance's **ticked** fields on top. Since fields start ticked, fields you did not write also override with their own struct defaults; to follow a style sheet field, untick it one at a time, one line each. A bit turned off is not turned on by writing `Style.X`.

At runtime, `SetStyle`, `SetStyleSource` and `SetStyleVariant` all push again immediately — changing the source without re-resolving would wait until something else happened to trigger a push. If you change the `Style` struct in place, call `ApplyStyle` yourself once. Note that `SetStyle` writes the instance's `Style`: when a style sheet is in force, writing an inline style shows no change; the push runs, but `StyleSource` still wins.

<a id="project-stylesheet"></a>

## Project style sheets

`UDreamUIStyleSheet` is a `UDataAsset`: the project agrees here on how controls look. One default value per family plus one named variant table is all a control needs to know — which family, and optionally a name.

1. Create a data asset in the Content Browser, choosing `DreamUIStyleSheet` as the class.
2. In the Assets category of *Project Settings ▸ Plugins ▸ Dream GUI*, point **Default Style Sheet** at it (`UDreamGUISettings::DefaultStyleSheet`).
3. Controls that need a different look set `StyleVariant`; instances that need full customisation switch to `Inline` or `ProjectStyleSheetOverride`.

A few things worth knowing:

- **The plugin ships no default style sheet.** A project without a style sheet is a supported state, not a missing piece: the struct's own C++ defaults are the built-in theme.
- **`DefaultStyleSheet` is a `TSoftObjectPtr<UDataAsset>`**, because the core module does not know the control library's types; the picker lists only style sheets, and `UDreamUIStyleSheet::GetProjectSheet()` does the conversion. It loads the first time it is called; when unset it returns null, which callers read as "use inline defaults", not an error.
- **Resolution looks up by name**, as with Slate style sets; replacing the theme asset wholesale at runtime is not supported. Individual controls can still re-resolve and re-push immediately through `StyleSource` / `StyleVariant`.
- **A misspelt variant name falls back to the family default** instead of failing: something is always visible on screen, and almost always it is right. For that reason a typo does not report an error either; when the appearance is wrong, check the `StyleVariant` string first.
- A variant in the style sheet is itself a style struct, with the tick bits also all on by default: its ticked fields override the family default and unticked fields follow the default. To tweak a look, copy the fields and change them, or choose field by field with the override bits.

`.dui` preset libraries and control style sheets are two separate things. The plugin has `Default`, `Ember`, `Signal` and `Paper` libraries in `DreamSource/UI/Presets/`, applied to nodes through language styles; the styles they set on `Native.Button`, `Native.ProgressBar` and the like write `StyleSource = Inline`, so they work whether or not the project has a style sheet. Comparison:

| | `.dui` language styles | Control style sheets |
|---|---|---|
| Declaration | `.dui`'s `style Name { … }` | The `UDreamUIStyleSheet` data asset |
| Applied by | `: Name` on a node (chainable) | The control's `StyleSource` / `StyleVariant` |
| Scope | Any node property, component, slot line | Fields of the control's `Style` struct |
| Inheritance or override | Style inheritance and `: A : B` | `bOverride_` bits, field by field |

<a id="face-state-and-image-brushes"></a>

## Face brushes, state faces and image brushes

<a id="face-brush"></a>

### Skinning a control's face: `FDreamUIFaceBrush`

Every control's face is a procedural rounded rectangle (`UDreamRectBlock`). `FDreamUIFaceBrush` is an optional layer of skin: when empty the face stays a plain rectangle; given an image, the face draws that image **inside the same outline** — corner radius, border and selectable tinting work as usual, because the image is the rectangle's main texture, not another visual. A control's face never stops being a rectangle.

| Field | Meaning |
|---|---|
| `Image` | A texture or an atlas sprite. |
| `Tint` | Colour multiplied onto the image (Slate's tint); independent of the style's state colour, the two multiply. |
| `ScaleMode` | `Stretch` / `FitIn` / `Envelop`, corresponding to UMG's Stretch / ScaleToFit / ScaleToFill. |
| `DrawMode` | `Image` / `Box` / `Border`, Slate's DrawAs; the last two are nine-slicing and only apply to plain textures, sprites always draw as `Image`. |
| `Margin` | Nine-slice margin in **texture pixels**: an 8-pixel-wide edge in the file stays 8 pixels wide at any rectangle size. |
| `ImageSize` | The image's own draw size; zero means no opinion, and a non-zero value overrides the style size of parts that have a size field (a toggle's box and tick, a radio button's box and dot, a slider's handle). |

<a id="state-faces"></a>

### Five ways to draw a face: `FDreamUIStateFaces`

Style colours can only distinguish five states; projects whose normal and pressed buttons are **two different images** used to have to fork the control. `FDreamUIStateFaces` fills that gap without introducing a second state machine: the selectable has already decided which state the control is in, and this only decides what that state looks like.

| Field | Meaning |
|---|---|
| `Normal`, `Hovered`, `Pressed`, `Disabled`, `Focused` | One face brush per state; a state with no image falls back to `Normal`, and if `Normal` has no image either it falls back to the control's own brush. |
| `bTintForeground` + five `…Foreground` colours | The colour in each state of the control's **own** foreground parts (its own label or icon, not the host's content); off by default. |
| `bUsePressedPadding` + `PressedPadding` | The margin around content while pressed (the "pressed in" effect); at rest the margin is the control's own `ContentPadding`. |
| `HoveredSound`, `PressedSound`, `ClickedSound` | The three moments the control makes a sound, decided as part of the style. |

All fields are optional, so by default it changes nothing: an empty state group draws pixel-for-pixel as before. It is **a field** in styles such as those for the button, toggle, dropdown face and list rows, not a base struct — USTRUCT inheritance does not survive merging override bits. Focus and hover are two separate questions (focus stays after the pointer leaves, and a gamepad has no pointer at all), so `Focused` gets a slot of its own.

<a id="image-brush"></a>

### The brush of the `Image` visual: `FDreamUIImageBrush`

`FDreamUIImageBrush` is the brush of the core module's `Image` visual (`UDreamImage::Brush`), and `UUIToggle`, `UUIDropdown` and `UDreamSelectableStyle` use it too. It is not a control's face and can draw in more ways:

| Field | Meaning |
|---|---|
| `ResourceObject` | A texture, a material, a `SlateTextureAtlasInterface` or a `DreamUISpriteData_BaseObject`. |
| `TintColor` | Colour. |
| `DrawAs` | `None`, `Box`, `Border`, `Image`, `Tiled` (tiled at its own size), `Filled` (shows only part, like a progress bar), `RoundedBox` (a rounded outline); `Box` by default. |
| `ImageSize`, `Margin`, `UVRegion`, `PixelsPerUnitMultiplier` | Size, margin from 0 to 1, UV region, pixel density. |
| `FillAmount`, `FillMethod`, `FillOrigin`, `FillDirectionFlip` | `Filled` only: how much shows, the cut shape, where it starts from, and the other direction. |
| `CornerRadius`, `CornerSegments` | `RoundedBox` only: the radius of each corner (pixels, clockwise from top-left) and the number of points per arc (1 to 32, default 6); `RectBlock`'s `CornerRadius` is ordered bottom-right, top-right, top-left, bottom-left. |

`RoundedBox` is an outline cut geometrically: corner smoothness depends on the segment count and it has no antialiasing of its own. For precise, resolution-independent rounded rectangles with borders or gradients, use `RectBlock`.

<a id="two-things-beside-them"></a>

## Two things beside them

- **`UDreamSelectableStyle`**: a data asset in the input layer attached to a behaviour (`UUISelectable::Style`) — a set of reusable state colours, state brushes, animation durations and sounds. When attached to a selectable it overrides the colours and sounds the control pushes.
- **`FDreamTextStyle`**: stroke, drop shadow and glow for text, one struct shared by the whole library; `FDreamRichTextStyle` carries it directly rather than defining its own.
- **`Template`**: when what you want to replace is not colours but **the whole tree**, use the control's `Template` property (in the Style category): give it a widget Blueprint with correctly named parts, and the control uses its tree with the same behaviour and style conventions. A template is instantiated only once at initialisation; see [The DreamUI control library](controls.md#how-a-control-assembles).

<a id="umg-mapping"></a>

## Mapping to UMG styles

The structure differs, but the vocabulary and where appearance belongs have a clear correspondence, recorded in `Resources/UMGParity/` (58 class tables, 960 members: `adopt` 605, `map` 301, `reject` 54). The main style mappings:

| UMG | DreamGUI |
|---|---|
| The list's `EntrySpacing` | `FDreamListStyle::RowSpacing`: entry spacing is appearance and lives in the list's style, not on the control. |
| The button's `WidgetStyle` | The control's `Style`, resolved through `StyleSource`. |
| UMG's per-state images (different images for button states) | `FDreamUIStateFaces` fields, or `FDreamSelectableStyle`. |
| `FSlateBrush`'s `DrawAs` / nine-slicing | Control faces use `FDreamUIFaceBrush` (skin inside a rounded rectangle); the `Image` visual uses `FDreamUIImageBrush` (more draw modes available). |

The rejected UMG style members are structural: there is no `FSlateBrush` here to draw into a procedural rectangle, and procedural rectangles have no separate material instance (for example `Border`'s `SetBrushFromMaterial`). Text stroke, drop shadow and glow are controlled by `FDreamTextStyle` and the text components' own fields, not in the control style sheet; see [Text layout, fonts and rich text](../features/text.md).

<a id="limitations"></a>

## Limits and failure surface

- **When the project has a style sheet, `Style.X` in `.dui` does not take effect by default.** `StyleSource` defaults to `ProjectStyleSheet`, which ignores the instance's `Style`. For inline styles write `StyleSource = Inline`; to override individual fields switch to `ProjectStyleSheetOverride` and untick the fields you do not override.
- **All override bits are ticked by default.** Switching from `Inline` to `ProjectStyleSheetOverride` without unticking anything is the same as `Inline`; a new variant is also a full fork. To follow the style sheet you must untick field by field (`Style.bOverride_X = false`).
- **Style sheets resolve by name at construction.** There is no whole-theme swap at runtime; a misspelt `StyleVariant` silently falls back to the family default, with no error and no failure.
- **The plugin ships no default style sheet.** An empty `DefaultStyleSheet` is a normal state; the struct defaults are the appearance.
- **`SetStyle` is not always visible.** When a style sheet is in force it only writes the instance `Style`, and `StyleSource` still wins; after changing the struct in place call `ApplyStyle`, and changing the source with `SetStyleSource` / `SetStyleVariant` / `SetStyle` pushes immediately.
- **`FDreamUIStateFaces` is not an independent state machine.** It only decides how the selectable's states are drawn; a state with no image falls back to `Normal`, then to the control's own brush. Focus and hover are separate.
- **`RoundedBox` is not an SDF.** Rounded corners rely on geometric subdivision (`CornerSegments` 1–32) and have no antialiasing; for precise rounded corners, strokes and shadows use `RectBlock`.
- **A control face's skin can only be a rectangle.** `FDreamUIFaceBrush` draws inside a procedural rounded rectangle and cannot turn the face into an arbitrary shape; for arbitrary outlines use a visual or a mask.
- **`UDreamNativeWidgetHost` has no style**; `Template` cannot switch trees after initialisation.
