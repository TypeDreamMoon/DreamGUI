---
title: "DreamUI 控件库"
description: "本页介绍 DreamGUIControls 的两层结构：代码构建的 `Dream*` 控件与可挂在任意控件上的 `UI*` 行为，按控件族列出 `.dui` 标签、组装顺序、UMG 命名约定与限制。"
---

`DreamGUIControls` 模块位于输入系统之上（L3），提供两层东西：

- **`Dream*` 控件**：按钮、开关、滑块、列表、对话框……每一个都是 `UDreamUserWidget` 的子类，**层级由代码构建**，不是从资产实例化的。
- **`UI*` 行为**：`UUIButton`、`UUIToggle`、`UUISlider` 这类组件。把行为挂到一个普通控件上，它就获得相应的交互；`Dream*` 控件就是由这些行为组装成的。

C++ 里使用这些类型时，在 `Build.cs` 的依赖模块里加入 `DreamGUIControls`；使用资产不需要额外步骤。控件的外观结构体集中定义在 `DreamControlStyles.h`，见[控件样式与样式表](styles.md)。

<a id="control-families"></a>

## 控件族

`.dui` 标签列是节点类型；类名链接到反射生成的参考页。每个控件的基类都是抽象的 [`UDreamUIControl`](../Reference/DreamUIControl.md)，它自己没有标签。

<a id="buttons-and-choices"></a>

### 按钮与选择

| 控件 | `.dui` 标签 | 是什么 |
|---|---|---|
| [`UDreamButton`](../Reference/DreamButton.md) | `Native.Button` | 一个面，面上有一个洞。**它自己不绘制文字**：显示什么取决于宿主嵌进洞里的内容。 |
| [`UDreamToggle`](../Reference/DreamToggle.md) | `Native.Toggle` | 复选框：一个框和一个勾。`CheckedState` 有 UMG 的第三个值，`bIsOn` 是它的布尔写法。 |
| [`UDreamRadioButton`](../Reference/DreamRadioButton.md) | `Native.RadioButton` | 开关的结构，单选的行为。 |
| [`UDreamInputKeySelector`](../Reference/DreamInputKeySelector.md) | `Native.InputKeySelector` | 一个标签为绑定按键的按钮，点击后监听下一个按键。 |

<a id="values-and-progress"></a>

### 数值与进度

| 控件 | `.dui` 标签 | 是什么 |
|---|---|---|
| [`UDreamSlider`](../Reference/DreamSlider.md) | `Native.Slider` | 一条轨道、一个填充和一个把手；横向或纵向是属性 `Direction`，不是两个资产。 |
| [`UDreamSpinBox`](../Reference/DreamSpinBox.md) | `Native.SpinBox` | `[-] 值 [+]`，一行三段：一个数值、一个范围、一个步长。 |
| [`UDreamProgressBar`](../Reference/DreamProgressBar.md) | `Native.ProgressBar` | 一条轨道和一个填充，没有行为。 |
| [`UDreamThrobber`](../Reference/DreamThrobber.md) | `Native.Throbber` | N 个片段脉动，只表达“有事在发生”。UMG 的 `Throbber` 和 `CircularThrobber` 在这里是一个类、调色板里的两行。 |

<a id="text"></a>

### 文本

| 控件 | `.dui` 标签 | 是什么 |
|---|---|---|
| [`UDreamTextInput`](../Reference/DreamTextInput.md) | `Native.TextInput` | 带框的文本字段；`bMultiLine = true` 是多行版本（默认 false）。对应 UMG 的 `EditableTextBox` / `MultiLineEditableTextBox`。 |
| [`UDreamEditableText`](../Reference/DreamEditableText.md) | `Native.EditableText` | 不带框的输入框，对应 UMG 的 `EditableText`。 |
| [`UDreamMultiLineEditableText`](../Reference/DreamMultiLineEditableText.md) | `Native.MultiLineEditableText` | 不带框、跨多行的输入框。 |
| [`UDreamRichTextBlock`](../Reference/DreamRichTextBlock.md) | `Native.RichText` | 读取标记的一段文字，构建在 `UDreamText::bRichText` 之上。 |

文本输入的光标、选区、IME 与虚拟键盘由 `UUITextInput` 行为负责；字符要正确到达文本框，项目还必须接入键盘字符路由，见[配置键盘字符输入与输入模式](../start/keyboard-input.md)。

<a id="lists-and-scrolling"></a>

### 列表与滚动

| 控件 | `.dui` 标签 | 是什么 |
|---|---|---|
| [`UDreamListView`](../Reference/DreamListView.md) | `Native.List` | 在滚动视口中从数据源构建的行；比 UMG 的 `ListView` 小，不需要实现条目 widget 协议。 |
| [`UDreamTileView`](../Reference/DreamTileView.md) | `Native.TileView` | 行既横向又纵向排列的列表。 |
| [`UDreamTreeView`](../Reference/DreamTreeView.md) | `Native.TreeView` | 行带缩进和展开箭头的列表。 |
| [`UDreamScrollBox`](../Reference/DreamScrollBox.md) | `Native.ScrollBox` | 一个面、一个裁剪视口、其中滑动的内容栈，以及一个滚动条。 |
| [`UDreamScrollBar`](../Reference/DreamScrollBar.md) | `Native.ScrollBar` | 一条轨道和一个把手；横竖是同一个控件。 |

三种列表都派生自 [`UDreamListViewBase`](../Reference/DreamListViewBase.md)，它持有视口、滚动条、行模板、行池和选中逻辑。列表细节见[列表、滚动与多选](#lists-scrolling-and-selection)。

<a id="containers-popups-and-navigation"></a>

### 容器、弹层与导航

| 控件 | `.dui` 标签 | 是什么 |
|---|---|---|
| [`UDreamBorder`](../Reference/DreamBorder.md) | `Native.Border` | 一个面、一圈内边距，以及一个放东西的洞。注意它和布局容器 `Border` 不是同一个类。 |
| [`UDreamExpandableArea`](../Reference/DreamExpandableArea.md) | `Native.ExpandableArea` | 一个可点击的标题和它收起的内容。 |
| [`UDreamTabView`](../Reference/DreamTabView.md) | `Native.TabView` | 一排标签页，加一个页面切换器。 |
| [`UDreamDialog`](../Reference/DreamDialog.md) | `Native.Dialog` | 遮罩、居中面板、标题、消息和一排按钮。通过 `UDreamUIModalSubsystem::ShowModal` 打开，遮罩、输入拦截和焦点由子系统负责。 |
| [`UDreamMenuAnchor`](../Reference/DreamMenuAnchor.md) | `Native.MenuAnchor` | 菜单从哪里弹出，以及谁负责收起它。菜单是每个玩家一层弹出层上的弹层。 |
| [`UDreamDropdown`](../Reference/DreamDropdown.md) | `Native.Dropdown` | 一个带标题的面，加一个弹出的列表。 |
| [`UDreamRingMenu`](../Reference/DreamRingMenu.md) | `Native.RingMenu` | 围着中心的扇区，按方向选择。 |

<a id="interop"></a>

### 互操作

| 控件 | `.dui` 标签 | 是什么 |
|---|---|---|
| [`UDreamNativeWidgetHost`](../Reference/DreamNativeWidgetHost.md) | `Native.NativeWidgetHost` | DreamGUI 层级里的一个洞，由一个 UMG 控件填上；细节见[在 DreamGUI 中嵌入 UMG](../features/umg-interop.md)。 |

<a id="using-controls"></a>

## 在 `.dui` 里使用控件

控件节点用**注册表标签**作为类型：`Scope.Name`，插件自己的控件都在 `Native` 下。标签不是语言内建的：一个类在自己的 `.cpp` 里用一行把自己登记到注册表：

```cpp
DECLARE_DREAM_GUI_WIDGET("Native", "Toggle", UDreamToggle)
```

项目插件可以用同一个宏声明自己的作用域（例如 `Game.HealthBar`）；编译器、符号导出、“未知标签”诊断和写回都从同一张表读取。节点类型查不到是 `DUI3003`。对于没有注册标签的类，可以写完整类路径（`/Script/DreamGUIControls.DreamDialog`），但设计器写回总是写标签：类路径带着模块名，类换模块后那个文件就读不回来了。

一个短例子：

```dui
class /Game/UI/WBP_AudioSettings

events {
    MuteToggled()
    VolumeMoved()
}

VerticalBox Root {
    Spacing = 12
    Padding = (48, 32, 48, 32)

    HorizontalBox {
        Spacing = 8
        Native.Toggle Mute {
            @slot MinDesiredSize = (28, 28)
            OnToggleChanged -> emit MuteToggled()
        }
        Text { Text = "Mute" }
    }
    Native.Slider Volume {
        MinValue = 0
        MaxValue = 1
        Value = 0.8
        OnValueChanged -> emit VolumeMoved()
    }
    Native.Button Apply {
        Text { Text = "Apply" }
        OnClicked -> HandleApply
    }
}
```

要点：

- 节点的行设置**控件**的属性（例如 `MinValue`、`Value` 是 `UDreamSlider` 的）；样式结构体用点路径写：`Style.TickChecked = #FF3355`。
- **嵌套内容进入控件的默认洞。** `Native.Button` 里的 `Text { }` 就是按钮的标签，因为按钮自己不画字。开关没有洞；它旁边的文字是你自己的布局，所以上例把它和 `Text` 放进同一个 `HorizontalBox`。
- 事件用路由接。`OnClicked -> HandleApply` 要求用户控件类上有这个函数（没有是 `DUI6004`）；`OnClicked -> emit Name()` 触发类自己声明的事件。参数是由该类求值的绑定表达式，不带控件事件自带的参数。
- 按钮装不下文字样式：`FDreamButtonStyle` 没有 `LabelColor` 或 `FontSize`。需要控件自己负责文字的地方由那个控件自己的样式提供，例如 `FDreamDialogStyle::ButtonLabelColor`。

<a id="how-a-control-assembles"></a>

## 一个控件怎样搭起来

`UDreamUIControl` 在 `NativeOnInitialized` 里按固定顺序跑四步，子类只通过钩子说明“我是什么”：

1. **树**：有 `Template` 就实例化它的树（`RealizeTemplate`），否则由代码搭建（`RealizeBuiltIn`）。
2. **部件**：按名字在树里找部件（`BindParts`），名单来自 `CollectParts` 这一处声明。
3. **行为**：在找到的部件上挂行为（`WireParts`）；用“缺了就加”的方式获取组件，所以模板树上作者没挂的 `UUIButton` 也会被补上。
4. **外观**：解析样式并推到部件上（`ApplyStyle`）；之后任何属性变化都会再推一次。

把树和部件分开，是 `Template` 能成立的原因。它相当于 WPF 的 ControlTemplate：控件保留行为、状态机和样式约定，模板决定长什么样、有哪些节点。部件按显示名匹配，所以模板就是一个“里面有名为 `Face` 和 `Label` 的部件”的控件蓝图，不需要继承什么或实现什么接口。模板缺少必需部件时会按名字报一次；`GetUnboundRequiredParts` 返回所有没找到的必需部件，空数组才是健康的。Blueprint 子类想碰部件要等 **On Control Ready**（`OnControlReady`），不是 On Initialized：后者在四步之前触发，部件还不存在。`FindPart` 按显示名在控件自己的内容里找部件。

`Template` 在初始化时只实例化一次，已经持有部件的控件不能再换另一棵树（除非丢掉接在旧树上的所有行为和绑定），所以它属于只在构造时生效的旋钮。

<a id="ui-behaviours"></a>

## `UI*` 行为

行为是挂在控件上的 `UDreamUIBehaviour` 组件，在 `.dui` 里写成 `+ ClassName { }` 块。控件由它们拼成，你也可以直接用它们让一个自己画的控件获得交互，例如 `+ UIButton { TransitionType = None }`。

| 行为 | 模块 | 做什么 |
|---|---|---|
| `UUISelectable` | `DreamGUIInput` | 所有可交互行为的基类：普通、悬停、按下、禁用、聚焦五种状态及其过渡，导航和声音。 |
| `UUIButton` | `DreamGUIControls` | 点击。 |
| `UUIToggle`、`UUIToggleGroup` | `DreamGUIControls` | 开关；一组开关互斥。 |
| `UUISlider`、`UUIScrollbar` | `DreamGUIControls` | 拖动取值。 |
| `UUIScrollView`、`UUIScrollViewWithScrollbar`、`UUIRecyclableScrollView` | `DreamGUIControls` | 滚动视图；带滚动条的；回收复用格子的。 |
| `UUIListView`、`UUITileView`、`UUITreeView`、`UUIListEntry` | `DreamGUIControls` | 回收式列表，以及每一行身上的条目行为。 |
| `UUIDropdown` | `DreamGUIControls` | 下拉框。 |
| `UUITextInput` | `DreamGUIControls` | 文本编辑：光标、选区、IME、虚拟键盘。 |
| `UUITextHyperlink` | `DreamGUIControls` | 文字里的超链接。 |
| `UUIProgressBar` | `DreamGUIControls` | 进度条。 |

`UUISelectable` 放在输入层而不是控件层，因为导航和焦点需要它；控件层的行为都派生自它或 `UDreamUIBehaviour`。设计器的调色板把这些行为放在 **Legacy** 分类里，正常情况下应该用对应的控件。

<a id="umg-naming-parity"></a>

## UMG 命名约定与差异

DreamGUI 和 UMG 的结构不同（锚点加枢轴、控件是 `UObject`、盒子优先），但词汇刻意保持一致：`ScrollWidgetIntoView` 接受目标位置和边距，滚动框有 `bFrontPadScrolling` 和 `WheelScrollMultiplier`，数值框有 `MinSliderValue` 和 `ClearMaxValue`，槽有 `Nudge` 和 `bForceNewLine`，每个控件都有 `SetIsEnabled`、`SetRenderShear` 和 `FlowDirectionPreference`。细节面板能拧的旋钮，蓝图在运行时也能拧。

名字保不住的地方写在 `Resources/UMGParity/` 里，每个 UMG 类一张 JSON 表：共 58 张，覆盖 960 个面向蓝图的成员——`adopt` 605（同名同义）、`map` 301（换了名字或在另一个类型上）、`reject` 54（刻意没有，附理由）。`reject` 的理由都是结构性的：这里没有即时模式的绘制上下文可往里画，程序化矩形没有自己的材质实例。测试套件 `DreamGUI.UMGParity.*` 从两个方向对照 UMG 反射，并检查 `_BlueprintWritableExceptions.json` 里记录的例外。

常见对应：

| UMG | DreamGUI |
|---|---|
| `UCheckBox` | `UDreamToggle` |
| `UComboBoxString` | `UDreamDropdown` |
| `UEditableTextBox`、`UMultiLineEditableTextBox` | `UDreamTextInput` |
| `UCircularThrobber`、`UThrobber` | `UDreamThrobber` |
| `UListView`、`UListViewBase` | `UDreamListView` |
| 每一种 `…Slot` | `UDreamPanelSlot` |
| `UPanelWidget` | `UDreamPanelLayoutBase` |
| `UWidget` | `UDreamWidget` |
| `UWidgetBlueprintLibrary` | `UDreamUIWidgetLibrary` |
| `UWidgetLayoutLibrary` | `UDreamUILayoutLibrary` |
| `USlateBlueprintLibrary` | `UDreamUIWidgetGeometryLibrary` |
| `UCanvasPanel`、`UVerticalBox` 及其他面板 | 同名的 `UDreamLayoutContainer…` |

两条需要提前知道的差别：

- **新旋钮的默认值保留控件原本的行为，不跟随 UMG 的默认值。** 例如滚动框的 `ScrollWhenFocusChanges` 在这里默认是 `AnimatedScroll`，UMG 是 `NoScroll`：这里的导航一直会把目标滚进视野，改成 `NoScroll` 会让手柄驱动的列表不再跟随焦点。对照表会逐条记录这种差别。
- **外观在样式结构体，行为在控件上。** 有些 UMG 属性因此下沉一层：列表的 `EntrySpacing` 是 `FDreamListStyle::RowSpacing`，按钮的 `WidgetStyle` 是 `Style`（经 `StyleSource` 解析）。见[控件样式与样式表](styles.md)。

插件的 `Docs/Reference/` 由 `DreamGUIReferenceDocs` commandlet 从反射打印，每个类一页，末尾附 UMG 对照；本站的[参考](../Reference/index.md)就是这些页面。

<a id="lists-scrolling-and-selection"></a>

## 列表、滚动与多选

虚拟化列表在绑定项仍位于同一显示槽位时复用它。滚动后订阅 `OnItemScrolledIntoView` 可以拿到接下来进入视图的项；要检查已在屏幕上的行，用该项在数据源里的索引调用 `GetRowWidget`。源数据刷新可能改变现有索引处的对象。

对于固定尺寸的单元格，单个滚动步骤跨过超过一整个行池时，`UUIRecyclableScrollView` 及其列表、磁贴子类默认跳过中间的绑定赋值（`DreamGUI.Scroll.SkipUnseenLines` 默认 1）：请在 `SetCell` 里绑定显示目标单元格需要的数据。如果数据源需要每个中间项的回调，设 `DreamGUI.Scroll.SkipUnseenLines 0`；循环视图仍逐行遍历。跳转到网格索引时，用列做水平滚动、用行做垂直滚动。

行**拖动**和行**选择**是两套开关：

- `bAllowDragging`（默认 false）与 `bAllowDragDrop`（默认 false）是有意分开的；要拿起列表行，还要把 `FingerDrag` 从默认的 `ScrollList` 改为 `PickUpRow`，否则手指在行上拖动只是滚动列表。
- 多选列表、平铺和树里，1.1.0 起：鼠标普通点击选单行，Ctrl/Cmd 切换单行，Shift 选范围；手指在 Multi 模式下只会加选（手指没有 Ctrl 或 Shift 语义，也不清空其他已选项）。
- 滚动框的测量与内容范围更新见[文本与滚动框的测量边界](layout.md#text-and-scroll-measurement)。

`UDreamScrollBox` 自带视口、滚动条和内容栈；列表视图自带滚动视口，所以通常不需要再套一层。

<a id="action-bar"></a>

## 动作提示栏

`UDreamUIActionBar` 是屏幕底部那排“A：确认　B：返回”。它**读取动作路由器**，而不是由别人告诉它显示什么，所以不会和按键的真实作用脱节。

| 属性 | 含义 |
|---|---|
| `EntryClass` | 每条提示实例化一次的控件类，作为提示栏的子节点；为空时不显示任何条目。 |
| `UserIndex` | 谁的提示；`-1`（默认）表示拥有这个控件的玩家。 |
| `MaxEntries` | 最多几条（默认 8）。 |

它只在答案变化时重建：绑定增删、玩家切换设备、换了另一种手柄（图标按手柄型号区分）。屏幕自己的动作之后，如果玩家有一个能由肩键切换的标签页视图，还会追加“上一页 / 下一页”两条提示，按键取自项目设置的 `PreviousTabKeys` 和 `NextTabKeys`。`GetPrompts` 返回上次重建放上去的提示列表，不需要条目控件也能读。

每条提示的根上挂 `UDreamUIActionBarEntry`，指向 `LabelText`、`IconImage`（当前设备没有图标时隐藏）和 `KeyText`（没有图标时显示按键名）。更复杂的画法覆盖蓝图事件 `OnBindingChanged`；长按动作的进度通过 `OnHoldProgressChanged` 推送。

<a id="umg-interop"></a>

## UMG 互操作

`Native.NativeWidgetHost`（`UDreamNativeWidgetHost`）是 DreamGUI 层级里的洞，由一个 UMG 控件填上。它基于两个组件：`UDreamUMGWidget`（`.dui` 里的视觉标签 `UMGWidget`）把 `UUserWidget` 渲染到渲染目标，再当作 DreamGUI 几何体绘制；`UDreamUMGWidgetInteraction` 把指针事件转发进去。

| 属性 | 含义 |
|---|---|
| `WidgetClass` | 要实例化并绘制的 UMG 控件类；为空就是一个空洞。 |
| `ResolutionScale` | 一个本地单位对应多少渲染目标像素，默认 1（像素对像素）。 |
| `BackgroundColor` | 被托管控件没画到的地方透出什么，默认透明。 |

这**不是**混合两套布局的办法：被托管的 UMG 控件按这个控件的尺寸画进一张纹理，对周围一无所知，既推不动 DreamGUI 的布局，DreamGUI 也进不去它里面。它还需要一个世界：无头测试或设计器里不建世界的部分，节点存在、有尺寸、有位置，只是什么都不画。交互方面，表面上的每个 DreamGUI 指针分别转发：鼠标作为 Slate 光标，每根手指作为一个触点；多个 `UDreamUMGWidgetInteraction` 可以共用一个 `VirtualUserIndex`，同一时刻只有一个能占用那个模拟光标，由每个世界一个的管理器仲裁。完整说明见[在 DreamGUI 中嵌入 UMG](../features/umg-interop.md)。

<a id="behaviour-changes-in-1-1-0"></a>

## 1.1.0 的控件行为变化

1.1.0 调整了几处默认行为；新项目直接按新行为工作，旧项目需要检查的地方在[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)里有对应说明：

- **文本默认不再接收指针命中。** 新建的 `UDreamText` 把 `bRaycastTarget` 设为 false（旧资产在反序列化时保持 true）。要在 `.dui` 里让一段标签自己处理按下，显式写 `bRaycastTarget = true`。
- **菜单和下拉的外部点击会穿透到下方控件。** 项目设置 `bMenusConsumeOutsideClick` 默认 false：菜单关闭后那次按下继续生效；设为 true 则只关闭菜单并吞掉这次按下。`UUIDropdown` 还有自己的 `bUseInteractionBlock`。
- **多选与拖动。** 见上一节：鼠标点击选单行、Ctrl/Cmd 切换、Shift 连选；手指拖动默认滚列表；触摸滑块轨道需要拖动一段后才改值。
- **禁用的控件把按下传给父级。** 禁用控件不再吞掉按下事件。
- **数值框箭头步进；链接可以成为焦点停靠点。**
- **触摸不显示 tooltip。** 手指按下会关闭已显示的气泡，但点按、按住和拖到控件上都不会触发新的气泡。
- **列表跳过不可见行的回调。** `DreamGUI.Scroll.SkipUnseenLines` 默认 1；需要逐行回调时设 0。

这些变化连同性能与编辑器调整记录在[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)。

<a id="limitations"></a>

## 限制与失败面

- **控件树不能在编辑器里展开编辑。** 层级由 `UDreamUIControl` 的代码或 `Template` 决定；能改的是控件的属性、行为、`Style` 和 `Template`。要改外观，用样式结构体或换一个有正确命名部件的 `Template`。
- **按钮不绘制文字。** 需要标签就嵌入内容；`FDreamButtonStyle` 没有文字样式。对话框这类自己管理文字的控件由自己的样式提供标签颜色。
- **开关的尺寸口径有文档与源码的差异。** 文档称 `Native.Toggle` 默认只有 14 × 19 px，而 `FDreamToggleStyle` 的源码默认是 `BoxSize = (26, 26)`、`TickSize = (14, 14)`；没有在编辑器里测量，以项目实际显示为准。无论按哪个值，它都小于合适的触摸目标，给 `@slot MinDesiredSize`（例如 `(28, 28)`）更稳妥；布局检查会把小于 24 × 24 px 的可按下控件报为 `DUI8003`。
- **不是 100% 的 UMG。** 54 个 UMG 成员被明确 `reject`（如 `Border` 的 `SetBrushFromMaterial`），原因是结构性的，不是遗漏；`Dream*` 控件不继承 UMG 的槽类、动画或样式类型。
- **`Content/Controls` 里的旧预设仍在。** `BP_Button`、`BP_Toggle`、`BP_Dropdown` 等旧资产保留是为了让建在它们上的界面还能读懂；`BP_Button` 曾长期缺少 `UIButton` 而点击无反应，新界面请使用 `Dream*` 控件或直接挂 `UI*` 行为。代码构建的控件不存在这种半成品状态。
- **面板不裁剪内容。** 放进固定高度 `VerticalBox` 的 `ExpandableArea` 或增长的列表会画出边界；需要滚动或裁剪请用 `ScrollBox` / `Clipping`。
- **列表的触摸与多选语义有限。** 手指在 Multi 下只能加选，不能清空其他项，也没有范围选择；想拿起行必须把 `FingerDrag` 设为 `PickUpRow`，并且打开拖放开关。
- **UMG 宿主只是画一张纹理。** 无 world 时不绘制，托管控件不参与 DreamGUI 布局；一个 `VirtualUserIndex` 同时只能有一个交互组件占用。
- **虚线/材质等外观细节**（图片刷子、九宫格、状态面）属于样式，见[控件样式与样式表](styles.md)。

<a id="samples"></a>

## 示例

插件自带一个最小可运行屏幕：`Content/Samples/HelloDreamGUI.dui`，复制到项目源文件夹后修改，用法见[创建第一个文本控件蓝图](../start/first-widget.md)。

`DreamGUISamples` 模块（L4，位于控件之上）提供两块展示屏幕背后的原生基类：

| 类 | 用途 |
|---|---|
| `UDreamUIShowcasePanel` | 展示屏幕的基类：`.dui` 绑定的 `bMuted`、`IsMuted()`、`GetFade()`，以及 `each` 使用的 `Tracks`、`GetHistory()`。 |
| `UDreamUIControlsGalleryPanel` | 控件画廊的基类：每类输入控件一个处理函数，每次交互向事件日志追加一行。 |
| `UDreamUIShowcaseDialog` | 展示屏幕的对话框按钮打开的 `Native.Dialog` 子类。 |
| `UDreamUIShowcaseTrack` | `each` 迭代的数据行。 |

示例屏幕的 `.dui` 和控件蓝图属于使用插件的项目，不随插件发布；`DreamGUISamples` 只提供它们背后的 C++。
