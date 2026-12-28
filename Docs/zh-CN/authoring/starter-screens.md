---
title: "起始界面"
description: "五个由构建块与预设搭成的完整 `.dui` 界面——标题菜单、物品栏、野外 HUD、任务日志与结算界面——的布局、完整源码、交互入口与改造要点。"
---

五个完整的界面，各代表一类画面：标题菜单、物品栏、野外 HUD、任务日志与结算界面。每个都是一个 `.dui` 文件，由[构建块](building-blocks.md)搭成，外观只通过 `Theme.dui` 取[预设](presets.md)。它们布局在 1920×1080 的设计画布上，由 `ScaleBox` 适配视口；其中的名称、地点与数值是按游戏口吻写的占位数据，接入时换成你自己的。

文档记录五个界面在 `Default`、`Ember`、`Signal`、`Paper` 四种预设，以及 1920×1080、1280×720 与 2560×1440 三种尺寸下都能无问题布局；本页没有重新运行检查。复制、建类、编译的步骤与构建块相同，见[构建块的「放进项目」](building-blocks.md#add-to-project)：先把 `Theme.dui` 与 `Blocks/` 放好，再把 `Starter/` 的五个文件放到 `<源根>/Starter/`，按每个文件的 `class` 行建 `UDreamTextUserWidget` 蓝图并指向源文件。

从最接近需求的界面开始改，不要从空文件写起。下面先给出共同约定与一览，再逐屏说明布局、源码与改动点，最后是接入数据、交互与常见错误。

<a id="at-a-glance"></a>

## 五个界面一览

| 界面 | 文件（`Starter/` 下） | 类 | 用到的块 | 画面 | 3D |
|---|---|---|---|---|---|
| [标题菜单](#title-menu) | `TitleMenu.dui` | `/Game/UI/Starter/WBP_TitleMenu` | `MenuItem`, `KeyHint` | 左：标题与五行菜单；右：存档卡；角：版本号、按键提示 | 存档卡 `RenderRotation = (0, 14, 0)` |
| [物品栏](#inventory) | `Inventory.dui` | `/Game/UI/Starter/WBP_Inventory` | `Panel`, `Tab`, `StatBar`, `ItemSlot`, `Icon`, `KeyHint` | 顶栏；左侧 6×5 格；右侧详情；底部提示 | 无 |
| [野外 HUD](#field-hud) | `FieldHud.dui` | `/Game/UI/Starter/WBP_FieldHud` | `HudPlate`, `ItemSlot`, `KeyHint` | 目标、罗盘、地点时间、交互提示、生命体征、快捷栏；`Scene` 仅预览 | 无 |
| [任务日志](#quest-journal) | `Journal.dui` | `/Game/UI/Starter/WBP_Journal` | `Tab`, `ListRow`, `Icon`, `KeyHint` | 左：任务列表；右：任务页 | 无 |
| [结算界面](#results) | `Results.dui` | `/Game/UI/Starter/WBP_Results` | `StatBar`, `ItemCard` | 左：评级；中：本局数据；右：战利品；下：按钮 | 评级卡 `RenderRotation = (0, -16, 0)` |

<a id="shared-rules"></a>

## 共同约定

- **一个设计画布。** 每屏都是 `ui.FillParent` + `Overlay`；标题菜单、物品栏、任务日志与结算在最底层放整屏背景（`ui.ScreenBackdrop`），野外 HUD 用 `Scene` 作为预览用的假背景（真 HUD 里删掉）。背景都放在 `ScaleBox` 外面；画布是 1920×1080 的 `Widget Design`，同时写 `SizeDelta` 与 `@slot Size`。只有背景在画布外，其余节点都按设计像素放在画布里。规则见[屏幕的根节点](building-blocks.md#screen-root)。
- **边距有节奏。** 主要面板离左右边缘 112 px（物品栏、任务日志与结算的右栏），按键提示也贴着 112 px；HUD 分组离边缘 48 px；标题菜单按构图用 160 / 200 px。上下组之间复用同一组间距；面板里的空白留在列表末尾或按钮上方，不塞进无关内容之间。
- **三级文字。** 标题与数字用 `Ink`，正文用 `InkSoft`，标签与小字用 `InkFaint` 或 `Overline`；强调色留给最重要的东西——评级的字母、选中的一行、主按钮，不要给每个标题都上色。
- **层次。** 面板比背景高一层（渐变、细边、柔和阴影），卡片比面板高一层，凹槽低一层。光晕放在数字或图标后面，永远不在文字上方。
- **有节制地用 3D。** 只有标题菜单的存档卡与结算的评级卡朝屏幕中央转了一个 Yaw；需要长时间阅读的内容保持平面。
- **状态靠 `Selected`。** 选中的标签、行与卡片是同一块加 `Selected = true`，标记件用 `Shown <- Selected` 显隐，不复制两套。
- **文案像真实数据。** 名称、地点、数量彼此不同、读起来像游戏里的文本；它们是静态占位，接数据时改成绑定（见[如何修改](#how-to-modify)）。

<a id="title-menu"></a>

## 标题菜单

游戏启动后的第一个界面：左侧是游戏名与五行菜单，右侧是 `Continue` 要接着的存档卡，左下版本号，右下按键提示。它演示 `MenuItem`、`KeyHint` 与一块朝屏幕中央转动的面板。

**布局与组成**

- 根是标准骨架：`ScreenBackdrop` 在 `ScaleBox` 外，`Design` 是 1920×1080 并写 `@slot Size = (1920, 1080)`。
- 左列 `VerticalBox Column` 锚在左侧中点，`Pivot = (0, 0.5)`、`AnchoredPosition = (160, 10)`、`SizeDelta = (560, 720)`、间距 12：Overline 标语 → 96 px 的 `Display` 游戏名 → `Lead` 简介（底部留 40 px）→ 五行 `MenuItem`：`Continue`（备注 Chapter III、初始选中）、`New journey`、`Load`（备注 6 saves）、`Settings`、`Quit`。
- 右卡 `Widget Save` 锚在右侧中点，`(-200, 20)`、600×360，`RenderRotation = (0, 14, 0)`。卡内 `Overlay` 依次是 `ui.Panel` 面、顶部 `ui.AccentFade`、一个 `VerticalBox`：Continue 小标、章节标题与地点、分隔线、Level / Played / Saved 三项、占位空间、章节进度 64 % 与进度条。`Light`（`ui.Glow`，900×900，不透明度 0.7）先于左列与卡片绘制，作为右半屏的柔和背景光。
- 版本号 `Caption` 用 `@noloc` 标成不翻译；右下 `Hints` 是两个 `KeyHint`（Enter / Select、W S / Move）。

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

**怎么改**

- 标题与文案：改 `Text = "..."`；`Note` 留空就不显示备注。初始选中只有一个 `Continue`，切换时改它的 `Selected`。
- 菜单动作：五行都没有接事件。给每行写 `Picked -> HandleContinue` 一类路由，在 `WBP_TitleMenu` 的蓝图里实现处理函数；`MenuItem` 只发 `Picked`，不会切换选中项，也不会关闭界面。路由规则见[事件路由、绑定与 ViewModel](bindings.md#event-routes)。
- 存档卡数据：章节、地点、Level / Played / Saved 与进度条 0.64 都是静态值；接数据时在界面类上加变量或视图模型，把 `Text =` 改成 `<-` 绑定，把 `Percent = 0.64` 改成 `Percent <- ...`。
- 3D 方向：存档卡在右侧，所以 Yaw 为正（`+14`）；把它挪到左边就改负。左边的长菜单不要加旋转。
- 版本号不参与本地化：保留 `@noloc`；要本地化就删掉它，再给字符串加 `@key` / `@note`（见[值](dui.md#values)）。
- 卡内内容变多时给它更高尺寸，或减少行数；面板不裁剪，超出会画到卡片矩形之外。

<a id="inventory"></a>

## 物品栏

顶栏（标题、五个标签页、钱袋与负重）、左侧 6 列 × 5 行的物品格、右侧所选物品的详情面板、左下按键提示。它把 `Panel`、`Tab`、`StatBar`、`ItemSlot`、`Icon` 与 `KeyHint` 组合在一起，是用到构建块种类最多的一屏。

**布局与组成**

- 顶栏 `Header` 横跨顶部：`AnchorMin = (0, 1)`、`AnchorMax = (1, 1)`、`Pivot = (0.5, 1)`、`AnchoredPosition = (0, -56)`、`SizeDelta = (-224, 96)`（左右各留 112 px）。`HorizontalBox` 间距 48：`Titles`（Overline Inventory、Heading Pack）、`Tabs`（All 选中、Weapons、Armour、Supplies、Materials，各 132×44）、`Purse`（`Icon Kind = 5` 32×32、`Figure` 1,240、分隔线、Body 38 / 60 kg）。
- 左侧 `Grid` 锚左侧中点，`(112, -24)`、748×720：`ui.Panel` 面加 `VerticalBox`（内边距 32 / 28 / 32 / 32，间距 12）。表头是 “14 of 30 slots” 与 “Sorted by kind”；下方 5 行 × 6 列：前两行每行 6 个 `rows ItemSlot : Cell`，第三行前两格用 `rows`、后四格是 `ItemSlot : EmptyCell`，第四、五行全空。`Cell` 为 104×104，`EmptyCell` 继承它并设 `Empty = true`。共 30 格、14 个有内容。
- 右侧 `Panel Detail` 锚右侧中点，`(-112, -24)`、880×720；`Kicker = "Rare weapon"`、`Heading = "Ashwood Longbow"`。主体依次是 Showcase（200×200 凹槽、`ui.Glow`、`Icon Kind = 0` 120×120；右侧简介与 Damage / Weight / Value）、三条 `StatBar`（Draw weight 48 / +6 / 64 %；Range 62 m / 78 %；Handling 31 / −4 / 31 %）、Traits 下三个 chip（`ui.Chip` + `Caption`），以及 `slot Footer` 里的 Drop、Compare、Equip 三个按钮（前两个次要，Equip 主要）。
- 左下 `Hints`：Enter / Equip、S / Sort by kind、Esc / Close。
- 长简介显式写了 `bAutoWrapText = true` 与 `OverflowType = VerticalOverflow`。在横向盒里排换行文本仍要写 `WrapTextAt`，见[文本与滚动框的测量边界](layout.md#text-and-scroll-measurement)。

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

**怎么改**

- 格子内容是 `rows` 表格里的写值，不是绑定。动态背包用 `for` / `each`，或把 `ItemSlot` 包进带 props 的组件逐格绑定；规则见 [`rows`](dui.md#rows)。
- 格子是 6 列、104×104、间距 12；加行要同时改 `Grid` 的高度与 `rows` / 空位行。需要滚动就把 `VerticalBox` 换进 `ScrollBox`。
- 五个 `Tab` 没有接事件，`Selected` 写死在 All；`Picked` 发到宿主后由宿主切换选中项（`Tab` 不会自动切换）。
- 详情面板的名称、数值、属性条、特性与按钮都是静态的；换物品时改 `Kicker` / `Heading` 与 `Icon Kind`（0 是剑，见[占位图标](building-blocks.md#placeholder-icons)），把数值接到变量。
- 钱袋与负重：`Icon Kind = 5` 是硬币占位图标；“1,240”与“38 / 60 kg”是文本。
- 面板高 720；加内容或把名称写长后跑一次 `layout`。面板不裁剪内容，超出会画到外面。

<a id="field-hud"></a>

## 野外 HUD

叠加在游戏画面上的 HUD：左上任务目标、上中罗盘、右上地点与时间、中右交互提示、左下生命体征、下中快捷栏。它演示 `HudPlate`、`ui.Plate`、`ItemSlot` 与 `KeyHint` 在透明画面上的用法；`Scene` 节点只是预览用的假背景，真正接入时删掉。

**布局与组成**

- HUD 不铺整屏背景：除 `Scene` 外，每组都立在 `ui.Plate` 上，删掉 `Scene` 后画布外是透明的。
- 左上目标 `Objective`：锚左上 `(48, -48)`、440×168；Plate + `VerticalBox`（内边距 22 / 18，间距 10）：Overline Objective（强调色）、Lead “Ring the drowned bell”、两步——已完成（Good 填充的 16×16 方框 + 删除线文本）与下一步（透明填充、InkSoft 边框 + 右侧距离 120 m）。`StepBox` 样式定义方框的圆角、边框宽度与槽位尺寸。
- 罗盘 `Compass`：锚上中 `(0, -48)`、720×44；9 个方位标签依次为 W / 300 / NW / 330 / N / 30 / NE / 60 / E，N 用强调色；底部中间 24×3 的 `ui.AccentBar` 是航向刻度。
- 右上地点与时间 `Place`：锚右上 `(-48, -48)`、260×132；Plate + `VerticalBox`（内边距 20 / 14，间距 4）：Region（Saltmarsh）、Clock（Dusk, 21:40）、`ui.WarnText`（Tide turns in 4 min）与 `Native.ProgressBar : ui.MeterWarn`（0.3）。
- 中右交互提示 `Prompt`：默认锚点（画布中心）加 `(300, -40)`、240×56；Plate + `KeyHint`（E / Ring the bell），按键提示的槽设为 Fill、垂直居中、左右内边距 14。
- 左下生命体征 `Vitals`：`HudPlate` 380×104，锚左下 `(48, 48)`，Name / Level / Health 0.72 / Stamina 0.45。
- 下中快捷栏 `Belt`：锚下中 `(0, 48)`、368×128；Plate + `VerticalBox`（内边距 14 / 12 / 14 / 10，间距 6）：`rows ItemSlot : Quick (Glyph, Rarity, Count)` 四个槽（`Quick` 为 76×76）与四个键位标签 1–4（`KeyLabel` 76×20、居中）。
- 样式 `Corner`、`StepBox`、`Bearing`、`Quick` 写在根之前，`KeyLabel` 写在根之后；`.dui` 里样式声明顺序自由。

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

**怎么改**

- 真正接入时删掉 `RectBlock Scene`：它只用渐变模仿天空与地面，留着会盖住整个游戏画面。想检查透明区域的 HUD，用 `preview` 的 `background = checker`（见 [preview 的测量](../tools/mcp-scripting.md#what-preview-measures)）。
- 快捷栏是 4 个 76×76 槽加 4 个键位标签；在 `rows` 里加槽时同时给 `Keys` 加键位标签，并按 76 px 槽宽加 12 px 间距加宽 `Belt` 与 `BeltBack`（当前 368）。
- `HudPlate` 的 Name / Level / Health / Stamina 是 props，可绑到角色数据；目标步骤、地点、时间、潮汐条与快捷栏内容都是静态值。
- 交互提示的锚点是画布中心 + `(300, -40)`，不是右上角的 Place；移动它只改它的 `AnchoredPosition`。
- 罗盘 9 个方位标签（W / 300 / NW / 330 / N / 30 / NE / 60 / E）中 N 用强调色、底部用刻度条标当前航向；加宽画布或改方位时保持中轴在画布中央。
- HUD 分组离边缘 48 px；改画布尺寸时按锚点与偏移调整，或保留 1920×1080 画布让 `ScaleBox` 统一缩放。

<a id="quest-journal"></a>

## 任务日志

左侧是带标签页的任务列表，右侧是所选任务页：标签、标题、故事、各项目标及其状态、最后一条记录、奖励与操作；左下是按键提示。它把 `Tab`、`ListRow`、`Icon`、`KeyHint` 同自定义的标签 chip、目标勾选结构组合在一起。

**布局与组成**

- 左上标题：Overline Journal 在 `(112, -64)`（400×20），Heading Quests 在 `(112, -88)`（400×56），都锚在左上。
- 左侧 `List`：锚在左侧并上下拉伸，`Pivot = (0, 0.5)`、`AnchoredPosition = (112, -24)`、`SizeDelta = (620, -304)`（从画布高度减去 304）。`ui.Panel` 面 + `VerticalBox`（内边距 24 / 20 / 24 / 24，间距 8）：三枚 `Tab`（Active 选中、Done、Lore，124×44，底部留 12）、5 个 `ListRow`（`QuestRow` 高 72），徽章是 `Dot`（`ui.FillParent` 的圆）按状态着色（Accent / Good / Warn / InkFaint）；底部 `ListGap` 撑开，再加 Caption “5 active, 12 done”。
- 右侧 `Page`：锚在右侧并上下拉伸，`Pivot = (1, 0.5)`、`AnchoredPosition = (-112, 32)`、`SizeDelta = (1020, -192)`（从画布高度减去 192）。`ui.Panel` 面 + 顶部 `ui.AccentFade` + `VerticalBox`（内边距 48 / 40 / 48 / 36，间距 18）：三个标签 chip（`TagCell`：`ui.Chip` + `Caption`，文字为 Saltmarsh / Level 12 / Main story）、Heading 标题、`Lead` 故事段、分隔线、Objectives 下三段步骤（`Tick` 18×18 方框 + 文本；已完成用 Good 并加删除线，进行中为强调色边框并带距离，未开始为普通边框）、Last entry（Overline）与最后一条记录、`Gap` 撑开、底部 `Bottom`：左侧 Rewards（三个 88×88 奖励格：`Well` + `Icon` 48×48 + 数量或标签），右侧 Abandon 与 Track 按钮（次要 / 主要）。
- Last entry 的正文用插件自带的斜体距离场字体 `/DreamGUI/DefaultFont_DistanceField_Italic`。
- 左下 `Hints`：Enter / Track、Q E / Tabs、Esc / Close。
- 根是标准骨架；`TagCell` 样式写在根之后——`.dui` 里样式声明顺序自由。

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

**怎么改**

- 选中项：`Bell` 行与 `Active` 标签写死选中。点击切换由宿主完成：`Tab` 发 `Picked` 后可让宿主改 `Selected`；`ListRow` 没有事件，要把整行做成按钮需自己叠按钮（参考[列表行](building-blocks.md#list-row)）。
- 标题、故事、目标、Last entry、奖励与按钮都是静态的；接数据时把字符串改成绑定，目标步骤可改成 `for`。三个标签 chip 是手写的 `TagCell` 结构，不是构建块。
- 字体：换 Last entry 的字体时替换 `Font` 值，并确认字形已经烘焙（见[字形包、字体排查与打包](../features/glyph-packs.md)）。
- 行数：任务行直接写在 `VerticalBox` 里，且没有滚动框；加到超出列表高度时会画到面板外（面板不裁剪）。长列表改用 `ScrollBox` 或 `Native.ListView`（见[控件库](controls.md)）。
- 高度：左列表与右任务页都用拉伸锚点加负的 `SizeDelta` 从画布高度里减去边距；改画布高度或上方标题区时要一起调。
- 阅读内容保持平面；这一屏没有 3D 旋转。

<a id="results"></a>

## 结算界面

一局结束后的结算：顶部标题、左侧转向屏幕中央的评级卡、中间本局数据与经验、右侧战利品卡、底部操作按钮。它把 `StatBar` 与 `ItemCard` 放进信息层级最清楚的三栏里。

**布局与组成**

- 顶部标题 `Top`：锚上中 `(0, -72)`、900×110；Overline “Expedition complete”（强调色）+ Heading “The Flooded Chapel”。
- 左侧评级 `Rank`：锚左侧中点 `(380, -20)`、360×460，`RenderRotation = (0, -16, 0)`；其后是 620×620 的 `ui.Glow`（`RankLight`）。Panel 面 + 顶部 `ui.AccentFade` + `VerticalBox`（内边距 36，间距 4）：Rank 小标、200 px 的 `Display` 评级字母 A（强调色）、“Better than 88 % of runs”、占位、分隔线、Best time 17:58。
- 中间数据 `Numbers`：锚画布中心并偏移 `(60, -20)`、520×340；Panel 面 + `VerticalBox`（内边距 32 / 26，间距 4）：Overline “The run”、四行 Tally（Time 18:42；Foes driven off 47；Damage taken 1,280；Secrets found 3 / 5，数值用 `Figure` 与 `SizeLead`）、`Spare` 占位、`StatBar Experience`（Level 14 to 15、+2,400 xp、0.82）。
- 右侧战利品 `Found`：锚右侧中点 `(-112, -20)`、352×340；Overline “Found”、两张 `ItemCard`（168×220，由 `CardCell` 定尺寸：River Garnet / Gem / Glyph 3 / x2 与 Fen Tonic / Consumable / Glyph 2 / x3）、Body “and 350 crowns”。
- 底部按钮 `Actions`：锚下中 `(0, 72)`、360×52；Run again（次要）与 Continue（主要），各用 `@fill` 平分宽度。
- 样式 `Tally`、`TallyLabel`、`TallyValue`、`CardCell`、`Block` 写在根之前。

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

**怎么改**

- 评级卡在左侧，所以 Yaw 为负（`-16`）。它后面的 `RankLight` 与卡同中心，移动卡时一起移动。右侧战利品与中间数据保持平面。
- 四行 Tally 是“标签 + `Figure`”；加一行照抄结构，但 `Numbers` 面板高 340，先跑 `layout` 看是否溢出。经验条来自 `Blocks/StatBar.dui`，要再加一条属性条直接加即可。
- 战利品卡尺寸由 `CardCell` 决定（168×220）；要更多卡就加宽 `Found` 或换成 `WrapBox`。`ItemCard` 没有点击事件。
- 两个按钮都没有 `OnClicked`；补上路由或声明 `events` 后用 `emit`，处理函数要在界面类上。见[事件路由](bindings.md#event-routes)。
- 评级字母、Tally 数值、经验值、战利品与按钮文案都是占位数据，换成你的结果。

<a id="how-to-modify"></a>

## 如何修改

<a id="bind-to-data"></a>

### 接数据：把静态值换成绑定

- 字符串改成绑定：`Text = "..."` 换成 `Text <- ...`；组件实例的 props 也接受单向 `<-`，例如 `StatBar Draw { Percent <- PlayerVM.Draw }`。props 不支持 `<->`（见[组件](dui.md#props)）。
- 在界面文件里加 `props { ... }`，或声明 `viewmodels` 再绑定；`props` 会变成 `Create Dream Widget` 的 Expose on Spawn 引脚，可以在控件初始化前传参（见[显示到屏幕上](../start/first-widget.md#show-on-screen)）。绑定的刷新条件（FieldNotify 与逐帧轮询）见[事件路由、绑定与 ViewModel](bindings.md)。
- `rows` 表格与逐行写出的 `Text` 都是静态值；动态列表用 `for` / `each`（规则见 [`rows`](dui.md#rows) 与[控制流](dui.md#control-flow)）。
- 五个界面目前都没有 `props`、`events` 或 `viewmodels` 声明；要从外部传参或对外抛事件时再加上。

<a id="change-the-look"></a>

### 换外观：改预设而不是改界面

- 改源根 `Theme.dui` 的预设名；只改一个宿主界面自己的 `use` 行不会换它的构建块，因为块文件各自 `use "Theme.dui" as ui`。
- 改单个块的内部结构（圆角、间距、图标尺寸）就改复制到项目里的文件，所有引用它的界面一起变；只想影响一个界面，复制成新文件、改 `class` 行并建新类，再让该界面 `use` 新文件。
- 四个预设的颜色、尺寸与样式见[预设](presets.md)；项目级样式表与 `.dui` 预设是两套，区别见[控件样式与样式表](styles.md)。

<a id="add-interaction"></a>

### 加交互：路由事件

- `Tab`、`MenuItem` 与 `Native.Button` 只负责外观与发事件；五个界面里它们都没有路由。给实例写 `Picked -> HandleTab`、`OnClicked -> HandleEquip`，并在界面类（蓝图或 C++）上实现同名同签名的函数。
- 要把事件继续交给宿主控件，声明 `events { ... }` 后用 `emit` 抛出，再由宿主路由。详细规则与 `DUI6004` / `DUI6005` 的处理见[事件路由](bindings.md#event-routes)。
- `Selected` 没有自动切换或单选组：收到事件后由宿主改 props。

<a id="fit-and-verify"></a>

### 适配尺寸与验证

- 依次运行 `check`、`compile`、`layout`（用 `sizes` 带上 `"1280x720, 2560x1440"`）与 `preview`；无头宿主与命令行的用法见[检查与布局工具](../tools/mcp-scripting.md#dui-ps1-and-headless-host)。
- `DUI8006` 表示某个附加尺寸新出现布局问题；`DUI8002` 是文本截断或溢出，`DUI8008` 是绘制超出面板，`DUI8009` 是装饰盖住文字。阈值与解释见[布局的失败面](layout.md#layout-failures)与[诊断](../diagnostics/index.md)。
- 常见溢出点：更长的名称或故事、更多列表行或快捷栏槽位、面板里多出来的一段。面板不裁剪，列表面板也不会自动滚动；换行文本在水平布局里要写 `WrapTextAt`（见[文本与滚动框的测量边界](layout.md#text-and-scroll-measurement)）。
- 逐个预设检查时改 `Theme.dui` 再 `preview`；HUD 用 `background = checker` 看透明区域。

<a id="replace-icons"></a>

### 替换占位图标

五个界面里的图标都来自 `Blocks/Icon.dui` 的 `Kind`：物品栏顶栏与详情、野外 HUD 的快捷栏（经 `ItemSlot`）、任务日志的奖励、结算的 `ItemCard`。要换成美术资源，把对应组件里的 `Icon` 改成 `Image` 并接线，或替换 `Icon.dui` 内部并保留 `Kind` 接口；`Kind` 对照见[占位图标](building-blocks.md#placeholder-icons)。

<a id="common-mistakes"></a>

## 常见错误与排查

| 现象 | 原因 | 处理 |
|---|---|---|
| 导入失败或组件找不到 | 只复制了 `Starter/`；`Theme.dui` 或 `Blocks/` 缺失，或蓝图与 `class` 行不一致 | 补全文件；`DUI2012` 查文件路径与源根，`DUI5018` 查蓝图与 `class` 行；见[为每个文件建类并编译](building-blocks.md#classes)。 |
| 整屏被放大、超出视口 | 画布缺 `@slot Size`，或只改了一处尺寸 | `SizeDelta` 与 `@slot Size` 两处都写；见[屏幕的根节点](building-blocks.md#screen-root)。 |
| HUD 盖住了游戏 | 真 HUD 里留着 `Scene` | 删除 `RectBlock Scene`。 |
| 菜单或标签点击没反应、选中不切换 | 没有路由事件；选中由宿主维护 | 加 `Picked` / `OnClicked` 路由并实现处理函数；在事件里改 `Selected`。 |
| 行、卡片或提示大小不对 | 根是 `ui.FillParent`，槽位没给尺寸 | 给 `@slot Size` 或 `MinDesiredSize`。 |
| 长名称或新行导致 `DUI8002` / `DUI8008` | 文本溢出，或内容超出面板 | 加宽、加高、换行或改滚动；面板不裁剪。 |
| 换预设后只有部分外观变 | 只改了宿主 `use` 行，块仍取自己的 `Theme.dui` | 改源根 `Theme.dui`，或改块自己的 `use` 行。 |
| 数据变了但格子或行不变 | `rows` 单元格与静态 `Text` 是写值 | 改成绑定；动态列表用 `for` / `each`。 |
| 点按钮报 `DUI6004` / `DUI6005` | 处理函数不在界面类上，或签名不符 | 在蓝图或 C++ 类上补函数，或改用 `emit` 声明事件。 |

<a id="verify"></a>

## 验证与提交前检查

推荐顺序是 `check` → `compile` → `layout -Sizes "1280x720, 2560x1440"` → `preview`，入口与参数见[检查与布局工具](../tools/mcp-scripting.md)；布局诊断的编号与阈值见[诊断](../diagnostics/index.md)与[布局的失败面](layout.md#layout-failures)。检查布局问题只看 `layout` / `preview`，编译本身不会因布局问题失败。
