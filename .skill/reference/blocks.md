# Building blocks

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/authoring/building-blocks.md` by `.skill/build-reference.ps1`.
The building blocks are the reusable `.dui` components in the DreamGUI example library: each block is a whole file whose colours, font sizes, spacing and control styles all come from a [preset](https://gui.toolchain.64hz.cn/en/docs/authoring/presets/), with the choice made by `Theme.dui` at the source root. After importing with `use`, a component is a node type; [Add to a project](#add-to-project) below gives the file locations and class setup steps, [Interface reference](#interfaces) lists each block's interface, and each block's section gives usage, limits and the complete source. For the five complete screens built from them, see [Starter screens](https://gui.toolchain.64hz.cn/en/docs/authoring/starter-screens/).

The plugin documentation records that these blocks compile without errors and lay out without problems under all four presets, `Default`, `Ember`, `Signal` and `Paper`; this page has not re-run the checks. After changing a path or content, run `check` and `layout` according to the [check and layout tools](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/). For the basics of `.dui`, see [Writing interfaces in `.dui` text](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/) and the [cheat sheet](https://gui.toolchain.64hz.cn/en/docs/authoring/cheatsheet/).

<a id="add-to-project"></a>

## Add to a project

<a id="layout-and-theme"></a>

### File layout and `Theme.dui`

These files do not enter a project with the plugin automatically — the `DreamSource/UI/` folder shipped with plugin 1.1.0 holds the four presets and `Examples/ComponentStudio.dui`, while the component sources on this page and the five starter screens are given as documentation (and are also kept under the plugin repository's `Docs/`). Copy the code blocks below into your project's source folder in this layout:
```text
DreamSource/UI/
  Theme.dui
  Blocks/
    Skeleton.dui  Panel.dui  StatBar.dui  Tab.dui  ListRow.dui
    Icon.dui  ItemCard.dui  ItemSlot.dui  HudPlate.dui
    KeyHint.dui  MenuItem.dui
  Starter/
    TitleMenu.dui  Inventory.dui  FieldHud.dui  Journal.dui  Results.dui
```

`use` paths are relative to the **source root**, not to the current file: `use "Theme.dui" as ui` in `Blocks/Panel.dui` points at `DreamSource/UI/Theme.dui`, and `use "Blocks/Icon.dui" as Icon` points at `DreamSource/UI/Blocks/Icon.dui`. Do not put `Theme.dui` in `Blocks/`. If the source directory moves elsewhere, place this tree under the configured source root as well; see [Source directories and legacy DUI folders](https://gui.toolchain.64hz.cn/en/docs/start/source-directory/).

`Theme.dui` needs only one line, and the namespace is fixed as `ui`:
```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

Replace `Default` with `Ember`, `Signal` or `Paper` to reskin everything; see [Presets](https://gui.toolchain.64hz.cn/en/docs/authoring/presets/) for each preset's colours, sizes and style names.

<a id="classes"></a>

### Create a class for each file and compile

The `class` line in each file names the widget Blueprint it belongs to, for example `/Game/UI/Blocks/WBP_Panel` for `Blocks/Panel.dui`. `use ... as Panel` resolves to that class, not to the file itself; every file that will be imported with `use` or compiled as a standalone screen needs a corresponding class:

1. Following the path in the `class` line, create a **DreamUI Text User Widget** (`UDreamTextUserWidget`) Blueprint in the Content Browser; create one for each of the five starter screens.
2. Open the Blueprint, pick the matching `.dui` with **Set Source File...** on the designer toolbar, and compile. For the steps and compile status see [Creating your first text widget Blueprint](https://gui.toolchain.64hz.cn/en/docs/start/first-widget/).
3. `use` it and place it in the screen.
```dui
use "Theme.dui" as ui
use "Blocks/Panel.dui" as Panel
use "Blocks/Tab.dui" as Tab

Panel Detail {
    Kicker = "Rare weapon"
    Heading = "Ashwood Longbow"
    AnchorData.AnchorMin = (0.5, 0.5)
    AnchorData.AnchorMax = (0.5, 0.5)
    AnchorData.SizeDelta = (720, 560)

    HorizontalBox Tabs {
        Spacing = 4
        Tab All {
            Label = "All"
            Selected = true
            @slot Size = (120, 44)
        }
    }

    slot Footer {
        Native.Button Equip : ui.ButtonPrimary {
            Text : ui.LabelOnAccent { Text = "Equip" }
        }
    }
}
```

A few things to keep in mind:

- A `use` file that cannot be read, cannot be parsed or imports in a cycle reports `DUI2012`; a `use ... as` alias that cannot resolve its class reports `DUI5018`, usually because the matching Blueprint was not created or the path does not match the `class` line.
- A mismatch between the `class` line and the Blueprint package path only warns with `DUI6003`, but do not rely on it. When moving or renaming, change the `class` line, the Blueprint path and all `use` lines together.
- Paths are relative to the source root; moving a block to another directory means updating every `use` line that references it.
- To borrow a block's technique just once, copy the needed nodes and `style` into your own file: a file compiled into a class can have only one root node, and an alias such as `use "Theme.dui" as ui` cannot be declared twice in the same file.

<a id="interfaces"></a>

## Interface reference

Every block's class sits under `/Game/UI/Blocks/` and is named `WBP_<file name>`; the `class` line in the source is authoritative. Every `props` field can be assigned on an instance or bound one-way with `<-` by the host; events are routed with `->`.

| Block | File (under the source root) | `props` (defaults) | Slots / events |
|---|---|---|---|
| [Screen root](#screen-root) | `Blocks/Skeleton.dui` | — | — |
| [Panel](#panel) | `Blocks/Panel.dui` | `Kicker`, `Heading` | Default slot (body); named slot `Footer` |
| [Stat bar](#stat-bar) | `Blocks/StatBar.dui` | `Label`, `Value`, `Gain`, `Loss`, `Percent = 0.5` | — |
| [Tab](#tab) | `Blocks/Tab.dui` | `Label`, `Selected = false` | Event `Picked` |
| [List row](#list-row) | `Blocks/ListRow.dui` | `Label`, `Detail`, `Value`, `Selected = false` | Named slot `Badge` |
| [Placeholder icon](#placeholder-icons) | `Blocks/Icon.dui` | `Kind = 0` (0–7) | — |
| [Item card](#item-card) | `Blocks/ItemCard.dui` | `Name`, `Kind`, `Glyph = 0`, `Count`, `Selected = false` | — |
| [Item slot](#item-slot) | `Blocks/ItemSlot.dui` | `Glyph = 0`, `Rarity = 0`, `Count`, `Empty = false`, `Selected = false` | — |
| [HUD plate](#hud-plate) | `Blocks/HudPlate.dui` | `Name`, `Level`, `Health = 0.8`, `Stamina = 0.6` | — |
| [Key hint](#key-hint) | `Blocks/KeyHint.dui` | `Key`, `Action` | — |
| [Menu item](#menu-item) | `Blocks/MenuItem.dui` | `Label`, `Note`, `Selected = false` | Event `Picked` |

`Text` props without a default value are empty strings. `ItemCard.Kind` is the category text under the card while `Glyph` is the icon number; `ItemSlot.Glyph` is the `Kind` of its `Icon` in the same way.

<a id="conventions"></a>

## Conventions shared by all blocks

- **Size comes from outside.** Every block's root is `ui.FillParent` and has no size of its own; in a box, size it with a slot line (`@slot Size`, `MinDesiredSize` or `ui.FillSlot`), on a canvas with `AnchorData`. A node with neither an anchor nor a slot is 100×100 (see [Anchors, pivots and sizes](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#anchors-pivots-and-size)).
- **Decoration never covers text or leaves the panel.** Accent edges, glows, selection fills and icon parts are drawn before the content or placed in the gap left by padding; layers above a clickable face (such as `Wash` and `Edge` in [the menu item](#menu-item)) set `Raycastable = Disabled`. Do the same when adding your own layers, or clicks will land on the decoration.
- **Selection is the same block, not another one.** Selected tabs, rows, cards and slots carry `Selected = true`, and the marker parts toggle with `Shown <- Selected`; do not duplicate the block.
- **Colours and fonts come from the preset.** Blocks hard-code no colours, font sizes or control styles; everything is `@ui.*` or `: ui.*`. Blocks follow automatically when the preset changes (see [Presets and look combinations](#presets)).
- **Presentation and interaction are separate.** Only `Tab` and `MenuItem` fire `Picked`, and they do not change `Selected` themselves; `ListRow`, `ItemCard`, `ItemSlot` and the rest do not respond to clicks. Selection, clicks and data are the host screen's responsibility.

<a id="screen-root"></a>

## Screen root

`Blocks/Skeleton.dui` is the starting point of every screen: the full-screen backdrop, the `ScaleBox` that scales the 1920×1080 design canvas to the viewport, and the `Design` canvas that holds the content. It has no `props`; the blocks that follow and all the starter screens live on this canvas.
```dui
// DreamSource/UI/Blocks/Skeleton.dui
class /Game/UI/Blocks/WBP_Skeleton
use "Theme.dui" as ui

Widget Root : ui.FillParent {
    + Overlay { }

    // Full bleed: the backdrop fills the whole viewport, whatever its shape.
    RectBlock Backdrop : ui.ScreenBackdrop : ui.FillSlot

    // The design canvas: everything is laid out on a 1920 x 1080 canvas, which the scale box shrinks or grows to fit
    // the viewport. The canvas must say its size to the scale box with @slot Size; without it the scale box measures
    // the canvas by what is inside it and scales the whole screen off the edges.
    ScaleBox Fit : ui.FillSlot {
        Stretch = ScaleToFit
        Widget Design {
            AnchorData.SizeDelta = (1920, 1080)
            @slot Size = (1920, 1080)

            // From here on, place things in design pixels. Anchors hold them to the canvas's edges; Y goes up.
            Text Heading : ui.Heading {
                Text = "A screen"
                AnchorData.AnchorMin = (0, 1)
                AnchorData.AnchorMax = (0, 1)
                AnchorData.Pivot = (0, 1)
                AnchorData.AnchoredPosition = (112, -72)
                AnchorData.SizeDelta = (800, 56)
            }
        }
    }
}
```

Key points:

- **The backdrop is outside the scale box.** `Backdrop` is the first child of the root `Overlay` and outside the `ScaleBox`, so on a viewport wider than 16:9 the canvas is centred and the backdrop fills both sides; putting the backdrop inside `Design` leaves blank bars.
- **The canvas declares its own size.** `Design` writes both `AnchorData.SizeDelta = (1920, 1080)` and `@slot Size = (1920, 1080)`. The `ScaleBox` learns the scale from `@slot Size`; with only `SizeDelta` it measures the canvas by its content and scales the screen off the edges. For the full explanation of scaling a design to the viewport, see [Measurement boundaries in layout](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#text-and-scroll-measurement).
- The canvas is a plain `Widget` with no layout container, so its children are positioned with anchors and `AnchoredPosition` Y points up; when you need grouped layout, add an `Overlay`, `VerticalBox` or similar container yourself. For the formulas see [Anchors, pivots and sizes](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#anchors-pivots-and-size).
- To change the canvas size, change both places (`SizeDelta` and `@slot Size`); every other position is written in 1920×1080 design pixels.
- The root uses `ui.FillParent` and receives the screen size once attached to the viewport. Components inside the canvas are positioned with `AnchorData`; for example the `Heading` in the sample is pinned to the top-left with `AnchorMin/Max = (0, 1)`, `Pivot = (0, 1)` and `AnchoredPosition = (112, -72)`.

<a id="panel"></a>

## Panel

`Blocks/Panel.dui` is a panel with a header, body and footer. `Kicker` is the small label above the title and `Heading` is the title, both bound to props. The body is the default slot: children nested directly in an instance go into the inner vertical box (spacing 14), with margins from the outer padding. The footer is the named slot `Footer`, right-aligned, for buttons.
```dui
// DreamSource/UI/Blocks/Panel.dui
class /Game/UI/Blocks/WBP_Panel
use "Theme.dui" as ui

props {
    Text Kicker
    Text Heading
}

Widget Root : ui.FillParent {
    + Overlay { }

    // Drawn first, so everything after it is on top: the face, then a thin accent along the top edge, inset
    // from the rounded corners. Neither can reach the text, which starts below the padding.
    RectBlock Face : ui.Panel : ui.FillSlot
    RectBlock TopEdge : ui.AccentFade {
        @slot { HorizontalAlignment = Fill  VerticalAlignment = Top  Padding = (16, 0, 16, 0)  Size = (0, 2) }
    }

    VerticalBox Column : ui.FillSlot {
        Padding = (32, 28, 32, 28)
        Spacing = 20

        VerticalBox Header {
            Spacing = 6
            @slot HorizontalAlignment = Fill
            Text KickerText : ui.Overline {
                Text <- Kicker
                @slot HorizontalAlignment = Fill
            }
            Text HeadingText : ui.Title {
                Text <- Heading
                @slot HorizontalAlignment = Fill
            }
        }
        RectBlock Rule : ui.Divider {
            @slot { HorizontalAlignment = Fill  Size = (0, 2) }
        }
        slot Body default {
            + VerticalBox { Spacing = 14 }
            @slot { HorizontalAlignment = Fill  SizeRule = Fill }
        }
        slot Footer {
            + HorizontalBox { Spacing = 12 }
            @slot HorizontalAlignment = Right
        }
    }
}
```

Usage and limits:

- The panel root is `ui.FillParent`. Position and size it on a canvas with anchors, or in a box with `@slot Size` or `ui.FillSlot`.
- Default-slot content stacks vertically; `@slot HorizontalAlignment = Fill` makes nodes fill the width, and fixed heights use `MinDesiredSize` or `@slot Size`. `ui.FillSlot` suits backgrounds and content that fill the whole block: it removes the node's own 100×100 size and makes the slot fill in both directions.
- Content in `slot Footer { ... }` goes into a right-aligned `HorizontalBox` (spacing 12) and can hold several buttons directly; the starter screens wrap another `HorizontalBox` inside to set their own spacing. For left alignment or a different arrangement, skip `Footer` and put the content in the body.
- The header is fixed at two lines. If you do not want a Kicker or need a different title structure, copy the file into a local variant instead of overriding it on every instance.
- The decorations `Face` and `TopEdge` are drawn before `Column`; `TopEdge` is inset from the rounded corners by 16 px left and right padding. Do not draw the accent edge after the text or push it into the text area.
- Panels do not clip content; a body taller than the instance draws outside the panel (see [Measurement boundaries in layout](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#text-and-scroll-measurement)). Give it enough height, or put growing content in a `ScrollBox`.

<a id="stat-bar"></a>

## Stat bar

`Blocks/StatBar.dui` is a stat line with a label, a value, comparison gains and losses, and a meter. `Gain` and `Loss` are signed text already (such as `"+6"`, `"-4"`); leave them empty to show only the label and meter.
```dui
// DreamSource/UI/Blocks/StatBar.dui
class /Game/UI/Blocks/WBP_StatBar
use "Theme.dui" as ui

// A labelled meter with its value, and what a comparison would gain or lose (leave both empty for none).
props {
    Text   Label
    Text   Value
    Text   Gain
    Text   Loss
    Number Percent = 0.5
}

Widget Root : ui.FillParent {
    + VerticalBox { Spacing = 8 }
    HorizontalBox Top {
        Spacing = 8
        @slot HorizontalAlignment = Fill
        Text LabelText : ui.Body {
            Text <- Label
            @fill
        }
        Text ValueText : ui.Figure {
            Text <- Value
            FontSize = @ui.SizeBody
            HAlign = Right
        }
        Text GainText : ui.GoodText {
            Text <- Gain
            HAlign = Right
        }
        Text LossText : ui.BadText {
            Text <- Loss
            HAlign = Right
        }
    }
    Native.ProgressBar Meter : ui.Meter {
        Percent <- Percent
        @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 8) }
    }
}
```

Usage and limits:

- Give it a row height in your screen, for example:
  ```dui
  StatBar Draw {
      Label = "Draw weight"
      Value = "48"
      Gain = "+6"
      Percent = 0.64
      @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 52) }
  }
  ```

  The starter screens reuse it with `style StatRow { @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 52) } }`.
- `Percent` is a 0–1 `Number` fed to `Native.ProgressBar`; `Value` is `Text`, not `Number`. To show a dynamic value, bind the props with `<-` in the host; the component's internal `Percent <- Percent` updates along with it.
- Gains and losses use the preset's `ui.GoodText` and `ui.BadText`; leave them empty when not comparing.
- The meter is at least 8 px high; for a taller one, change the `MinDesiredSize` on `Meter`'s slot in the block.
- The whole bar uses the preset's `ui.Meter` (accent colour). For semantically meaningful bars such as health or experience, use `MeterGood`, `MeterBad` or `MeterWarn`; see [HUD plate](#hud-plate).

<a id="tab"></a>

## Tab

`Blocks/Tab.dui` is one tab in a tab bar. Place several `Tab`s in a `HorizontalBox`; the selected instance is marked `Selected = true` and shows a face with a weak accent fill and an underline, while the unselected one shows the quiet face. Clicking either face fires `Picked`.
```dui
// DreamSource/UI/Blocks/Tab.dui
class /Game/UI/Blocks/WBP_Tab
use "Theme.dui" as ui

props {
    Text Label
    Bool Selected = false
}
events {
    Picked
}

Widget Root : ui.FillParent {
    + Overlay { }
    // Two faces, one shown at a time: the selected one is filled with the weak accent and underlined.
    Native.Button On : ui.TabOn : ui.FillSlot {
        Shown <- Selected
        OnClicked -> emit Picked()
        Text OnLabel : ui.Label { Text <- Label }
    }
    Native.Button Off : ui.TabOff : ui.FillSlot {
        Shown <- !Selected
        OnClicked -> emit Picked()
        Text OffLabel : ui.LabelQuiet { Text <- Label }
    }
    RectBlock Underline : ui.AccentBar {
        Shown <- Selected
        @slot { HorizontalAlignment = Fill  VerticalAlignment = Bottom  Padding = (12, 0, 12, 0)  Size = (0, 3) }
    }
}
```

Usage and limits:

- Size each tab in its slot, for example `@slot Size = (120, 44)` or a `TabCell` style; the root is `ui.FillParent`, so without a size it takes the default size. The starter screens use 132×44 (inventory), 124×44 (journal) and 120×44 (sample).
- The host decides selection: set `Selected = true` on exactly one tab. `Picked` takes no arguments and routes per instance, for example `Tab All { Picked -> HandleAll }`; then update each instance's `Selected` in the handler, or use a ViewModel selection index instead. `Tab` never switches selection itself.
- Route to a function on the screen class; a missing handler or a signature mismatch reports `DUI6004` / `DUI6005`; see [Event routes](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/#event-routes).
- If you only need the look and leave page switching to `Native.TabView`, this block still works; if you want page switching as well, use the control's `Native.TabView` directly (see [The DreamUI control library](https://gui.toolchain.64hz.cn/en/docs/authoring/controls/)).
- The 3 px `ui.AccentBar` underneath and the selected face both toggle via `Shown <- Selected`; deselecting hides both layers.

<a id="list-row"></a>

## List row

`Blocks/ListRow.dui` is one row in a list: a badge on the left, two lines of text (name and detail) and a value on the right. A selected row gains a weak accent fill and an accent bar on the left.
```dui
// DreamSource/UI/Blocks/ListRow.dui
class /Game/UI/Blocks/WBP_ListRow
use "Theme.dui" as ui

props {
    Text  Label
    Text  Detail
    Text  Value
    Bool  Selected = false
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Wash : ui.CardSelected : ui.FillSlot {
        Shown <- Selected
    }
    RectBlock Edge : ui.AccentBar {
        Shown <- Selected
        @slot { HorizontalAlignment = Left  VerticalAlignment = Fill  Padding = (0, 10, 0, 10)  Size = (3, 0) }
    }
    HorizontalBox Line : ui.FillSlot {
        Padding = (20, 0, 20, 0)
        Spacing = 16
        // What the host puts here marks the row: a dot of a rarity or state colour, a small icon.
        slot Badge {
            @slot { VerticalAlignment = Center  Size = (12, 12) }
        }
        VerticalBox Words {
            Spacing = 2
            @fill
            @slot VerticalAlignment = Center
            Text LabelText : ui.Lead {
                Text <- Label
                FontSize = @ui.SizeBody
                @slot HorizontalAlignment = Fill
            }
            Text DetailText : ui.Caption {
                Text <- Detail
                Color = @ui.InkSoft
                @slot HorizontalAlignment = Fill
            }
        }
        Text ValueText : ui.Figure {
            Text <- Value
            FontSize = @ui.SizeBody
            HAlign = Right
            @slot VerticalAlignment = Center
        }
    }
}
```

Usage and limits:

- The root is `ui.FillParent`; give it height in the row's slot (the starter screens use `MinDesiredSize` of 64–72 px). Directly in a `VerticalBox`, write `@slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 72) }`.
- `Badge` is a slot with **no layout container**, only 12×12: its content is placed by its own anchors, and it accepts a single widget. Use `ui.FillParent` for the badge (the `Dot` style in the starter screens) or set anchors and size yourself; a node with the default 100×100 will overflow the whole row:
  ```dui
  style Dot : ui.FillParent { CornerRadius = (1, 1, 1, 1) }
  ListRow Bell {
      Label = "The Drowned Bell"; Detail = "Saltmarsh, east of the ferry"; Value = "Lv 12"; Selected = true
      slot Badge { RectBlock : Dot { BodyColor = @ui.Accent } }
  }
  ```

- `Label` uses `ui.Lead` (with the font size changed to body size), `Detail` uses `ui.Caption` coloured `ui.InkSoft`, and `Value` uses `ui.Figure` right-aligned. To show something else, edit the file or make a local variant.
- This block has no click event. To make the whole row a button, overlay a `Native.Button` on it and route `OnClicked`; when the button sits under decoration layers, set `Raycastable = Disabled` on the decoration (see [Menu item](#menu-item)).
- Selection is the same row with `Selected`; do not duplicate two rows and alternate them.

<a id="placeholder-icons"></a>

## Placeholder icon

`Blocks/Icon.dui` is a neutral placeholder icon drawn from rectangle blocks, polygons and rings, so a screen looks complete before the art arrives. `Kind` selects which drawing is shown; the icon lives in a 64×64 design box and scales with a `ScaleBox`, so it draws at whatever size the instance gives it.
```dui
// DreamSource/UI/Blocks/Icon.dui
class /Game/UI/Blocks/WBP_Icon
use "Theme.dui" as ui

// A neutral placeholder icon drawn from shapes, in a 64 x 64 box. Kind picks the drawing:
//   0 Sword (a weapon)   1 Shield (armour)   2 Potion   3 Gem   4 Skill   5 Coin (currency)   6 Scroll (a quest)   7 Key
// Size the instance; the drawing scales with it. Swap it for art later without touching the screens.
// A rect block's CornerRadius runs bottom-right, top-right, top-left, bottom-left.
props {
    Integer Kind = 0
}

style Part {
    Raycastable = Disabled
}
style Metal : Part {
    BodyColor = @ui.Ink
}
style Shade : Part {
    BodyColor = @ui.InkFaint
}
style Tint : Part {
    BodyColor = @ui.Accent
}
style Round {
    CornerRadius = (1, 1, 1, 1)
}
style Glyph : ui.FillParent {
    Raycastable = Disabled
}

Widget Root : ui.FillParent {
    + ScaleBox { Stretch = ScaleToFit }
    Widget Box {
        AnchorData.SizeDelta = (64, 64)
        @slot Size = (64, 64)

        Widget Sword : Glyph {
            Shown <- Kind == 0
            RenderRotation = (0, 0, 45)
            RectBlock Blade : Metal {
                AnchorData.AnchoredPosition = (0, 8)
                AnchorData.SizeDelta = (8, 42)
                CornerRadiusUnitMode = Value
                CornerRadius = (1, 4, 4, 1)
            }
            RectBlock Guard : Shade {
                AnchorData.AnchoredPosition = (0, -14)
                AnchorData.SizeDelta = (26, 6)
                CornerRadiusUnitMode = Value
                CornerRadius = (3, 3, 3, 3)
            }
            RectBlock Grip : Tint {
                AnchorData.AnchoredPosition = (0, -22)
                AnchorData.SizeDelta = (6, 12)
                CornerRadius = (0, 0, 0, 0)
            }
            RectBlock Pommel : Shade : Round {
                AnchorData.AnchoredPosition = (0, -30)
                AnchorData.SizeDelta = (9, 9)
            }
        }

        Widget Shield : Glyph {
            Shown <- Kind == 1
            RectBlock Rim : Shade {
                AnchorData.SizeDelta = (44, 52)
                CornerRadiusUnitMode = Value
                CornerRadius = (22, 6, 6, 22)
            }
            RectBlock Face : Metal {
                AnchorData.AnchoredPosition = (0, 1)
                AnchorData.SizeDelta = (36, 44)
                CornerRadiusUnitMode = Value
                CornerRadius = (18, 4, 4, 18)
            }
            RectBlock Boss : Tint {
                AnchorData.AnchoredPosition = (0, 2)
                AnchorData.SizeDelta = (6, 30)
                CornerRadiusUnitMode = Value
                CornerRadius = (3, 3, 3, 3)
            }
        }

        Widget Potion : Glyph {
            Shown <- Kind == 2
            RectBlock Flask : Metal : Round {
                AnchorData.AnchoredPosition = (0, -8)
                AnchorData.SizeDelta = (40, 40)
            }
            RectBlock Liquid : Tint : Round {
                AnchorData.AnchoredPosition = (0, -12)
                AnchorData.SizeDelta = (30, 26)
                CornerRadius = (1, 0.3, 0.3, 1)
            }
            RectBlock Neck : Metal {
                AnchorData.AnchoredPosition = (0, 16)
                AnchorData.SizeDelta = (14, 14)
                CornerRadius = (0, 0, 0, 0)
            }
            RectBlock Cork : Shade {
                AnchorData.AnchoredPosition = (0, 25)
                AnchorData.SizeDelta = (18, 7)
                CornerRadiusUnitMode = Value
                CornerRadius = (2, 2, 2, 2)
            }
        }

        Widget Gem : Glyph {
            Shown <- Kind == 3
            RectBlock Stone : Tint {
                AnchorData.SizeDelta = (36, 36)
                RenderRotation = (0, 0, 45)
                CornerRadiusUnitMode = Value
                CornerRadius = (3, 3, 3, 3)
            }
            RectBlock Facet : Metal {
                AnchorData.AnchoredPosition = (0, 6)
                AnchorData.SizeDelta = (16, 16)
                RenderRotation = (0, 0, 45)
                CornerRadiusUnitMode = Value
                CornerRadius = (2, 2, 2, 2)
                RenderOpacity = 0.85
            }
        }

        Widget Skill : Glyph {
            Shown <- Kind == 4
            Polygon Frame : Part {
                AnchorData.SizeDelta = (52, 52)
                Sides = 6
                Color = @ui.Accent
            }
            Polygon Core : Part {
                AnchorData.SizeDelta = (40, 40)
                Sides = 6
                Color = @ui.Sunken
            }
            RectBlock Spark : Metal {
                AnchorData.SizeDelta = (16, 16)
                RenderRotation = (0, 0, 45)
                CornerRadius = (0, 0, 0, 0)
            }
        }

        Widget Coin : Glyph {
            Shown <- Kind == 5
            RectBlock Disc : Tint : Round {
                AnchorData.SizeDelta = (46, 46)
            }
            Ring Edge : Part {
                AnchorData.SizeDelta = (34, 34)
                StartAngle = 0
                EndAngle = 360
                LineWidth = 3
                Segment = 48
                Color = @ui.OnAccent
                RenderOpacity = 0.45
            }
            RectBlock Mark : Part {
                AnchorData.SizeDelta = (6, 16)
                BodyColor = @ui.OnAccent
                CornerRadiusUnitMode = Value
                CornerRadius = (3, 3, 3, 3)
                RenderOpacity = 0.6
            }
        }

        Widget Scroll : Glyph {
            Shown <- Kind == 6
            RectBlock Sheet : Metal {
                AnchorData.SizeDelta = (38, 48)
                CornerRadiusUnitMode = Value
                CornerRadius = (3, 3, 3, 3)
            }
            VerticalBox Lines {
                AnchorData.SizeDelta = (24, 26)
                Spacing = 6
                RectBlock L1 : Shade { CornerRadius = (0, 0, 0, 0);  @slot { HorizontalAlignment = Fill  Size = (0, 3) } }
                RectBlock L2 : Shade { CornerRadius = (0, 0, 0, 0);  @slot { HorizontalAlignment = Fill  Size = (0, 3) } }
                RectBlock L3 : Tint { CornerRadius = (0, 0, 0, 0);  @slot { HorizontalAlignment = Left  Size = (14, 3) } }
            }
        }

        Widget Key : Glyph {
            Shown <- Kind == 7
            RenderRotation = (0, 0, -45)
            Ring Bow : Part {
                AnchorData.AnchoredPosition = (0, 14)
                AnchorData.SizeDelta = (20, 20)
                StartAngle = 0
                EndAngle = 360
                LineWidth = 6
                Segment = 40
                Color = @ui.Accent
            }
            RectBlock Shaft : Metal {
                AnchorData.AnchoredPosition = (0, -8)
                AnchorData.SizeDelta = (6, 30)
                CornerRadius = (0, 0, 0, 0)
            }
            RectBlock Bit : Metal {
                AnchorData.AnchoredPosition = (6, -18)
                AnchorData.SizeDelta = (8, 6)
                CornerRadius = (0, 0, 0, 0)
            }
        }
    }
}
```

| `Kind` | Name | Drawing |
|---|---|---|
| `0` | Sword | A blade rotated 45°, with guard, grip and pommel |
| `1` | Shield | A rounded shield rim, face and central boss |
| `2` | Potion | A round flask, liquid surface, neck and cork |
| `3` | Gem | A square stone at 45° with a brighter small facet |
| `4` | Skill | A hexagonal frame, inner core and diamond spark |
| `5` | Coin | A disc, a thin ring and a vertical mark |
| `6` | Scroll | A sheet and three lines of writing, the last in the accent colour |
| `7` | Key | A ring bow, shaft and bit, tilted −45° overall |

Usage and limits:

- Write `Icon PurseIcon { Kind = 5 }` in an instance and size it with a slot or anchors; the screens use 32 (purse), 48 (rewards), 56 (item slot), 72 (item card), 120 (item details) and 64 (icon demo).
- It uses preset colours only (`ui.Ink`, `ui.InkFaint`, `ui.Accent`, `ui.Sunken`, `ui.OnAccent`) and references no textures. When replacing it with art later, change the users such as `ItemCard` and `ItemSlot` (swap `Icon` for `Image`), or replace the interior of `Icon.dui` while keeping the `Kind` interface; callers need no change.
- A `Kind` outside 0–7 draws nothing and leaves only empty space.
- Parts set `Raycastable = Disabled` and never block clicks.
- The order of `RectBlock.CornerRadius` is **bottom-right, top-right, top-left, bottom-left** (not clockwise from top-left), and the unit defaults to percent (`1` is a full corner radius); preset panel styles set the mode to `Value` and write pixels. The `Round` style relies on the default percent mode.

<a id="item-card-and-slot"></a>

## Item card and item slot

<a id="item-card"></a>

### Item card

`Blocks/ItemCard.dui` is a card in a list of selectable things: an icon and glow in a well, a name, a category and a count badge in the corner; when selected it switches to the `ui.CardSelected` face.
```dui
// DreamSource/UI/Blocks/ItemCard.dui
class /Game/UI/Blocks/WBP_ItemCard
use "Theme.dui" as ui
use "Blocks/Icon.dui" as Icon

props {
    Text   Name
    Text   Kind
    Integer Glyph = 0
    Text   Count
    Bool   Selected = false
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Face : ui.Card : ui.FillSlot
    RectBlock Picked : ui.CardSelected : ui.FillSlot {
        Shown <- Selected
    }
    VerticalBox Column : ui.FillSlot {
        Padding = (16, 16, 16, 14)
        Spacing = 10
        // The icon sits in a well of its own, so nothing drawn for it can reach the words below.
        Widget Art {
            + Overlay { }
            @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 112) }
            RectBlock ArtWell : ui.Well : ui.FillSlot
            RectBlock Halo : ui.Glow {
                @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Size = (104, 104) }
            }
            Icon Picture {
                Kind <- Glyph
                @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Size = (72, 72) }
            }
            Text CountText : ui.Caption {
                Text <- Count
                Color = @ui.Ink
                HAlign = Right
                @slot { HorizontalAlignment = Right  VerticalAlignment = Bottom  Padding = (0, 0, 8, 6) }
            }
        }
        Text NameText : ui.Lead {
            Text <- Name
            FontSize = @ui.SizeBody
            @slot HorizontalAlignment = Fill
        }
        Text KindText : ui.Caption {
            Text <- Kind
            Color = @ui.InkSoft
            @slot HorizontalAlignment = Fill
        }
    }
}
```

Usage and limits:

- Size the card in a horizontal box: the starter screens use 168×220 (results loot and demos) and the curved-card sample uses 200×250. For example `ItemCard Garnet : CardCell { Name = "River Garnet"; Kind = "Gem"; Glyph = 3; Count = "x2" }`.
- `Glyph` is the `Kind` of the `Icon`; `Kind` is the category text under the card; `Count` is written in the bottom-right corner of the icon area (it may be empty); `Name` is the name. Treating `Glyph` as the category and `Kind` as the number is the most common mix-up.
- The icon sits centred at 72 px in a 112 px high well; the glow stays inside the well and the name and category below, so decoration never covers text. Change the file if you need a larger icon.
- This block is presentation plus the `Selected` look, with no click event; to make it selectable, overlay a `Native.Button` or wrap it.
- Long names can overflow the width; after changing copy, run `layout` to check for `DUI8002`.

<a id="item-slot"></a>

### Item slot

`Blocks/ItemSlot.dui` is one cell of an inventory grid: a well, an icon, a rarity strip along the bottom, a count at the top-right and a selection fill.
```dui
// DreamSource/UI/Blocks/ItemSlot.dui
class /Game/UI/Blocks/WBP_ItemSlot
use "Theme.dui" as ui
use "Blocks/Icon.dui" as Icon

// One square of an inventory grid. Glyph is the Icon's Kind; Rarity 0 to 4 is common to legendary and colours the
// strip along the bottom; Empty shows the bare well.
props {
    Integer Glyph = 0
    Integer Rarity = 0
    Text    Count
    Bool    Empty = false
    Bool    Selected = false
}

style Strip {
    Raycastable = Disabled
    CornerRadius = (0, 0, 0, 0)
    @slot { HorizontalAlignment = Fill  VerticalAlignment = Bottom  Padding = (8, 0, 8, 6)  Size = (0, 3) }
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Well : ui.Well : ui.FillSlot
    RectBlock Picked : ui.CardSelected : ui.FillSlot {
        Shown <- Selected
    }
    Icon Picture {
        Kind <- Glyph
        Shown <- !Empty
        @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Padding = (0, 0, 0, 6)  Size = (56, 56) }
    }
    RectBlock Common : Strip { BodyColor = @ui.Common;  Shown <- !Empty && Rarity == 0 }
    RectBlock Uncommon : Strip { BodyColor = @ui.Uncommon;  Shown <- !Empty && Rarity == 1 }
    RectBlock Rare : Strip { BodyColor = @ui.Rare;  Shown <- !Empty && Rarity == 2 }
    RectBlock Epic : Strip { BodyColor = @ui.Epic;  Shown <- !Empty && Rarity == 3 }
    RectBlock Legendary : Strip { BodyColor = @ui.Legendary;  Shown <- !Empty && Rarity == 4 }
    Text CountText : ui.Caption {
        Text <- Count
        Color = @ui.Ink
        HAlign = Right
        @slot { HorizontalAlignment = Right  VerticalAlignment = Top  Padding = (0, 6, 8, 0) }
    }
}
```

Usage and limits:

- The starter screens give grid cells `@slot Size = (104, 104)` and use 76×76 for the quick bar; `rows` tables can write the values directly (in the order `Glyph`, `Rarity`, `Count`):
  ```dui
  rows ItemSlot : Cell (Glyph, Rarity, Count) {
      0, 2, "" { Selected = true };  1, 1, "";  2, 0, "x3"
  }
  ```

  Empty cells use `ItemSlot : EmptyCell`, where `style EmptyCell : Cell { Empty = true }`.
- `Rarity` ranges from 0 to 4 and maps to the `Common`, `Uncommon`, `Rare`, `Epic` and `Legendary` rarity strips; `Empty = true` draws no icon or rarity strip, but `Count` is still drawn, so do not pass a count for an empty slot. A `Rarity` outside 0–4 has no strip.
- `Glyph` is the `Kind` of the `Icon`.
- Like `ItemCard`, it is a presentation block with no click event; selection is controlled by `Selected`.

<a id="hud-plate"></a>

## HUD plate

`Blocks/HudPlate.dui` is one corner of a HUD: a name, a level and two meters (health and stamina) on a translucent plate. It stands on `ui.Plate`, so it stays readable over a bright sky or a dark cave.
```dui
// DreamSource/UI/Blocks/HudPlate.dui
class /Game/UI/Blocks/WBP_HudPlate
use "Theme.dui" as ui

// A HUD corner: a name, a level and two meters on a see-through plate that keeps them readable over any scene.
props {
    Text   Name
    Text   Level
    Number Health = 0.8
    Number Stamina = 0.6
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Back : ui.Plate : ui.FillSlot
    VerticalBox Column : ui.FillSlot {
        Padding = (20, 16, 20, 18)
        Spacing = 10
        HorizontalBox Top {
            Spacing = 10
            @slot HorizontalAlignment = Fill
            Text NameText : ui.Lead {
                Text <- Name
                FontSize = @ui.SizeBody
                @fill
            }
            Text LevelText : ui.AccentText {
                Text <- Level
                HAlign = Right
            }
        }
        Native.ProgressBar HealthBar : ui.MeterBad {
            Percent <- Health
            @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 10) }
        }
        Native.ProgressBar StaminaBar : ui.MeterGood {
            Percent <- Stamina
            @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 6) }
        }
    }
}
```

Usage and limits:

- Size it and anchor it to a corner of the HUD, for example 380×104, 48 px from the bottom-left; the starter field HUD puts it bottom-left (`AnchorData.AnchorMin/Max = (0, 0)`, `Pivot = (0, 0)`, `AnchoredPosition = (48, 48)`).
- `Health` and `Stamina` are 0–1 `Number`s using `MeterBad` and `MeterGood` respectively; `Level` is accent-coloured text. The two meters are fixed; for a third, copy the file into a local variant (change the `class` line and its callers).
- It covers one HUD group only; the full HUD is made of plates and prompts. Do not give it a full-screen backdrop in a real HUD (the field HUD's `Scene` is for preview only).
- Presentation block; bind the props to character data to update it.

<a id="key-hint-and-menu-item"></a>

## Key hint and menu item

<a id="key-hint"></a>

### Key hint

`Blocks/KeyHint.dui` is a key cap plus a line of description, used for prompts along the bottom of a screen or in a HUD.
```dui
// DreamSource/UI/Blocks/KeyHint.dui
class /Game/UI/Blocks/WBP_KeyHint
use "Theme.dui" as ui

// A prompt: a key cap and what it does. Give the instance a size in its slot, e.g. @slot Size = (150, 36).
props {
    Text Key
    Text Action
}

Widget Root : ui.FillParent {
    + HorizontalBox { Spacing = 10 }
    Widget Cap {
        // No size of its own (a node's default is 100 x 100): the cap is as wide as its label.
        AnchorData.SizeDelta = (0, 0)
        + Overlay { }
        @slot { VerticalAlignment = Center  MinDesiredSize = (36, 32) }
        RectBlock CapFace : ui.KeyCap : ui.FillSlot
        // Filling the cap, the label measures the cap: as wide as the key's name and its margin, never narrower
        // than the cap's 36.
        Text KeyText : ui.Label {
            Text <- Key
            AnchorData.SizeDelta = (0, 0)
            FontSize = @ui.SizeCaption
            Margin = (10, 0, 10, 0)
            @slot { HorizontalAlignment = Fill  VerticalAlignment = Fill }
        }
    }
    Text ActionText : ui.Caption {
        Text <- Action
        Color = @ui.InkSoft
        @fill
        @slot VerticalAlignment = Center
    }
}
```

Usage and limits:

- Give it a slot size, for example `KeyHint Pick { Key = "Enter"; Action = "Equip"; @slot Size = (150, 36) }`; the root is `ui.FillParent`, and the default 100×100 will look large. Write multi-key combinations (`"W S"`, `"Q E"`) directly into `Key`.
- The key cap sizes to its text: both `Cap` and `KeyText` set `AnchorData.SizeDelta = (0, 0)`, otherwise the node's default 100×100 becomes the cap size; the cap is at least 36×32, with 10 px left and right of the label. Keep both sizes at zero when changing the cap style.
- The description uses `ui.Caption` and `ui.InkSoft`, centred vertically in the remaining space. It takes no input and only prompts.
- Put several prompts in one row with a `HorizontalBox`; the starter screens put the whole group in a corner of the screen.

<a id="menu-item"></a>

### Menu item

`Blocks/MenuItem.dui` is one line of a vertical menu: a label on the left, a short note on the right and an accent bar when selected. Clicking the whole line fires `Picked`.
```dui
// DreamSource/UI/Blocks/MenuItem.dui
class /Game/UI/Blocks/WBP_MenuItem
use "Theme.dui" as ui

// One line of a vertical menu: a label, and a short note on the right. The selected line gets the weak accent fill
// and an accent bar on its left edge.
props {
    Text Label
    Text Note
    Bool Selected = false
}
events {
    Picked
}

Widget Root : ui.FillParent {
    + Overlay { }
    Native.Button Face : ui.TabOff : ui.FillSlot {
        OnClicked -> emit Picked()
    }
    RectBlock Wash : ui.AccentFade : ui.FillSlot {
        Shown <- Selected
        RenderOpacity = 0.25
        Raycastable = Disabled
    }
    RectBlock Edge : ui.AccentBar {
        Shown <- Selected
        Raycastable = Disabled
        @slot { HorizontalAlignment = Left  VerticalAlignment = Fill  Padding = (0, 8, 0, 8)  Size = (3, 0) }
    }
    HorizontalBox Line : ui.FillSlot {
        Padding = (24, 0, 20, 0)
        Raycastable = Disabled
        Text LabelText : ui.Lead {
            Text <- Label
            @fill
            @slot VerticalAlignment = Center
        }
        Text NoteText : ui.Caption {
            Text <- Note
            Color = @ui.InkSoft
            HAlign = Right
            @slot VerticalAlignment = Center
        }
    }
}
```

Usage and limits:

- Put it in a `VerticalBox` and give it a row height (60 for the title menu): `style Line { @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 60) } }`, then `MenuItem Continue : Line { Label = "Continue"; Note = "Chapter III"; Selected = true }`.
- The clickable face is `Face` underneath (`Native.Button : ui.TabOff`), which fires `Picked` on click; the `Wash` and `Edge` above it on selection are look only and set `Raycastable = Disabled`. Any decoration you add to the line must also ignore the pointer, or clicks will land on the decoration.
- Only one item is selected: the host maintains `Selected`; `Picked` takes no arguments and routes per instance (`Picked -> HandleContinue`) or is captured at the parent; `MenuItem` never switches selection itself.
- `Note` may be empty; `ui.TabOff` provides the hover fill, and the selected fill uses `ui.AccentFade` (opacity 0.25).

<a id="turned-in-3d"></a>

## Turned-in-3D examples

Game interfaces repeatedly need three kinds of turn: two side panels facing the centre of the screen, a tabletop seen at a downward angle, and a row of cards curved toward the player. The three screens `Blocks/FacingPanels.dui`, `Blocks/TableTop.dui` and `Blocks/CardArc.dui` in the example library demonstrate these three techniques; they are not `use`-able components, and the key syntax is as follows.

| View | Technique | Effect |
|---|---|---|
| Left panel facing the centre | `RenderRotation = (0, -14, 0)` | The panel's right edge (the inner side) is farther away and drawn shorter |
| Right panel facing the centre | `RenderRotation = (0, 14, 0)` | The panel's left edge (the inner side) is farther away and drawn shorter |
| A tabletop seen from above at an angle, tilted back | `RenderRotation = (-35, 0, 0)` | The top edge is farther away and narrower |
| A row of cards curved toward the player | Yaw is negative to the left of centre and positive to the right, growing with distance from the centre, and `0` at the centre | Each card's inner edge is farther away, and the middle card faces the player |
| Move outer cards back / the middle card forward | `RenderTranslation = (60, 0, 0)` / `(-40, 0, 0)` | X is depth: positive pushes away, negative pulls closer |

`RenderRotation = (Pitch, Yaw, Roll)`: positive Yaw brings the node's right edge closer, and positive Pitch brings the top edge closer. Rotation is around `RenderTransformPivot`; `RenderRotation`, `RenderTranslation` and `RenderScale` affect drawing only and do not enter layout (see [Positions, sizes and render transforms](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#positions-sizes-and-transforms)). `layout` writes a facing description for faces tilted more than 2° (`faces` and the inline `turned in 3D`); read that line to verify the direction, see [What layout returns](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/#what-layout-returns).

`CardArc.dui` uses the same card block; the five cards differ only in rotation and translation:
```dui
style CardSlot { @slot Size = (200, 250) }

HorizontalBox Arc {
    Spacing = 40
    AnchorData.SizeDelta = (1160, 250)
    ItemCard FarLeft : CardSlot {
        Name = "Tidecaller"; Kind = "Relic"; Glyph = 3
        RenderRotation = (0, -24, 0)
        RenderTranslation = (60, 0, 0)
    }
    ItemCard Left : CardSlot {
        Name = "Ashen Crown"; Kind = "Relic"; Glyph = 4
        RenderRotation = (0, -12, 0)
        RenderTranslation = (20, 0, 0)
    }
    ItemCard Middle : CardSlot {
        Name = "Heron Lantern"; Kind = "Relic"; Glyph = 6; Selected = true
        RenderTranslation = (-40, 0, 0)
    }
    ItemCard Right : CardSlot {
        Name = "Ferryman's Coin"; Kind = "Relic"; Glyph = 5
        RenderRotation = (0, 12, 0)
        RenderTranslation = (20, 0, 0)
    }
    ItemCard FarRight : CardSlot {
        Name = "Saltglass Eye"; Kind = "Relic"; Glyph = 2
        RenderRotation = (0, 24, 0)
        RenderTranslation = (60, 0, 0)
    }
}
```

`FacingPanels.dui` anchors two 440×480 `Panel`s at the left and right midpoints (`AnchoredPosition = (120, 0)` and `(-120, 0)`), with `RenderRotation = (0, -14, 0)` on the left and `(0, 14, 0)` on the right, each containing four `ListRow`s. `TableTop.dui` places a 1240×680 board at `(0, -60)` with an overall `RenderRotation = (-35, 0, 0)`; the board's six `Region` cards (`ui.Card`, one of them `ui.CardSelected`) tilt with the plane in their own plane.

<a id="demo-screens"></a>

## Demo screens

Two more full-screen files arrange the blocks together so you can review all styles and preset combinations at once: `Blocks/PanelsDemo.dui` is a `Panel` with an introduction, three `StatBar`s and footer buttons plus a list panel with three `Tab`s and five `ListRow`s; `Blocks/ItemsDemo.dui` is a `HudPlate`, a row of six `ItemCard`s and a row of eight `Icon` kinds. They are not `use`-able components, and their layout follows the same block usage; for one visual check page that gathers every block, you can put one together from the blocks above following this structure. The five starter screens show more complete combinations; see [Starter screens](https://gui.toolchain.64hz.cn/en/docs/authoring/starter-screens/).

<a id="common-mistakes"></a>

## Editing, common mistakes and diagnostics

The order for changing a block:

1. **Change the look** by editing `Theme.dui` at the source root first; to change a block's structure, edit the copy in your project — every screen that `use`s it changes too. To affect only one screen, copy to a new name, change the `class` line and create a new class, then have that screen `use` the new file.
2. **Connect data** by assigning props or binding with `<-`; cells in `rows` are written values, not bindings.
3. **Add interaction** with `Picked -> Handler` or `OnClicked -> Handler`; the handler must be on the screen class. To forward the event outward, declare `events { ... }` and then `emit`.
4. **Check the paths**: the `class` line, the Blueprint path and the `use` path must agree.
5. **Re-check**: `check` → `compile` → `layout` (use `sizes` to test several viewports) → `preview`; see [Check and layout tools](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/).

| Symptom | Cause | Fix |
|---|---|---|
| The whole screen is scaled up or overflows the viewport | The design canvas lacks `@slot Size`, or only `SizeDelta` was changed | Write `(1920, 1080)` in both; see [Screen root](#screen-root). |
| No backdrop on the sides of a wide viewport | `Backdrop` was put inside `ScaleBox` | Move it outside `ScaleBox`, before `Design`. |
| Badge or slot content becomes 100×100 and overflows | Slots without a layout box place content by anchors, and a node defaults to 100×100 | Use `ui.FillParent` for the badge (such as `Dot`), or set anchors and size yourself. |
| Rows or tabs are the wrong size | The root is `ui.FillParent` and the slot gives no size | Give `@slot Size` or `MinDesiredSize`. |
| Clicking a menu item does nothing | A decoration layer took the hit, or `Picked` is not routed | Set `Raycastable = Disabled` on the decoration; write `Picked -> Handler` on the instance. |
| Selection state does not change | Clicking does not change props | Change `Selected` in the host handler and ensure only one is `true`. |
| `DUI8008` or `DUI8009` | Decoration leaves the card or is drawn over text | Adjust padding and sizes; when overflow is intentional, add the `Bleed` tag to the node; see [Layout failures](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#layout-failures). |
| `DUI2012` or `DUI5018` | The file cannot be read or the component class does not exist | Check the source root and `use` paths; create a Blueprint for the file from its `class` line. |
| Colours do not change after switching presets | The block hard-codes colours or sizes, or only the host screen's `use` line was changed | Use `@ui.*`; edit `Theme.dui` at the source root (see [Presets and look combinations](#presets)). |
| `DUI4003` | A resource was put in a tuple, for example `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` | A resource is a complete value; write literal numbers, or use the style's `Padding`. |
| Table data updates have no effect | Cells in `rows` are written values | Use `for` / `each` for dynamic lists, or make rows components with prop bindings; see [`rows`](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#rows). |

Layout diagnostics are produced only when laying out for a given viewport (`layout` / `preview`) and never fail compilation; for all codes and causes see [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/).

<a id="presets"></a>

## Presets and look combinations

The preset names each block uses are listed below (for the full list see [Presets](https://gui.toolchain.64hz.cn/en/docs/authoring/presets/)):

| Block | Preset styles and resources used |
|---|---|
| Screen root | `ScreenBackdrop`, `Heading`, `FillParent`, `FillSlot` |
| Panel | `Panel`, `AccentFade`, `Overline`, `Title`, `Divider`, `FillParent`, `FillSlot` |
| Stat bar | `Body`, `Figure`, `GoodText`, `BadText`, `Meter`, `SizeBody` |
| Tab | `TabOn`, `TabOff`, `Label`, `LabelQuiet`, `AccentBar`, `FillParent`, `FillSlot` |
| List row | `CardSelected`, `AccentBar`, `Lead`, `Caption`, `InkSoft`, `Figure`, `FillParent`, `FillSlot` |
| Placeholder icon | `Ink`, `InkFaint`, `Accent`, `Sunken`, `OnAccent`, `FillParent` |
| Item card | `Card`, `CardSelected`, `Well`, `Glow`, `Lead`, `Caption`, `Ink`, `InkSoft`, `SizeBody`, `FillParent`, `FillSlot` |
| Item slot | `Well`, `CardSelected`, `Caption`, `Ink`, `Common`, `Uncommon`, `Rare`, `Epic`, `Legendary`, `FillParent`, `FillSlot` |
| HUD plate | `Plate`, `Lead`, `AccentText`, `MeterBad`, `MeterGood`, `SizeBody`, `FillParent`, `FillSlot` |
| Key hint | `KeyCap`, `Label`, `Caption`, `InkSoft`, `SizeCaption`, `FillParent`, `FillSlot` |
| Menu item | `TabOff`, `AccentFade`, `AccentBar`, `Lead`, `Caption`, `InkSoft`, `FillParent`, `FillSlot` |

- Reskinning only changes the preset name in `Theme.dui`; every block and screen that gets `ui` through it changes together. **Changing only the host screen's own `use` line is not enough**: block files each write `use "Theme.dui" as ui` and still take the preset from the source root.
- To make your own preset: copy a preset to the source root (do not put it in `<source root>/Presets/`, which would shadow the plugin's preset of the same name), keep the name it declares, change the values, then point `Theme.dui` at it.
- Layout sizes in the blocks are written for the 1920×1080 design canvas; scaling is handled by the root's `ScaleBox`, so do not calculate scale again inside each block.
- Control styles for buttons, progress bars, tabs and so on are set to `StyleSource = Inline` by the presets, so they apply even when the project has a style sheet; for the difference between project-level style sheets and `.dui` preset libraries see [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/).

For the complete source of the five screens and per-screen adaptation notes, see [Starter screens](https://gui.toolchain.64hz.cn/en/docs/authoring/starter-screens/).
