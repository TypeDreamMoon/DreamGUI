---
title: ".dui 速查表"
description: "一页可复制的 `.dui` 参考：文件与语句、节点和值、锚点、槽位与组件、样式与 `use`、`props`/`events`、绑定与视图模型、`if`/`for`/`each`、`rows`、`timeline`，以及写回和常见诊断。"
---

本页是 1.1.0 版 `.dui` 的参考附录，供写界面时随手查。它不替代规则说明：完整语义在[用 `.dui` 文本编写界面](dui.md)，布局在[布局容器、锚点与枢轴](layout.md)，绑定在[事件路由、绑定与 ViewModel](bindings.md)，动画在[动画：Tween、Timeline、Motion、视觉状态](../features/animation.md)，诊断在[诊断](../diagnostics/index.md)。

`.dui` 不是 QML、XAML、UMG 或 CSS。类型名、属性名和样式名都要能在符号里查到；不认识的名字是错误，不会被当成空操作。

<a id="file-and-statements"></a>

## 文件与语句

一个 `.dui` 放在项目的 `DreamSource/UI/` 或插件的 `DreamSource/UI/` 下（旧 `DUI/` 仍会读取；两个目录并存时只读新目录，见[管理源目录与旧 DUI 目录](../start/source-directory.md)）。语句在行尾或 `;` 结束，注释用 `// …` 与 `/* … */`，顶层顺序自由。

| 顶层语句 | 作用 |
|---|---|
| `class /Game/UI/WBP_Settings` | 文件所属的控件蓝图；至多一行，也给出本地化命名空间。 |
| `use …` | 引入另一个文件或类；见[样式、资源与 use](#styles-resources-and-use)。 |
| `resources { … }` | 具名常量，写作 `@Accent`。 |
| `props { … }` | 类向宿主公开的值。 |
| `events { … }` | 类发出的事件。 |
| `viewmodels { … }` | 类持有的视图模型。 |
| `style Name { … }` | 一组具名的属性行，可以多个。 |
| `states Group { … }` | 视觉状态组，可以多个；见[视觉状态入口](bindings.md#visual-states)。 |
| `timeline Name { … }` | 文件拥有的动画，可以多个。 |
| 一个节点 | 树的根。 |

编译成蓝图的文件必须恰好有一个根节点；没有根节点或根节点不合法是 `DUI2006`。没有根节点的文件是**库**，只能被 `use`。

```dui
class /Game/UI/WBP_Settings

VerticalBox Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)
    Spacing = 12

    Text Title { Text = "Settings" }
}
```

<a id="nodes-ids-and-values"></a>

## 节点、id 与值

节点写作 `Type Id { … }`；块内可放属性、`@slot`、`@tag`、`+ Component`、子节点、`if` 与 `for`/`each`。不需要内容的节点可以只写 `Type Id`。

```dui
Text Heading : ui.Title {
    Text  = "Settings"
    @fill
}
```

- **id** 是控件显示名，也是编译后的变量名和绑定、动画路径的键。它必须是 C++ 标识符（非 ASCII 字母可用，所以可以是中文），在文件内不区分大小写唯一，不能是关键字。
- 可以链式套样式 `: A : B`；也可以在 id 后用 `(was: OldId)` 声明改名，让旧引用和动画轨道迁到新 id。
- 没被引用的节点可以省掉 id，只要后面跟块或样式子句；解析器生成稳定但不可见的 `<外层>__<类型><序号>`，这类节点不能带 `(was: …)`。
- `@tag` 把用途标签写进 `Tags`（如 `@tag Trim`、`@tag Glow, UI.Accent`）；`Bleed` 标签让节点及其内容免于 `DUI8008` 与 `DUI8009`。运行时用 `Tags`、`HasTag`、`GetWidgetsByTag` 查找。

| 值 | 例子 |
|---|---|
| 数字 | `24`、`0.95`、`-3` |
| 字符串 | `"Settings"`；写在 `FText` 上会本地化，可跟 `@key("…")`、`@note("…")`、`@max(16)`、`@noloc` |
| 颜色 | `#FFF`、`#1E1E1E`、`#1E1E1ECC`；按 **sRGB** 编码 |
| 元组 | `(400, 240)`、`(0, 8, 0, 0)` |
| 词 | `Left`、`Collapsed`、`true`、`None` |
| 资产路径 | `/Game/UI/T_Icon`、`/Script/MyGame.MyWidget` |
| 资源 | `@Accent`、`@ui.Ink` |
| 节点 id | `CheckMark`（写在控件属性上时，指本文件里的节点） |
| 列表 / Map | `[1, 2]`、`{ Hover: #FFCC00 }` |
| Struct | `{ Distance: 12, Angle: 45 }` |

颜色按 sRGB 存储；写到 `FLinearColor` 属性时会先解码，所以 `#808080` 约为 0.22。列表写在不是数组或 Set 的属性上是 `DUI4009`；标志位枚举没有 `|`，组合写成相加的数字。

<a id="anchors-and-transforms"></a>

## 锚点、尺寸与渲染变换

不在面板里的节点由 `AnchorData` 定位；`(0, 0)` 是父节点左下角，**Y 轴向上**。

| 字段 | 默认值 | 含义 |
|---|---|---|
| `AnchorMin` / `AnchorMax` | `(0.5, 0.5)` | 父节点上的两个点，每轴 0 到 1。 |
| `Pivot` | `(0.5, 0.5)` | 节点自身的点；锚点对到枢轴上。 |
| `AnchoredPosition` | `(0, 0)` | 锚点到枢轴的偏移，单位像素。 |
| `SizeDelta` | `(100, 100)` | 锚点重合的轴上是宽高；拉伸的轴上是增量。 |

```dui
// 铺满父节点
AnchorData.AnchorMin = (0, 0)
AnchorData.AnchorMax = (1, 1)
AnchorData.SizeDelta = (0, 0)
```

节点在盒子、网格、`Overlay` 等面板里时，位置和尺寸改由父面板的槽位决定；`CanvasPanel` 的子节点仍按自己的 `AnchorData` 定位。公式与各面板的规则见[布局容器、锚点与枢轴](layout.md#anchors-pivots-and-size)。

`RenderTranslation`、`RenderRotation`、`RenderScale` 只改变绘制，不改布局：

- `RenderTranslation = (X, Y, Z)`：X 是深度（负值近、正值远），Y 向右，Z 向上。
- `RenderRotation = (Pitch, Yaw, Roll)`：单位是度；右边缘朝观察者靠近时 Yaw 为正，左边缘靠近时 Yaw 为负。
- `RenderScale = (X, Y, Z)`：缩放绘制结果。

<a id="slots-and-components"></a>

## 槽位与组件

```dui
Text Label {
    @slot HorizontalAlignment = Fill
    @slot Padding = (0, 4, 0, 4)
}
```

几条槽位行可以合成一个块：`@slot { SizeRule = Fill  Padding = (0, 8, 0, 0) }`。

| 简写 | 等于 |
|---|---|
| `@fill` | `@slot SizeRule = Fill` |
| `@fill 2` | `@slot SizeRule = Fill` 加 `@slot FillWeight = 2` |
| `@slot Size = (120, 48)` | 同时设 `MinDesiredSize` 与 `MaxDesiredSize` |

槽位默认 `Fill`、`SizeRule = Auto`、`FillWeight = 1`。父节点不排布时写槽位行是 `DUI5003`；`@slot Size` 只能用 `=` 赋值，不能绑定。

`+ Class` 给节点挂一个行为、布局容器或自身布局对象，并设置它的属性：

```dui
Widget Confirm {
    + UIButton { TransitionType = None }
    + VerticalBox { Spacing = 10  Padding = (24, 28, 24, 28) }
}
```

一个节点只有一个布局容器；在普通 `Widget` 上写 `+ VerticalBox` 与把节点类型写成 `VerticalBox` 是一回事。

组件用 `slot` 给宿主留内容的位置；`default` 是宿主没指名时的入口，每个文件只能有一个：

```dui
slot Footer
slot Rows default
slot Detail : DetailPanel {
    + VerticalBox { Spacing = 15 }
    @slot SizeRule = Fill
}
```

宿主嵌套内容时，直接写子节点就是填默认槽，写 `slot Name { … }` 就是填具名槽：

```dui
ListPage Page_2 {
    Row Item_0 { Label = "Warped Wire" }
    slot Detail {
        Text Note { Text = "A length of wire bent out of shape." }
    }
}
```

槽的块里只放组件、属性、槽位行与 `@tag`，不放子节点；填充里只能放控件。填一个组件没有声明的槽名是 `DUI5020`。

<a id="styles-resources-and-use"></a>

## 样式、资源与 use

```dui
style Caption {
    FontSize = 14
    Color    = #8C93A6
}

style Warning : Caption {
    Color = #E05A47
}

Text Note : Warning { Text = "Unsaved changes" }
```

样式可以继承，节点可以链式套多个样式；应用顺序是基样式、派生样式，靠后的覆盖靠前的，最后是节点自己的行。样式也能带 `+ Component` 块与 `@slot` 行。本地样式遮住导入的同名样式；未知样式是 `DUI3004`，循环继承是 `DUI3015`。

```dui
resources {
    Color   Accent = #FF6600
    Number  Gap    = 8
    Vector2 Icon   = (24, 24)
    String  Brand  = "Dream"
    Asset   Row    = /Game/UI/WBP_Row
}
```

资源是完整的值，不能拆进元组：`Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` 会得到 `DUI4003`。

| 写法 | 含义 |
|---|---|
| `use "UI/Library.dui"` | 合并一个库的样式、资源与组件别名。 |
| `use "UI/Components/Row.dui" as Row` | 把有根节点的文件取作组件类型，只取它的类。 |
| `use /Game/UI/WBP_Slider as Slider` | 给没有 `.dui` 的类起短名；`as` 必填。 |
| `use "UI/Common.dui" as nier` | 把库放进命名空间：`nier.Label`、`@nier.Ink`、`nier.Row`。 |

项目通常用一个只含 `use` 行的 `Theme.dui` 选预设，其余文件只认这个命名空间：

```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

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

预设的完整名称和切换方式见[界面预设](presets.md)；`.dui` 样式与控件样式表（`StyleSource`、`StyleVariant`）是两件不同的事，见[控件样式与样式表](styles.md#style-source-and-variants)。

<a id="props-and-events"></a>

## props 与 events

```dui
props {
    Text   Label
    Number ValueIndex = 0
    Enum   /Script/MyGame.ERowKind Kind = Cycle
}

events {
    Picked(Number Index)
    Closed
}
```

- `props` 每行是类型、名字和可选的默认值；类型有 `Text`、`String`、`Number`、`Integer`、`Bool`、`Color`、`Vector2`、`Asset`、`Class`，以及带枚举路径的 `Enum`。宿主可赋值，也可用单向 `<-` 绑定；props 没有 setter，不支持 `<->`。
- `events` 每项成为类上的事件分发器。组件在自己的路由上写 `emit`，宿主像路由其他事件一样接它。

```dui
// 组件内部：把按钮点击变成自己的事件
+ UIButton { OnClick -> emit Picked(ValueIndex) }

// 宿主：接住并处理
Row Audio { Picked -> HandleAudioPicked }
```

事件处理函数必须在类上存在且签名匹配（`DUI6004`、`DUI6005`）；`emit` 本文件没有声明的事件是 `DUI6010`。

<a id="bindings-and-viewmodels"></a>

## 绑定与视图模型

| 写法 | 作用 |
|---|---|
| `Text <- GetTitle()` | 属性跟随表达式或成员重新求值。 |
| `Value <-> Volume` | 与 FieldNotify 变量或对象成员双向镜像。 |
| `OnClicked -> HandleConfirm` | 事件路由到处理函数；`+=` 加到其他监听者旁，`=` 是单播事件的唯一监听者。 |
| `Shown <- Count() > 0` | 显隐绑定：`true` 是 `Visible`，`false` 是 `Collapsed`。 |
| `RenderOpacity <- Fade() * 0.8` | 表达式可用 `\|\|`、`&&`、`==`、`!=`、`<`、`<=`、`>`、`>=`、`+`、`-`、`*`、`%`、`!` 和括号；没有 `/`，也没有 `? :`。 |

绑定只能落在控件、视觉或行为的**整个**属性上，不能绑槽位属性，也不能绑结构体里的字段；属性需要有 setter（`DUI5005`），但组件 `props` 例外，只接受 `<-`。依赖全是 FieldNotify 时在变化时更新，否则每帧轮询；带实参的调用（如 `Format(Gold)`）总是轮询。

```dui
viewmodels {
    PlayerVM    Player                   // 宿主传入
    SettingsVM  Settings = new           // 控件自己创建
    InventoryVM Inventory = global       // 按类从 UDreamViewModelSubsystem 共享
    InventoryVM Stash = global "Stash"   // 按类和名字共享
    PartyVM     Party = parent           // 外层用户控件的条目
}
```

视图模型条目是类上的 FieldNotify、Expose on Spawn 变量，绑定写作 `Player.Name`、`Settings.MasterVolume`。视图模型实现 `INotifyFieldValueChanged`（`UDreamViewModel` 或 `UMVVMViewModelBase`）时，绑定只在字段广播变化时更新；否则每帧读取。写一个视图模型用 `DREAM_VM_SET(Member, Value)` 广播变化。来源、失败码与例子见[ViewModel](bindings.md#view-models)。

<a id="control-flow"></a>

## 控制流：if、for、each

```dui
if HasSave() {
    Row Continue { Label = "Continue" }
} else if IsLoading() {
    Native.Throbber Spinner { }
} else {
    Text NoSave { Text = "No save data" }
}
```

每一支里的控件按顺序成为外层节点的子节点，各自带一个 `Shown` 绑定；切换只改可见性，隐藏支是 `Collapsed`，不销毁，状态保留。分支里只能放控件，否则 `DUI2018`。

```dui
for Item in Inventory.Items {
    HorizontalBox {
        Text { Text <- Item.Name }
        Native.Button { OnClicked += Item.Use() }
    }
}
```

| 写法 | 用于 | 行为 |
|---|---|---|
| `for Item in Items` | 短列表 | 把模板按项复制进宿主，不虚拟化；模板留在树里折叠。 |
| `each Items` | 长列表 | 填宿主控件上的列表视图（`+ UIListView`）；单元格随滚动创建和回收。 |

两者都要求循环体恰好是一个控件，循环不能作根，也不能嵌套在另一个循环里；循环体内只允许单跳的 `Item.Member` 绑定与 `Item.Func()` 路由。完整限制见[控制流](dui.md#control-flow)。

<a id="rows"></a>

## rows：把实例写成表

```dui
ListPage Page_0 : PageSize {
    Icon = @IconMap
    rows Row : ListRow (Label, Description) {
        "City Ruins",  "The overgrown remains of a city."
        "Desert Zone", "Sand and wind as far as the eye can see."
        "Factory",     "An abandoned factory." { Kind = Count }
    }
}
```

- 表头是 `rows`、节点类型、可选的 `: Style` 和括号里的列名；每列只写一次。
- 每行按列序给值；值的个数必须与列数一致（`DUI2020`），一行可以写多条并用 `;` 分隔。
- 值是写进去的，不是绑定：一列等于 `=`，永远不是 `<-`。行尾的 `{ … }` 可补属性、`@slot`、`@tag`、`+` 组件和子节点，同名属性会覆盖单元格。
- 行的 id 由第一个值生成（`<父 id>__<类型>_<key>`）；`rows` 只在后面跟类型与列名列表时才是关键字。

<a id="timeline"></a>

## timeline

```dui
timeline Pulse {
    duration = 0.6
    loop     = PingPong

    Icon.RenderScale            : 0.0 = (1, 1, 1), 0.3 = (1.25, 1.25, 1) ease InOutQuad, 0.6 = (1, 1, 1)
    Row/Title.RenderTranslation : 0.0 = (0, -40, 0), 0.2 = (0, 0, 0) ease OutCubic
    @0.3 -> Landed
}

timeline Celebrate external
```

- 每条轨道一行：`节点路径.属性 : 时间 = 值 [ease 缓动名]`；路径用 `/` 分隔，没有路径时驱动动画所在的控件。
- `@时间 -> 事件名` 是事件轨道上的键；`loop` 取 `Once`、`Loop`、`PingPong`；省略 `duration` 时取最后一个关键帧。
- 轨道只能驱动带 `Interp` 标记的属性，例如 `RenderOpacity`、`RenderScale`、`RenderTranslation`。
- 文件拥有的动画每次编译重建；要交给资产里的 Sequencer 编辑，写 `timeline Name external`。

<a id="write-back-and-compile"></a>

## 写回与编译

- `SourceFile` 指向 `.dui` 的类，把文件当作层级唯一的真相：设计器改值、移动、增删节点或改绑定，都会写回对应的行；一次手势一个撤销步，其余内容不变。写不回的编辑会先报 `DUI7004`，不会悄悄改文件。
- 在外部编辑器保存后，已加载的类在收集 0.75 秒后自动重编译；失败时保留上一版树。一次改动超过 8 个文件时不自动编译，会提供 **Rebuild them now**。
- 手动重建用 **Tools ▸ Rebuild DUI** 或 `DreamUICompileWidgets` commandlet；其余入口见[设计器与文本双向编辑](designer.md)。
- 源文件不可读是 `DUI6001`，解析成功但没有树是 `DUI6002`，未落盘的写回重试后仍失败是 `DUI6023`。

<a id="common-diagnostics"></a>

## 常见诊断

诊断按 `File.dui(line,col): error DUIxxxx: …` 打印；首位数字是阶段：1 词法、2 语法、3 语义、4 值、5 建树、6 编译、7 写回、8 布局。完整索引与修复方式在[诊断](../diagnostics/index.md)。

| 看到什么 | 代码 | 先检查 |
|---|---|---|
| 文件没有根节点或根节点不合法 | `DUI2006` | 编译成类的文件恰有一个根；库文件不能编译。 |
| 类型名不认识 | `DUI3003` | 用内置标签、布局容器、`use … as` 别名、`Native.*` 或资产路径。 |
| 样式未知、重复或循环继承 | `DUI3004`、`DUI3005`、`DUI3015` | `style` 名与 `: A : B` 的继承链。 |
| 资源未知、重复或类型不符 | `DUI4007`、`DUI3014`、`DUI4008` | `resources` 条目与 `@名称` 的拼写。 |
| 属性不存在 | `DUI4001` | 点分路径与属性名；消息会给最接近的匹配。 |
| 属性不属于这个节点类型 | `DUI5002` | 属性在控件、视觉、容器、行为上的归属。 |
| 父节点不排布却写了槽位行 | `DUI5003` | 去掉 `@slot`，或改用面板容器。 |
| 属性不能绑定或没有 setter | `DUI5005`、`DUI5008` | 绑定整个有 setter 的属性，不绑槽位或结构体字段。 |
| 处理函数不存在或签名不符 | `DUI6004`、`DUI6005` | 类上的处理函数与事件签名。 |
| 资源放进了元组 | `DUI4003` | 写具体数字，或改用样式上的 `Spacing` / `Padding`。 |
| 设计器写不回这一处编辑 | `DUI7004` | 该编辑没有对应的文本行；直接改 `.dui`。 |
| 布局警告：越界、截断、遮挡、过小 | `DUI8001`–`DUI8010` | 用 `layout` 看提示，在三个分辨率下修；见[布局失败面](layout.md#layout-failures)。 |

<a id="common-pitfalls"></a>

## 容易返工的地方

- 项目存在样式表时，`Style.X = v` 不会生效；先写 `StyleSource = Inline`。预设里给 `Native.Button`、`Native.ProgressBar` 等设置的控件样式已经带了 `StyleSource = Inline`，按原样套用即可。
- 颜色字面量是 sRGB；`FLinearColor` 属性会解码，`#808080` 约为 0.22。
- 屏幕根节点的 1920 × 1080 设计画布同时需要 `AnchorData.SizeDelta = (1920, 1080)` 与 `@slot Size = (1920, 1080)`，背景放在 `ScaleBox` 之外；少了槽尺寸，整屏会被缩放到边缘之外。可以直接复制[构建块](building-blocks.md)里的屏幕根节点。
- 有意溢出面板或覆盖在文字上的装饰用 `@tag Bleed` 声明，否则会报 `DUI8008` 或 `DUI8009`。
- 能编译不等于完成：在 `1280x720`、`1920x1080`、`2560x1440` 下执行 `layout`，修掉每一个 `DUI8xxx`。
