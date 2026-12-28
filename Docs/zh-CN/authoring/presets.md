---
title: "界面预设"
description: "DreamGUI 自带的四个 `.dui` 预设库 Default、Ember、Signal、Paper：各自的外观、用途和强调色，怎样一次切换和改名引用，有哪些名称与使用限制，以及它与控件样式表、构建块和起始界面的关系。"
---

预设是 DreamGUI 自带的四套界面外观：`Default`、`Ember`、`Signal` 与 `Paper`。它们不是图片主题，也不是样式表资产，而是四个 `.dui` 库：只声明颜色、字号、间距和命名样式，界面用 `use` 引用它们，不必在节点上写十六进制颜色和原始像素。四个库位于插件的 `DreamSource/UI/Presets/` 下，没有根节点也没有 `class` 行，因此不会被编译成资产。

<a id="the-four-presets"></a>

## 四种预设

| 预设 | 底色与材质 | 强调色 | 读起来像 |
|---|---|---|---|
| `Default` | 石墨灰，圆角 | 柔和的蓝色 | 不限定题材的中性界面；从零起步时最稳妥。 |
| `Ember` | 暖炭灰与羊皮纸色的墨色，小圆角 | 琥珀色 | 奇幻、冒险、叙事类界面；偏暖，带纸张感。 |
| `Signal` | 蓝黑玻璃，紧凑圆角 | 薄荷绿 | 科幻、战术、仪表盘与 HUD；偏冷，适合信息密集的界面。 |
| `Paper` | 暖白纸张与深色墨色（浅色主题） | 朱红 | 文档、设置页和需要长时间阅读的浅色界面。 |

四个预设都低饱和度、只用一种强调色，各有三级文字颜色（`Ink`、`InkSoft`、`InkFaint`）和三级表面颜色（`Surface`、`Raised`、`Sunken`），并且每种文字颜色在它适用的每个表面上都达到 4.5 : 1 的对比度。它们声明相同的名称，只有值不同；同一个界面换一个预设名，节点上的 `: ui.Panel` 与 `@ui.Ink` 不用改。

<a id="name-the-preset-once"></a>

## 只命名一次

项目在源文件夹根部放一个 `Theme.dui`，里面只写 `use` 行：

```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

其他文件都通过它取预设，命名空间是 `ui`：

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

把 `Theme.dui` 里的 `Default` 改成 `Ember`、`Signal` 或 `Paper`，所有 `use "Theme.dui" as ui` 的界面与组件会在下次编译时一起换外观。

单个界面也可以直接写 `use "Plugin.DreamGUI:Presets/Ember.dui" as ui` 来试另一种外观；这样只有这个文件换，它 `use` 的组件仍保持各自主题文件赋予的外观。要让整套界面一起换，改 `Theme.dui`。

<a id="make-your-own"></a>

## 用自己的预设

把插件里的一个预设文件复制到项目的源文件夹（例如 `DreamSource/UI/MyTheme.dui`），改其中的值并**保留名称**，再让 `Theme.dui` 指向它：

```dui
use "MyTheme.dui"
```

界面与组件继续写 `use "Theme.dui" as ui`，名称不用动。

- 不要把自己的预设放进源文件夹下的 `Presets/` 子文件夹：同名文件会先于插件的 `Presets/Default.dui` 被解析，遮蔽插件提供的预设。
- 不要直接改插件目录里的预设文件；插件升级会覆盖它们，项目自己的副本会保留。
- 只改值不改名称；想增加新名称时，在副本里新增资源或样式条目，再在界面里使用。

<a id="using-the-names"></a>

## 使用这些名称

- 颜色、字号、间距都写 `@ui.Name`：`Color = @ui.Ink`、`BodyColor = @ui.Surface`、`FontSize = @ui.SizeBody`、`Spacing = @ui.Gap4`。预设已经命名的值不要再用十六进制颜色或原始尺寸；只引用预设值的界面会随预设一起变。
- 外观用命名样式套到节点上：`Text : ui.Title`、`RectBlock : ui.Panel`、`Native.Button : ui.ButtonPrimary`。节点自己的行赢过样式里的行，所以 `Text : ui.Caption { Color = @ui.Ink }` 是使用主文字颜色的说明文字。
- 所有尺寸都是以 1920 × 1080 设计画布为基准的像素值。把界面放在会缩放到视口的画布上（[构建块](building-blocks.md)的屏幕根节点就是这种画布）；在 1280 × 720 下，20 px 的正文会绘成 13 px。
- 资源是完整的值，不能拆进元组：`Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` 会得到 `DUI4003`。写具体数字，或者通过样式设置 `Spacing` 与该盒子的 `Padding`。
- 预设只通过 `use` 生效；文件里没有 `use "Theme.dui" as ui`，就写不出 `@ui.Ink`。
- 预设里的 `.dui` 样式与控件的 `Style` 结构体不是同一层；区别见下文与[控件样式与样式表](styles.md)。

<a id="colours"></a>

### 颜色

| 名称 | 用途 |
|---|---|
| `Base` | 所有内容背后的屏幕底色；`ScreenBackdrop` 在此基础上调节。 |
| `Surface` | 面板的主体。 |
| `Raised` | 面板上的卡片、键帽、次要按钮。 |
| `Sunken` | 凹陷进面板的部分：空槽位、凹槽。 |
| `Edge`、`EdgeStrong` | 面板的细线边缘与分隔线；为被框住的内容提供更强的边缘。 |
| `Ink`、`InkSoft`、`InkFaint` | 三级文字：最先阅读的内容、辅助阅读的内容、可以跳过的内容。 |
| `Accent` | 唯一的强调色：主要按钮、选中标签页的条、进度条的填充。 |
| `AccentSoft` | 强调色的浅填充：选中行、选中的标签页、chip。 |
| `AccentGlow`、`AccentEdge` | 透明版本的强调色：光晕、选中卡片的边缘。 |
| `OnAccent` | 强调色上的文字，例如主要按钮的标签。 |
| `Good`、`Bad`、`Warn` | 状态色：获得、治疗、完成；受伤、失去；即将耗尽。 |
| `Common`、`Uncommon`、`Rare`、`Epic`、`Legendary` | 物品稀有度。 |
| `Scrim` | HUD 组下方的透明底板，让内容在任何场景上都清晰可读。 |
| `Shadow` | 面板下方的阴影。 |

<a id="sizes"></a>

### 尺寸

| 名称 | 值 |
|---|---|
| `SizeCaption`、`SizeBody`、`SizeLead`、`SizeTitle`、`SizeHeading`、`SizeDisplay` | 16、20、24、30、44、72 |
| `Gap1` 到 `Gap8` | 4、8、12、16、24、32、48、64 |
| `RadiusSmall`、`Radius`、`RadiusLarge` | 预设的圆角，以像素为单位（`Signal` 最紧凑）。 |
| `EdgeWidth` | 细线边缘的宽度。 |
| `FontRegular`、`FontBold` | 插件的距离场字体。 |

<a id="styles"></a>

### 样式

| 样式 | 应用于 | 用途 |
|---|---|---|
| `Display`、`Heading`、`Title` | `Text` | 屏幕的名称；页面的标题；面板或卡片的标题。粗体，`Ink`。 |
| `Lead`、`Body`、`Caption` | `Text` | 开篇的一行；正文（`InkSoft`）；小字说明（`InkFaint`）。 |
| `Overline` | `Text` | 一组内容上方的小号加宽大写标签：SECTION、SLOT。 |
| `Figure` | `Text` | 作为其方框重点的数字：等级、价格。 |
| `AccentText`、`GoodText`、`BadText`、`WarnText` | `Text` | 使用强调色或状态色的文字。 |
| `Label`、`LabelOnAccent`、`LabelQuiet` | `Text` | 按钮、标签页或键帽内的标签，居中。 |
| `ScreenBackdrop` | `RectBlock` | 整屏所处的底色：基础色，视线落点处更亮。 |
| `Panel` | `RectBlock` | 面板：渐变的主体、细线边缘、圆角、柔和阴影。 |
| `Card`、`CardSelected` | `RectBlock` | 面板上的卡片；同一张卡片被选中时。 |
| `Well` | `RectBlock` | 凹陷于面板之中：空槽位、图标的边框。 |
| `Plate` | `RectBlock` | HUD 分组下方的半透明底板。 |
| `Chip`、`KeyCap` | `RectBlock` | 小标签；按键提示的键帽。 |
| `Divider`、`AccentBar`、`AccentFade` | `RectBlock` | 细线；短的实心强调色条；向右淡出的强调色。它们没有自身尺寸，需指定 `@slot Size` 或 `SizeDelta`。 |
| `Glow` | `RectBlock` | 强调色的柔和圆形光晕，位于数字或图标之后。不要盖在文本上。 |
| `ButtonPrimary`、`ButtonSecondary` | `Native.Button` | 界面最希望用户执行的那个操作；其他所有操作。 |
| `TabOn`、`TabOff` | `Native.Button` | 选中的标签页；其他标签页。 |
| `Meter`、`MeterGood`、`MeterBad`、`MeterWarn` | `Native.ProgressBar` | 使用强调色或状态色的进度条；需在其槽位中指定高度。 |
| `FillParent` | 任意节点 | 锚定到父级的四个角：填满父级。 |
| `FillSlot` | 面板中的任意节点 | 双向填满其槽位，没有自身尺寸。 |

<a id="limits"></a>

## 限制

- **不是资产，也不是样式表。** 预设是 `.dui` 库，不能在 Project Settings 里指派，也不能像 `UDreamUIStyleSheet` 那样用 `StyleSource` 切换；换它靠 `use` 行和重新编译。
- **不能把预设值当元组元素。** 例如 `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` 是 `DUI4003`；写具体数字，或改用样式上的 `Spacing` 与 `Padding`。
- **尺寸是设计像素。** 直接用 `@ui.SizeBody` 之类写固定尺寸的节点不会自己适配视口；先要有缩放到视口的画布。
- **直接命名预设只影响当前文件。** 组件按自己的 `use` 行取外观；整套切换要改 `Theme.dui`。
- **手写 `Style.X = v` 受项目样式表影响。** 项目配置了样式表时，`Style.X` 行能编译却不生效，除非控件的 `StyleSource` 是 `Inline`。预设给 `Native.Button`、`Native.ProgressBar` 等控件设置的样式已经写了 `StyleSource = Inline`，按原样套用即可；自己写裸 `Style.TickChecked = …` 时先写 `StyleSource = Inline`。
- **装饰样式没有自身尺寸。** `Divider`、`AccentBar`、`AccentFade` 用 `@slot Size = (w, h)` 或 `AnchorData.SizeDelta` 给尺寸；`Meter*` 要在槽位里给高度；`Glow` 只放在数字或图标后面，不覆盖文本。
- **不要把预设名称当节点类型。** 它们没有根节点，不能 `use "…/Default.dui" as Row` 当组件用；库要么用 `use "Theme.dui" as ui` 取命名空间，要么用普通 `use` 合并。

<a id="with-styles-blocks-and-starters"></a>

## 与样式库、构建块、起始界面的关系

- **样式库。** 插件里的 `Presets/*.dui` 本身就是只含 `resources` 与 `style` 的库；项目也可以写自己的样式与资源库，再用 `use` 合并或放进命名空间。这些是 `.dui` 语言层的东西，和控件样式表 `UDreamUIStyleSheet` 是两套：后者挂在控件上，由 `StyleSource` 与 `StyleVariant` 选择，管的是控件 `Style` 结构体的字段。预设里的 `Native.Button`、`Native.ProgressBar` 样式会写 `StyleSource = Inline`，所以无论项目有没有样式表都生效。对照见[控件样式与样式表](styles.md#style-source-and-variants)。
- **构建块。** [构建块](building-blocks.md)是可直接复制进项目的完整 `.dui` 文件（面板、卡片、标签页、列表行、HUD 板等）；它们通过 `Theme.dui` 套用预设，所以复制时要把 `Theme.dui` 一起复制。换预设名，它们的外观随之变化，节点结构不用动。
- **起始界面。** [起始界面](starter-screens.md)用这些构建块搭成五个完整界面（标题菜单、物品栏、野外 HUD、任务日志、结算界面），同样通过 `Theme.dui` 取预设。它们在四种预设下，在 1920 × 1080、1280 × 720 与 2560 × 1440 下都能正常布局；其中的文字是占位内容，替换成项目自己的文本与数值即可起步。
- **语言基础。** 预设依靠 `.dui` 的 `use`、`style`、`resources` 与 `: Style` 才成立；这些写法的规则在[用 `.dui` 文本编写界面](dui.md#styles-resources-and-use)。想边写边查，用[.dui 速查表](cheatsheet.md)。
