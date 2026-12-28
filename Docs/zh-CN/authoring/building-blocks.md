---
title: "构建块"
description: "一组可直接复制进项目的 `.dui` 组件源码：设计画布根、面板、属性条、选项卡、列表行、物品卡与物品槽、占位图标、HUD 底板、按键提示与菜单行，含接口、接入步骤、限制与预设搭配。"
---

构建块是 DreamGUI 示例库里那组可直接复用的 `.dui` 组件：每个块是一个完整文件，颜色、字号、间距与控件样式全部取自[预设](presets.md)，由源根的 `Theme.dui` 决定用哪一套。用 `use` 引入后，组件就是节点类型；下面的[放进项目](#add-to-project)给出文件位置和建类步骤，[接口速查](#interfaces)列出每个块的接口，各块小节给出用法、限制与完整源码。由它们搭出的五个完整界面见[起始界面](starter-screens.md)。

插件文档记录这些块在 `Default`、`Ember`、`Signal`、`Paper` 四种预设下都能无错编译、无布局问题；本页没有重新运行检查。改完路径或内容后，按[检查与布局工具](../tools/mcp-scripting.md)跑 `check` 与 `layout`。`.dui` 的基本写法见[用 `.dui` 文本编写界面](dui.md)与[速查表](cheatsheet.md)。

<a id="add-to-project"></a>

## 放进项目

<a id="layout-and-theme"></a>

### 文件布局与 `Theme.dui`

这些文件不随插件自动进入项目——插件 1.1.0 自带的 `DreamSource/UI/` 里是四个预设和 `Examples/ComponentStudio.dui`，本页的组件源码与五个起始界面以文档形式给出（也收在插件仓库的 `Docs/` 里）。把下面的代码块复制到项目的源目录，按这个布局放：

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

`use` 的路径从**源根**算起，不是从当前文件算起：`Blocks/Panel.dui` 里的 `use "Theme.dui" as ui` 指向 `DreamSource/UI/Theme.dui`，`use "Blocks/Icon.dui" as Icon` 指向 `DreamSource/UI/Blocks/Icon.dui`。不要把 `Theme.dui` 放进 `Blocks/`。源目录改成别的位置时，同样把这棵树放进配置的源根；规则见[管理源目录与旧 DUI 目录](../start/source-directory.md)。

`Theme.dui` 只需要一行，命名空间固定叫 `ui`：

```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

把 `Default` 换成 `Ember`、`Signal` 或 `Paper` 就整体换肤；各预设的颜色、尺寸与样式名见[预设](presets.md)。

<a id="classes"></a>

### 为每个文件建类并编译

每个文件的 `class` 行指定它所属的控件蓝图，例如 `Blocks/Panel.dui` 的 `/Game/UI/Blocks/WBP_Panel`。`use ... as Panel` 取到的是这个类，而不是文件本身；凡是会被 `use` 或作为独立界面编译的文件，都要有对应的类：

1. 按 `class` 行给出的路径，在内容浏览器里新建一个 **DreamUI Text User Widget**（`UDreamTextUserWidget`）蓝图；五个起始界面各建一个。
2. 打开蓝图，用设计器工具栏的 **Set Source File...** 选中对应的 `.dui`，编译。步骤与编译状态见[创建第一个文本控件蓝图](../start/first-widget.md)。
3. 在界面里 `use` 并使用它。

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

几个需要留意的地方：

- `use` 的文件读不到、无法解析或循环导入是 `DUI2012`；`use ... as` 的别名取不到类是 `DUI5018`，通常是没有建对应蓝图，或路径与 `class` 行不一致。
- `class` 行与蓝图包路径不一致只警告 `DUI6003`，但不建议依赖它。移动或改名时，`class` 行、蓝图路径与所有 `use` 行一起改。
- 路径以源根为基准；把块挪到别的目录，要改掉所有引用它的 `use` 行。
- 只想一次性借用某个块的写法时，把需要的节点与 `style` 复制进自己的文件即可：编译成类的文件只能有一个根节点，`use "Theme.dui" as ui` 这样的别名也不能在同一个文件里重复声明。

<a id="interfaces"></a>

## 接口速查

每个块的类都在 `/Game/UI/Blocks/` 下，名为 `WBP_<文件名>`；源码里的 `class` 行是准。所有 `props` 都能在实例上赋值，或在宿主里用 `<-` 单向绑定；事件用 `->` 路由。

| 块 | 文件（源根下） | `props`（默认值） | 槽位 / 事件 |
|---|---|---|---|
| [屏幕的根节点](#screen-root) | `Blocks/Skeleton.dui` | — | — |
| [面板](#panel) | `Blocks/Panel.dui` | `Kicker`, `Heading` | 默认槽（主体）；具名槽 `Footer` |
| [属性条](#stat-bar) | `Blocks/StatBar.dui` | `Label`, `Value`, `Gain`, `Loss`, `Percent = 0.5` | — |
| [选项卡](#tab) | `Blocks/Tab.dui` | `Label`, `Selected = false` | 事件 `Picked` |
| [列表行](#list-row) | `Blocks/ListRow.dui` | `Label`, `Detail`, `Value`, `Selected = false` | 具名槽 `Badge` |
| [占位图标](#placeholder-icons) | `Blocks/Icon.dui` | `Kind = 0`（0–7） | — |
| [物品卡](#item-card) | `Blocks/ItemCard.dui` | `Name`, `Kind`, `Glyph = 0`, `Count`, `Selected = false` | — |
| [物品槽](#item-slot) | `Blocks/ItemSlot.dui` | `Glyph = 0`, `Rarity = 0`, `Count`, `Empty = false`, `Selected = false` | — |
| [HUD 底板](#hud-plate) | `Blocks/HudPlate.dui` | `Name`, `Level`, `Health = 0.8`, `Stamina = 0.6` | — |
| [按键提示](#key-hint) | `Blocks/KeyHint.dui` | `Key`, `Action` | — |
| [菜单行](#menu-item) | `Blocks/MenuItem.dui` | `Label`, `Note`, `Selected = false` | 事件 `Picked` |

没有写默认值的 `Text` 型 props 为空字符串。`ItemCard.Kind` 是卡片下方的分类文字，`Glyph` 才是图标编号；`ItemSlot.Glyph` 同样是 `Icon` 的 `Kind`。

<a id="conventions"></a>

## 所有块共有的约定

- **尺寸来自外部。** 每个块的根都是 `ui.FillParent`，没有自己的尺寸；放进盒子用槽位行（`@slot Size`、`MinDesiredSize` 或 `ui.FillSlot`），放进画布用 `AnchorData`。一个没有锚点、也没有槽位的节点是 100×100（见[锚点、枢轴与尺寸](layout.md#anchors-pivots-and-size)）。
- **装饰不压文字、不超出面板。** 强调边、光晕、选中底色和图标部件都画在内容之前，或放在内边距留出的空区；盖在可点击面之上的层（如[菜单行](#menu-item)的 `Wash` 与 `Edge`）写了 `Raycastable = Disabled`。自己加层时照做，否则点击会落在装饰上。
- **选中是同一块，不是另一块。** 选中的标签、行、卡与槽都带 `Selected = true`，标记件用 `Shown <- Selected` 开关；不复制两份。
- **颜色与字体来自预设。** 块里不写死颜色、字号或控件样式，全部是 `@ui.*` 或 `: ui.*`。换预设时块自动跟着变（见[预设与外观组合](#presets)）。
- **展示与交互分开。** 只有 `Tab` 与 `MenuItem` 发 `Picked`，而且它们不会自己改 `Selected`；`ListRow`、`ItemCard`、`ItemSlot` 等不响应点击。选中、点击与数据由宿主界面负责。

<a id="screen-root"></a>

## 屏幕的根节点

`Blocks/Skeleton.dui` 是每个界面的起点：整屏背景、把 1920×1080 设计画布缩放到视口的 `ScaleBox`，以及放内容的 `Design` 画布。它没有 `props`；后续各块与起始界面都在这块画布里。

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

要点：

- **背景在缩放框之外。** `Backdrop` 是根 `Overlay` 的第一个孩子，不在 `ScaleBox` 里，所以宽于 16:9 的视口里画布居中、两侧由背景填满；把背景放进 `Design` 会留下空白边。
- **画布自报尺寸。** `Design` 同时写 `AnchorData.SizeDelta = (1920, 1080)` 和 `@slot Size = (1920, 1080)`。`ScaleBox` 靠 `@slot Size` 知道该缩放多少；只写 `SizeDelta` 时它会按画布内容测量，把屏幕放大到超出边缘。把设计缩放到视口的完整说明见[布局的测量边界](layout.md#text-and-scroll-measurement)。
- 画布是普通 `Widget`，没有布局容器，所以里面的节点由锚点摆放，`AnchoredPosition` 的 Y 向上；需要成组排布时自己放一个 `Overlay`、`VerticalBox` 等容器。公式见[锚点、枢轴与尺寸](layout.md#anchors-pivots-and-size)。
- 画布尺寸要改就两处一起改（`SizeDelta` 与 `@slot Size`），其他位置都是按 1920×1080 设计像素写的。
- 根用 `ui.FillParent`，挂到视口后它拿到屏幕大小。画布内的组件用 `AnchorData` 定位，例如例子里的 `Heading` 用 `AnchorMin/Max = (0, 1)`、`Pivot = (0, 1)`、`AnchoredPosition = (112, -72)` 固定在左上角。

<a id="panel"></a>

## 面板

`Blocks/Panel.dui` 是带头部、主体与页脚的面板。`Kicker` 是标题上方的小标签，`Heading` 是标题，都绑定到 props。主体是默认槽：在实例里直接嵌套的子节点进入内部的纵向盒（间距 14），由外层内边距留白。页脚是具名槽 `Footer`，右对齐，放按钮。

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

用法与限制：

- 面板根是 `ui.FillParent`。在画布上用锚点给它位置与尺寸，在盒子里用 `@slot Size` 或 `ui.FillSlot`。
- 默认槽的内容按纵向排列；`@slot HorizontalAlignment = Fill` 让节点在横向上撑满，固定高度用 `MinDesiredSize` 或 `@slot Size`。`ui.FillSlot` 适合整块填充的背景与内容，它同时去掉节点自身的 100×100 尺寸并让槽双向填满。
- `slot Footer { ... }` 里的内容进入一个右对齐的 `HorizontalBox`（间距 12），可以直接放多个按钮；起始界面又套了一层 `HorizontalBox` 来自己设间距。要左对齐或放别的布局，就别用 `Footer`，把内容放进主体。
- 头部固定为两行。不要 Kicker 或想要别的标题结构，复制文件做本地变体，别在每个实例上硬改。
- 装饰 `Face` 与 `TopEdge` 画在 `Column` 之前；`TopEdge` 用左右 16 px 的 padding 从圆角内缩进。不要把强调边放进文字之后或压进文字区。
- 面板不裁剪内容；主体内容高于实例尺寸时会画到面板外（见[布局的测量边界](layout.md#text-and-scroll-measurement)）。给足高度，或把会增长的内容放进 `ScrollBox`。

<a id="stat-bar"></a>

## 属性条

`Blocks/StatBar.dui` 是一条带标签、数值、比较时增减量和计量条的属性条。`Gain` 与 `Loss` 是已经带符号的文字（如 `"+6"`、`"-4"`），留空则只显示标签与计量条。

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

用法与限制：

- 在界面里给它行高，例如：

  ```dui
  StatBar Draw {
      Label = "Draw weight"
      Value = "48"
      Gain = "+6"
      Percent = 0.64
      @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 52) }
  }
  ```

  起始界面用 `style StatRow { @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 52) } }` 复用它。
- `Percent` 是 0–1 的 `Number`，喂给 `Native.ProgressBar`；`Value` 是 `Text`，不要写成 `Number`。要显示动态值，在宿主用 `<-` 绑定 props；组件内部的 `Percent <- Percent` 会跟着更新。
- 增减量用预设的 `ui.GoodText` 与 `ui.BadText`；不用比较时留空。
- 计量条最少 8 px 高；要更高就改块里 `Meter` 的槽位 `MinDesiredSize`。
- 整条使用预设的 `ui.Meter`（强调色）。生命、经验一类有语义的条用 `MeterGood`、`MeterBad`、`MeterWarn`，见 [HUD 底板](#hud-plate)。

<a id="tab"></a>

## 选项卡

`Blocks/Tab.dui` 是选项卡栏里的一个标签。多个 `Tab` 放进 `HorizontalBox`；选中的实例标成 `Selected = true`，显示带弱强调色底的面与下划线，未选中的显示安静的一面。点击任意一面都会发出 `Picked`。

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

用法与限制：

- 在槽位里给每个标签尺寸，例如 `@slot Size = (120, 44)` 或定义一个 `TabCell` 样式；根是 `ui.FillParent`，不给尺寸就按默认大小。起始界面用 132×44（物品栏）、124×44（任务日志）与 120×44（示例）。
- 选中由宿主决定：只在一个标签上写 `Selected = true`。`Picked` 不带参数，按实例路由，例如 `Tab All { Picked -> HandleAll }`，然后在处理函数里改各实例的 `Selected`，或改用 ViewModel 的选中索引。`Tab` 自己不会切换选中项。
- 路由到界面类上的函数；处理函数不存在或签名不符是 `DUI6004` / `DUI6005`，见[事件路由](bindings.md#event-routes)。
- 只需要外观、标签页切换交给 `Native.TabView` 时，这个块仍然可用；要连页面切换一起要，直接用控件的 `Native.TabView`（见[控件库](controls.md)）。
- 底下 3 px 的 `ui.AccentBar` 与选中的面都靠 `Shown <- Selected` 开关；取消选中时两层都会隐藏。

<a id="list-row"></a>

## 列表行

`Blocks/ListRow.dui` 是列表中的一行：左侧徽章、两行文字（名称与详情）和右侧数值。选中的行多一层弱强调底色与左侧强调条。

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

用法与限制：

- 根是 `ui.FillParent`，在行的槽位里给高度（起始界面用 `MinDesiredSize` 64–72 px）。直接放进 `VerticalBox` 时写 `@slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 72) }`。
- `Badge` 是**没有布局容器**的槽，只有 12×12，内容按自己的锚点放在里面，并且只接收一个控件。徽章要用 `ui.FillParent`（起始界面里的 `Dot` 样式）或自己写锚点与尺寸；放一个默认 100×100 的节点会溢出整行：

  ```dui
  style Dot : ui.FillParent { CornerRadius = (1, 1, 1, 1) }
  ListRow Bell {
      Label = "The Drowned Bell"; Detail = "Saltmarsh, east of the ferry"; Value = "Lv 12"; Selected = true
      slot Badge { RectBlock : Dot { BodyColor = @ui.Accent } }
  }
  ```

- `Label` 用 `ui.Lead`（字号改成正文大小），`Detail` 用 `ui.Caption` 并着色为 `ui.InkSoft`，`Value` 用 `ui.Figure` 右对齐。要显示别的内容，改文件或做本地变体。
- 这个块不带点击事件。要把整行做成按钮，在它上面叠一个 `Native.Button` 并路由 `OnClicked`；按钮在装饰层之下时，给装饰写 `Raycastable = Disabled`（参考[菜单行](#menu-item)）。
- 选中是同一行加 `Selected`；不要复制两份行交替显示。

<a id="placeholder-icons"></a>

## 占位图标

`Blocks/Icon.dui` 是用矩形块、多边形和圆环画出来的中性占位图标，让界面在美术到位前看起来完整。`Kind` 选择画哪一种；图标装在一个 64×64 的设计盒里并用 `ScaleBox` 缩放，所以实例给多大就画多大。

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

| `Kind` | 名称 | 画法 |
|---|---|---|
| `0` | 剑 | 45° 旋转的剑身，护手、握柄与剑首 |
| `1` | 盾 | 圆角盾框、盾面与中央盾饰 |
| `2` | 药水 | 圆瓶、液面、瓶颈与软木塞 |
| `3` | 宝石 | 45° 的方石与较亮的小切面 |
| `4` | 技能 | 六边形外框、内芯与菱形火花 |
| `5` | 硬币 | 圆盘、细环与竖刻线 |
| `6` | 卷轴 | 纸面与三行字线，最后一行用强调色 |
| `7` | 钥匙 | 环首、钥匙杆与齿，整体 −45° |

用法与限制：

- 实例里写 `Icon PurseIcon { Kind = 5 }`，并用槽位或锚点给尺寸；界面里用过 32（钱袋）、48（奖励）、56（物品槽）、72（物品卡）、120（物品详情）与 64（图标演示）。
- 只用预设颜色（`ui.Ink`、`ui.InkFaint`、`ui.Accent`、`ui.Sunken`、`ui.OnAccent`），不引用贴图。以后换成美术资源时，改 `ItemCard`、`ItemSlot` 等使用方（把 `Icon` 换成 `Image`），或替换 `Icon.dui` 内部并保留 `Kind` 接口；使用方不用改。
- `Kind` 超出 0–7 时所有图形都不显示，只剩空白。
- 部件用 `Raycastable = Disabled`，不会挡住点击。
- `RectBlock.CornerRadius` 的顺序是**右下、右上、左上、左下**（不是从左上顺时针），单位默认百分比（`1` 为完全圆角）；预设的面板样式把模式设为 `Value` 后写像素。`Round` 样式依赖默认的百分比模式。

<a id="item-card-and-slot"></a>

## 物品卡与物品槽

<a id="item-card"></a>

### 物品卡

`Blocks/ItemCard.dui` 是可选事物列表里的卡片：凹槽中的图标与光晕、名称、分类和角标数量；选中时换成 `ui.CardSelected` 面。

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

用法与限制：

- 在横向盒子里给卡片尺寸：起始界面用 168×220（结算战利品与演示），弯曲卡片示例用 200×250。例如 `ItemCard Garnet : CardCell { Name = "River Garnet"; Kind = "Gem"; Glyph = 3; Count = "x2" }`。
- `Glyph` 是 `Icon` 的 `Kind`；`Kind` 是卡片下方的分类文字；`Count` 写在图标区域右下角（可空）；`Name` 是名称。把 `Glyph` 当分类、把 `Kind` 当编号是最常见的混淆。
- 图标在 112 px 高的凹槽里、居中 72 px；光晕在凹槽内、名称与分类在下方，装饰不会盖住文字。需要更大图标时改这个文件。
- 这个块只有展示与 `Selected` 外观，没有点击事件；需要可选择就把 `Native.Button` 叠在上面或包一层。
- 长名称可能超宽；改文案后用 `layout` 看 `DUI8002`。

<a id="item-slot"></a>

### 物品槽

`Blocks/ItemSlot.dui` 是物品栏网格中的一格：凹槽、图标、底部稀有度条、右上角数量与选中底色。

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

用法与限制：

- 起始界面给物品格 `@slot Size = (104, 104)`，快捷栏用 76×76；`rows` 表格里可以直接写（依次是 `Glyph`、`Rarity`、`Count`）：

  ```dui
  rows ItemSlot : Cell (Glyph, Rarity, Count) {
      0, 2, "" { Selected = true };  1, 1, "";  2, 0, "x3"
  }
  ```

  空位用 `ItemSlot : EmptyCell`，其中 `style EmptyCell : Cell { Empty = true }`。
- `Rarity` 取 0–4，对应 `Common`、`Uncommon`、`Rare`、`Epic`、`Legendary` 的稀有度条；`Empty = true` 不画图标和稀有度条，但 `Count` 仍会画，别给空槽传数量。超出 0–4 的 `Rarity` 没有条。
- `Glyph` 是 `Icon` 的 `Kind`。
- 与 `ItemCard` 一样是展示块，没有点击事件；选中由 `Selected` 决定。

<a id="hud-plate"></a>

## HUD 底板

`Blocks/HudPlate.dui` 是 HUD 的一个角：半透明底板上的名字、等级和两条计量条（生命与耐力）。它立在 `ui.Plate` 上，所以在明亮天空或黑暗洞穴上方都能读。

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

用法与限制：

- 给它尺寸并锚到 HUD 的一角，例如 380×104、离左下角 48 px；起始的野外 HUD 就把它放在左下（`AnchorData.AnchorMin/Max = (0, 0)`、`Pivot = (0, 0)`、`AnchoredPosition = (48, 48)`）。
- `Health` 与 `Stamina` 是 0–1 的 `Number`，分别用 `MeterBad` 与 `MeterGood`；`Level` 用强调色文字。两条计量条是固定的，要加第三条就复制文件做本地变体（改 `class` 行与使用方）。
- 它只覆盖一个 HUD 分组；整个 HUD 另由底板与提示组成。真正的 HUD 不要给它加整屏背景（野外 HUD 的 `Scene` 仅用于预览）。
- 展示块；把 props 绑定到角色数据即可更新。

<a id="key-hint-and-menu-item"></a>

## 按键提示与菜单行

<a id="key-hint"></a>

### 按键提示

`Blocks/KeyHint.dui` 是一个键帽加一段功能说明，用在屏幕底部或 HUD 的交互提示里。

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

用法与限制：

- 给它槽位尺寸，例如 `KeyHint Pick { Key = "Enter"; Action = "Equip"; @slot Size = (150, 36) }`；根是 `ui.FillParent`，默认 100×100 会显得很大。多个按键的写法（`"W S"`、`"Q E"`）直接写进 `Key`。
- 键帽按文字宽度自适应：`Cap` 与 `KeyText` 都写了 `AnchorData.SizeDelta = (0, 0)`，否则节点默认的 100×100 会成为键帽尺寸；键帽最小 36×32，标签左右各留 10 px。改键帽样式时保留这两个尺寸归零。
- 说明文字用 `ui.Caption`、`ui.InkSoft`，在余下空间内垂直居中。它不接收输入，仅提示。
- 多个提示排在一行就用 `HorizontalBox`；起始界面把整组放在屏幕的角上。

<a id="menu-item"></a>

### 菜单行

`Blocks/MenuItem.dui` 是纵向菜单的一行：左侧标签、右侧短注与选中时的强调条。点击整行发出 `Picked`。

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

用法与限制：

- 放进 `VerticalBox`，并给行高（标题菜单用 60）：`style Line { @slot { HorizontalAlignment = Fill  MinDesiredSize = (0, 60) } }`，然后 `MenuItem Continue : Line { Label = "Continue"; Note = "Chapter III"; Selected = true }`。
- 可点击面是下面的 `Face`（`Native.Button : ui.TabOff`），点击发出 `Picked`；选中时上面的 `Wash` 与 `Edge` 只是外观，并且写了 `Raycastable = Disabled`。给这行加自己的装饰时同样让它们不接收指针，否则点击会落在装饰上。
- 只有一个选中项：`Selected` 由宿主维护；`Picked` 不带参数，按实例路由（`Picked -> HandleContinue`）或在父级捕获；`MenuItem` 不会自动切换。
- `Note` 可为空；`ui.TabOff` 提供悬停底色，选中底色用 `ui.AccentFade`（不透明度 0.25）。

<a id="turned-in-3d"></a>

## 转向 3D 的示例

游戏界面反复需要三种转向：左右两块面板朝屏幕中央、斜俯视的桌面、一排朝玩家弯曲的卡片。示例库里的三块屏幕 `Blocks/FacingPanels.dui`、`Blocks/TableTop.dui`、`Blocks/CardArc.dui` 分别演示这三种写法；它们不是可 `use` 的组件，关键写法如下。

| 画面 | 写法 | 效果 |
|---|---|---|
| 左侧的面板朝向中间 | `RenderRotation = (0, -14, 0)` | 面板的右边缘（内侧）更远、画得更短 |
| 右侧的面板朝向中间 | `RenderRotation = (0, 14, 0)` | 面板的左边缘（内侧）更远、画得更短 |
| 像从上方斜看的桌面，向后倾 | `RenderRotation = (-35, 0, 0)` | 上边缘更远、更窄 |
| 朝玩家弯曲的一排卡片 | 中间左侧 Yaw 为负、右侧为正，离中间越远角度越大，中间为 `0` | 每张卡的内侧边更远，中间那张正对玩家 |
| 让外侧卡片退后 / 中间卡片向前 | `RenderTranslation = (60, 0, 0)` / `(-40, 0, 0)` | X 是深度：正数推远、负数拉近 |

`RenderRotation = (Pitch, Yaw, Roll)`：正 Yaw 让节点的右边缘更近，正 Pitch 让上边缘更近。旋转绕 `RenderTransformPivot`；`RenderRotation`、`RenderTranslation`、`RenderScale` 只改变绘制，不进入布局（见[位置、尺寸与渲染变换](dui.md#positions-sizes-and-transforms)）。`layout` 会给倾斜超过 2° 的面写出朝向描述（`faces` 与行内的 `turned in 3D`），读那一行核对方向，见 [layout 的结果](../tools/mcp-scripting.md#what-layout-returns)。

`CardArc.dui` 用同一套卡片块，五张只差旋转与平移：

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

`FacingPanels.dui` 把两块 440×480 的 `Panel` 分别锚在左右中点（`AnchoredPosition = (120, 0)` 与 `(-120, 0)`），左块 `RenderRotation = (0, -14, 0)`、右块 `(0, 14, 0)`，各自内含四行 `ListRow`。`TableTop.dui` 把一块 1240×680 的棋盘放在 `(0, -60)` 并整体 `RenderRotation = (-35, 0, 0)`；棋盘上的六块 `Region` 卡片（`ui.Card`，其中一块 `ui.CardSelected`）在它自己的平面里随平面倾斜。

<a id="demo-screens"></a>

## 演示屏幕

另有两块整屏文件把块摆在一起，方便一次查看全部样式与预设组合：`Blocks/PanelsDemo.dui` 是一个带简介、三条 `StatBar` 和页脚按钮的 `Panel`，加一个带三枚 `Tab` 与五行 `ListRow` 的列表面板；`Blocks/ItemsDemo.dui` 是一个 `HudPlate`、一排六张 `ItemCard` 和一排八种 `Icon`。它们不是可 `use` 的组件，布局与各块用法相同；要一张把全部块放在一起的视觉检查页，可以按这段结构用上面的块自行拼出。五个起始界面则展示更完整的组合，见[起始界面](starter-screens.md)。

<a id="common-mistakes"></a>

## 修改、常见错误与诊断

改一个块的顺序：

1. **换外观**先改源根的 `Theme.dui`；要改块的结构，改复制到项目里的那个文件——所有 `use` 它的界面会一起变。只想影响一个界面，就复制成新名字、改 `class` 行并建新类，再让该界面 `use` 新文件。
2. **接数据**用 props 赋值或 `<-` 绑定；`rows` 里的单元格是写值，不是绑定。
3. **加交互**用 `Picked -> Handler` 或 `OnClicked -> Handler`；处理函数要在界面类上。把事件继续往外抛，先声明 `events { ... }` 再 `emit`。
4. **核对路径**：`class` 行、蓝图路径、`use` 路径三处一致。
5. **复查**：`check` → `compile` → `layout`（用 `sizes` 多测几个视口）→ `preview`；入口见[检查与布局工具](../tools/mcp-scripting.md)。

| 现象 | 原因 | 处理 |
|---|---|---|
| 整屏被放大或超出视口 | 设计画布缺 `@slot Size`，或只改了 `SizeDelta` 一处 | 两处都写 `(1920, 1080)`；见[屏幕的根节点](#screen-root)。 |
| 宽屏两侧没有背景 | `Backdrop` 被放进 `ScaleBox` | 移到 `ScaleBox` 外、`Design` 之前。 |
| 徽章或槽位里的内容变成 100×100 并溢出 | 无布局框的槽按锚点放置，节点默认 100×100 | 徽章用 `ui.FillParent`（如 `Dot`），或自己写锚点与尺寸。 |
| 行或标签页大小不对 | 根是 `ui.FillParent`，槽位没给尺寸 | 给 `@slot Size` 或 `MinDesiredSize`。 |
| 点菜单行没反应 | 装饰层抢了命中，或没有路由 `Picked` | 装饰层写 `Raycastable = Disabled`；实例上写 `Picked -> Handler`。 |
| 选中态不切换 | 点击不会改 props | 在宿主处理函数里改 `Selected`，并保证只有一个 `true`。 |
| `DUI8008` 或 `DUI8009` | 装饰超出卡片，或画到了文字上 | 调整内边距与尺寸；有意溢出时给节点加 `Bleed` 标签；见[布局的失败面](layout.md#layout-failures)。 |
| `DUI2012` 或 `DUI5018` | 文件读不到，或组件类不存在 | 检查源根与 `use` 路径；为文件按 `class` 行建蓝图。 |
| 换预设后颜色没变 | 块里写了原始颜色或尺寸，或只改了宿主界面的 `use` 行 | 改用 `@ui.*`；改源根 `Theme.dui`（见[预设与外观组合](#presets)）。 |
| `DUI4003` | 把资源塞进了元组，例如 `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` | 资源是完整值；写具体数字，或用样式的 `Padding`。 |
| 表格数据更新不生效 | `rows` 的单元格是写值 | 动态列表用 `for` / `each`，或把行做成组件用 props 绑定；见 [`rows`](dui.md#rows)。 |

布局诊断只在给定视口做布局时产生（`layout` / `preview`），从不让编译失败；全部编号与原因见[诊断](../diagnostics/index.md)。

<a id="presets"></a>

## 预设与外观组合

每个块用到的预设名称如下（完整清单见[预设](presets.md)）：

| 块 | 使用的预设样式与资源 |
|---|---|
| 屏幕的根节点 | `ScreenBackdrop`、`Heading`、`FillParent`、`FillSlot` |
| 面板 | `Panel`、`AccentFade`、`Overline`、`Title`、`Divider`、`FillParent`、`FillSlot` |
| 属性条 | `Body`、`Figure`、`GoodText`、`BadText`、`Meter`、`SizeBody` |
| 选项卡 | `TabOn`、`TabOff`、`Label`、`LabelQuiet`、`AccentBar`、`FillParent`、`FillSlot` |
| 列表行 | `CardSelected`、`AccentBar`、`Lead`、`Caption`、`InkSoft`、`Figure`、`FillParent`、`FillSlot` |
| 占位图标 | `Ink`、`InkFaint`、`Accent`、`Sunken`、`OnAccent`、`FillParent` |
| 物品卡 | `Card`、`CardSelected`、`Well`、`Glow`、`Lead`、`Caption`、`Ink`、`InkSoft`、`SizeBody`、`FillParent`、`FillSlot` |
| 物品槽 | `Well`、`CardSelected`、`Caption`、`Ink`、`Common`、`Uncommon`、`Rare`、`Epic`、`Legendary`、`FillParent`、`FillSlot` |
| HUD 底板 | `Plate`、`Lead`、`AccentText`、`MeterBad`、`MeterGood`、`SizeBody`、`FillParent`、`FillSlot` |
| 按键提示 | `KeyCap`、`Label`、`Caption`、`InkSoft`、`SizeCaption`、`FillParent`、`FillSlot` |
| 菜单行 | `TabOff`、`AccentFade`、`AccentBar`、`Lead`、`Caption`、`InkSoft`、`FillParent`、`FillSlot` |

- 换肤只改 `Theme.dui` 里的预设名；所有通过它取 `ui` 的块与界面一起变。**只改宿主界面自己的 `use` 行不够**：块文件各自写 `use "Theme.dui" as ui`，仍取源根的预设。
- 做自己的预设：把一个预设复制到源根（不要放进 `<源根>/Presets/`，那会遮蔽插件的同名预设），保留它声明的名字、改值，再让 `Theme.dui` 指向它。
- 块里的布局尺寸是按 1920×1080 设计画布写的；缩放由根节点的 `ScaleBox` 负责，不要在每个块里另算缩放。
- 按钮、进度条、标签页等控件样式由预设设置 `StyleSource = Inline`，项目即使有样式表也照样生效；项目级样式表与 `.dui` 预设库的区别见[控件样式与样式表](styles.md)。

五个界面的完整源码与逐屏改造要点见[起始界面](starter-screens.md)。
