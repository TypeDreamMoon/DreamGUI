---
title: "用 `.dui` 文本编写界面"
description: "本页说明怎样把控件树的源码写成 `.dui`：文件结构与节点写法、值与类型、样式与 `use`、组件、控制流、`rows`、时间线，以及绑定和写回的入口。"
---

`.dui` 是 DreamGUI 控件蓝图的源码。一个文件用文本写出一个类的内容：节点树、属性、`props`、`events`、`viewmodels`、`style`、`states` 和 `timeline`。把类默认值里的 `SourceFile` 指向它并编译，类就得到这棵树；设计器编辑的也是同一个文件。它是源码，不是资产，不放在 `Content/` 下。

本页是语言的入口。更大的话题在各自的页面里展开：文件怎样写回和重新编译见[设计器与文本双向编辑](designer.md)，锚点、面板与测量见[布局容器、锚点与枢轴](layout.md)，`Native.*` 控件与行为见[控件库](controls.md)，控件的样式结构体见[控件样式与样式表](styles.md)，事件、属性绑定和视图模型见[事件路由、绑定与 ViewModel](bindings.md)，动画见[动画：Tween、Timeline、Motion、视觉状态](../features/animation.md)。

<a id="file-and-structure"></a>

## 文件的位置与结构

一个 `.dui` 放在项目的源文件夹里（默认 `DreamSource/UI/`）或已启用插件的源文件夹里（`<Plugin>/DreamSource/UI/`）；旧项目里的 `DUI/` 仍会被读取。两个目录同时存在时只读新目录。目录和路径解析的完整规则见[管理源目录与旧 DUI 目录](../start/source-directory.md)。

指向另一个 `.dui` 的路径有三种写法：

| 写法 | 含义 |
|---|---|
| `UI/Settings.dui` | 相对源根：先找项目的源根，再找各启用插件的源根，取第一个存在的。 |
| `Plugin.MyPlugin:UI/Settings.dui` | 该插件的源文件夹。 |
| `D:/Work/Proj/DreamSource/UI/Settings.dui` | 绝对路径，按原样使用。 |

文件是一串语句，语句在行尾或 `;` 处结束；注释用 `// …` 和 `/* … */`。顶层可以出现：

| 语句 | 用途 |
|---|---|
| `class /Game/UI/WBP_Settings` | 这个文件所属的控件蓝图。至多一行。 |
| `use …` | 引入另一个文件或类；可以多行，写法见下文。 |
| `resources { … }` | 具名常量；可以写多个块累积。 |
| `props { … }` | 这个类向宿主公开的值。 |
| `events { … }` | 这个类发出的事件。 |
| `viewmodels { … }` | 这个类持有的视图模型。 |
| `style Name { … }` | 一组具名的属性行，可以声明多个。 |
| `states Group { … }` | 一组视觉状态，可以声明多个。 |
| `timeline Name { … }` | 一个由文件拥有的动画；可以声明多个。 |
| 一个节点 | 树的根节点。 |

语句的顺序是自由的：样式可以写在用到它的节点下面。编译成类的文件必须恰有一个根节点，没有根节点时报 `DUI2006`。没有根节点的文件是**库**：它只能被 `use`，不能被编译。

`class` 行做两件事：说明文件用于哪个蓝图，并给出文件里所有本地化字符串的命名空间；编译进另一个蓝图只会警告 `DUI6003`。没有 `class` 行时，命名空间是文件在源文件夹下的路径（`UI/Settings.dui`），这样换机器也不变。

一份最小的文件：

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

`VerticalBox` 是布局容器节点，`Text` 是视觉节点；`Root` 锚定到父级四角，所以它会铺满自己被放进的空间。

<a id="nodes-ids-and-types"></a>

## 节点、id 与类型

一个节点写作 `Type Id { … }`。块里可以任意顺序放属性、`@slot` 行、`@tag` 行、`+ Component` 块、子节点，以及 `if` 和 `for` / `each`；不需要表达内容的节点可以只写 `Type Id`。

**id** 是节点的名字：它是控件的显示名，是编译后的蓝图变量，也是绑定与动画路径使用的键。

- 必须是 C++ 标识符：字母、数字和 `_`，不以数字开头（`DUI3002`）。ASCII 以外的字符算字母，所以 id 可以是中文。
- 在一个文件里唯一，比较时不区分大小写（`DUI3001`）；它变成的变量是 `FName`，而 `FName` 忽略大小写。
- 不能是关键字：`class`、`style`、`resources`、`slot`、`for`、`each`、`in`、`was`、`use`、`timeline`、`external`、`ease`。
- id 后面可以跟 `: StyleName`（可以写多个，`: A : B`）或 `(was: OldId)`。`(was: OldId)` 让下一次编译把指向旧 id 的蓝图引用、绑定和动画轨道迁到新 id；至少成功编译一次后再删它。再次改名时保留第一个旧 id；`DUI3010` 到 `DUI3013` 是改名可能被拒绝的几种情况。

没有谁按名字引用的节点可以省掉 id，只要类型后面跟着块或样式子句。解析器按 `<外层 id>__<类型><序号>` 生成 id：例如 `Root__Overlay0__Text1`。同样的文本总得到同样的 id，但在这个无名节点前面插入一个同类型的无名兄弟会让后面的节点重新编号。无名节点仍然有自己的隐藏变量，用来在运行时找到绑定所在的控件，但蓝图图表看不到它；它也不能带 `(was: …)`（`DUI2004`）。只有类型、既没有 id 也没有块或样式的一行同样是 `DUI2004`。

<a id="tags"></a>

### `@tag`：按用途给控件起名字

标签让代码按“它是什么”而不是按 id 找控件。一行 `@tag` 可以给一个或多个名字：

```dui
Image TrimLeft {
    @tag Trim
    @tag Glow, UI.Accent
}
```

- 名字是标识符，保留大小写；`.` 可以连接标识符（`UI.Accent`），ASCII 以外的字符算字母。名字之间用逗号分隔。`tag` 只有在紧跟 `@` 且小写时才是关键字。
- 可以写在任意控件节点上，包括 `slot` 声明块、`rows` 的行块，以及 `for` / `each` 重复出来的控件（每份副本都带这些标签）。不能写在 `style` 或循环体里直接裸写（`DUI2024`）；`if` 分支里只能放控件，所以标签应写在控件上（`DUI2018`）。
- 空标签、数字或字符串作标签、名字之间漏逗号等格式错误是 `DUI2024`。同一个名字写两次仍算一个标签。
- 标签落在每个控件都有的 `Tags`（`TArray<FName>`）里；同一节点上的 `Tags = [Trim, Glow]` 会与 `@tag` 叠加。
- `Bleed` 标签会被布局检查读取：标记它的节点及其内容免于 `DUI8008` 和 `DUI8009`（[布局诊断](layout.md#layout-failures)）。

运行期用 `Tags`、`HasTag(FName)`、`AddTag`、`RemoveTag`；用户控件用 `GetWidgetsByTag` 找自身内容里的控件，C++ 用 `ForEachWidgetWithTag`。它先父后子、同级按顺序搜索，不进入嵌套组件自身的内容；在控件初始化前以及 `None` 上为空。库本身不读取 `Tags`。

<a id="node-type-resolution"></a>

### 节点类型按什么顺序解析

1. **内置标签**：`Widget`（没有视觉的矩形容器），以及视觉标签 `Text`、`Image`、`RectBlock`、`Sprite`、`Texture`、`Ring`、`Polygon`、`PolygonLine`、`Shape`、`Line2DRaw`、`Line2DChildren`、`Empty`、`StaticMesh`、`BackgroundBlur`、`BackgroundPixelate`、`PixelSort`、`PostProcessRenderElement`、`PostProcessRenderElementText`、`CanvasRenderTargetPreviewer`、`UMGWidget`。插件可以用 `DECLARE_DREAM_GUI_VISUAL` 增加视觉标签。
2. **布局容器**：`VerticalBox`、`HorizontalBox`、`StackBox`、`Overlay`、`CanvasPanel`、`GridPanel`、`UniformGridPanel`、`WrapBox`、`SizeBox`、`ScaleBox`、`SafeZone`、`ScrollBox`、`WidgetSwitcher`、`Border`、`MenuAnchor`。这样的节点是挂着该容器的普通控件，它自己的行既能设容器属性也能设控件属性；同名属性归控件。容器类型的节点不能再写第二个容器（`DUI5022`）。
3. **组件别名**：由 `use … as` 给出的名字。
4. **`@Name`**：某个 `resources` 里的 `Asset` 条目所指的控件类。这是旧写法，推荐用 `use … as`。
5. **注册标签**：`Scope.Name`，由 `DECLARE_DREAM_GUI_WIDGET` 注册。插件自己的控件都在 `Native` 下：`Native.Button`、`Native.Toggle`、`Native.Slider`、`Native.SpinBox`、`Native.ProgressBar`、`Native.Dropdown`、`Native.TextInput`、`Native.EditableText`、`Native.MultiLineEditableText`、`Native.RichText`、`Native.ScrollBox`、`Native.ScrollBar`、`Native.List`、`Native.TileView`、`Native.TreeView`、`Native.TabView`、`Native.ExpandableArea`、`Native.Border`、`Native.Dialog`、`Native.MenuAnchor`、`Native.RingMenu`、`Native.RadioButton`、`Native.InputKeySelector`、`Native.Throbber`、`Native.NativeWidgetHost`。每个控件是什么见[控件库](controls.md)。
6. **资产路径**：`/Game/UI/WBP_Row`，原生类写 `/Script/MyGame.MyWidget`。

由 3 到 6 类作为类型的节点是那个类的组件实例；类必须是具体的 DreamUI 用户控件（`DUI5006`）。因为标签和容器最先判定，别名不能改变 `Text` 或 `VerticalBox` 的含义；试图这样做是 `DUI3018`。未知类型是 `DUI3003`，`+ Name` 解析不到控件能挂的东西是 `DUI3006`。

<a id="properties-values-and-placement"></a>

## 属性、值与位置

属性写作 `Name = Value`，名字可以是一条点分路径：

```dui
AnchorData.SizeDelta = (400, 240)
Style.TickChecked     = #FF3355
```

名字先按控件解析，再按它的视觉、布局容器，最后按它的各个行为解析；第一个拥有该属性的对象接收这个值。谁都没有这个名字是 `DUI4001`，并给出最接近的匹配。同一个块里写两次同一个属性，后写的赢；节点自己的行赢过样式里的行。属性在拥有它的对象上查找：`bRaycastTarget` 属于视觉（`Image`、`RectBlock`、`Empty`），写在只有控件的 `Widget` 节点上是 `DUI5002`；控件自己拥有的是 `Raycastable`（`Inherit`、`Enabled`、`Disabled`），设为 `Disabled` 会把该控件及继承自它的东西排除在命中测试之外。

<a id="values"></a>

### 值

| 种类 | 例子 | 说明 |
|---|---|---|
| 数字 | `24`、`0.95`、`-3`、`1e-45` | 按属性的数值类型读取。 |
| 字符串 | `"Settings"`、`"a \"quote\""` | 支持 `\"`、`\\`、`\n`、`\t`、`\r`；写在 `FText` 上会被本地化。 |
| 颜色 | `#FFF`、`#FFFF`、`#1E1E1E`、`#1E1E1EFF` | 3、4、6 或 8 位十六进制，按 sRGB 编码。 |
| 元组 | `(400, 240)`、`(0, 8, 0, 0)` | 向量、边距、旋转等；可以跨行。 |
| 词 | `Left`、`Collapsed`、`true`、`None` | 枚举、布尔，或空引用 `None`。 |
| 资产路径 | `/Game/UI/T_Icon`、`"/Game/UI/T_Icon.T_Icon"` | 对象或类引用；加引号也行。 |
| 资源 | `@Accent` | `resources` 条目的值。 |
| 节点 id | `CheckMark` | 写在控件、视觉或行为的属性上时，指本文件里那个 id 的节点。 |
| 列表 | `[1, 2, 3]`、`["A", "B"]`、`[]` | 数组或 Set；Set 不保留顺序；末尾可以多一个逗号。 |
| Map | `{ Hover: #FFCC00, Pressed: #AA8800 }`、`{}` | 键和值各按自己的类型读取。 |
| Struct | `{ Distance: 12, Angle: 45 }` | 没有短写形式的 struct 写成字段映射；未写的字段取默认值。 |
| 等高线 | `Gaussian`、`"custom(0 0, 0.5 1 corner, 1 0)"` | 图层样式的等高线：命名形状或自定义点。 |

颜色字面量按 sRGB 编码；写在 `FColor` 属性上时按原样存储，写在 `FLinearColor` 上时先解码为线性值。标志位枚举没有 `|`，组合写成各标志相加的数字。列表写在不是数组或 Set 的属性上、Map 写在不是 Map 的属性上，是 `DUI4009`；括号不闭合、Map 条目漏 `:`（主字段除外）是 `DUI2023`。

字符串可以带本地化注解，跟在字符串后面，顺序随意：

```dui
Text = "OK" @key("Dialog.Confirm")
Text = "应用 {Count} 项更改" @note("Footer button; applies at once") @max(16)
Text = "v1.0.3" @noloc
```

不带 `@key` 时，键是 `<node id>.<property>`（`+` 块里的行还会带上组件类和位置），位于 `class` 行给出的命名空间里。`@note` 随文字交给本地化工具；`@max(n)` 是译文的最大显示宽度（全角字符算 2）；`@noloc` 表示永不翻译，不能与另外三个同用。每个注解只写一次；写在非字符串值后面或格式不对是 `DUI2022`。

<a id="structs-as-fields"></a>

### 结构体写成字段映射

没有短写形式的 struct 写成 `field: value` 的 Map，包括出现在数组、Set 或 Map 元素里的时候：

```dui
Style.DropShadows = [{ Distance: 12, Angle: 45 }, { Distance: 4 }]
```

带主字段（`DreamGUI_PrimaryField`）的 struct 可以把主字段作为第一个不带键的条目：`{ "Lamp", Tag: Lamp }` 等于 `{ Label: "Lamp", Tag: Lamp }`；目前 `FDreamRingMenuItem` 的主字段是 `Label`。只有第一个条目可以省略键；在真正的 `TMap` 或没有主字段的 struct 上这样做是 `DUI4009`。旧的字符串形式 `["(Distance=12)"]` 仍能读取；写回只为指定了主字段的 struct 打印 Map，其余保持带引号的字符串形式，原因见[设计器写回](designer.md#what-the-designer-writes-back)。

<a id="positions-sizes-and-transforms"></a>

### 位置、尺寸与渲染变换

不在布局容器里的节点由 `AnchorData` 放置（Y 轴向上，`(0, 0)` 是父节点左下角）：

- `AnchorMin` / `AnchorMax`：父节点上的两个点，每个轴从 0 到 1。相等时把节点固定在该点；不同时让节点随父节点拉伸。
- `Pivot`：节点自身的点，`(0.5, 0.5)` 是中心；`AnchoredPosition` 把锚点放到这个点上。
- `AnchoredPosition`：锚点到枢轴的偏移，单位像素；Y 为正向上。
- `SizeDelta`：锚点重合的轴上就是宽高；锚点拉伸的轴上表示比锚点跨度大（或小）多少。`AnchorMin=(0,0)`、`AnchorMax=(1,1)`、`SizeDelta=(0,0)` 会填满父节点。

完整的公式与默认值见[布局容器、锚点与枢轴](layout.md#anchors-pivots-and-size)。位于面板（`VerticalBox`、`HorizontalBox`、网格等）内的节点改由面板通过槽位行放置，见下一节。

`RenderTranslation`、`RenderRotation`、`RenderScale` 只移动或缩放绘制，不改变布局：

- `RenderTranslation = (X, Y, Z)`，X 是深度（负值拉近、正值推远），Y 向右，Z 向上。
- `RenderRotation = (Pitch, Yaw, Roll)`，单位为度，绕 `RenderTransformPivot`；Yaw 绕垂直轴，Pitch 绕水平轴，Roll 在屏幕平面内顺时针为正。
- `RenderScale = (X, Y, Z)` 缩放绘制结果。

<a id="slot-lines-and-components"></a>

## 槽位行与 `+ Class`

一个控件在面板里时，面板怎么摆放它由**槽位**（父面板为子节点保存的一个 `UDreamPanelSlot`）决定。`@slot` 行设的就是槽位：

```dui
Text Label {
    @slot HorizontalAlignment = Fill
    @slot Padding = (0, 4, 0, 4)
}
```

几条槽位行可以合成块：`@slot { SizeRule = Fill  Padding = (0, 8, 0, 0) }`。盒子布局的常见写法有简写：

| 简写 | 等于 |
|---|---|
| `@fill` | `@slot SizeRule = Fill` |
| `@fill 2` | `@slot SizeRule = Fill` 加 `@slot FillWeight = 2` |
| `@slot Size = (120, 48)` | 同时把 `MinDesiredSize` 和 `MaxDesiredSize` 设为该值，两个轴向都保持这个尺寸 |

父节点不排布面板的节点写了槽位行是 `DUI5003`。`@slot Size` 只能用 `=` 赋值，写成 `@slot Size <- Function()` 是 `DUI4001`，消息会提示分别绑定 `MinDesiredSize` 和 `MaxDesiredSize`。槽位的完整属性与默认值见[布局容器、锚点与枢轴](layout.md#panel-slots)。

`+ Class { … }` 给节点挂一个行为、布局容器或自身布局对象，并设置那个对象的属性：

```dui
Widget Confirm {
    + UIButton { TransitionType = None }
    + VerticalBox { Spacing = 10  Padding = (24, 28, 24, 28) }
}
```

类按名字查找，会尝试插件的前缀（`VerticalBox` 找到布局容器，`UIButton` 找到按钮行为，写 `Button` 也可以），也接受完整的 `/Script/Module.Class` 路径。一个节点只有一个布局容器；在普通 `Widget` 上写 `+ VerticalBox` 和把类型写成 `VerticalBox` 是同一件事。解析不到控件能挂的东西是 `DUI3006`。可用的行为见[控件库](controls.md#ui-behaviours)。

<a id="styles-resources-and-use"></a>

## 样式、资源与 `use`

<a id="styles"></a>

### 样式

`style Name { … }` 是一组具名的属性行，用 `: Name` 套到节点上：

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

- 样式可以继承另一个样式：先套基样式，再套派生样式，最后是节点自己的。样式还可以带 `+ Component` 块和 `@slot` 行，于是一个栏目可以只写一个样式名：

  ```dui
  style RowColumn {
      + VerticalBox { Spacing = 15 }
      @fill
  }

  Widget Left : RowColumn { … }
  ```

  样式里的组件先挂；节点自己也写了同一个类的组件时，它们是同一个对象，样式的值先套、节点的值后套。节点自己的 `@slot` 行赢过样式的。
- 样式、节点和 `rows` 头都可以链式写多个样式（`: A : B`）。从左到右应用：每个名称先递归应用它的基样式；一个样式只在首次出现处应用一次；靠后的覆盖靠前的；节点自身的行最后应用。未知名称是 `DUI3004`，循环继承是 `DUI3015`，命名一个已经应用的样式会得到警告 `DUI3025`（例如 `: A : A`，或 `A` 继承 `Base` 后又写 `: A : Base`）。
- 本地样式遮住导入的同名样式；两个同名本地样式是 `DUI3005`。
- **控件的 `Style` 属性不属于这里。** 每个控件有一个名为 `Style` 的结构体属性，字段因控件而异（例如开关的 `Style.TickChecked = #FF3355`），由 `StyleSource` 选择；它和 `.dui` 的 `style`、`style Name` 是两件事，见[控件样式与样式表](styles.md)。

<a id="resources"></a>

### 资源

```dui
resources {
    Color   Accent = #FF6600
    Number  Gap    = 8
    Vector2 Icon   = (24, 24)
    String  Brand  = "Dream"
    Asset   Row    = /Game/UI/WBP_Row
}
```

之后凡是能写值的地方，`@Accent` 就代表 `#FF6600`，绑定表达式里也一样。类型对照条目自己的值（`DUI4008`）；引用不存在的条目是 `DUI4007`；同一个名字重复声明是 `DUI3014`。每个条目还会成为编译类的一个变量，蓝图图表可以读取。资源是完整的值，不能拆进元组，例如 `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` 会得到 `DUI4003`。指向控件类的 `Asset` 条目可以当作节点类型 `@Row Audio { … }`，但 `use … as` 是更推荐的写法。

<a id="use"></a>

### `use`

```dui
use "UI/Library.dui"                  // 合并一个库
use "UI/Components/Row.dui" as Row    // 给一个有根节点的组件起短名
use /Game/UI/WBP_Slider as Slider     // 给没有 .dui 的类起短名
use "UI/NieR_Common.dui" as nier      // 把库放进命名空间
```

- **合并**：普通 `use` 文件会把它的样式、资源和它声明的组件别名带进来；它自己的 `use` 行也随之层叠。本地声明遮住导入的同名声明。
- **组件**：对**有根节点**的文件写 `use "…" as Row`，只取该文件 `class` 行指向的类当节点类型，不借它的样式。没有 `class` 行时，编辑器会反查 Source File 指向它的蓝图；在没有编辑器的 commandlet 里是 `DUI5018`，补一行 `class` 即可。
- **类**：`use /Game/UI/WBP_Slider as Slider` 给没有 `.dui` 的类起短名，`as` 必填。
- **命名空间**：对无根节点的库写 `use "…" as nier`，得到 `nier.X` 前缀：样式写 `: nier.Label`，资源写 `@nier.Ink`，组件别名写 `nier.Row`。库内部仍能解析它自己的短名。
- **转发**：库自己的 `use … as Row` 行会随库一起走——普通 `use` 之后叫 `Row`，`use … as nier` 之后叫 `nier.Row`。

`as` 后面的名字是一个词、不是关键字（`DUI2015`）、不是标签或容器名（`DUI3018`）、每个文件只给一次（`DUI3017`）。使用未声明的命名空间是 `DUI3021`；读不出、解析失败或循环导入是 `DUI2012`。

插件自带四个预设库（`Default`、`Ember`、`Signal`、`Paper`），位于 `DreamSource/UI/Presets/`。它们只有 `resources` 和 `style`，没有根节点和 `class`，不会被编译成资产。项目通常在源文件夹根部放一个只含 `use` 行的 `Theme.dui`，再让各界面通过 `use "Theme.dui" as ui` 使用它：

```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

```dui
use "Theme.dui" as ui

Widget Root : ui.FillParent {
    + Overlay {}
    Text Heading : ui.Heading { Text = "Settings" }
    Native.Button Apply : ui.ButtonPrimary {
        Text Label { Text = "Apply" }
    }
}
```

改 `Theme.dui` 里的一行即可在下次编译时换掉所有使用它的界面的外观。

<a id="components"></a>

## 组件：`props`、`events` 与 `slot`

组件就是一个在别的树里使用的控件蓝图。除了自己的树，它还可以声明宿主能设置什么、听到什么、往里放什么。

<a id="props"></a>

### `props`

```dui
props {
    Text   Label
    Number ValueIndex = 0
    Enum   /Script/MyGame.ERowKind Kind = Cycle
}
```

每行一个类型、一个名字和可选的 `= default`。类型有 `Text`、`String`、`Number`、`Integer`、`Bool`、`Color`、`Vector2`、`Asset`、`Class`，以及后面跟枚举路径的 `Enum`。每一项都成为该类的一个蓝图变量，实例上可编辑；C++ 父类已有同名同类型属性时直接复用。宿主可以赋值，也可以绑定：prop 没有 setter，但接受单向 `<-`（不支持 `<->`），绑定在值变化时直接写进实例并广播，所以组件内部基于这个 prop 的绑定会跟着更新。

格式错误是 `DUI2016`，重名是 `DUI3019`；编译时没有蓝图引脚类型是 `DUI6008`，名字已被类占用是 `DUI6009`，默认值装不进类型是 `DUI6013`。

<a id="events"></a>

### `events` 与 `emit`

```dui
events {
    Picked(Number Index)
    Closed
}
```

条目在换行或 `;` 处结束。每项成为该类的一个事件分发器。组件在路由上用 `emit` 触发，参数写成绑定表达式；宿主像路由其他事件一样路由它：

```dui
+ UIButton { OnClick -> emit Picked(ValueIndex) }
```

```dui
Row Audio { Picked -> HandleAudioPicked }
```

格式错误是 `DUI2017`，重名是 `DUI3020`；`emit` 一个本文件没有声明的事件是 `DUI6010`，实参与事件参数对不上是 `DUI6011`，`emit` 出现在无法编译的位置（循环体内，或事件参数蓝图接不住）是 `DUI6012`，事件名与类成员重名是 `DUI6014`。

<a id="slots"></a>

### `slot`

组件用 `slot` 开一个洞：

```dui
slot Footer
slot Rows default
slot Detail : DetailPanel {
    + VerticalBox { Spacing = 15 }
    @slot SizeRule = Fill
}
```

- `default` 标出宿主没指名时内容进入的槽；每个文件只能有一个（`DUI3022`）。
- 槽的块或样式只放组件、属性、槽位行和 `@tag` 行，不放子节点（`DUI2019`）。带布局容器的槽能接收多个控件；没有容器的槽只接收一个。
- 槽也可以像节点一样用 `(was: OldName)` 改名。

宿主在实例里嵌套内容就是填默认槽；写一个自己的 `slot Name { … }` 块就是填具名槽：

```dui
ListPage Page_2 {
    Row Item_0 { Label = "Warped Wire" }      // 进默认槽
    slot Detail {
        Text Note { Text = "A length of wire bent out of shape." }
    }
}
```

填充里只能放控件；旁边出现 `@tag` 行是 `DUI2019`。槽声明块里可以写布局容器来接收多个控件；没有布局容器的槽只接收一个。在组件实例之外填槽是 `DUI5019`；填组件没有声明的槽名是 `DUI5020`。

<a id="control-flow"></a>

## 控制流：`if`、`for` 与 `each`

<a id="if-and-else"></a>

### `if` / `else if` / `else`

```dui
if HasSave() {
    Row Continue { Label = "Continue" }
} else if IsLoading() {
    Native.Throbber Spinner { }
} else {
    Text NoSave { Text = "No save data" }
}
```

条件是绑定表达式。每一支里的每个控件都按顺序成为外层节点的子节点，并得到一个 `Shown` 绑定，条件是“走的正是这一支”：第一支是 `HasSave()`，第二支是 `!HasSave() && IsLoading()`，最后一支是 `!HasSave() && !IsLoading()`。切换只改可见性：隐藏的支是折叠（Collapsed），不销毁，状态保留。

- 分支里只能放控件；属性、槽位行、`@tag` 行、`+` 块、槽位或循环都会报 `DUI2018`。
- 分支里的控件自己也可以写 `Shown`；它要显示，所在支被选中且自己的条件成立。
- `if` 只能写在节点内；顶层或没有对应 `if` 的 `else` 是 `DUI2018`。`else` 可以跟在 `}` 同一行或下一行。

<a id="for-and-each"></a>

### `for` 与 `each`

两者都按源的每一项复制一个模板控件。源可以是函数 `GetOptions()`、变量 `Options`（FieldNotify 数组变化时刷新），或成员路径 `Inventory.Items`、`Inventory.Filtered()`（路径上任何一处变化都刷新）。循环体里的 `Prop <- Item.Member` 把每个副本的属性绑到该项的成员，`Event -> Item.Func()` 把副本的事件路由到该项的函数。项实现了 `INotifyFieldValueChanged` 且成员是 FieldNotify 时，只更新该副本；否则随列表刷新重读。

```dui
for Item in Inventory.Items {
    HorizontalBox {
        Text { Text <- Item.Name }
        Native.Button { OnClicked += Item.Use() }
    }
}
```

`for` 把副本按项顺序插在宿主的子节点之间（模板留在树里折叠），完全不虚拟化，适合短列表。`each` 填的是它所在控件的列表视图（`+ UIListView` 或可回收的滚动视图），单元格随滚动创建和回收，适合长列表。

两者共同的规则：

- 循环体恰好是一个控件（`DUI5021`、`DUI5012`）；要重复多个就包进一个容器。循环不能作根，也不能嵌套在另一个循环里；要嵌套就写成一个组件，内层循环放在组件自己的文件里。
- `for` 要求宿主能接任意多个子节点；`each` 要求宿主带 `+ UIListView`。
- 循环体里唯一能写的绑定是单跳的 `Item.Member`，唯一能写的对象路由是 `Item.Func` / `Item.Func()`；表达式、`<->`、路由到别的对象是 `DUI5014`。
- 源必须在类上存在（`DUI6006`），且是对象数组（`DUI6007`）。元素类已知时（`TArray<UItemVM*>`），成员和函数必须匹配（`DUI6021`、`DUI6022`）；元素是 `UObject` 时在运行时判定，对不上的行被跳过。

<a id="rows"></a>

## `rows`：把实例写成表

同一个组件写多次、彼此只差几个值时，可以写成一张表。类型、样式和列名只写一次，每行一个实例：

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

这等价于在表格的位置写三个无名 `Row : ListRow { Label = "…"  Description = "…" }`。运行时什么也不跑：表格被读成那些控件。

- 表头是 `rows`、节点类型、可选的 `: Style`（可以多个），以及括号里的列名（可以是点分路径）。每个列名只写一次（`DUI2020`）。
- 每行按列序给值，值之间用逗号分开；一行可以一条，也可以一行写多条并用 `;` 分隔。值的个数必须与列数完全一致（`DUI2020`）；读不出来的行不产生控件。值是**写**进去的，不是绑定：一列相当于 `=`，永远不是 `<-`。
- 行尾的块（`{ Kind = Count }`）可以补属性、`@slot`、`@tag`、`+` 组件、子节点；块里写与列同名的属性会覆盖单元格。
- 行的 id 由第一个值生成：`<父节点 id>__<类型>_<key>`，键里 id 装不下的字符换成 `_` 并截到 32 个字符，例如 `Page_0__Row_City_Ruins`。插入或移动一行不会改变其他行的 id 与本地化键。两行生成同一个 id 时警告 `DUI3023`，第二行得到 `_1` 后缀，后缀会随行序变化。键里没有一个字符是 id 能装的字符时，按普通无名节点编号。
- `rows` 只有在后面跟一个类型和一个列名列表时才是关键字；叫 `rows` 的属性或类型照常读取。代码要按名字拿某一行，就把那一行写成单独的节点。

<a id="bindings-viewmodels-and-visual-states"></a>

## 绑定、视图模型与视觉状态入口

三种箭头把树接到类上（完整规则见[事件路由、绑定与 ViewModel](bindings.md)）：

| 写法 | 作用 |
|---|---|
| `Text <- GetTitle()` | 属性跟随表达式或成员重新求值。 |
| `Value <-> Volume` | 属性与变量双向镜像；控件产生的变化写回变量。 |
| `OnClicked -> HandleConfirm` | 事件路由到用户控件上的函数；`+=` 加到其他监听者旁边，`=` 是单播事件的唯一监听者。 |
| `Shown <- Count() > 0` | 每个控件都有的显隐绑定，`true` 是 Visible、`false` 是 Collapsed。 |

`viewmodels` 块声明类持有的对象，每行一个类型、一个名字和可选的来源：

```dui
viewmodels {
    PlayerVM    Player                      // 宿主传入
    SettingsVM  Settings = new              // 控件自己创建
    InventoryVM Inventory = global          // 从 UDreamViewModelSubsystem 按类共享
    InventoryVM Stash = global "Stash"      // 按类和名字共享
    PartyVM     Party = parent              // 最近外层用户控件的同类型同名字段
}
```

每个条目成为类的一个对象引用变量，带 FieldNotify、Expose on Spawn，位于 ViewModels 分类下；绑定读取的成员要对蓝图可见。视图模型实现 `INotifyFieldValueChanged`（`UDreamViewModel` 或 `UMVVMViewModelBase`）时，绑定只在字段广播变化时更新，否则每帧读取。来源、`new` / `global` / `parent` 的失败和周期见[视图模型](bindings.md#view-models)。

视觉状态（1.1.0 新增）在文件作用域写 `states`，把一组控件共同呈现的外观组合成独立状态组，可绑定到 FieldNotify 属性或视图模型；入口与示例见[视觉状态入口](bindings.md#visual-states)。

<a id="timeline"></a>

## 时间线

`timeline` 块是文件拥有的一个动画：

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

- 每条轨道一行：节点路径（`Row/Title`，没有路径就驱动动画所在的控件）、它驱动的属性和关键帧 `time = value`，关键帧可以带 `ease`（名称取自补间库的缓动）。
- `@time -> Name` 是事件轨道上的关键帧；`loop` 取 `Once`、`Loop` 或 `PingPong`；`duration` 缺省取最后一个关键帧。
- 轨道只能驱动标了 `Interp` 的属性，例如 `RenderScale`、`RenderTranslation`、`RenderOpacity`。
- 文件拥有的动画每次编译都由 `.dui` 重建；要交给资产里的 Sequencer 编辑，写 `timeline Name external`，它不生成内容，只在文件里留下清单。

编译后的动画是类上的一个 `UDreamWidgetAnimation`，运行时用 `UDreamUserWidget` 的 `PlayAnimation`、`PlayAnimationByName` 等播放；时间线编辑器的写回规则与一处文档口径差异见[设计器写回](designer.md#animation-and-visual-states)。动画、Tween 与 Motion 的完整用法见[动画：Tween、Timeline、Motion、视觉状态](../features/animation.md)。

<a id="write-back-and-compile"></a>

## 写回与编译入口

类一旦把 `SourceFile` 指向 `.dui`，文件就是层级唯一的真相：

- 在设计器里改值、移动控件、增删节点或改绑定，设计器会把改动写回持有的那一行；一次手势一个撤销步，其余内容逐字节不变。写不回的编辑在动手前以 `DUI7004` 等诊断说明原因。
- 在外部编辑器保存 `.dui` 后，已加载的类会在收集 0.75 秒后重新编译；失败时保留上一版树。一次改动超过 8 个文件时不会自动编译，会提供 **Rebuild them now**；也可以用 **Tools ▸ Rebuild DUI** 或 `DreamUICompileWidgets` commandlet。
- 编译时源文件不可读是 `DUI6001`，解析成功但没有树是 `DUI6002`，未落盘写回在重试后仍失败是 `DUI6023`。

完整规则、入口与验证步骤见[设计器与文本双向编辑](designer.md)。

<a id="language-additions-in-1-1-0"></a>

## 1.1.0 的语言新增

1.1.0 在 `.dui` 里新增了：`rows` 表格、`@tag` 标签、`@slot Size` 简写、链式样式组合，以及 `+=` / `=` 事件路由写法。同一版本还加入了 `viewmodels` 块、FieldNotify 绑定订阅与视觉状态（`states`）；属性绑定在重编译后对纯 FieldNotify 依赖改为订阅而不是每帧轮询，细节见[事件路由、绑定与 ViewModel](bindings.md)。发行说明见[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)。

<a id="diagnostics"></a>

## 失败面与诊断

诊断按 `File.dui(line,col): error DUIxxxx: …` 打印；没有位置时是 `severity DUIxxxx: …`。首位数表示拒绝阶段：1 词法、2 语法、3 语义、4 值、5 建树、6 编译进蓝图、7 写回、8 布局（只由 DreamMCP 的 `layout` / `preview` 报告，永不使编译失败）。全部代码与修复方式在[诊断](../diagnostics/index.md)。

| 看到什么 | 代码 | 去哪里看 |
|---|---|---|
| 文件没有根节点、根节点不合法 | `DUI2006` | 加一个根节点；库文件不能被编译。 |
| `class` 行不是正在编译的蓝图 | `DUI6003`（警告） | 改 `class` 行或换指向它的类。 |
| 类型名不认识、别名与内置标签冲突 | `DUI3003`、`DUI3018` | [节点类型解析](#node-type-resolution)。 |
| 属性不存在、属性不属于这个节点类型 | `DUI4001`、`DUI5002` | 属性在控件、视觉、容器、行为上的归属。 |
| 样式名未知、重复、循环继承 | `DUI3004`、`DUI3005`、`DUI3015` | [样式](#styles)。 |
| `use` 的文件读不出、别名不合法或重名、命名空间未声明 | `DUI2012`、`DUI2015`、`DUI3017`、`DUI3018`、`DUI3021` | [`use`](#use)。 |
| 处理函数不在类上、签名不匹配 | `DUI6004`、`DUI6005` | [事件路由](bindings.md#event-routes)。 |
| 属性不能绑定、函数不存在、路径不可见 | `DUI5005`、`DUI5008`、`DUI5004`、`DUI5023`、`DUI5024` | [属性绑定](bindings.md#property-bindings)。 |
| 设计器改不到一行、值无法写出 | `DUI7004`、`DUI7003` | [写不回去的编辑](designer.md#unwritable-edits)。 |
| 源文件不可读、空树、写回尚未落盘 | `DUI6001`、`DUI6002`、`DUI6023` | [编译触发](designer.md#compile-triggers)。 |
| 布局越界、遮挡文本、控件太小 | `DUI8001`–`DUI8010`（警告/信息） | [布局失败面](layout.md#layout-failures)。 |

`DreamUI.ExportSymbols` 会写出 `Intermediate/DreamSource/ui.db` 里的符号，包含每个标签、容器和注册控件及其属性，供编辑器补全使用。
