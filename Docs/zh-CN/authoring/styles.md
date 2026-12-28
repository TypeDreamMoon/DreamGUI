---
title: "控件样式与样式表"
description: "本页说明控件的 `F*Style` 结构体、`StyleSource` 与样式表变体、逐字段覆盖位、面刷子与图片刷子，以及这些外观项在 UMG 里对应什么。"
---

`Dream*` 控件的树由代码构建，没有人能打开它进层级里改颜色，所以每个外观决定都必须是一个旋钮——这些旋钮集中在每个控件的 **`F*Style` 结构体**里，形状参照 Slate 的 `FButtonStyle`。分工是固定的：

- **外观在样式里**：按钮的颜色、圆角、内边距、状态图是 `FDreamButtonStyle` 的字段；
- **行为在控件上**：它什么时候算点击（`ClickMethod`）、接受哪些鼠标键（`AcceptedMouseButtons`）是 `UDreamButton` 自己的属性。

控件库本身见[控件库](controls.md)。**先分清三个同名概念**：`.dui` 的 `style Name { … }` 是语言里的具名属性行（见[用 `.dui` 文本编写界面](dui.md#styles)）；这里讲的是控件的 `Style` 属性；`UDreamUIStyleSheet` 是项目级的样式表资产。

<a id="style-structs"></a>

## 样式结构体

每个控件有一个 `Style` 属性，类型是它这一族的结构体；项目样式表里每一族有一个默认值和一张命名变体表。

| 控件 | 样式结构体 | 样式表里的字段 |
|---|---|---|
| `UDreamButton` | [`FDreamButtonStyle`](../Reference/DreamButtonStyle.md) | `Button`, `ButtonVariants` |
| `UDreamToggle` | [`FDreamToggleStyle`](../Reference/DreamToggleStyle.md) | `Toggle`, `ToggleVariants` |
| `UDreamRadioButton` | [`FDreamRadioButtonStyle`](../Reference/DreamRadioButtonStyle.md) | `RadioButton`, `RadioButtonVariants` |
| `UDreamInputKeySelector` | [`FDreamInputKeySelectorStyle`](../Reference/DreamInputKeySelectorStyle.md) | `InputKeySelector`, `InputKeySelectorVariants` |
| `UDreamSlider` | [`FDreamSliderStyle`](../Reference/DreamSliderStyle.md) | `Slider`, `SliderVariants` |
| `UDreamSpinBox` | [`FDreamSpinBoxStyle`](../Reference/DreamSpinBoxStyle.md) | `SpinBox`, `SpinBoxVariants` |
| `UDreamProgressBar` | [`FDreamProgressBarStyle`](../Reference/DreamProgressBarStyle.md) | `ProgressBar`, `ProgressBarVariants` |
| `UDreamThrobber` | [`FDreamThrobberStyle`](../Reference/DreamThrobberStyle.md) | `Throbber`, `ThrobberVariants` |
| `UDreamTextInput`、`UDreamEditableText`、`UDreamMultiLineEditableText` | [`FDreamTextInputStyle`](../Reference/DreamTextInputStyle.md) | `TextInput`, `TextInputVariants` |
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

`UDreamNativeWidgetHost` 没有样式：它唯一的旋钮 `ResolutionScale` 是保真度和内存的取舍，针对一个被托管的 UMG 控件，样式表对它没有意义。

几条贯穿所有样式的约定：

- **颜色是 `FColor`**，整个样式家族都是。
- **字体是 `Font`**：位于 `FontSize` 旁边的字体数据资产，用于自己绘制文本的控件样式——文本输入、数值框、富文本、可展开区域（标题）和环形菜单（条目与中心标题）。为 `Null` 时沿用项目默认字体。
- **按钮没有文字样式**。按钮自己不画字，标签是宿主放进洞里的内容，所以 `FDreamButtonStyle` 没有 `LabelColor` 或 `FontSize`。需要控件自己提供标签的地方，由那个控件自己的样式说，例如 `FDreamDialogStyle::ButtonLabelColor`。
- **禁用色和聚焦色也是样式状态**：推一个聚焦色就是打开 selectable 的聚焦视觉，所以手柄导航总会落在有反应的东西上。

<a id="style-source-and-variants"></a>

## 外观从哪里来：`StyleSource`

每个控件有两个属性决定用哪份样式：

| 属性 | 含义 |
|---|---|
| `StyleSource` | `ProjectStyleSheet`（默认）：从项目样式表解析；`ProjectStyleSheetOverride`：样式表的值，再写上这个实例**勾选了的**字段；`Inline`：整个用这个实例自己的 `Style`。 |
| `StyleVariant` | 样式表里的命名条目（如 `"Danger"`、`"Compact"`）；为空表示这一族的默认值。只在从样式表解析时有意义。 |

默认是项目样式表：一个代码搭的控件没有树可以打开重新上色，没有项目级答案的话，每个实例都会成为一份手调的 fork。

**项目里没有样式表时**，实例自己的 `Style` 就是生效的外观——不管 `StyleSource` 写的是什么。这也是 `Style` 一直可编辑、没有被 `StyleSource` 置灰的原因。

<a id="per-field-override-bits"></a>

### 逐字段的覆盖位

每个样式结构体的每个字段旁边都有一个 `bOverride_<Field>` 位，和 `FPostProcessSettings` 的习惯一样：细节面板上是值旁边的一个勾，没勾的值显示为灰色（但仍然显示——那是这个实例勾上时会推出什么）。合并且只认这些位：

- **变体**：这一族的默认值，再写上变体勾选了的字段。一个字段不勾就是“跟这一族的默认值走”，没有 Parent 指针，也没有环要检查的继承。
- **`ProjectStyleSheetOverride`**：样式表解析出的样式，再写上这个实例勾选了的字段。

所有位**默认都是勾上的**。这样既有内容一个字节都不变：每个位都勾着的变体就是它一直以来的完整 fork。反过来，切到 `ProjectStyleSheetOverride` 却什么都没取消勾选，效果和 `Inline` 一样；要跟随样式表的字段，必须把它的勾去掉。在 `.dui` 里用 `Style.bOverride_Y = false` 关闭一位。

<a id="in-dui-and-at-runtime"></a>

### 在 `.dui` 和运行时里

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

`Style.TickChecked = #FF3355` 只写实例自身 `Style` 的这一个字段，别的什么都不改。`.dui` 从不改变 `bOverride_` 位，所以 `Style.X = v` 不会自动打开 `bOverride_X`；好在每个位初始都是勾选状态。值是否被使用取决于 `StyleSource`：

- **`Inline`**，或项目里没有样式表：实例的 `Style` 整体生效，不读那些位。所以项目有样式表时，上面的例子必须写 `StyleSource = Inline`。
- **`ProjectStyleSheet`**（默认）且项目里存在样式表：实例的 `Style` 被**忽略**。文件里的 `Style.X` 行能编译，却不改变任何东西；请写 `StyleSource = Inline`，或用 `StyleVariant` 挑样式表条目。
- **`ProjectStyleSheetOverride`**：以样式表为底，再覆盖实例里**已勾选**的字段。由于字段初始都勾着，你没写的字段也会用自己的结构体默认值覆盖；要跟随样式表的字段要逐个取消勾选，每行一个。关闭的位不会因为写 `Style.X` 而打开。

运行时：`SetStyle`、`SetStyleSource`、`SetStyleVariant` 都会立即重新推送——改了来源却不重新解析的样式，要等别的东西碰巧触发推送才会生效。如果你在原地改了 `Style` 结构体，自己调用一次 `ApplyStyle`。注意 `SetStyle` 写的是实例的 `Style`：样式表生效时写内联样式看不到变化，虽然推送跑了，赢的仍然是 `StyleSource` 指定的那一份。

<a id="project-stylesheet"></a>

## 项目样式表

`UDreamUIStyleSheet` 是一个 `UDataAsset`：项目在这里约定控件怎么长。每一族一个默认值加一张命名变体表，这就是一个控件需要知道的全部——哪一族，可选再加一个名字。

1. 在内容浏览器里新建一个数据资产，类选 `DreamUIStyleSheet`。
2. 在 *Project Settings ▸ Plugins ▸ Dream GUI* 的 Assets 分类里，把 **Default Style Sheet** 指向它（`UDreamGUISettings::DefaultStyleSheet`）。
3. 需要使用不同外观的控件填 `StyleVariant`；需要完全自定义的实例切到 `Inline` 或 `ProjectStyleSheetOverride`。

几件值得知道的事：

- **插件不带默认样式表。** 没有样式表的项目是受支持的状态，不是缺东西：结构体自己的 C++ 默认值就是内置主题。
- **`DefaultStyleSheet` 是 `TSoftObjectPtr<UDataAsset>`**，因为核心模块不认识控件库的类型；选择器只列样式表，`UDreamUIStyleSheet::GetProjectSheet()` 负责转换。它第一次被调用时加载；没配置时返回空，调用方把它读作“用内联默认值”，不算错误。
- **解析按名字查找**，和 Slate 的样式集一样；不支持在运行时整套替换主题资产。单个控件仍可通过 `StyleSource` / `StyleVariant` 重新解析并立即重推。
- **拼错的变体名回落到这一族默认值**而不是失败：屏幕上总有可见的东西，绝大多数时候是对的。也正因为如此，拼写错误不会报错，外观不对时先检查 `StyleVariant` 字符串。
- 样式表里的变体本身也是一个样式结构体，勾选位同样默认全开：它勾选的字段覆盖这一族的默认值，取消勾选的字段跟随默认值。要微调某种外观，复制一份字段再改，或用覆盖位逐字段取舍。

`.dui` 预设库和控件样式表是两套东西。插件在 `DreamSource/UI/Presets/` 里有 `Default`、`Ember`、`Signal`、`Paper` 四个库，通过语言样式套到节点上；其中给 `Native.Button`、`Native.ProgressBar` 等控件设置的样式会写 `StyleSource = Inline`，所以无论项目有没有样式表都生效。对比：

| | `.dui` 语言样式 | 控件样式表 |
|---|---|---|
| 声明 | `.dui` 的 `style Name { … }` | `UDreamUIStyleSheet` 数据资产 |
| 套用 | 节点上的 `: Name`（可链式） | 控件的 `StyleSource` / `StyleVariant` |
| 作用范围 | 任意节点属性、组件、槽位行 | 控件 `Style` 结构体的字段 |
| 继承或覆盖 | 样式继承与 `: A : B` | `bOverride_` 位逐字段覆盖 |

<a id="face-state-and-image-brushes"></a>

## 面刷子、状态面与图片刷子

<a id="face-brush"></a>

### 控件面的皮肤：`FDreamUIFaceBrush`

每个控件的面都是一个程序化圆角矩形（`UDreamRectBlock`）。`FDreamUIFaceBrush` 是可选的一层皮：为空时面保持普通矩形；给了图，面在**同一个轮廓里**画这张图——圆角、边框和 selectable 的着色照常工作，因为图是矩形的主体纹理，而不是另一个视觉。控件的面永远不会不再是矩形。

| 字段 | 含义 |
|---|---|
| `Image` | 一张纹理或一个图集精灵。 |
| `Tint` | 乘在图上的颜色（Slate 的 tint）；与样式的状态色是两条独立通道，两者相乘。 |
| `ScaleMode` | `Stretch` / `FitIn` / `Envelop`，对应 UMG 的 Stretch / ScaleToFit / ScaleToFill。 |
| `DrawMode` | `Image` / `Box` / `Border`，Slate 的 DrawAs；后两个是九宫格，只对普通纹理生效，精灵总按 `Image` 绘制。 |
| `Margin` | 九宫格边距，单位是**纹理像素**：文件里 8 像素宽的边，在任何矩形尺寸下都保持 8 像素宽。 |
| `ImageSize` | 图自己的绘制尺寸；零表示不表态，非零时覆盖带尺寸字段的部件（开关的框和勾、单选的框和点、滑块的把手）的样式尺寸。 |

<a id="state-faces"></a>

### 一个面的五种画法：`FDreamUIStateFaces`

样式的颜色只能区分五种状态；普通按钮和按下按钮是**两张不同图**的项目以前只能 fork 控件。`FDreamUIStateFaces` 补上这个缺口，并且不引入第二个状态机：selectable 已经决定控件处于哪个状态，这里只决定那个状态画成什么。

| 字段 | 含义 |
|---|---|
| `Normal`、`Hovered`、`Pressed`、`Disabled`、`Focused` | 每种状态一个面刷子；没有图的状态回落到 `Normal`，`Normal` 也没有图就回落到控件自己那一张刷子。 |
| `bTintForeground` + 五个 `…Foreground` 颜色 | 控件**自己的**前景部件（自己的标签或图标，不碰宿主的内容）在每种状态的颜色；默认关闭。 |
| `bUsePressedPadding` + `PressedPadding` | 按下时内容周围的边距（“按下去”效果）；静止时的边距是控件自己的 `ContentPadding`。 |
| `HoveredSound`、`PressedSound`、`ClickedSound` | 控件出声的三个时刻，作为样式决定。 |

所有字段都可选，所以它默认什么都不改变：空的状态组画出来和以前逐像素相同。它是按钮、开关、下拉框的面和列表行这些样式里的**一个字段**，而不是基结构体——USTRUCT 继承经不住覆盖位的合并。焦点和悬停是两个问题（焦点在指针离开后仍在，手柄上根本没有指针），所以 `Focused` 单独占一格。

<a id="image-brush"></a>

### `Image` 视觉的刷子：`FDreamUIImageBrush`

`FDreamUIImageBrush` 是核心模块 `Image` 视觉（`UDreamImage::Brush`）的刷子，`UUIToggle`、`UUIDropdown` 和 `UDreamSelectableStyle` 也用它。它不是控件的面，能画的方式更多：

| 字段 | 含义 |
|---|---|
| `ResourceObject` | 纹理、材质、`SlateTextureAtlasInterface` 或 `DreamUISpriteData_BaseObject`。 |
| `TintColor` | 颜色。 |
| `DrawAs` | `None`、`Box`、`Border`、`Image`、`Tiled`（按自身尺寸平铺）、`Filled`（只显示一部分，进度条那样）、`RoundedBox`（圆角轮廓）；默认 `Box`。 |
| `ImageSize`、`Margin`、`UVRegion`、`PixelsPerUnitMultiplier` | 尺寸、0 到 1 的边距、UV 区域、像素密度。 |
| `FillAmount`、`FillMethod`、`FillOrigin`、`FillDirectionFlip` | 仅 `Filled`：显示多少、切割形状、从哪端开始、另一个方向。 |
| `CornerRadius`、`CornerSegments` | 仅 `RoundedBox`：每个角的半径（像素，从左上角顺时针），以及每段圆弧的点数（1 到 32，默认 6）；`RectBlock` 的 `CornerRadius` 则按右下、右上、左上、左下顺序。 |

`RoundedBox` 是从几何上切出来的轮廓：角的平滑程度取决于段数，不自带抗锯齿。要精确、与分辨率无关、带边框或渐变的圆角矩形，用 `RectBlock`。

<a id="two-things-beside-them"></a>

## 旁边的两样东西

- **`UDreamSelectableStyle`**：输入层的数据资产，挂在行为（`UUISelectable::Style`）上——一组可复用的状态色、状态刷子、动画时长和声音。selectable 上挂着它时，它压过控件推过来的颜色和声音。
- **`FDreamTextStyle`**：文字的描边、投影和发光，整个库共用一个结构体；`FDreamRichTextStyle` 直接带着它，而不是自己再定义一份。
- **`Template`**：当要换掉的不是颜色而是**整棵树**时，用控件的 `Template` 属性（在 Style 分类里）：给一个里面有正确命名部件的控件蓝图，控件用它的树，行为和样式约定照旧。模板在初始化时只实例化一次；见[控件库](controls.md#how-a-control-assembles)。

<a id="umg-mapping"></a>

## 与 UMG 样式的对应

结构不同，但词汇和外观的归属有明确对照，记录在 `Resources/UMGParity/`（58 张类表、960 个成员：`adopt` 605、`map` 301、`reject` 54）。样式的几个热点映射：

| UMG | DreamGUI |
|---|---|
| 列表的 `EntrySpacing` | `FDreamListStyle::RowSpacing`：条目间距是外观，住在列表的样式里，而不是控件上。 |
| 按钮的 `WidgetStyle` | 控件的 `Style`，经 `StyleSource` 解析。 |
| UMG 的逐状态图片（按钮不同状态用不同图） | `FDreamUIStateFaces` 字段，或 `FDreamSelectableStyle`。 |
| `FSlateBrush` 的 `DrawAs` / 九宫格 | 控件面用 `FDreamUIFaceBrush`（圆角矩形内的皮）；`Image` 视觉用 `FDreamUIImageBrush`（可选绘制方式更多）。 |

`Reject` 的 UMG 样式成员都是结构性的：这里没有 `FSlateBrush` 可以往程序化矩形里画，程序化矩形没有独立材质实例（例如 `Border` 的 `SetBrushFromMaterial`）。文本的描边、投影和发光由 `FDreamTextStyle` 与文本组件自己的字段控制，不在控件样式表里，见[文本排版、字体与富文本](../features/text.md)。

<a id="limitations"></a>

## 限制与失败面

- **项目有样式表时，`.dui` 里的 `Style.X` 默认不生效。** `StyleSource` 默认是 `ProjectStyleSheet`，该模式忽略实例的 `Style`。要内联样式就写 `StyleSource = Inline`；要覆盖个别字段就切 `ProjectStyleSheetOverride` 并取消勾选不覆盖的字段。
- **全部覆盖位默认勾上。** 从 `Inline` 切到 `ProjectStyleSheetOverride` 而不取消任何勾，等于 `Inline`；新建变体也是完整 fork。要跟随样式表，必须逐字段删勾（`Style.bOverride_X = false`）。
- **样式表在构造时按名字解析。** 没有运行时整套换主题；拼错的 `StyleVariant` 静默回落这一族默认值，不报错、不失败。
- **插件不带默认样式表。** `DefaultStyleSheet` 为空是正常状态，结构体默认值就是外观。
- **`SetStyle` 不总是看得见。** 样式表生效时它只写实例 `Style`，赢的还是 `StyleSource`；原地改结构体后要调用 `ApplyStyle`，改来源用 `SetStyleSource` / `SetStyleVariant` / `SetStyle` 会立即重推。
- **`FDreamUIStateFaces` 不是独立状态机。** 它只决定 selectable 的状态怎么画；没有图的状态回落到 `Normal`，再回落到控件自己的刷子。焦点与悬停是分开的。
- **`RoundedBox` 不是 SDF。** 圆角靠几何细分（`CornerSegments` 1–32），没有抗锯齿；要精确圆角、描边、阴影用 `RectBlock`。
- **控件面的皮只能是矩形。** `FDreamUIFaceBrush` 画在程序化圆角矩形内部，不能把面变成任意形状；要任意轮廓用视觉或遮罩。
- **`UDreamNativeWidgetHost` 没有样式**；`Template` 初始化后不能换树。
