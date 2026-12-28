# Starter screens

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/authoring/starter-screens.md` by `.skill/build-reference.ps1`.
Five complete screens, each representing a kind of view: a title menu, an inventory, a field HUD, a quest journal and a results screen. Each is one `.dui` file built from the [building blocks](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/), taking its look from a [preset](https://gui.toolchain.64hz.cn/en/docs/authoring/presets/) only through `Theme.dui`. They are laid out on a 1920×1080 design canvas and fitted to the viewport by a `ScaleBox`; the names, places and values in them are placeholder data written in a game's voice, to be replaced with your own on integration.

The documentation records that all five screens lay out without problems under the four presets `Default`, `Ember`, `Signal` and `Paper`, and at the three sizes 1920×1080, 1280×720 and 2560×1440; this page has not re-run the checks. Copying, class creation and compilation work the same way as for the building blocks, see [Add to a project](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/#add-to-project): first place `Theme.dui` and `Blocks/`, then put the five `Starter/` files under `<source root>/Starter/`, create a `UDreamTextUserWidget` Blueprint from each file's `class` line and point it at the source file.

Start from the screen closest to what you need, not from an empty file. Below come the shared conventions and an overview first, then each screen's layout, source and change points, and finally data binding, interaction and common mistakes.

<a id="at-a-glance"></a>

## The five screens at a glance

| Screen | File (under `Starter/`) | Class | Blocks used | View | 3D |
|---|---|---|---|---|---|
| [Title menu](#title-menu) | `TitleMenu.dui` | `/Game/UI/Starter/WBP_TitleMenu` | `MenuItem`, `KeyHint` | Left: title and five-line menu; right: save card; corners: version, key hints | Save card `RenderRotation = (0, 14, 0)` |
| [Inventory](#inventory) | `Inventory.dui` | `/Game/UI/Starter/WBP_Inventory` | `Panel`, `Tab`, `StatBar`, `ItemSlot`, `Icon`, `KeyHint` | Header bar; left 6×5 grid; right details; bottom prompts | None |
| [Field HUD](#field-hud) | `FieldHud.dui` | `/Game/UI/Starter/WBP_FieldHud` | `HudPlate`, `ItemSlot`, `KeyHint` | Objective, compass, place and time, interaction prompt, vitals, quick bar; `Scene` preview only | None |
| [Quest journal](#quest-journal) | `Journal.dui` | `/Game/UI/Starter/WBP_Journal` | `Tab`, `ListRow`, `Icon`, `KeyHint` | Left: quest list; right: quest page | None |
| [Results screen](#results) | `Results.dui` | `/Game/UI/Starter/WBP_Results` | `StatBar`, `ItemCard` | Left: rank; centre: run stats; right: loot; bottom: buttons | Rank card `RenderRotation = (0, -16, 0)` |

<a id="shared-rules"></a>

## Shared conventions

- **One design canvas.** Every screen is `ui.FillParent` + `Overlay`; the title menu, inventory, journal and results put a full-screen backdrop (`ui.ScreenBackdrop`) at the bottom layer, and the field HUD uses `Scene` as a fake preview backdrop (delete it in a real HUD). All backdrops sit outside the `ScaleBox`; the canvas is a 1920×1080 `Widget Design` writing both `SizeDelta` and `@slot Size`. Only the backdrop is outside the canvas; every other node is placed in design pixels on the canvas. See [Screen root](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/#screen-root) for the rules.
- **Margins have a rhythm.** Main panels stay 112 px from the left and right edges of the canvas (the right column of the inventory, journal and results), and key hints sit at 112 px too; HUD groups stay 48 px from the edges; the title menu uses 160 / 200 px for its composition. Groups at the top and bottom reuse the same spacing; empty space inside panels stays at the end of a list or above its buttons, not between unrelated content.
- **Three levels of text.** Titles and figures use `Ink`, body text uses `InkSoft`, labels and small print use `InkFaint` or `Overline`; the accent is reserved for the most important things — the rank letter, the selected row, the primary button — do not colour every heading.
- **Layering.** Panels sit one step above the backdrop (gradient, hairline edge, soft shadow), cards a step above panels, and wells a step below. Glows go behind figures or icons, never over text.
- **Use 3D sparingly.** Only the title menu's save card and the results rank card turn toward the centre of the screen by a Yaw; content that is read for long stays flat.
- **State via `Selected`.** Selected tabs, rows and cards are the same block with `Selected = true`, with marker parts toggled by `Shown <- Selected`; do not duplicate two versions.
- **Copy reads like real data.** Names, places and counts differ from one another and read like text in a game; they are static placeholders, to become bindings when data is connected (see [How to modify](#how-to-modify)).

<a id="title-menu"></a>

## Title menu

The first screen after the game launches: the game name and a five-line menu on the left, the save card that `Continue` resumes on the right, the version number at bottom-left and key hints at bottom-right. It demonstrates `MenuItem`, `KeyHint` and a panel turned toward the centre of the screen.

**Layout and composition**

- The root is the standard skeleton: `ScreenBackdrop` outside `ScaleBox`, and `Design` at 1920×1080 writing `@slot Size = (1920, 1080)`.
- The left column `VerticalBox Column` is anchored at the left midpoint with `Pivot = (0, 0.5)`, `AnchoredPosition = (160, 10)`, `SizeDelta = (560, 720)` and spacing 12: Overline tagline → 96 px `Display` game name → `Lead` pitch (40 px bottom padding) → five `MenuItem`s: `Continue` (note Chapter III, selected initially), `New journey`, `Load` (note 6 saves), `Settings`, `Quit`.
- The right card `Widget Save` is anchored at the right midpoint at `(-200, 20)`, 600×360, with `RenderRotation = (0, 14, 0)`. Inside the card, `Overlay` holds, in order, the `ui.Panel` face, a top `ui.AccentFade`, and a `VerticalBox`: Continue kicker, chapter title and place, divider, the Level / Played / Saved items, a spacer, chapter progress 64 % and a progress bar. `Light` (`ui.Glow`, 900×900, opacity 0.7) is drawn before the left column and the card, as a soft backdrop glow for the right half of the screen.
- The version `Caption` is marked `@noloc` so it is not translated; at bottom-right, `Hints` holds two `KeyHint`s (Enter / Select, W S / Move).
```dui
// DreamSource/UI/Starter/TitleMenu.dui
class /Game/UI/Starter/WBP_TitleMenu
use "Theme.dui" as ui
use "Blocks/MenuItem.dui" as MenuItem
use "Blocks/KeyHint.dui" as KeyHint

style Line {
    @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 60) }
}
style Fact {
    + VerticalBox { Spacing = 2 }
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Backdrop : ui.ScreenBackdrop : ui.FillSlot
    ScaleBox Fit : ui.FillSlot {
        Stretch = ScaleToFit
        Widget Design {
            AnchorData.SizeDelta = (1920, 1080)
            @slot Size = (1920, 1080)

            // A wide soft light behind the save card. It sits under the card and reaches no text.
            RectBlock Light : ui.Glow {
                AnchorData.AnchorMin = (1, 0.5)
                AnchorData.AnchorMax = (1, 0.5)
                AnchorData.AnchoredPosition = (-500, 20)
                AnchorData.SizeDelta = (900, 900)
                RenderOpacity = 0.7
            }

            // ---------------------------------------------------------------- the title and the menu, on the left
            VerticalBox Column {
                AnchorData.AnchorMin = (0, 0.5)
                AnchorData.AnchorMax = (0, 0.5)
                AnchorData.Pivot = (0, 0.5)
                AnchorData.AnchoredPosition = (160, 10)
                AnchorData.SizeDelta = (560, 720)
                Spacing = 12

                Text Tagline : ui.Overline { Text = "A tale of the Saltmarsh";  @slot HorizontalAlignment = Fill }
                Text Name : ui.Display { Text = "Hollow Tide";  FontSize = 96;  @slot HorizontalAlignment = Fill }
                Text Pitch : ui.Lead {
                    Text = "The sea took the village. The bell still rings."
                    Color = @ui.InkSoft
                    @slot { HorizontalAlignment = Fill  Padding = (0, 0, 0, 40) }
                }
                MenuItem Continue : Line { Label = "Continue";  Note = "Chapter III";  Selected = true }
                MenuItem NewJourney : Line { Label = "New journey" }
                MenuItem Load : Line { Label = "Load";  Note = "6 saves" }
                MenuItem Settings : Line { Label = "Settings" }
                MenuItem Quit : Line { Label = "Quit" }
            }

            // ---------------------------------------------------------------- the save the selected line resumes,
            // turned toward the menu
            Widget Save {
                AnchorData.AnchorMin = (1, 0.5)
                AnchorData.AnchorMax = (1, 0.5)
                AnchorData.Pivot = (1, 0.5)
                AnchorData.AnchoredPosition = (-200, 20)
                AnchorData.SizeDelta = (600, 360)
                RenderRotation = (0, 14, 0)
                + Overlay { }
                RectBlock SaveFace : ui.Panel : ui.FillSlot
                RectBlock SaveEdge : ui.AccentFade {
                    @slot { HorizontalAlignment = Fill  VerticalAlignment = Top  Padding = (16, 0, 16, 0)  Size = (0, 2) }
                }
                VerticalBox SaveColumn : ui.FillSlot {
                    Padding = (36, 32, 36, 32)
                    Spacing = 10
                    Text SaveKicker : ui.Overline { Text = "Continue";  Color = @ui.Accent;  @slot HorizontalAlignment = Fill }
                    Text Chapter : ui.Title { Text = "III. The Drowned Bell";  @slot HorizontalAlignment = Fill }
                    Text Place : ui.Body { Text = "Saltmarsh, east of the ferry";  @slot HorizontalAlignment = Fill }
                    RectBlock SaveRule : ui.Divider { @slot { HorizontalAlignment = Fill  Padding = (0, 12, 0, 12)  Size = (0, 2) } }
                    HorizontalBox Facts {
                        Spacing = 48
                        Widget Level : Fact {
                            Text LevelLabel : ui.Overline { Text = "Level" }
                            Text LevelValue : ui.Figure { Text = "14" }
                        }
                        Widget Played : Fact {
                            Text PlayedLabel : ui.Overline { Text = "Played" }
                            Text PlayedValue : ui.Figure { Text = "12 h 40 m" }
                        }
                        Widget Saved : Fact {
                            Text SavedLabel : ui.Overline { Text = "Saved" }
                            Text SavedValue : ui.Figure { Text = "2 h ago" }
                        }
                    }
                    Widget Spacer { AnchorData.SizeDelta = (0, 0);  @fill }
                    HorizontalBox ProgressLine {
                        Spacing = 12
                        @slot HorizontalAlignment = Fill
                        Text ProgressLabel : ui.Caption { Text = "Chapter progress";  @fill }
                        Text ProgressValue : ui.Caption { Text = "64 %";  Color = @ui.Ink;  HAlign = Right }
                    }
                    Native.ProgressBar Progress : ui.Meter {
                        Percent = 0.64
                        @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 6) }
                    }
                }
            }

            // ---------------------------------------------------------------- the corners
            Text Version : ui.Caption {
                Text = "Version 0.9.2" @noloc
                AnchorData.AnchorMin = (0, 0)
                AnchorData.AnchorMax = (0, 0)
                AnchorData.Pivot = (0, 0)
                AnchorData.AnchoredPosition = (160, 52)
                AnchorData.SizeDelta = (300, 24)
            }
            HorizontalBox Hints {
                Spacing = 40
                AnchorData.AnchorMin = (1, 0)
                AnchorData.AnchorMax = (1, 0)
                AnchorData.Pivot = (1, 0)
                AnchorData.AnchoredPosition = (-160, 46)
                AnchorData.SizeDelta = (320, 36)
                KeyHint Pick { Key = "Enter";  Action = "Select";  @slot Size = (150, 36) }
                KeyHint Move { Key = "W S";  Action = "Move";  @slot Size = (130, 36) }
            }
        }
    }
}
```

**How to change it**

- Titles and copy: change `Text = "..."`; leave `Note` empty to hide the note. Only `Continue` is selected initially; change its `Selected` when switching.
- Menu actions: none of the five lines is wired to an event. Write routes such as `Picked -> HandleContinue` on each line and implement the handler in the `WBP_TitleMenu` Blueprint; `MenuItem` only fires `Picked` and neither switches selection nor closes the screen. For routing rules see [Event routes, bindings and viewmodels](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/#event-routes).
- Save card data: chapter, place, Level / Played / Saved and the 0.64 progress bar are static values; on integration, add variables or a viewmodel to the screen class, change `Text =` to a `<-` binding and change `Percent = 0.64` to `Percent <- ...`.
- 3D direction: the save card is on the right, so Yaw is positive (`+14`); move it to the left and make Yaw negative. Do not rotate the long menu on the left.
- The version number is not localized: keep `@noloc`; to localize it, remove it and add `@key` / `@note` to the string (see [Values](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#values)).
- When the card's content grows, give it a taller size or reduce the rows; panels do not clip, so overflow draws outside the card rectangle.

<a id="inventory"></a>

## Inventory

A header bar (title, five tabs, purse and weight), a 6-column × 5-row item grid on the left, the detail panel for the selected item on the right and key hints at bottom-left. It combines `Panel`, `Tab`, `StatBar`, `ItemSlot`, `Icon` and `KeyHint`, the widest range of building blocks of any screen.

**Layout and composition**

- The header `Header` spans the top: `AnchorMin = (0, 1)`, `AnchorMax = (1, 1)`, `Pivot = (0.5, 1)`, `AnchoredPosition = (0, -56)`, `SizeDelta = (-224, 96)` (112 px left and right). The `HorizontalBox` has spacing 48: `Titles` (Overline Inventory, Heading Pack), `Tabs` (All selected, Weapons, Armour, Supplies, Materials, each 132×44), `Purse` (`Icon Kind = 5` 32×32, `Figure` 1,240, divider, Body 38 / 60 kg).
- The left `Grid` is anchored at the left midpoint at `(112, -24)`, 748×720: a `ui.Panel` face plus a `VerticalBox` (padding 32 / 28 / 32 / 32, spacing 12). The headers are “14 of 30 slots” and “Sorted by kind”; below are 5 rows × 6 columns: the first two rows each have six `rows ItemSlot : Cell`, the third row uses `rows` for its first two cells and `ItemSlot : EmptyCell` for the remaining four, and the fourth and fifth rows are all empty. `Cell` is 104×104, and `EmptyCell` inherits it with `Empty = true`. That is 30 cells, 14 filled.
- The right `Panel Detail` is anchored at the right midpoint at `(-112, -24)`, 880×720, with `Kicker = "Rare weapon"` and `Heading = "Ashwood Longbow"`. The body holds, in order, Showcase (a 200×200 well, `ui.Glow`, `Icon Kind = 0` 120×120; on the right the blurb and Damage / Weight / Value), three `StatBar`s (Draw weight 48 / +6 / 64 %; Range 62 m / 78 %; Handling 31 / −4 / 31 %), three chips under Traits (`ui.Chip` + `Caption`), and the Drop, Compare and Equip buttons in `slot Footer` (the first two secondary, Equip primary).
- Bottom-left `Hints`: Enter / Equip, S / Sort by kind, Esc / Close.
- The long blurb explicitly sets `bAutoWrapText = true` and `OverflowType = VerticalOverflow`. Wrapped text in a horizontal box still needs `WrapTextAt`; see [Measurement boundaries for text and scroll boxes](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#text-and-scroll-measurement).
```dui
// DreamSource/UI/Starter/Inventory.dui
class /Game/UI/Starter/WBP_Inventory
use "Theme.dui" as ui
use "Blocks/Panel.dui" as Panel
use "Blocks/Tab.dui" as Tab
use "Blocks/StatBar.dui" as StatBar
use "Blocks/ItemSlot.dui" as ItemSlot
use "Blocks/Icon.dui" as Icon
use "Blocks/KeyHint.dui" as KeyHint

style Cell {
    @slot Size = (104, 104)
}
style EmptyCell : Cell {
    Empty = true
}
style GridRow {
    + HorizontalBox { Spacing = 12 }
}
style StatRow {
    @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 52) }
}
style ChipCell {
    AnchorData.SizeDelta = (0, 0)
    @slot MinDesiredSize = (0, 32)
}
style TabCell {
    @slot Size = (132, 44)
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Backdrop : ui.ScreenBackdrop : ui.FillSlot
    ScaleBox Fit : ui.FillSlot {
        Stretch = ScaleToFit
        Widget Design {
            AnchorData.SizeDelta = (1920, 1080)
            @slot Size = (1920, 1080)

            // ------------------------------------------------------------------ the header: title, tabs, purse
            Widget Header {
                AnchorData.AnchorMin = (0, 1)
                AnchorData.AnchorMax = (1, 1)
                AnchorData.Pivot = (0.5, 1)
                AnchorData.AnchoredPosition = (0, -56)
                AnchorData.SizeDelta = (-224, 96)
                + HorizontalBox { Spacing = 48 }
                VerticalBox Titles {
                    Spacing = 4
                    @slot VerticalAlignment = Center
                    Text Section : ui.Overline { Text = "Inventory" }
                    Text Heading : ui.Heading { Text = "Pack" }
                }
                HorizontalBox Tabs {
                    Spacing = 4
                    @fill
                    @slot VerticalAlignment = Center
                    Tab All : TabCell { Label = "All";  Selected = true }
                    Tab Weapons : TabCell { Label = "Weapons" }
                    Tab Armour : TabCell { Label = "Armour" }
                    Tab Supplies : TabCell { Label = "Supplies" }
                    Tab Materials : TabCell { Label = "Materials" }
                }
                HorizontalBox Purse {
                    Spacing = 10
                    @slot VerticalAlignment = Center
                    Icon PurseIcon { Kind = 5;  @slot { VerticalAlignment = Center  Size = (32, 32) } }
                    Text PurseText : ui.Figure { Text = "1,240";  FontSize = @ui.SizeLead;  @slot VerticalAlignment = Center }
                    RectBlock PurseRule : ui.Divider { @slot { VerticalAlignment = Center  Padding = (14, 0, 14, 0)  Size = (2, 28) } }
                    Text Load : ui.Body { Text = "38 / 60 kg";  @slot VerticalAlignment = Center }
                }
            }

            // ------------------------------------------------------------------ the grid: six by five, in a well
            Widget Grid {
                AnchorData.AnchorMin = (0, 0.5)
                AnchorData.AnchorMax = (0, 0.5)
                AnchorData.Pivot = (0, 0.5)
                AnchorData.AnchoredPosition = (112, -24)
                AnchorData.SizeDelta = (748, 720)
                + Overlay { }
                RectBlock GridFace : ui.Panel : ui.FillSlot
                VerticalBox Rows : ui.FillSlot {
                    Padding = (32, 28, 32, 32)
                    Spacing = 12
                    HorizontalBox GridHeader {
                        @slot { HorizontalAlignment = Fill  Padding = (0, 0, 0, 8) }
                        Text Slots : ui.Overline { Text = "14 of 30 slots";  @fill }
                        Text Sorting : ui.Caption { Text = "Sorted by kind";  HAlign = Right }
                    }
                    // One row of the grid per box; `rows` writes a row's filled slots as a table.
                    Widget Row1 : GridRow {
                        rows ItemSlot : Cell (Glyph, Rarity, Count) {
                            0, 2, "" { Selected = true };  1, 1, "";  2, 0, "x3";  3, 3, "";  4, 2, "";  5, 0, "1,240"
                        }
                    }
                    Widget Row2 : GridRow {
                        rows ItemSlot : Cell (Glyph, Rarity, Count) {
                            6, 1, "";  7, 4, "";  2, 1, "x12";  0, 0, "";  1, 0, "";  4, 1, ""
                        }
                    }
                    Widget Row3 : GridRow {
                        rows ItemSlot : Cell (Glyph, Rarity, Count) {
                            3, 1, "x4";  1, 2, ""
                        }
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                    }
                    Widget Row4 : GridRow {
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                    }
                    Widget Row5 : GridRow {
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                        ItemSlot : EmptyCell
                    }
                }
            }

            // ------------------------------------------------------------------ the detail of the picked item
            Panel Detail {
                Kicker = "Rare weapon"
                Heading = "Ashwood Longbow"
                AnchorData.AnchorMin = (1, 0.5)
                AnchorData.AnchorMax = (1, 0.5)
                AnchorData.Pivot = (1, 0.5)
                AnchorData.AnchoredPosition = (-112, -24)
                AnchorData.SizeDelta = (880, 720)

                HorizontalBox Showcase {
                    Spacing = 28
                    @slot HorizontalAlignment = Fill
                    Widget Art {
                        + Overlay { }
                        @slot Size = (200, 200)
                        RectBlock ArtWell : ui.Well : ui.FillSlot
                        RectBlock Halo : ui.Glow { @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Size = (190, 190) } }
                        Icon ArtIcon { Kind = 0;  @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Size = (120, 120) } }
                    }
                    VerticalBox About {
                        Spacing = 14
                        @fill
                        Text Blurb : ui.Body {
                            Text = "Drawn from a single stave of seasoned ash. Light enough to carry all day, stiff enough to drop a boar at sixty paces."
                            bAutoWrapText = true
                            OverflowType = VerticalOverflow
                            @slot HorizontalAlignment = Fill
                        }
                        HorizontalBox Facts {
                            Spacing = 32
                            VerticalBox Hit {
                                Spacing = 2
                                Text DamageLabel : ui.Overline { Text = "Damage" }
                                Text DamageValue : ui.Figure { Text = "42-58" }
                            }
                            VerticalBox Mass {
                                Spacing = 2
                                Text WeightLabel : ui.Overline { Text = "Weight" }
                                Text WeightValue : ui.Figure { Text = "2.4 kg" }
                            }
                            VerticalBox Price {
                                Spacing = 2
                                Text ValueLabel : ui.Overline { Text = "Value" }
                                Text ValueValue : ui.Figure { Text = "310" }
                            }
                        }
                    }
                }
                StatBar Draw : StatRow { Label = "Draw weight";  Value = "48";  Gain = "+6";  Percent = 0.64 }
                StatBar Reach : StatRow { Label = "Range";  Value = "62 m";  Percent = 0.78 }
                StatBar Handling : StatRow { Label = "Handling";  Value = "31";  Loss = "-4";  Percent = 0.31 }
                VerticalBox Traits {
                    Spacing = 10
                    @slot { HorizontalAlignment = Fill  Padding = (0, 8, 0, 0) }
                    Text TraitsLabel : ui.Overline { Text = "Traits" }
                    HorizontalBox Chips {
                        AnchorData.SizeDelta = (0, 0)
                        Spacing = 8
                        Widget QuietDraw : ChipCell {
                            + Overlay { }
                            RectBlock : ui.Chip : ui.FillSlot
                            Text : ui.Caption { Text = "Quiet draw";  Color = @ui.Ink;  Margin = (12, 0, 12, 0);  @slot { VerticalAlignment = Center } }
                        }
                        Widget AshCured : ChipCell {
                            + Overlay { }
                            RectBlock : ui.Chip : ui.FillSlot
                            Text : ui.Caption { Text = "Ash-cured";  Color = @ui.Ink;  Margin = (12, 0, 12, 0);  @slot { VerticalAlignment = Center } }
                        }
                        Widget TwoHanded : ChipCell {
                            + Overlay { }
                            RectBlock : ui.Chip : ui.FillSlot
                            Text : ui.Caption { Text = "Two-handed";  Color = @ui.Ink;  Margin = (12, 0, 12, 0);  @slot { VerticalAlignment = Center } }
                        }
                    }
                }
                slot Footer {
                    HorizontalBox Actions {
                        Spacing = 12
                        Native.Button Drop : ui.ButtonSecondary { Text : ui.Label { Text = "Drop" } }
                        Native.Button Compare : ui.ButtonSecondary { Text : ui.Label { Text = "Compare" } }
                        Native.Button Equip : ui.ButtonPrimary { Text : ui.LabelOnAccent { Text = "Equip" } }
                    }
                }
            }

            // ------------------------------------------------------------------ the prompts along the bottom
            HorizontalBox Hints {
                Spacing = 24
                AnchorData.AnchorMin = (0, 0)
                AnchorData.AnchorMax = (0, 0)
                AnchorData.Pivot = (0, 0)
                AnchorData.AnchoredPosition = (112, 48)
                AnchorData.SizeDelta = (800, 36)
                KeyHint Pick { Key = "Enter";  Action = "Equip";  @slot Size = (150, 36) }
                KeyHint Sort { Key = "S";  Action = "Sort by kind";  @slot Size = (160, 36) }
                KeyHint Back { Key = "Esc";  Action = "Close";  @slot Size = (130, 36) }
            }
        }
    }
}
```

**How to change it**

- Cell content is written values in the `rows` table, not bindings. For a dynamic inventory use `for` / `each`, or wrap `ItemSlot` in a component with props and bind cell by cell; for the rules see [`rows`](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#rows).
- The grid has 6 columns of 104×104 with spacing 12; adding a row means changing the `Grid` height and the `rows` / empty rows together. For scrolling, move the `VerticalBox` into a `ScrollBox`.
- The five `Tab`s are not wired to events and `Selected` is hard-coded on All; once `Picked` reaches the host, the host switches selection (`Tab` never switches itself).
- The detail panel's name, values, stat bars, traits and buttons are all static; when changing items, change `Kicker` / `Heading` and `Icon Kind` (0 is the sword; see [Placeholder icon](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/#placeholder-icons)) and connect the values to variables.
- Purse and weight: `Icon Kind = 5` is the coin placeholder icon; “1,240” and “38 / 60 kg” are text.
- The panel is 720 high; run `layout` once after adding content or writing longer names. Panels do not clip, so overflow draws outside.

<a id="field-hud"></a>

## Field HUD

A HUD overlaid on the game view: quest objective top-left, compass top-centre, place and time top-right, interaction prompt middle-right, vitals bottom-left and quick bar bottom-centre. It demonstrates `HudPlate`, `ui.Plate`, `ItemSlot` and `KeyHint` over a transparent view; the `Scene` node is only a fake backdrop for preview and is deleted on real integration.

**Layout and composition**

- The HUD adds no full-screen backdrop: apart from `Scene`, every group stands on a `ui.Plate`, and after deleting `Scene` the area outside the canvas is transparent.
- The top-left `Objective`: anchored top-left at `(48, -48)`, 440×168; Plate + `VerticalBox` (padding 22 / 18, spacing 10): Overline Objective (accent colour), Lead “Ring the drowned bell”, two steps — done (a 16×16 box filled with Good + struck-through text) and next (transparent fill, InkSoft border + distance 120 m on the right). The `StepBox` style defines the box's corner radius, border width and slot size.
- The `Compass`: anchored top-centre at `(0, -48)`, 720×44; the nine bearing labels are W / 300 / NW / 330 / N / 30 / NE / 60 / E in order, with N in the accent colour; the 24×3 `ui.AccentBar` at bottom-centre is the heading tick.
- The top-right place and time `Place`: anchored top-right at `(-48, -48)`, 260×132; Plate + `VerticalBox` (padding 20 / 14, spacing 4): Region (Saltmarsh), Clock (Dusk, 21:40), `ui.WarnText` (Tide turns in 4 min) and `Native.ProgressBar : ui.MeterWarn` (0.3).
- The middle-right interaction prompt `Prompt`: default anchor (canvas centre) plus `(300, -40)`, 240×56; Plate + `KeyHint` (E / Ring the bell), with the key hint's slot set to Fill, vertically centred and 14 px left/right padding.
- The bottom-left `Vitals`: `HudPlate` 380×104, anchored bottom-left at `(48, 48)`, with Name / Level / Health 0.72 / Stamina 0.45.
- The bottom-centre quick bar `Belt`: anchored bottom-centre at `(0, 48)`, 368×128; Plate + `VerticalBox` (padding 14 / 12 / 14 / 10, spacing 6): `rows ItemSlot : Quick (Glyph, Rarity, Count)` with four slots (`Quick` is 76×76) and four key labels 1–4 (`KeyLabel` 76×20, centred).
- Styles `Corner`, `StepBox`, `Bearing` and `Quick` are written before the root, and `KeyLabel` after it; style declaration order is free in `.dui`.
```dui
// DreamSource/UI/Starter/FieldHud.dui
class /Game/UI/Starter/WBP_FieldHud
use "Theme.dui" as ui
use "Blocks/HudPlate.dui" as HudPlate
use "Blocks/ItemSlot.dui" as ItemSlot
use "Blocks/KeyHint.dui" as KeyHint

// A HUD is drawn over the game, so nothing here has a backdrop of its own: every group sits on a ui.Plate, which
// keeps it readable over a bright sky or a dark cave alike. The Scene node only stands in for the game in a preview;
// delete it in a real HUD.

style Corner {
    + Overlay { }
}
style StepBox {
    AnchorData.SizeDelta = (0, 0)
    CornerRadiusUnitMode = Value
    CornerRadius = (3, 3, 3, 3)
    bEnableBorder = true
    BorderWidthUnitMode = Value
    BorderWidth = 2
    @slot { VerticalAlignment = Center  Size = (16, 16) }
}
style Bearing {
    HAlign = Center
    Color = @ui.InkSoft
    @slot Size = (72, 24)
}
style Quick {
    @slot Size = (76, 76)
}

Widget Root : ui.FillParent {
    + Overlay { }

    RectBlock Scene : ui.FillSlot {
        CornerRadius = (0, 0, 0, 0)
        bEnableBodyGradient = true
        BodyGradient = "linear-gradient(180deg, #56636E, #8E9690 52%, #4A4C42 53%, #2E2F28)"
    }

    ScaleBox Fit : ui.FillSlot {
        Stretch = ScaleToFit
        Widget Design {
            AnchorData.SizeDelta = (1920, 1080)
            @slot Size = (1920, 1080)

            // ------------------------------------------------------------------ objective, top left
            Widget Objective : Corner {
                AnchorData.AnchorMin = (0, 1)
                AnchorData.AnchorMax = (0, 1)
                AnchorData.Pivot = (0, 1)
                AnchorData.AnchoredPosition = (48, -48)
                AnchorData.SizeDelta = (440, 168)
                RectBlock ObjectiveBack : ui.Plate : ui.FillSlot
                VerticalBox Steps : ui.FillSlot {
                    Padding = (22, 18, 22, 18)
                    Spacing = 10
                    Text ObjectiveKicker : ui.Overline { Text = "Objective";  Color = @ui.Accent }
                    Text ObjectiveName : ui.Lead { Text = "Ring the drowned bell";  @slot HorizontalAlignment = Fill }
                    HorizontalBox StepDone {
                        Spacing = 12
                        @slot HorizontalAlignment = Fill
                        RectBlock DoneBox : StepBox { BodyColor = @ui.Good;  BorderColor = @ui.Good }
                        Text DoneText : ui.Body { Text = "Find the tower key";  Color = @ui.InkSoft;  bStrikethrough = true;  @fill }
                    }
                    HorizontalBox StepNext {
                        Spacing = 12
                        @slot HorizontalAlignment = Fill
                        RectBlock NextBox : StepBox { BodyColor = #00000000;  BorderColor = @ui.InkSoft }
                        Text NextText : ui.Body { Text = "Climb the bell tower";  Color = @ui.Ink;  @fill }
                        Text NextDistance : ui.Caption { Text = "120 m";  Color = @ui.Ink;  HAlign = Right }
                    }
                }
            }

            // ------------------------------------------------------------------ compass, top centre
            Widget Compass : Corner {
                AnchorData.AnchorMin = (0.5, 1)
                AnchorData.AnchorMax = (0.5, 1)
                AnchorData.Pivot = (0.5, 1)
                AnchorData.AnchoredPosition = (0, -48)
                AnchorData.SizeDelta = (720, 44)
                RectBlock CompassBack : ui.Plate : ui.FillSlot
                HorizontalBox Bearings : ui.FillSlot {
                    Padding = (36, 0, 36, 0)
                    Text W : ui.Caption : Bearing { Text = "W";  @slot VerticalAlignment = Center }
                    Text WNW : ui.Caption : Bearing { Text = "300";  @slot VerticalAlignment = Center }
                    Text NW : ui.Caption : Bearing { Text = "NW";  @slot VerticalAlignment = Center }
                    Text NNW : ui.Caption : Bearing { Text = "330";  @slot VerticalAlignment = Center }
                    Text N : ui.Label : Bearing { Text = "N";  Color = @ui.Accent;  @slot VerticalAlignment = Center }
                    Text NNE : ui.Caption : Bearing { Text = "30";  @slot VerticalAlignment = Center }
                    Text NE : ui.Caption : Bearing { Text = "NE";  @slot VerticalAlignment = Center }
                    Text ENE : ui.Caption : Bearing { Text = "60";  @slot VerticalAlignment = Center }
                    Text E : ui.Caption : Bearing { Text = "E";  @slot VerticalAlignment = Center }
                }
                // The heading: a short accent tick on the plate's lower edge, under the N.
                RectBlock Heading : ui.AccentBar {
                    @slot { HorizontalAlignment = Center  VerticalAlignment = Bottom  Size = (24, 3) }
                }
            }

            // ------------------------------------------------------------------ place and time, top right
            Widget Place : Corner {
                AnchorData.AnchorMin = (1, 1)
                AnchorData.AnchorMax = (1, 1)
                AnchorData.Pivot = (1, 1)
                AnchorData.AnchoredPosition = (-48, -48)
                AnchorData.SizeDelta = (260, 132)
                RectBlock PlaceBack : ui.Plate : ui.FillSlot
                VerticalBox PlaceLines : ui.FillSlot {
                    Padding = (20, 14, 20, 14)
                    Spacing = 4
                    Text Region : ui.Overline { Text = "Saltmarsh";  Color = @ui.InkSoft;  HAlign = Right;  @slot HorizontalAlignment = Fill }
                    Text Clock : ui.Lead { Text = "Dusk, 21:40";  FontSize = @ui.SizeBody;  HAlign = Right;  @slot HorizontalAlignment = Fill }
                    Text Tide : ui.WarnText { Text = "Tide turns in 4 min";  FontSize = @ui.SizeCaption;  HAlign = Right;  @slot { HorizontalAlignment = Fill  Padding = (0, 10, 0, 0) } }
                    Native.ProgressBar TideBar : ui.MeterWarn { Percent = 0.3;  @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 4) } }
                }
            }

            // ------------------------------------------------------------------ what can be done here, right of centre
            Widget Prompt : Corner {
                AnchorData.AnchoredPosition = (300, -40)
                AnchorData.SizeDelta = (240, 56)
                RectBlock PromptBack : ui.Plate : ui.FillSlot
                KeyHint Ring {
                    Key = "E"
                    Action = "Ring the bell"
                    @slot { HorizontalAlignment = Fill  VerticalAlignment = Center  Padding = (14, 0, 14, 0)  Size = (0, 36) }
                }
            }

            // ------------------------------------------------------------------ vitals, bottom left
            HudPlate Vitals {
                Name = "Wren Halloway"
                Level = "Lv 14"
                Health = 0.72
                Stamina = 0.45
                AnchorData.AnchorMin = (0, 0)
                AnchorData.AnchorMax = (0, 0)
                AnchorData.Pivot = (0, 0)
                AnchorData.AnchoredPosition = (48, 48)
                AnchorData.SizeDelta = (380, 104)
            }

            // ------------------------------------------------------------------ quick slots, bottom centre
            Widget Belt : Corner {
                AnchorData.AnchorMin = (0.5, 0)
                AnchorData.AnchorMax = (0.5, 0)
                AnchorData.Pivot = (0.5, 0)
                AnchorData.AnchoredPosition = (0, 48)
                AnchorData.SizeDelta = (368, 128)
                RectBlock BeltBack : ui.Plate : ui.FillSlot
                VerticalBox BeltColumn : ui.FillSlot {
                    Padding = (14, 12, 14, 10)
                    Spacing = 6
                    HorizontalBox Slots {
                        Spacing = 12
                        rows ItemSlot : Quick (Glyph, Rarity, Count) {
                            2, 1, "x3";  0, 2, "";  6, 0, "";  7, 4, ""
                        }
                    }
                    HorizontalBox Keys {
                        Spacing = 12
                        Text K1 : ui.Caption : KeyLabel { Text = "1" }
                        Text K2 : ui.Caption : KeyLabel { Text = "2" }
                        Text K3 : ui.Caption : KeyLabel { Text = "3" }
                        Text K4 : ui.Caption : KeyLabel { Text = "4" }
                    }
                }
            }
        }
    }
}

style KeyLabel {
    HAlign = Center
    Color = @ui.InkSoft
    @slot Size = (76, 20)
}
```

**How to change it**

- Delete `RectBlock Scene` on real integration: it only fakes sky and ground with gradients, and leaving it in covers the whole game view. To inspect a HUD's transparent areas, use `preview` with `background = checker` (see [What preview measures](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/#what-preview-measures)).
- The quick bar is four 76×76 slots plus four key labels; when adding slots in `rows`, add key labels to `Keys` too, and widen `Belt` and `BeltBack` by 76 px per slot plus 12 px spacing (currently 368).
- `HudPlate`'s Name / Level / Health / Stamina are props and can bind to character data; the objective steps, place, time, tide bar and quick bar content are static values.
- The interaction prompt's anchor is the canvas centre + `(300, -40)`, not the Place in the top-right corner; to move it, change only its `AnchoredPosition`.
- The compass's nine bearing labels (W / 300 / NW / 330 / N / 30 / NE / 60 / E) have N in the accent colour and a tick bar at the bottom marking the current heading; when widening the canvas or changing bearings, keep the centre axis at the canvas centre.
- HUD groups stay 48 px from the edges; when changing the canvas size, adjust anchors and offsets accordingly, or keep the 1920×1080 canvas and let `ScaleBox` scale uniformly.

<a id="quest-journal"></a>

## Quest journal

A quest list with tabs on the left and the selected quest page on the right: tags, title, story, each objective with its state, the last entry, rewards and actions; key hints at bottom-left. It combines `Tab`, `ListRow`, `Icon` and `KeyHint` with custom tag chips and objective tick structures.

**Layout and composition**

- Top-left titles: Overline Journal at `(112, -64)` (400×20), Heading Quests at `(112, -88)` (400×56), both anchored top-left.
- The left `List` is anchored left and stretches vertically, with `Pivot = (0, 0.5)`, `AnchoredPosition = (112, -24)`, `SizeDelta = (620, -304)` (304 subtracted from the canvas height). A `ui.Panel` face + `VerticalBox` (padding 24 / 20 / 24 / 24, spacing 8): three `Tab`s (Active selected, Done, Lore, 124×44, 12 px bottom padding), five `ListRow`s (`QuestRow` 72 high) whose badges are `Dot` (a `ui.FillParent` circle) coloured by state (Accent / Good / Warn / InkFaint); at the bottom `ListGap` fills the space, then a Caption “5 active, 12 done”.
- The right `Page` is anchored right and stretches vertically, with `Pivot = (1, 0.5)`, `AnchoredPosition = (-112, 32)`, `SizeDelta = (1020, -192)` (192 subtracted from the canvas height). A `ui.Panel` face + top `ui.AccentFade` + `VerticalBox` (padding 48 / 40 / 48 / 36, spacing 18): three tag chips (`TagCell`: `ui.Chip` + `Caption`, with text Saltmarsh / Level 12 / Main story), Heading title, `Lead` story paragraph, divider, three steps under Objectives (`Tick` 18×18 box + text; done uses Good plus strikethrough, in progress has an accent border with distance, not started has a normal border), Last entry (Overline) and the last record, `Gap` filling the space, then the bottom `Bottom`: Rewards on the left (three 88×88 reward cells: `Well` + `Icon` 48×48 + count or label), and Abandon and Track buttons on the right (secondary / primary).
- The Last entry body uses the plugin's built-in italic distance field font `/DreamGUI/DefaultFont_DistanceField_Italic`.
- Bottom-left `Hints`: Enter / Track, Q E / Tabs, Esc / Close.
- The root is the standard skeleton; the `TagCell` style is written after the root — style declaration order is free in `.dui`.
```dui
// DreamSource/UI/Starter/Journal.dui
class /Game/UI/Starter/WBP_Journal
use "Theme.dui" as ui
use "Blocks/Tab.dui" as Tab
use "Blocks/ListRow.dui" as ListRow
use "Blocks/Icon.dui" as Icon
use "Blocks/KeyHint.dui" as KeyHint

style TabCell {
    @slot Size = (124, 44)
}
style QuestRow {
    @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 72) }
}
// A slot with no layout box places what is put in it by its anchors: the dot fills the row's badge hole.
style Dot : ui.FillParent {
    CornerRadius = (1, 1, 1, 1)
}
style Step {
    + HorizontalBox { Spacing = 14 }
    @slot HorizontalAlignment = Fill
}
style Tick {
    AnchorData.SizeDelta = (0, 0)
    CornerRadiusUnitMode = Value
    CornerRadius = (3, 3, 3, 3)
    bEnableBorder = true
    BorderWidthUnitMode = Value
    BorderWidth = 2
    @slot { VerticalAlignment = Center  Size = (18, 18) }
}
style Reward {
    + Overlay { }
    @slot Size = (88, 88)
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Backdrop : ui.ScreenBackdrop : ui.FillSlot
    ScaleBox Fit : ui.FillSlot {
        Stretch = ScaleToFit
        Widget Design {
            AnchorData.SizeDelta = (1920, 1080)
            @slot Size = (1920, 1080)

            Text Section : ui.Overline {
                Text = "Journal"
                AnchorData.AnchorMin = (0, 1)
                AnchorData.AnchorMax = (0, 1)
                AnchorData.Pivot = (0, 1)
                AnchorData.AnchoredPosition = (112, -64)
                AnchorData.SizeDelta = (400, 20)
            }
            Text Heading : ui.Heading {
                Text = "Quests"
                AnchorData.AnchorMin = (0, 1)
                AnchorData.AnchorMax = (0, 1)
                AnchorData.Pivot = (0, 1)
                AnchorData.AnchoredPosition = (112, -88)
                AnchorData.SizeDelta = (400, 56)
            }

            // ------------------------------------------------------------------ the list, on the left
            Widget List {
                AnchorData.AnchorMin = (0, 0)
                AnchorData.AnchorMax = (0, 1)
                AnchorData.Pivot = (0, 0.5)
                AnchorData.AnchoredPosition = (112, -24)
                AnchorData.SizeDelta = (620, -304)
                + Overlay { }
                RectBlock ListFace : ui.Panel : ui.FillSlot
                VerticalBox ListColumn : ui.FillSlot {
                    Padding = (24, 20, 24, 24)
                    Spacing = 8
                    HorizontalBox Tabs {
                        Spacing = 4
                        @slot { Padding = (0, 0, 0, 12) }
                        Tab Active : TabCell { Label = "Active";  Selected = true }
                        Tab Done : TabCell { Label = "Done" }
                        Tab Lore : TabCell { Label = "Lore" }
                    }
                    ListRow Bell : QuestRow {
                        Label = "The Drowned Bell";  Detail = "Saltmarsh, east of the ferry";  Value = "Lv 12";  Selected = true
                        slot Badge { RectBlock : Dot { BodyColor = @ui.Accent } }
                    }
                    ListRow Copper : QuestRow {
                        Label = "A Debt in Copper";  Detail = "Ironmonger's Row";  Value = "Lv 9"
                        slot Badge { RectBlock : Dot { BodyColor = @ui.Good } }
                    }
                    ListRow Lanterns : QuestRow {
                        Label = "Lanterns for the Pass";  Detail = "Greyhook Pass";  Value = "Lv 15"
                        slot Badge { RectBlock : Dot { BodyColor = @ui.Warn } }
                    }
                    ListRow Ferryman : QuestRow {
                        Label = "The Ferryman's Coin";  Detail = "Old ferry landing";  Value = "Lv 11"
                        slot Badge { RectBlock : Dot { BodyColor = @ui.InkFaint } }
                    }
                    ListRow Heron : QuestRow {
                        Label = "Where the Herons Nest";  Detail = "Reedbank";  Value = "Lv 13"
                        slot Badge { RectBlock : Dot { BodyColor = @ui.InkFaint } }
                    }
                    Widget ListGap { AnchorData.SizeDelta = (0, 0);  @fill }
                    Text Tally : ui.Caption { Text = "5 active, 12 done";  @slot { HorizontalAlignment = Fill  Padding = (20, 0, 0, 0) } }
                }
            }

            // ------------------------------------------------------------------ the picked quest, on the right
            Widget Page {
                AnchorData.AnchorMin = (1, 0)
                AnchorData.AnchorMax = (1, 1)
                AnchorData.Pivot = (1, 0.5)
                AnchorData.AnchoredPosition = (-112, 32)
                AnchorData.SizeDelta = (1020, -192)
                + Overlay { }
                RectBlock PageFace : ui.Panel : ui.FillSlot
                RectBlock PageEdge : ui.AccentFade {
                    @slot { HorizontalAlignment = Fill  VerticalAlignment = Top  Padding = (16, 0, 16, 0)  Size = (0, 2) }
                }
                VerticalBox PageColumn : ui.FillSlot {
                    Padding = (48, 40, 48, 36)
                    Spacing = 18

                    HorizontalBox Tags {
                        Spacing = 10
                        Widget Region : TagCell {
                            RectBlock RegionFace : ui.Chip : ui.FillSlot
                            Text RegionText : ui.Caption { Text = "Saltmarsh";  Color = @ui.Ink;  Margin = (12, 0, 12, 0);  @slot VerticalAlignment = Center }
                        }
                        Widget Level : TagCell {
                            RectBlock LevelFace : ui.Chip : ui.FillSlot
                            Text LevelText : ui.Caption { Text = "Level 12";  Color = @ui.Ink;  Margin = (12, 0, 12, 0);  @slot VerticalAlignment = Center }
                        }
                        Widget Main : TagCell {
                            RectBlock MainFace : ui.Chip : ui.FillSlot
                            Text MainText : ui.Caption { Text = "Main story";  Color = @ui.Ink;  Margin = (12, 0, 12, 0);  @slot VerticalAlignment = Center }
                        }
                    }
                    Text Title : ui.Heading { Text = "The Drowned Bell";  @slot HorizontalAlignment = Fill }
                    Text Story : ui.Body {
                        Text = "Since the flood the old bell has rung every night at the turn of the tide, though no one has climbed the tower in nine years. The ferryman swears the rope moves on its own. Someone should find out who, or what, is pulling it."
                        bAutoWrapText = true
                        OverflowType = VerticalOverflow
                        FontSize = @ui.SizeLead
                        @slot HorizontalAlignment = Fill
                    }
                    RectBlock Rule : ui.Divider { @slot { HorizontalAlignment = Fill  Padding = (0, 6, 0, 6)  Size = (0, 2) } }

                    Text StepsLabel : ui.Overline { Text = "Objectives" }
                    Widget StepKey : Step {
                        RectBlock KeyTick : Tick { BodyColor = @ui.Good;  BorderColor = @ui.Good }
                        Text KeyText : ui.Body { Text = "Find the tower key in the drowned chapel";  bStrikethrough = true;  @fill }
                    }
                    Widget StepClimb : Step {
                        RectBlock ClimbTick : Tick { BodyColor = #00000000;  BorderColor = @ui.Accent }
                        Text ClimbText : ui.Body { Text = "Climb the bell tower before the tide turns";  Color = @ui.Ink;  @fill }
                        Text ClimbNote : ui.Caption { Text = "120 m north";  Color = @ui.InkSoft;  HAlign = Right }
                    }
                    Widget StepRing : Step {
                        RectBlock RingTick : Tick { BodyColor = #00000000;  BorderColor = @ui.EdgeStrong }
                        Text RingText : ui.Body { Text = "Ring the bell once, and listen";  @fill }
                    }

                    Text EntryLabel : ui.Overline { Text = "Last entry";  @slot Padding = (0, 14, 0, 0) }
                    Text Entry : ui.Body {
                        Text = "The rope was wet to the top. The tower has had no roof since the flood, and it has not rained in a week."
                        Font = /DreamGUI/DefaultFont_DistanceField_Italic
                        bAutoWrapText = true
                        OverflowType = VerticalOverflow
                        @slot HorizontalAlignment = Fill
                    }
                    Widget Gap { AnchorData.SizeDelta = (0, 0);  @fill }

                    HorizontalBox Bottom {
                        Spacing = 16
                        @slot HorizontalAlignment = Fill
                        VerticalBox Rewards {
                            Spacing = 10
                            @fill
                            Text RewardsLabel : ui.Overline { Text = "Rewards" }
                            HorizontalBox RewardItems {
                                Spacing = 12
                                Widget Coins : Reward {
                                    RectBlock CoinsWell : ui.Well : ui.FillSlot
                                    Icon CoinsIcon { Kind = 5;  @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Padding = (0, 0, 0, 10)  Size = (48, 48) } }
                                    Text CoinsCount : ui.Caption { Text = "350";  Color = @ui.Ink;  @slot { HorizontalAlignment = Center  VerticalAlignment = Bottom  Padding = (0, 0, 0, 6) } }
                                }
                                Widget Bow : Reward {
                                    RectBlock BowWell : ui.Well : ui.FillSlot
                                    Icon BowIcon { Kind = 0;  @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Padding = (0, 0, 0, 10)  Size = (48, 48) } }
                                    Text BowCount : ui.Caption { Text = "Rare";  Color = @ui.Rare;  @slot { HorizontalAlignment = Center  VerticalAlignment = Bottom  Padding = (0, 0, 0, 6) } }
                                }
                                Widget Map : Reward {
                                    RectBlock MapWell : ui.Well : ui.FillSlot
                                    Icon MapIcon { Kind = 6;  @slot { HorizontalAlignment = Center  VerticalAlignment = Center  Padding = (0, 0, 0, 10)  Size = (48, 48) } }
                                    Text MapCount : ui.Caption { Text = "Map";  Color = @ui.Ink;  @slot { HorizontalAlignment = Center  VerticalAlignment = Bottom  Padding = (0, 0, 0, 6) } }
                                }
                            }
                        }
                        HorizontalBox Actions {
                            Spacing = 12
                            @slot VerticalAlignment = Bottom
                            Native.Button Abandon : ui.ButtonSecondary { Text : ui.Label { Text = "Abandon" } }
                            Native.Button Track : ui.ButtonPrimary { Text : ui.LabelOnAccent { Text = "Track" } }
                        }
                    }
                }
            }

            HorizontalBox Hints {
                Spacing = 40
                AnchorData.AnchorMin = (0, 0)
                AnchorData.AnchorMax = (0, 0)
                AnchorData.Pivot = (0, 0)
                AnchorData.AnchoredPosition = (112, 48)
                AnchorData.SizeDelta = (600, 36)
                KeyHint Pick { Key = "Enter";  Action = "Track";  @slot Size = (150, 36) }
                KeyHint Switch { Key = "Q E";  Action = "Tabs";  @slot Size = (130, 36) }
                KeyHint Back { Key = "Esc";  Action = "Close";  @slot Size = (130, 36) }
            }
        }
    }
}

style TagCell {
    AnchorData.SizeDelta = (0, 0)
    + Overlay { }
    @slot MinDesiredSize = (0, 30)
}
```

**How to change it**

- Selection: the `Bell` row and the `Active` tab are hard-coded selected. Click switching is the host's job: after `Tab` fires `Picked` the host can change `Selected`; `ListRow` has no event, so to make the whole row a button overlay a button yourself (see [List row](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/#list-row)).
- Titles, story, objectives, Last entry, rewards and buttons are all static; when connecting data, change strings to bindings, and the objective steps can become `for`. The three tag chips are hand-written `TagCell` structures, not blocks.
- Fonts: to change the Last entry font, replace the `Font` value and make sure the glyphs are baked (see [Glyph packs, font diagnostics and packaging](https://gui.toolchain.64hz.cn/en/docs/features/glyph-packs/)).
- Row count: quest rows are written directly in the `VerticalBox` with no scroll box; adding rows beyond the list height draws outside the panel (panels do not clip). For long lists use a `ScrollBox` or `Native.ListView` (see [The DreamUI control library](https://gui.toolchain.64hz.cn/en/docs/authoring/controls/)).
- Height: the left list and right quest page both use stretching anchors plus negative `SizeDelta` to subtract margins from the canvas height; adjusting the canvas height or the heading area at the top means changing these together.
- Reading content stays flat; this screen has no 3D rotation.

<a id="results"></a>

## Results screen

The summary after a run: the heading at the top, a rank card turned toward the centre on the left, the run's stats and experience in the middle, loot cards on the right and action buttons at the bottom. It places `StatBar` and `ItemCard` in the three columns with the clearest information hierarchy.

**Layout and composition**

- The top heading `Top`: anchored top-centre at `(0, -72)`, 900×110; Overline “Expedition complete” (accent colour) + Heading “The Flooded Chapel”.
- The left `Rank`: anchored at the left midpoint at `(380, -20)`, 360×460, with `RenderRotation = (0, -16, 0)`; behind it is a 620×620 `ui.Glow` (`RankLight`). Panel face + top `ui.AccentFade` + `VerticalBox` (padding 36, spacing 4): Rank kicker, 200 px `Display` rank letter A (accent colour), “Better than 88 % of runs”, spacer, divider, Best time 17:58.
- The centre `Numbers`: anchored at the canvas centre with offset `(60, -20)`, 520×340; Panel face + `VerticalBox` (padding 32 / 26, spacing 4): Overline “The run”, four Tally rows (Time 18:42; Foes driven off 47; Damage taken 1,280; Secrets found 3 / 5, with values in `Figure` and `SizeLead`), a `Spare` spacer, `StatBar Experience` (Level 14 to 15, +2,400 xp, 0.82).
- The right `Found`: anchored at the right midpoint at `(-112, -20)`, 352×340; Overline “Found”, two `ItemCard`s (168×220, sized by `CardCell`: River Garnet / Gem / Glyph 3 / x2 and Fen Tonic / Consumable / Glyph 2 / x3), Body “and 350 crowns”.
- The bottom `Actions`: anchored bottom-centre at `(0, 72)`, 360×52; Run again (secondary) and Continue (primary), each using `@fill` to split the width equally.
- Styles `Tally`, `TallyLabel`, `TallyValue`, `CardCell` and `Block` are written before the root.
```dui
// DreamSource/UI/Starter/Results.dui
class /Game/UI/Starter/WBP_Results
use "Theme.dui" as ui
use "Blocks/StatBar.dui" as StatBar
use "Blocks/ItemCard.dui" as ItemCard

style Tally {
    + HorizontalBox { Spacing = 12 }
    @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 40) }
}
style TallyLabel {
    @fill
    @slot VerticalAlignment = Center
}
style TallyValue {
    HAlign = Right
    @slot VerticalAlignment = Center
}
style CardCell {
    @slot Size = (168, 220)
}
style Block {
    + Overlay { }
}

Widget Root : ui.FillParent {
    + Overlay { }
    RectBlock Backdrop : ui.ScreenBackdrop : ui.FillSlot
    ScaleBox Fit : ui.FillSlot {
        Stretch = ScaleToFit
        Widget Design {
            AnchorData.SizeDelta = (1920, 1080)
            @slot Size = (1920, 1080)

            // ------------------------------------------------------------------ the heading, top centre
            VerticalBox Top {
                AnchorData.AnchorMin = (0.5, 1)
                AnchorData.AnchorMax = (0.5, 1)
                AnchorData.Pivot = (0.5, 1)
                AnchorData.AnchoredPosition = (0, -72)
                AnchorData.SizeDelta = (900, 110)
                Spacing = 6
                Text Kicker : ui.Overline { Text = "Expedition complete";  Color = @ui.Accent;  HAlign = Center;  @slot HorizontalAlignment = Fill }
                Text Name : ui.Heading { Text = "The Flooded Chapel";  HAlign = Center;  @slot HorizontalAlignment = Fill }
            }

            // ------------------------------------------------------------------ the rank, turned toward the centre
            RectBlock RankLight : ui.Glow {
                AnchorData.AnchorMin = (0, 0.5)
                AnchorData.AnchorMax = (0, 0.5)
                AnchorData.AnchoredPosition = (380, -20)
                AnchorData.SizeDelta = (620, 620)
            }
            Widget Rank : Block {
                AnchorData.AnchorMin = (0, 0.5)
                AnchorData.AnchorMax = (0, 0.5)
                AnchorData.AnchoredPosition = (380, -20)
                AnchorData.SizeDelta = (360, 460)
                RenderRotation = (0, -16, 0)
                RectBlock RankFace : ui.Panel : ui.FillSlot
                RectBlock RankEdge : ui.AccentFade {
                    @slot { HorizontalAlignment = Fill  VerticalAlignment = Top  Padding = (16, 0, 16, 0)  Size = (0, 2) }
                }
                VerticalBox RankColumn : ui.FillSlot {
                    Padding = (36, 36, 36, 36)
                    Spacing = 4
                    Text RankLabel : ui.Overline { Text = "Rank";  HAlign = Center;  @slot HorizontalAlignment = Fill }
                    Text RankLetter : ui.Display {
                        Text = "A"
                        FontSize = 200
                        Color = @ui.Accent
                        HAlign = Center
                        @slot HorizontalAlignment = Fill
                    }
                    Text RankNote : ui.Lead { Text = "Better than 88 % of runs";  HAlign = Center;  FontSize = @ui.SizeBody;  @slot HorizontalAlignment = Fill }
                    Widget RankGap { AnchorData.SizeDelta = (0, 0);  @fill }
                    RectBlock RankRule : ui.Divider { @slot { HorizontalAlignment = Fill  Padding = (0, 0, 0, 16)  Size = (0, 2) } }
                    HorizontalBox Best {
                        @slot HorizontalAlignment = Fill
                        Text BestLabel : ui.Caption { Text = "Best time";  @fill }
                        Text BestValue : ui.Caption { Text = "17:58";  Color = @ui.Ink;  HAlign = Right }
                    }
                }
            }

            // ------------------------------------------------------------------ the run in numbers, centre
            Widget Numbers : Block {
                AnchorData.AnchorMin = (0.5, 0.5)
                AnchorData.AnchorMax = (0.5, 0.5)
                AnchorData.AnchoredPosition = (60, -20)
                AnchorData.SizeDelta = (520, 340)
                RectBlock NumbersFace : ui.Panel : ui.FillSlot
                VerticalBox NumbersColumn : ui.FillSlot {
                    Padding = (32, 26, 32, 26)
                    Spacing = 4
                    Text NumbersLabel : ui.Overline { Text = "The run";  @slot { HorizontalAlignment = Fill  Padding = (0, 0, 0, 8) } }
                    Widget Time : Tally {
                        Text TimeLabel : ui.Body : TallyLabel { Text = "Time" }
                        Text TimeValue : ui.Figure : TallyValue { Text = "18:42";  FontSize = @ui.SizeLead }
                    }
                    Widget Foes : Tally {
                        Text FoesLabel : ui.Body : TallyLabel { Text = "Foes driven off" }
                        Text FoesValue : ui.Figure : TallyValue { Text = "47";  FontSize = @ui.SizeLead }
                    }
                    Widget Hurt : Tally {
                        Text HurtLabel : ui.Body : TallyLabel { Text = "Damage taken" }
                        Text HurtValue : ui.Figure : TallyValue { Text = "1,280";  FontSize = @ui.SizeLead }
                    }
                    Widget Secrets : Tally {
                        Text SecretsLabel : ui.Body : TallyLabel { Text = "Secrets found" }
                        Text SecretsValue : ui.Figure : TallyValue { Text = "3 / 5";  FontSize = @ui.SizeLead }
                    }
                    Widget Spare { AnchorData.SizeDelta = (0, 0);  @fill }
                    StatBar Experience {
                        Label = "Level 14 to 15"
                        Value = "+2,400 xp"
                        Percent = 0.82
                        @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 52) }
                    }
                }
            }

            // ------------------------------------------------------------------ what was found, right
            VerticalBox Found {
                AnchorData.AnchorMin = (1, 0.5)
                AnchorData.AnchorMax = (1, 0.5)
                AnchorData.Pivot = (1, 0.5)
                AnchorData.AnchoredPosition = (-112, -20)
                AnchorData.SizeDelta = (352, 340)
                Spacing = 14
                Text FoundLabel : ui.Overline { Text = "Found" }
                HorizontalBox FoundCards {
                    Spacing = 16
                    ItemCard Garnet : CardCell { Name = "River Garnet";  Kind = "Gem";  Glyph = 3;  Count = "x2" }
                    ItemCard Tonic : CardCell { Name = "Fen Tonic";  Kind = "Consumable";  Glyph = 2;  Count = "x3" }
                }
                Text Crowns : ui.Body { Text = "and 350 crowns";  @slot HorizontalAlignment = Fill }
            }

            // ------------------------------------------------------------------ what next, bottom centre
            HorizontalBox Actions {
                AnchorData.AnchorMin = (0.5, 0)
                AnchorData.AnchorMax = (0.5, 0)
                AnchorData.Pivot = (0.5, 0)
                AnchorData.AnchoredPosition = (0, 72)
                AnchorData.SizeDelta = (360, 52)
                Spacing = 16
                Native.Button Retry : ui.ButtonSecondary { @fill;  Text : ui.Label { Text = "Run again" } }
                Native.Button Continue : ui.ButtonPrimary { @fill;  Text : ui.LabelOnAccent { Text = "Continue" } }
            }
        }
    }
}
```

**How to change it**

- The rank card is on the left, so Yaw is negative (`-16`). `RankLight` behind it shares the card's centre; move both together. Loot on the right and stats in the middle stay flat.
- The four Tally rows are “label + `Figure`”; copy the structure for another row, but the `Numbers` panel is 340 high, so run `layout` first to check for overflow. The experience bar comes from `Blocks/StatBar.dui`; add another `StatBar` directly for another stat.
- Loot card size is set by `CardCell` (168×220); for more cards, widen `Found` or switch to a `WrapBox`. `ItemCard` has no click event.
- Neither button has `OnClicked`; add routes or declare `events` and use `emit`, with handlers on the screen class. See [Event routes](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/#event-routes).
- The rank letter, Tally values, experience, loot and button copy are placeholder data; replace them with your results.

<a id="how-to-modify"></a>

## How to modify

<a id="bind-to-data"></a>

### Connect data: replace static values with bindings

- Change strings to bindings: replace `Text = "..."` with `Text <- ...`; props on component instances also accept one-way `<-`, for example `StatBar Draw { Percent <- PlayerVM.Draw }`. Props do not support `<->` (see [Components](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#props)).
- Add `props { ... }` to the screen file, or declare `viewmodels` and bind; `props` become Expose on Spawn pins on `Create Dream Widget`, so you can pass arguments before the widget initializes (see [Show on screen](https://gui.toolchain.64hz.cn/en/docs/start/first-widget/#show-on-screen)). For binding refresh conditions (FieldNotify and per-frame polling) see [Event routes, bindings and viewmodels](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/).
- `rows` tables and `Text` written line by line are both static values; for dynamic lists use `for` / `each` (rules in [`rows`](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#rows) and [Control flow](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#control-flow)).
- None of the five screens currently declares `props`, `events` or `viewmodels`; add them when you need to pass arguments in or raise events out.

<a id="change-the-look"></a>

### Change the look: edit the preset, not the screen

- Change the preset name in `Theme.dui` at the source root; changing only a host screen's own `use` line does not change its blocks, because block files each write `use "Theme.dui" as ui`.
- To change a single block's internal structure (corner radius, spacing, icon size), edit the copy in your project; every screen that references it changes too. To affect only one screen, copy to a new file, change the `class` line, create a new class, and have that screen `use` the new file.
- For the colours, sizes and styles of the four presets see [Presets](https://gui.toolchain.64hz.cn/en/docs/authoring/presets/); project-level style sheets and `.dui` presets are two separate things, and their difference is explained in [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/).

<a id="add-interaction"></a>

### Add interaction: route events

- `Tab`, `MenuItem` and `Native.Button` only handle looks and fire events; none of the five screens routes them. Write `Picked -> HandleTab` or `OnClicked -> HandleEquip` on the instance and implement a function with the same name and signature on the screen class (Blueprint or C++).
- To pass an event on to the host widget, declare `events { ... }` and raise it with `emit`, then let the host route it. For detailed rules and handling of `DUI6004` / `DUI6005` see [Event routes](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/#event-routes).
- `Selected` has no automatic switching or radio group: the host changes the props after receiving the event.

<a id="fit-and-verify"></a>

### Fit sizes and verify

- Run `check`, `compile`, `layout` (with `sizes` set to `"1280x720, 2560x1440"`) and `preview` in order; for the headless host and command line see [Check and layout tools](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/#dui-ps1-and-headless-host).
- `DUI8006` means an additional size introduced a new layout problem; `DUI8002` is text truncation or overflow, `DUI8008` is drawing outside a panel, and `DUI8009` is decoration covering text. For thresholds and explanations see [Layout failures](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#layout-failures) and [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/).
- Common overflow points: longer names or stories, more list rows or quick bar slots, an extra paragraph in a panel. Panels do not clip, and list panels do not scroll automatically; wrapped text in a horizontal layout still needs `WrapTextAt` (see [Measurement boundaries for text and scroll boxes](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#text-and-scroll-measurement)).
- To check preset by preset, change `Theme.dui` and run `preview` again; for the HUD use `background = checker` to inspect transparent areas.

<a id="replace-icons"></a>

### Replace placeholder icons

The icons in all five screens come from the `Kind` values in `Blocks/Icon.dui`: the inventory header and details, the field HUD quick bar (through `ItemSlot`), the journal rewards and the `ItemCard`s on results. To replace them with art, change `Icon` to `Image` in the relevant component and wire it up, or replace the interior of `Icon.dui` while keeping the `Kind` interface; for the `Kind` table see [Placeholder icon](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/#placeholder-icons).

<a id="common-mistakes"></a>

## Common mistakes and troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| Import fails or a component cannot be found | Only `Starter/` was copied; `Theme.dui` or `Blocks/` is missing, or a Blueprint does not match its `class` line | Add the missing files; for `DUI2012` check the file path and source root, for `DUI5018` check the Blueprint and `class` line; see [Create a class for each file and compile](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/#classes). |
| The whole screen is scaled up and overflows the viewport | The canvas lacks `@slot Size`, or only one size was changed | Write both `SizeDelta` and `@slot Size`; see [Screen root](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/#screen-root). |
| The HUD covers the game | `Scene` was left in the real HUD | Delete `RectBlock Scene`. |
| Clicking a menu item or tab does nothing, selection does not switch | Events are not routed; selection is maintained by the host | Add `Picked` / `OnClicked` routes and implement handlers; change `Selected` in the event. |
| Rows, cards or prompts are the wrong size | The root is `ui.FillParent` and the slot gives no size | Give `@slot Size` or `MinDesiredSize`. |
| Long names or new rows cause `DUI8002` / `DUI8008` | Text overflow or content outside the panel | Widen, heighten, wrap or scroll; panels do not clip. |
| Only some looks change after switching presets | Only the host `use` line was changed, and blocks still take their own `Theme.dui` | Change `Theme.dui` at the source root, or change the block's own `use` line. |
| Data changes but cells or rows do not | Cells in `rows` and static `Text` are written values | Change them to bindings; use `for` / `each` for dynamic lists. |
| Clicking a button reports `DUI6004` / `DUI6005` | The handler is not on the screen class, or the signature does not match | Add the function on the Blueprint or C++ class, or declare an event and use `emit`. |

<a id="verify"></a>

## Verification and pre-commit checks

The recommended order is `check` → `compile` → `layout -Sizes "1280x720, 2560x1440"` → `preview`; entry points and arguments are in [Check and layout tools](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/); layout diagnostic codes and thresholds are in [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/) and [Layout failures](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#layout-failures). Only `layout` / `preview` check layout problems; compilation itself never fails because of layout problems.
