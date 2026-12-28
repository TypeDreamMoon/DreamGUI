---
title: "布局容器、锚点与枢轴"
description: "本页说明控件的锚点与枢轴怎样决定矩形，15 个面板容器与共用槽位怎样测量和排布，文本换行在哪种测量下失效，以及布局诊断。"
---

每个控件自带一份 `AnchorData`；当父节点带有布局容器时，父节点测量子节点、决定它们的矩形，并把结果写回子节点的位置与尺寸。布局容器是挂在控件上的 Instanced 子对象，不是单独的控件类，所以一个控件可以按一种方式布局、按另一种方式绘制。子节点上的 `bIgnoreLayout`（默认 false）会让它退出父级布局。

本页给出锚点与枢轴的公式、容器与槽位清单、测量规则和文本的边界。`.dui` 里锚点、槽位行与容器节点的写法见[用 `.dui` 文本编写界面](dui.md)；控件本身见[控件库](controls.md)。

<a id="anchors-pivots-and-size"></a>

## 锚点、枢轴与尺寸

`AnchorData` 的默认值决定了“什么都没写”的节点放在哪里：

| 字段 | 默认值 | 含义 |
|---|---|---|
| `AnchorMin` / `AnchorMax` | `(0.5, 0.5)` | 父节点上的两个点，每个轴 0 到 1；`(0, 0)` 是父节点左下角，`(1, 1)` 是右上角。 |
| `Pivot` | `(0.5, 0.5)` | 节点自身的点，同样 0 到 1；`AnchoredPosition` 把锚点放到这个点上。 |
| `AnchoredPosition` | `(0, 0)` | 从锚点到枢轴的偏移，单位像素；Y 正方向向上。 |
| `SizeDelta` | `(100, 100)` | 锚点重合的轴上是宽高；锚点拉伸的轴上是相对锚点跨度的增量。 |

所以一个没有写任何 `AnchorData` 的节点是父节点中心的一个 100 × 100 的矩形。

**位置。** X 轴的位置按下面的公式求得（Y 轴同理，原点在父节点左下角，Y 向上）：

```text
X = ParentLeft
  + ParentWidth * AnchorMin.X
  + ParentWidth * (AnchorMax.X - AnchorMin.X) * Pivot.X
  + AnchoredPosition.X
```

其中 `ParentLeft` 是父矩形的左边缘。锚点把父节点上的点映射到节点自身的 `Pivot` 上，再由 `AnchoredPosition` 平移。

**尺寸。** `AnchorMin` 与 `AnchorMax` 在某个轴上相等时，该轴不拉伸，尺寸就是 `SizeDelta` 的对应分量。不相等时，该轴拉伸，尺寸为：

```text
Width = SizeDelta.X + ParentWidth * (AnchorMax.X - AnchorMin.X)
```

宽度和高度最后都会被钳到不小于 0。`AnchorMin=(0, 0)`、`AnchorMax=(1, 1)`、`SizeDelta=(0, 0)` 时，无论 `Pivot` 取什么，节点都正好铺满父节点；把 `SizeDelta` 设为 `(20, 20)` 会让它在两个轴上都比父节点大 20。

**常见写法**：

```dui
// 铺满父节点
AnchorData.AnchorMin = (0, 0)
AnchorData.AnchorMax = (1, 1)
AnchorData.SizeDelta = (0, 0)

// 固定在父节点左上角，宽 600、高 60，左上角对齐
AnchorData.AnchorMin = (0, 1)
AnchorData.AnchorMax = (0, 1)
AnchorData.Pivot     = (0, 1)
AnchorData.AnchoredPosition = (0, 0)
AnchorData.SizeDelta = (600, 60)
```

位于盒子、网格、`Overlay` 这类面板里的子节点不再由自己的 `AnchorData` 决定位置，而是由父面板通过槽位放置；`CanvasPanel` 是例外，它的子节点仍然按各自的 `AnchorData` 定位。节点退出布局（`bIgnoreLayout = true`）或不在面板里时，也由自己的 `AnchorData` 决定矩形。移动节点位置的是 `AnchorData`；`RenderTranslation`、`RenderRotation`、`RenderScale` 只改变绘制，不进入布局。

<a id="measure-and-arrange"></a>

## 测量与排布

布局分两个阶段，尽量不让测量产生副作用：

1. **测量是 `const` 的，并与布置分离。** 面板的 `MeasureLayout(WidthSpec, HeightSpec)` 回答“在这个约束内想要多大”，不写入任何内容。约束是 `FDreamMeasureSpec`：`Undefined`（无约束，报告自然尺寸）、`AtMost`（自然尺寸但不超过给定值）、`Exactly`（给定值，不管内容）。约束从唯一知道真实数值的地方——面板的布置——向下流；每个面板用 `ForChild` 按内边距、间距和其他子节点已经占用的范围缩小传给子节点的约束。
2. **布置产生一块不可变片段，一次提交。** 面板的 `ArrangeChildren` 把结果写进 `FDreamFragment`：自己的尺寸和每个子节点一个矩形，不直接改子节点几何；基类随后通过 `CommitFragment` 一次写入控件。这样布置在引发它的遍历还在运行时不会重新进入失效。
3. **期望尺寸在一轮遍历内记忆。** 测量一个面板要询问它的容器、容器询问每个子节点，复杂度可达 O(子级^深度)。一次测量或布置内的期望尺寸会被记住（`FDesiredSizeMemoScope`），最外层作用域结束时丢掉。
4. **失效带原因。** `EDreamLayoutInvalidation::Measure` 表示这个控件的期望尺寸可能变了，所有测量它的祖先都要重测；`Arrange` 表示只有它在父级中的位置变了，父级重新布置、遍历到此为止，不再向上。移动一个控件不需要重测整条祖先链。

有一条规则贯穿始终：**布局输出永远不会回馈进测量。** 面板询问子节点想要多大时，依次查看适配器、容器首选尺寸、视觉固有尺寸、内容子节点和作者写的矩形，不看布局遍历写回去的矩形。

从代码驱动布局：

| 调用 | 作用 |
|---|---|
| `GetDesiredSize` | 这个控件**想要**多大；没有测量它的父级时报告现有尺寸。 |
| `ForceLayoutPrepass` | 立即布局这棵树，而不是等到下一次遍历；改了内容又要在同一帧拿到尺寸时用。 |
| `InvalidateLayoutAndVolatility` / `UDreamUIBPLibrary::InvalidateLayout` | 请求下一帧做一次布局遍历。 |
| `UDreamPanelSlot::NotifySlotChanged(Reason)` | 槽发生变化。对齐、尺寸规则、填充权重和 Z 序按 `Arrange` 处理；内边距、网格坐标和 `bAutoSize` 按 `Measure` 处理。 |
| `UDreamPanelLayoutBase::GetOnLayoutCommittedEvent()` | 面板提交子节点矩形之后响应（包括空列表）；只测量不发这个事件。 |

原生滚动框就用这个提交事件在内容变化时刷新范围，因此不需要每帧扫描没有变化的布局。

<a id="panels"></a>

## 面板

每个面板都是 `UDreamPanelLayoutBase` 的子类，命名和行为仿照 UMG 对应物。在 `.dui` 里容器名本身可以作为节点类型。下表列出 15 个容器：

| `.dui` 类型 | 类 | 主要属性 | 说明 |
|---|---|---|---|
| `HorizontalBox` / `VerticalBox` / `StackBox` | [`UDreamLayoutContainerHorizontalBox`](../Reference/DreamLayoutContainerHorizontalBox.md) / `…VerticalBox` / `…StackBox` | `Padding`、`Spacing`，`StackBox` 还有 `Orientation` | 横向、纵向排列；两个盒子都是 `StackBox` 的子类。 |
| `Overlay` | [`UDreamLayoutContainerOverlay`](../Reference/DreamLayoutContainerOverlay.md) | `Padding` | 按声明顺序堆叠子节点，第一个在最下面。 |
| `CanvasPanel` | [`UDreamLayoutContainerCanvasPanel`](../Reference/DreamLayoutContainerCanvasPanel.md) | `bSortChildrenByZOrder` | 子节点按自己的锚点定位；不从右到左镜像。 |
| `GridPanel` | [`UDreamLayoutContainerGridPanel`](../Reference/DreamLayoutContainerGridPanel.md) | `Padding`、`Spacing`、`ColumnFill`、`RowFill` | 子节点由槽的 `Row`、`Column`、`RowSpan`、`ColumnSpan` 放置。 |
| `UniformGridPanel` | [`UDreamLayoutContainerUniformGridPanel`](../Reference/DreamLayoutContainerUniformGridPanel.md) | `SlotPadding`、`MinDesiredSlotWidth`、`MinDesiredSlotHeight` | 等大的格子。 |
| `WrapBox` | [`UDreamLayoutContainerWrapBox`](../Reference/DreamLayoutContainerWrapBox.md) | `WrapSize`、`bExplicitWrapSize`、`Orientation`、`HorizontalAlignment` | 还有三个 WrapBox 专用槽位属性，见下。 |
| `ScrollBox` | [`UDreamLayoutContainerScrollBox`](../Reference/DreamLayoutContainerScrollBox.md) | `ScrollOffset`、`WheelScrollMultiplier`、`bFrontPadScrolling`、`bBackPadScrolling`、`ScrollWhenFocusChanges` | 沿滚动轴不参与测量，内容范围不会上报给父级。 |
| `SizeBox` | [`UDreamLayoutContainerSizeBox`](../Reference/DreamLayoutContainerSizeBox.md) | `WidthOverride` / `HeightOverride`（各带 `bOverride*`）、`MinDesiredSize`、`MaxDesiredSize`、`MinAspectRatio`、`MaxAspectRatio` | 固定或约束自身尺寸。 |
| `ScaleBox` | [`UDreamLayoutContainerScaleBox`](../Reference/DreamLayoutContainerScaleBox.md) | `Stretch`、`UserSpecifiedScale`、`StretchDirection`（`Both`、`DownOnly`、`UpOnly`） | 唯一会缩放它所布置内容的面板。 |
| `SafeZone` | [`UDreamLayoutContainerSafeZone`](../Reference/DreamLayoutContainerSafeZone.md) | `bUsePlatformSafeZone`、四个 `bPad*`、`SafePadding` | 避开平台安全区。 |
| `WidgetSwitcher` | [`UDreamLayoutContainerWidgetSwitcher`](../Reference/DreamLayoutContainerWidgetSwitcher.md) | `ActiveWidgetIndex` | 只显示一个子节点。 |
| `Border` | [`UDreamLayoutContainerBorder`](../Reference/DreamLayoutContainerBorder.md) | `Padding`、`HorizontalAlignment`、`VerticalAlignment`、`BrushColor`、`ContentColorAndOpacity` | 和 UMG 一样，对齐属于边框，不在槽上。 |
| `MenuAnchor` | [`UDreamLayoutContainerMenuAnchor`](../Reference/DreamLayoutContainerMenuAnchor.md) | `Placement`、`MenuClass`、`bIsOpen`、`bFitInWindow` | 打开的菜单经过弹出层；入口见[输入、焦点导航、拖放与弹层](../features/input.md)。 |

几个跨面板的事实：

- `Border` 这个名字既是容器，也是一个控件族 `Native.Border`（`UDreamBorder`）；两者的区别见[控件库](controls.md)。
- 一个控件只有一个布局容器：容器类型节点上再写 `+ HorizontalBox` 是 `DUI5022`。
- 有些容器需要控件上带有相应的行为才能与 UMG 面板对齐（例如 `SizeBox` 需要内容控件行为），缺少的行为会在容器分配时自动补上。
- 容器可以为自己的布局结果做动画：`bUseAnimation` 配合 `AnimationHandler` 让子节点**补间**到新位置而不是跳变。相关类位于 `Core/Components/DreamLayout.h`：`UDreamLayoutAnimation`（`UObject` 基类，带 `GetLayoutContainer()` 和蓝图事件 `OnApplyLayoutResults`）、`UDreamLayoutAnimation_CommonTween`（通用补间，`Duration` 默认 0.3，可换曲线）和 `UDreamLayoutAnimation_SlideIn`（滑入）。它们是 `UObject`，不是挂在控件上的组件，所以在组件的 Add 列表里找不到。

<a id="panel-slots"></a>

## 槽位

UMG 为每种面板准备一个槽类；这里所有面板共用 `UDreamPanelSlot`，而且它由**子节点**拥有。`AddChild` 直接返回它，`UDreamUILayoutLibrary::SlotAsPanelSlot` 对应 UMG 的 `SlotAs*` 家族。

| 属性 | 说明 |
|---|---|
| `Padding` | 子节点四周的外边距。 |
| `HorizontalAlignment` / `VerticalAlignment` | `Fill`、`Left` / `Top`、`Center`、`Right` / `Bottom`；槽自身的默认值是 `Fill`。`Border` 的对齐在边框上。 |
| `SizeRule` / `FillWeight` | 在盒子中：`Auto` 取期望尺寸，`Fill` 按权重分配剩余空间。`.dui` 的 `@fill`、`@fill N` 是简写。 |
| `Row` / `Column` / `RowSpan` / `ColumnSpan` | 网格中的坐标和跨度。 |
| `ZOrder` | 兄弟间的绘制顺序；作为稳定重排。`Overlay` 和 `GridPanel` 总是读它，`CanvasPanel` 在 `bSortChildrenByZOrder` 开启时读，其他面板严格按兄弟顺序。UMG 网格槽的 `Layer` 对应它。 |
| `bAutoSize` | 按内容确定尺寸。 |
| `MinDesiredSize` / `MaxDesiredSize` | 对子节点测量结果按轴设置的下限和上限；0 表示没有意见。`.dui` 的 `@slot Size = (w, h)` 用一个值同时设这两个。 |
| `bFillEmptySpace` / `FillSpanWhenLessThan` / `bForceNewLine` | 仅 `WrapBox`：行末最后一个子节点占剩余空间；换行宽度低于该值时独占一行；从这里开始新行。 |
| `Nudge` | 在面板放置子节点的位置上再加一个固定偏移，位于面板的内容空间（x 向右、y 向下，与 `Padding` 同向）。 |

槽位默认都是 `Fill`、`SizeRule = Auto`、`FillWeight = 1`；`.dui` 和自行构建树的控件都按这个默认写。只有在设计器里**手动添加**子节点时，才会把面板特定的默认值写进槽（例如 Overlay 把内容堆在角上、盒子给每个子节点一条带、ScaleBox 居中），行为类似 UMG 的各类槽。UMG 的画布槽函数——`SetPosition`、`SetSize`、`SetOffsets`、`SetAnchors`、`SetAlignment`、`SetLayout`——读写子节点自己的 `AnchorData`；`GetAlignment` 就是这里的 `Pivot`。

`@fill`、`@fill N`、`@slot Size` 等写法见[槽位行与 `+ Class`](dui.md#slot-lines-and-components)；父节点不排布面板时写槽位行是 `DUI5003`。

<a id="self-layout-rtl-and-animation"></a>

## 自身布局、方向与面板动画

面板负责子节点；一个控件自己希望多大由**自身布局**（`LayoutSelf`）回答，这是与面板无关的子对象：

| 类 | 说明 |
|---|---|
| `UDreamLayoutSelf` | 默认的自身布局。 |
| `UDreamLayoutSelfAspectRatio` | 把自身约束到某个宽高比。 |
| `UDreamLayoutSelfAuthoredSurface` | 使用作者写的表面尺寸。 |
| `UDreamLayoutSelfSpacer` | 占用剩余空间的占位符。 |

**从右到左。** `FlowDirectionPreference` 取 `Inherit`、`Culture`、`LeftToRight`、`RightToLeft`；默认 `Inherit` 跟随最近一个声明了方向的祖先，所以在根上设 `Culture` 会镜像整个屏幕。镜像只在一个地方发生：面板围绕自身宽度反射已经完成的矩形。这会反转沿 x 方向排列的顺序、交换 `Left` 与 `Right` 对齐、交换面板与槽内边距的左右两半；垂直方向不动，测量不受影响。`CanvasPanel` 的子节点由锚点自行放置，不经过这一步，所以画布不镜像。

<a id="text-and-scroll-measurement"></a>

## 文本与滚动框的测量边界

**换行文本的高度取决于它拿到的宽度。** 面板总是在给子节点宽度之前先问它想要多大，所以测量结果取决于提问时有没有提供宽度：

- 提供宽度：垂直盒子测量子节点时提供自己的宽度，段落在 Fill 槽里按槽的宽度测量。
- 不提供宽度：水平盒子沿自身轴测量时不提供宽度，文本先按单行宽回答，排布得更窄时才换行。

因此水平排列里的换行文本要显式写 `WrapTextAt`，它便在该宽度处断行并按该宽度测量：

```dui
HorizontalBox Row {
    Image Icon { Brush.ImageSize = (32, 32) }
    Text Description {
        Text = "A description long enough to wrap."
        WrapTextAt = 320
        @fill
    }
}
```

`WrapTextAt` 也决定对齐基准：盒子仍然是文字对齐的参照，所以比盒子窄的换行宽度会得到一列窄文本，却仍在整个控件里居中。

**滚动框不沿滚动轴报告内容尺寸。** `ScrollBox` 测量时绝不把内容沿滚动轴的范围上报给父级——它在滚动轴上的首选尺寸只来自内边距，父级测量时回退到控件自己写的矩形（`AnchorData` / 尺寸）；交叉轴才受约束：交叉轴上的 `Fill` 子节点得到 `Exactly`，否则得到 `AtMost`，滚动轴得到 `Undefined`。实际效果是：

- 滚动框里的自动换行文本和嵌套 `Fill` 槽位按视口实际的交叉轴尺寸测量，沿滚动轴不限，所以内容可以滚动。
- 把滚动框放进盒子时，要给它一个明确的滚动方向尺寸（`@slot Size`、`MinDesiredSize` 或锚点/`SizeDelta`），否则父级拿不到可用的自然尺寸。
- 1.1.0 起，视口尺寸变化和已提交的内容布局变化会重新测量并更新范围，不需要手动 `RefreshContentExtent`；作者设置的内容内边距仍然可滚动。

**面板不裁剪。** 面板只排列框内的内容，既不裁剪也不阻止内容增长。高于框的内容——高度固定的 `VerticalBox` 里打开的 `ExpandableArea`，或者不断加行的列表——会画到面板边缘之外并盖住外面的东西。可增长的列表请放进 `ScrollBox`（或自带滚动框的列表视图），或放进 `Clipping = ClipToBounds` 的控件。

**把固定设计尺寸缩放到视口。** 常见的屏幕骨架是：根节点铺满视口，里面一个 `ScaleBox`（`Stretch = ScaleToFit`）装一块 1920 × 1080 的设计画布；画布同时写 `AnchorData.SizeDelta = (1920, 1080)` 和 `@slot Size = (1920, 1080)`。`@slot Size` 让 `ScaleBox` 知道画布的尺寸；没有它，`ScaleBox` 会按画布内部内容去测量，把整个屏幕放大到超出边缘。背景放在 `ScaleBox` 外面，才能铺满任意宽高比的视口。

<a id="layout-failures"></a>

## 布局失败面

布局诊断只在给定视口尺寸做布局时产生，来自 DreamMCP 的 `layout` / `preview`（例如用 `.skill/dui.ps1` 或编辑器里的工具入口），**从不由编译产生**，而且只有警告和信息，永远不让编译失败。入口见[把 `.dui` 界面交给 DreamMCP 检查](../tools/mcp-scripting.md)和[诊断](../diagnostics/index.md)。

| 代码 | 名称 | 报告什么 |
|---|---|---|
| `DUI8001` | `LayoutOffScreen` | 节点能显示的部分越过视口边缘，或完全在视口外。 |
| `DUI8002` | `LayoutTextOverflow` | 文本被溢出策略截断，或布局超出它的框。 |
| `DUI8003` | `LayoutTooSmall` | 要绘制或可按下的节点尺寸为 0，或可按下控件小于 24 × 24 px。 |
| `DUI8004` | `LayoutOverlappingControls` | 同一画布上两个可按下控件相互重叠。 |
| `DUI8005` | `LayoutNearlyAligned` | 同级节点的边缘、中心或间距相差 1 到 3 px（信息级）。 |
| `DUI8006` | `LayoutBreaksAtSize` | 在所要求的其他视口尺寸之一上出现布局问题，而第一个尺寸没有。 |
| `DUI8007` | `LayoutLowContrast` | 文本与背后内容的对比度低于 3 : 1（仅预览）。 |
| `DUI8008` | `LayoutOutsideFrame` | 节点绘制超出所在面板或卡片；带 `Bleed` 标签的节点及其内容除外。 |
| `DUI8009` | `LayoutCoversText` | 不接收指针的视觉元素画在文本之上盖住字形，或文本横跨其下的小图形边缘；带 `Bleed` 标签的节点除外。 |
| `DUI8010` | `LayoutUnbalanced` | 内容偏向一侧或留出大片空白的面板（信息级）。 |

编辑期会直接失败的布局相关错误：

- `DUI5022`：容器类型的节点又写了第二个布局容器。
- `DUI5003`：父节点不排布面板，子节点却写了 `@slot` / `@fill`。
- `DUI4001`：用绑定给 `@slot Size` 赋值；它是单个值，只能写 `=`，要绑定请分别绑 `MinDesiredSize` 和 `MaxDesiredSize`。
- `DUI5002`：把只属于视觉或容器的属性写到不含该对象的节点上（例如在 `Widget` 上写 `bRaycastTarget`）。

上游的 Lex 布局家族（FlexBox、Grid 以及对应的自身布局）已从插件中删除，没有重定向表；用它们布局的树需要手动重新布局。迁移说明见[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)。
