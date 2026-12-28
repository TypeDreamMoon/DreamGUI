# Presets

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/authoring/presets.md` by `.skill/build-reference.ps1`.
Presets are the four interface looks DreamGUI ships with: `Default`, `Ember`, `Signal` and `Paper`. They are not image themes or style sheet assets but four `.dui` libraries: they declare only colours, font sizes, spacing and named styles, and interfaces reference them with `use` instead of writing hex colours and raw pixels on nodes. The four libraries live under the plugin's `DreamSource/UI/Presets/`; they have no root node and no `class` line, so they are never compiled into assets.

<a id="the-four-presets"></a>

## The four presets

| Preset | Base and material | Accent | Reads as |
|---|---|---|---|
| `Default` | Graphite grey, rounded corners | Soft blue | A neutral interface for any subject; the safest place to start from scratch. |
| `Ember` | Warm charcoal and parchment-coloured ink, small corners | Amber | Fantasy, adventure and narrative interfaces; warm, with a paper feel. |
| `Signal` | Blue-black glass, tight corners | Mint green | Sci-fi, tactics, dashboards and HUDs; cool, for information-dense interfaces. |
| `Paper` | Warm white paper and dark ink (a light theme) | Vermilion | Documents, settings pages and light interfaces meant for long reading. |

All four presets are low in saturation and use a single accent colour; each has three levels of text colour (`Ink`, `InkSoft`, `InkFaint`) and three levels of surface colour (`Surface`, `Raised`, `Sunken`), and every text colour reaches a contrast of 4.5 : 1 on every surface it is meant for. They declare the same names, only with different values; switching an interface to another preset leaves the `: ui.Panel` and `@ui.Ink` on its nodes unchanged.

<a id="name-the-preset-once"></a>

## Name it once

A project puts a `Theme.dui` at the root of its source folder, containing only `use` lines:

```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

Other files take the preset through it, under the namespace `ui`:

```dui
use "Theme.dui" as ui

Widget Root : ui.FillParent {
    + Overlay {}
    Text Heading : ui.Title { Text = "Settings" }
    Native.Button Apply : ui.ButtonPrimary {
        Text Label { Text = "Apply" }
    }
}
```

Change `Default` in `Theme.dui` to `Ember`, `Signal` or `Paper`, and every interface and component that does `use "Theme.dui" as ui` changes its look together on the next compile.

A single interface can also write `use "Plugin.DreamGUI:Presets/Ember.dui" as ui` directly to try another look; only that file changes, while the components it `use`s keep the look their own theme files give them. To switch the whole set of interfaces together, change `Theme.dui`.

<a id="make-your-own"></a>

## Make your own preset

Copy one of the plugin's preset files into the project's source folder (for example `DreamSource/UI/MyTheme.dui`), change its values while **keeping the names**, and point `Theme.dui` at it:

```dui
use "MyTheme.dui"
```

Interfaces and components keep writing `use "Theme.dui" as ui`; no names need to change.

- Do not put your preset in a `Presets/` subfolder under the source folder: a file with the same name is resolved before the plugin's `Presets/Default.dui` and shadows the preset the plugin provides.
- Do not edit preset files in the plugin directory directly; a plugin upgrade overwrites them, while the project's own copy is kept.
- Change values, not names; to add a new name, add a resource or style entry to the copy and then use it in the interface.

<a id="using-the-names"></a>

## Using the names

- Write colours, font sizes and spacing as `@ui.Name`: `Color = @ui.Ink`, `BodyColor = @ui.Surface`, `FontSize = @ui.SizeBody`, `Spacing = @ui.Gap4`. Do not use hex colours or raw sizes for values the preset already names; an interface that references only preset values changes with the preset.
- Wear looks by applying named styles to nodes: `Text : ui.Title`, `RectBlock : ui.Panel`, `Native.Button : ui.ButtonPrimary`. A node's own lines win over lines in a style, so `Text : ui.Caption { Color = @ui.Ink }` is a caption in the main text colour.
- All sizes are pixel values based on the 1920 × 1080 design canvas. Lay the interface out on a canvas that scales to the viewport (the screen root in [Building blocks](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/) is such a canvas); at 1280 × 720, 20 px body text is drawn at 13 px.
- A resource is a complete value and cannot be split into tuple elements: `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` gives `DUI4003`. Write concrete numbers, or set `Spacing` and the box's `Padding` through a style.
- A preset takes effect only through `use`; without `use "Theme.dui" as ui` in the file, you cannot write `@ui.Ink`.
- The `.dui` styles in a preset and a control's `Style` struct are not the same layer; the difference is covered below and in [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/).

<a id="colours"></a>

### Colours

| Name | Used for |
|---|---|
| `Base` | The screen background behind everything; `ScreenBackdrop` grades it. |
| `Surface` | The body of a panel. |
| `Raised` | Cards on a panel, key caps, secondary buttons. |
| `Sunken` | Parts sunk into a panel: empty slots, wells. |
| `Edge`, `EdgeStrong` | A panel's hairline edge and dividers; a stronger edge for framed content. |
| `Ink`, `InkSoft`, `InkFaint` | Three levels of text: what to read first, what supports the reading, what can be skipped. |
| `Accent` | The single accent colour: the primary button, the selected tab's bar, the meter's fill. |
| `AccentSoft` | A weak fill of the accent: selected rows, selected tabs, chips. |
| `AccentGlow`, `AccentEdge` | Translucent versions of the accent: glows, the edge of a selected card. |
| `OnAccent` | Text on the accent colour, such as the primary button's label. |
| `Good`, `Bad`, `Warn` | State colours: gain, heal, done; hurt, lost; about to run out. |
| `Common`, `Uncommon`, `Rare`, `Epic`, `Legendary` | Item rarity. |
| `Scrim` | The translucent plate under a HUD group, keeping its content readable over any scene. |
| `Shadow` | The shadow under a panel. |

<a id="sizes"></a>

### Sizes

| Name | Value |
|---|---|
| `SizeCaption`, `SizeBody`, `SizeLead`, `SizeTitle`, `SizeHeading`, `SizeDisplay` | 16, 20, 24, 30, 44, 72 |
| `Gap1` to `Gap8` | 4, 8, 12, 16, 24, 32, 48, 64 |
| `RadiusSmall`, `Radius`, `RadiusLarge` | The preset's corner radii, in pixels (`Signal` is the tightest). |
| `EdgeWidth` | The width of hairline edges. |
| `FontRegular`, `FontBold` | The plugin's distance-field fonts. |

<a id="styles"></a>

### Styles

| Style | Applied to | Purpose |
|---|---|---|
| `Display`, `Heading`, `Title` | `Text` | A screen's name; a page's heading; a panel's or card's title. Bold, `Ink`. |
| `Lead`, `Body`, `Caption` | `Text` | An opening line; body text (`InkSoft`); small print (`InkFaint`). |
| `Overline` | `Text` | A small letter-spaced capital label above a group: SECTION, SLOT. |
| `Figure` | `Text` | A number that is the point of its box: a level, a price. |
| `AccentText`, `GoodText`, `BadText`, `WarnText` | `Text` | Text in the accent or a state colour. |
| `Label`, `LabelOnAccent`, `LabelQuiet` | `Text` | The label inside a button, tab or key cap, centred. |
| `ScreenBackdrop` | `RectBlock` | What the full screen sits on: the base colour, lighter where the eye lands. |
| `Panel` | `RectBlock` | A panel: a graded body, hairline edge, rounded corners and a soft shadow. |
| `Card`, `CardSelected` | `RectBlock` | A card on a panel; the same card when selected. |
| `Well` | `RectBlock` | Sunk into a panel: an empty slot, a frame for an icon. |
| `Plate` | `RectBlock` | The translucent plate under a HUD group. |
| `Chip`, `KeyCap` | `RectBlock` | A small tag; the cap of a key prompt. |
| `Divider`, `AccentBar`, `AccentFade` | `RectBlock` | A hairline; a short solid accent bar; the accent fading out to the right. They have no size of their own and need `@slot Size` or `SizeDelta`. |
| `Glow` | `RectBlock` | A soft round glow of the accent colour, placed behind a figure or icon. Do not put it over text. |
| `ButtonPrimary`, `ButtonSecondary` | `Native.Button` | The one action the interface most wants the user to take; every other action. |
| `TabOn`, `TabOff` | `Native.Button` | A selected tab; the other tabs. |
| `Meter`, `MeterGood`, `MeterBad`, `MeterWarn` | `Native.ProgressBar` | A progress bar in the accent or a state colour; give it a height in its slot. |
| `FillParent` | Any node | Anchored to its parent's four corners: fills the parent. |
| `FillSlot` | Any node in a panel | Fills its slot in both directions, with no size of its own. |

<a id="limits"></a>

## Limits

- **Not an asset, and not a style sheet.** A preset is a `.dui` library; it cannot be assigned in Project Settings or switched with `StyleSource` like `UDreamUIStyleSheet`. Switching it is done through the `use` line and a recompile.
- **Preset values cannot be tuple elements.** For example, `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` is `DUI4003`; write concrete numbers, or set `Spacing` and `Padding` in a style instead.
- **Sizes are design pixels.** A node given a fixed size directly with something like `@ui.SizeBody` does not adapt to the viewport by itself; you need a canvas that scales to the viewport first.
- **Naming a preset directly affects only the current file.** Components take their look from their own `use` lines; to switch the whole set, change `Theme.dui`.
- **Hand-written `Style.X = v` is affected by the project's style sheet.** When the project has a style sheet configured, `Style.X` lines compile but do not take effect unless the control's `StyleSource` is `Inline`. The styles the presets set on `Native.Button`, `Native.ProgressBar` and the like already write `StyleSource = Inline`, so apply them as they are; when writing a bare `Style.TickChecked = …` yourself, write `StyleSource = Inline` first.
- **Decorative styles have no size of their own.** Give `Divider`, `AccentBar` and `AccentFade` a size with `@slot Size = (w, h)` or `AnchorData.SizeDelta`; give `Meter*` a height in its slot; put `Glow` only behind a figure or icon, never over text.
- **Do not use preset names as node types.** They have no root node and cannot be used as components with `use "…/Default.dui" as Row`; use a library either with `use "Theme.dui" as ui` for a namespace or with a plain `use` to merge it.

<a id="with-styles-blocks-and-starters"></a>

## Relation to style libraries, building blocks and starter screens

- **Style libraries.** The plugin's `Presets/*.dui` are themselves libraries containing only `resources` and `style`; a project can also write its own style and resource libraries and then merge them with `use` or put them in a namespace. These belong to the `.dui` language layer, separate from the control style sheet `UDreamUIStyleSheet`: the latter hangs on controls and is selected by `StyleSource` and `StyleVariant`, managing the fields of the control's `Style` struct. The `Native.Button`, `Native.ProgressBar` styles in the presets write `StyleSource = Inline`, so they take effect whether or not the project has a style sheet. For the comparison, see [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/#style-source-and-variants).
- **Building blocks.** [Building blocks](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/) are complete `.dui` files you can copy straight into a project (panels, cards, tabs, list rows, HUD plates and so on); they take the preset through `Theme.dui`, so copy `Theme.dui` along with them. Change the preset name and their look changes with it, with no change to node structure.
- **Starter screens.** [Starter screens](https://gui.toolchain.64hz.cn/en/docs/authoring/starter-screens/) build five complete interfaces from these building blocks (a title menu, an inventory, a field HUD, a quest log and a results screen), also taking the preset through `Theme.dui`. They lay out correctly under all four presets at 1920 × 1080, 1280 × 720 and 2560 × 1440; their text is placeholder content, and replacing it with the project's own text and values is enough to start from.
- **Language foundation.** Presets rely on `.dui`'s `use`, `style`, `resources` and `: Style`; the rules for these forms are in [Writing interfaces in `.dui` text](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#styles-resources-and-use). For quick lookup while writing, use the [.dui cheat sheet](https://gui.toolchain.64hz.cn/en/docs/authoring/cheatsheet/).
