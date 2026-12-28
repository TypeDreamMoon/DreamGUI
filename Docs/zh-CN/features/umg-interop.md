---
title: "在 DreamGUI 中嵌入 UMG"
description: "说明如何用 NativeWidgetHost 把 UMG 控件渲染成 DreamGUI 几何、转发指针输入并放进正确的布局位置，包括步骤、验证、世界与分辨率限制，以及和 UMGParity 对照表的关系。"
---

DreamGUI 的控件树不能直接挂上 UMG 控件：两边的对象模型、布局和输入是两套系统。如果项目里已经有一块 UMG 界面需要保留——一个引擎控件、一个插件面板，或者一个纯 Slate 的编辑器表面——可以用渲染目标把它的画面接到 DreamGUI 的几何里。这个桥接是单向的画面嵌入，不是布局混合：UMG 控件被画进一张纹理，再作为 DreamGUI 的视觉元素显示，DreamGUI 的布局推不进它内部，它的内部也不会反过来推动 DreamGUI 的布局。

这一页从三个类的分工讲到操作步骤和验证；在 `.dui` 中添加节点的写法见[用 `.dui` 文本编写界面](../authoring/dui.md)，布局约束见[布局容器、锚点与枢轴](../authoring/layout.md)。

<a id="three-classes"></a>

## 三个类的分工

| 类 | 角色 | 说明 |
| --- | --- | --- |
| `UDreamUMGWidget` | 视觉组件 | 把 `UUserWidget`（也可以是一个裸的 `SWidget`）渲染到渲染目标，再作为 DreamGUI 自己的几何体绘制；在 `.dui` 里的视觉标签是 `UMGWidget` |
| `UDreamUMGWidgetInteraction` | 行为组件 | 把 DreamGUI 表面收到的指针事件转发给被托管的 UMG 控件 |
| `UDreamNativeWidgetHost` | 控件（`.dui` 标签 `Native.NativeWidgetHost`） | 继承 `UDreamUIControl`，把实例化、渲染、输入转发和尺寸设置包成一个节点；日常使用只需要它 |

`UDreamNativeWidgetHost` 是 DreamGUI 层级里的一个“洞”，由一个 UMG 控件填上。它的方向和 UMG 自带的 `NativeWidgetHost` 相反：那边是用 UMG 控件包住原始 Slate 控件，这里是 DreamGUI 树在外层，保留项目已有的 UMG 或 Slate 内容。Host 暴露只读的 `HostNode` 与 `HostVisual`，让需要访问底层桥接的代码可以拿到底层节点和视觉组件。

如果只需要最底层的能力，也可以自己把 `UDreamUMGWidget` 作为视觉挂到一个控件上，再配上 `UDreamUMGWidgetInteraction`，并自己决定尺寸；这三件原本就是作者手动添加、连接和定尺寸的组件，Host 只是把它们合成了一个控件。裸 `SWidget` 只能走这条底层路径，Host 的 `WidgetClass` 只接受 `UUserWidget` 的子类。

<a id="using-the-host"></a>

## 使用 NativeWidgetHost

<a id="steps"></a>

### 步骤

1. **准备 UMG 控件类。** 创建一个 `UUserWidget` 子类（蓝图或 C++），把它当作一块固定尺寸的界面来设计：它拿到的画布大小就是 Host 控件的矩形，里面不要假设自己铺满整个视口，也不要假设外层是 UMG 的某个面板。需要引用游戏数据时，在客户端真正创建它之后再赋值。
2. **在 DreamGUI 树里添加宿主。** 在控件蓝图的 `.dui` 里写一个 `Native.NativeWidgetHost` 节点，或在设计器的控件面板里添加同名控件。节点的尺寸、锚点、边距和槽位按普通 DreamGUI 控件设置；它如何被父面板摆放，由父面板决定。
3. **指定 UMG 类。** 在细节面板里把 `WidgetClass` 设为第 1 步的类，也可以用蓝图或 C++ 的 `SetWidgetClass`。`WidgetClass` 为空时 Host 是一个空洞，不绘制任何东西；在运行时替换 `WidgetClass` 会重新实例化被托管的控件，设为空则清空这个洞。
4. **决定分辨率与底色。** `ResolutionScale` 默认 1，表示一个本地单位对应一个渲染目标像素；`BackgroundColor` 默认透明，决定被托管控件没有绘制的地方透出什么颜色。这两个属性都会立即推送到宿主视觉。
5. **按需调整布局。** 先让宿主在 DreamGUI 里占好区域，再看 UMG 内容在该区域、该分辨率下是否合理。若 UMG 内容显得模糊，优先提高 `ResolutionScale`；若只想要更省内存的预览，可以降低它。Host 没有样式项，`ResolutionScale` 也不在样式表里。
6. **验证交互。** 进入 PIE，用鼠标点击、悬停、拖动并滚动 Host 上的 UMG 内容；在支持触摸的设备或输入模拟下用触点拖动，检查 UMG 的 `ScrollBox` 一类靠触点工作的控件是否能平移。确认 Host 没有被父级裁剪遮罩、禁用状态或透明命中层挡住。

一个最小的 `.dui` 节点长这样；`WidgetClass` 是 `TSubclassOf<UUserWidget>` 属性，既可以在细节面板中选类，也可以由蓝图或 C++ 设置：

```dui
Native.NativeWidgetHost MapHost {
    AnchorData.SizeDelta = (800, 450)
    ResolutionScale = 1
}
```

<a id="properties-and-functions"></a>

### 常用属性与函数

| 成员 | 类型 / 返回值 | 说明 |
| --- | --- | --- |
| `WidgetClass` | `TSubclassOf<UUserWidget>` | 要实例化并绘制的 UMG 类；默认空，为空即空洞 |
| `ResolutionScale` | `float` | 一个本地单位对应的渲染目标像素数，默认 1；保真度与内存的取舍 |
| `BackgroundColor` | `FLinearColor` | 渲染目标在被托管控件背后清成的颜色，默认透明 |
| `HostNode`、`HostVisual` | `UDreamWidget` / `UDreamUMGWidget` | 只读；节点与底层桥接视觉，供访问未包裹的能力 |
| `GetHostedWidget()` | `UUserWidget*` | 桥接创建的实例；没有世界或没有类时为 null |
| `SetWidgetClass`、`SetResolutionScale`、`SetBackgroundColor` | — | 运行时设置；类变化会重新实例化 |

<a id="rendering-layout-input"></a>

## 渲染、布局与输入边界

<a id="rendering-and-layout"></a>

### 渲染与布局

被托管的 UMG 控件按 Host 控件的尺寸画进一张渲染目标，然后作为 DreamGUI 的几何体绘制。这意味着：

- **单向布局。** UMG 的内容按它自己的布局规则排列，并且只知道 Host 给它的这块区域；它无法让外层 DreamGUI 控件变大或重新排布，DreamGUI 的布局系统也无法读取它内部的控件树或参与其排布。想要两者的尺寸联动，需要在外层用 DreamGUI 的属性或绑定来同步尺寸。
- **需要一个世界。** 实例化 `UUserWidget` 需要世界。没有世界时（无头测试，或者设计器中不构建世界的部分），Host 节点仍然存在、有尺寸、有位置，但什么都不绘制，`GetHostedWidget()` 也返回 null；有世界、但 `WidgetClass` 为空时同样没有控件。这和 UMG 自己的世界空间 `WidgetComponent` 是同一种取舍。
- **一张宿主一张目标。** 每个 Host 都有自己的 UMG 实例和渲染目标，需要创建、清屏和合成。数量多时先评估内存与绘制开销，再决定是否提高 `ResolutionScale`。
- **排序与后处理。** Host 作为 DreamGUI 视觉参与所在画布的绘制；它不进入引擎的 UMG 层级，也不参与 UMG 的 ZOrder。屏幕空间与渲染目标画布的渲染路径见[渲染、混合、遮罩、渐变与效果](rendering.md)；世界空间里如何挂载由外层控件决定，见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。

<a id="input-forwarding"></a>

### 输入转发

Host 会自动处理输入转发。表面上的每个 DreamGUI 指针都作为一个独立指针转发给被托管的 UMG 控件：鼠标作为 Slate 的光标，每根手指作为一个触点，因此 UMG 的 `ScrollBox` 一类按触点平移的控件可以工作。多个 `UDreamUMGWidgetInteraction` 可以共用一个 `VirtualUserIndex`，但同一时间只能有一个占用那个模拟光标，由每个世界一个的 `UDreamUMGWidgetInteractionManager` 仲裁；把多个 Host 配成同一个虚拟用户索引时要预期到这种互斥。

输入只有在 DreamGUI 侧先命中 Host 时才会到达 UMG：Host 被禁用、被裁剪、尺寸为 0、被别的视觉挡住或所在区域不在可交互视口内时，转发不会发生。分屏时每个本地玩家有自己的视口与指针，给 Host 安排位置与玩家时按本机玩家处理；相关概念见[输入、焦点导航、拖放与弹层](input.md)。

<a id="umg-over-dreamgui"></a>

## 另一个方向：UMG 叠在 DreamGUI 上

如果不把 UMG 嵌进 DreamGUI，而是让两套界面共用同一个视口（例如 UMG 的层画在 DreamGUI 画布上方），处理的是输入归属，而不是渲染目标桥接：

- 打开 Slate 输入源（项目设置里的 `bUseSlateInputSource`，默认关闭）后，指针落在绘制于视口上层的 UMG 控件上时，以及某个 UMG 控件持有键盘焦点时的按键输入，都不再归 DreamGUI 管。
- 当玩家拥有 DreamGUI 焦点或 Tab 停靠点时，`UDreamGameViewportClient` 会从裸视口接管 Slate 自身的导航（Tab、方向键），这样 Slate 不会把焦点移进上面的 UMG 层。
- 输入模式与键盘字符输入的完整配置见[配置键盘字符输入与输入模式](../start/keyboard-input.md)；合并两套 UI 的输入设置时，以这些边界为准。

这条路径不会把 UMG 放进 DreamGUI 的树，也不受 Host 的分辨率和宿主尺寸约束；它解决的是“两套界面同时显示时谁接收输入”。

<a id="limits"></a>

## 限制与失败面

- **不能混排布局。** 这是本桥接的核心限制，不是配置项。需要 UMG 参与 DreamGUI 的布局容器、让 DreamGUI 控件出现在 UMG 内部，或者让两棵树互相绑定，都不属于 Host 的能力。
- **UMG 资产不能转换。** `DreamUIConvertBlueprints` 转换的是设计器搭建的 `UDreamWidgetBlueprint`，不是引擎的 `UWidgetBlueprint`；UMG 的控件、样式和绑定不能直接变成 `.dui`。想在 DreamGUI 中使用 UMG 界面，只有嵌入渲染这一条路；转换步骤与适用对象见[把设计器搭建的控件蓝图转换成 `.dui`](../authoring/convert-to-dui.md)。
- **没有世界就不绘制。** 无头测试、不构建世界的设计器预览里，Host 存在但为空洞；不要把这当成 UMG 类加载失败。检查 `GetHostedWidget()` 是否为 null，以及世界是否可用。
- **指针转发有归属仲裁。** 多个 `UDreamUMGWidgetInteraction` 共用 `VirtualUserIndex` 时同一时间只有一个能占用虚拟光标。需要多个独立指针或分屏玩家时，为它们配置不同的虚拟用户索引。
- **性能与清晰度由 `ResolutionScale` 权衡。** 每个 Host 是一张渲染目标；分辨率过高会同时增加 GPU 内存和合成开销，过低会在 UI 放大或高 DPI 下变糊。这个属性不在 DreamGUI 样式表里，需要按每个 Host 单独设置；更换屏幕 DPI 或显示比例后应重新检查清晰度。
- **UMG 自己的行为不由 DreamGUI 接管。** 被托管控件里的动画、焦点、输入和布局按 UMG 的规则运行；DreamGUI 的 Tab 导航、模态、弹出层和输入模式不自动套到它内部。若 Host 里的控件需要键盘或文本输入，先按 Slate 输入源与输入模式的说明确认输入路径。
- **平台验证范围。** DreamGUI 1.1.0 的发布与验证目标是 Win64；UMG 互操作的行为在控件头文件与官方手册中有定义，但没有单独的跨平台验证记录，平台边界见[打包、平台与已知限制](../troubleshooting/platforms.md)。

<a id="umg-parity"></a>

## 与 UMGParity 的关系

`Resources/UMGParity/` 下按 UMG 类各有一张 JSON 对照表，记录 DreamGUI 自己的一套控件与 UMG 的同名成员是什么关系。每一行只有一个结论：

- `adopt`：同名同义；
- `map`：在 DreamGUI 这边换了名字或换到另一个类型上，并写明目标；
- `reject`：DreamGUI 这边刻意没有，并给出结构性理由，例如程序化矩形没有自己的材质实例，所以 `Border` 的 `SetBrushFromMaterial` 一类函数被拒绝。

自动化测试（`DreamGUI.UMGParity.*`）会拿这些表和 UMG 自己的反射做双向核对，本站的[API 参考](../Reference/index.md)也在每个类的末尾附上这份对照。它描述的是**用 DreamGUI 自己的控件重写 UMG 风格界面时**哪些词汇能对上、哪些 API 被有意舍弃；它既不是转换器，也不会改变被 Host 嵌入的真实 UMG 控件的行为。需要保留真实 UMG 控件或其行为时用 `UDreamNativeWidgetHost`；把界面改写成 DreamGUI 控件时，再查对照表并接受被标记为 `reject` 的差异。控件库与样式的整体入口见[DreamUI 控件库](../authoring/controls.md)与[控件样式与样式表](../authoring/styles.md)。

<a id="verification"></a>

## 验证清单

1. **画面出现。** 进入 PIE，确认 Host 的矩形内出现 UMG 内容；如果为空，依次检查世界是否存在、`WidgetClass` 是否已设置、Host 的尺寸是否大于 0、它是否被父级裁剪或遮挡。
2. **尺寸变化。** 调整外层 DreamGUI 布局或视口比例，确认宿主矩形变化后 UMG 内容按新尺寸重排；它不会但也不应反向撑大外层控件。
3. **鼠标交互。** 在 Host 内点击 UMG 按钮、悬停、拖动并滚动列表，确认指针转发到了 UMG 控件，而不只是 DreamGUI 自己消费了事件。
4. **触摸交互。** 在有触摸输入的设备或输入模拟里用触点拖动 UMG 的 `ScrollBox`，确认触点被作为独立指针转发。
5. **分辨率。** 临时把 `ResolutionScale` 从 1 调到 2，确认内容变清晰、开销随之增加；再恢复。模糊通常来自分辨率不足，不是 DreamGUI 的采样模式。
6. **多玩家与多宿主。** 分屏或联机时在本地玩家各自的界面里验证 Host 的归属；多个 Host 共用 `VirtualUserIndex` 时确认只有一个获得虚拟光标。

排查时打开 `DreamGUI` 与 `DreamGUIEditor` 日志类别；`.dui` 编译诊断和通用排错入口在[诊断、日志与排错入口](../troubleshooting/diagnostics.md)与[诊断](../diagnostics/index.md)，控件类的属性和函数签名以[API 参考](../Reference/index.md)为准。
