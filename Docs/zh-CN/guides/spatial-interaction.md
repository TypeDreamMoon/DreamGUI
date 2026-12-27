---
title: 空间交互区域
description: 在移动物体上放置可点击的标签或控件蓝图，响应指针输入，并在表面命中处提供操作。
---

使用 **Dream Spatial Interaction** 可在单个 Actor 上获得一组可单独点击的面板。例如，一台机器可以有一个电源按钮、一个在 `.dui` 中制作的显示器以及机壳上的涂装菜单。该组件在游戏开始时创建世界控件。区域设置和控件类保存在关卡中。

使用 [3D Designer](../tools/spatial-designer.md) 在关卡编辑器中编辑锚点。要让标签在相机转动时避开其他标签，可将区域与 [标注放置](spatial-callouts.md) 结合使用。

<a id="place-a-button"></a>

## 放置按钮

1. 将 **Dream Spatial Interaction** 添加到 Actor。将其附加到要跟随的网格体，或显式设置 **Target Component**。若两者都未设置，该组件使用 Actor 的根组件，再退回到自身。
2. 添加一个 **Zones** 条目。将 **Id** 设为 `Power`，**Label** 设为 `Start`，**Action** 设为 `StartMotor`。为每个区域指定各不相同且非空的 ID。某个 ID 的第一个有效条目拥有该面板。
3. 将 **Size** 设为 `(200, 64)`，**Anchor → Scale 3D** 设为 `(0.1, 0.1, 0.1)`。在缩放为单位值的父级下，这会得到一个 20 × 6.4 cm 的按钮。其中心即锚点，局部 +Y 向右，+Z 向上，−X 朝向观察者。将其放置在紧贴表面之外。对于移动手柄上的开关，请在锚点上输入其插槽或骨骼名称。
4. 留空 **Widget Class** 即使用内置按钮。**Color** 设置其背景。**Label Font** 应用于内置标签和菜单行。请选择覆盖你发布的每种语言的字体。标签应保持简短，以便在一行内显示。较长的标题会使用省略号。
5. 绑定 **On Zone Activated**。根据动作名称分支以启动电机，然后以 ID `Power`、新标签和新颜色调用 **Set Zone Appearance**。空动作默认为区域 ID。

若要改用完整控件，请在 **Widget Class** 中选择编译后的 DreamGUI 控件蓝图。这包括带有 [`.dui` 源](../language/index.md) 的蓝图。将其内容根设为 `: Fill`，使其跟随区域大小。使用 **Get Zone Widget** 并将结果转换为该类以更新它。该类控制自身的文本、颜色和子事件。区域在根处接收事件，包括从子级冒泡上来的事件。消耗点击的子控件可以处理自己的命令，而不会同时激活区域。

<a id="offer-a-choice"></a>

## 提供选项

对于涂装选择器，将 **Context Actions** 设为两个条目，其 ID 分别为 `Ocean` 和 `Coral`。为每个条目指定本地化标签和颜色。右键单击、按住，或调用 **Show Zone Context** 可在按钮旁打开选项。菜单跟随面板。在区域上设置 **Context on Left** 可在左侧（局部 −Y）打开其菜单，在组件上设置 **Context Close Label** 可自定义最后的 **Close** 行。该行会关闭菜单而不发出命令。

| 事件 | 监听器接收到的内容 |
| --- | --- |
| **On Zone Hover Changed** | 区域 ID、进入或退出标志以及指针数据 |
| **On Zone Activated** | 区域 ID、主要动作名称以及指针数据 |
| **On Zone Held** | 达到输入用户的长按阈值时的区域 ID、主要动作名称以及指针数据 |
| **On Context Action** | 区域 ID、所选动作（包括其 ID、标签和线性颜色）以及指针数据 |

已开始的拖动会阻止长按。长按后释放不会同时触发区域的主要命令。菜单在 **On Context Action** 运行前关闭，因此处理程序可以打开下一个菜单。在该处理程序中将所选颜色或命令应用到游戏对象。

要在裸几何体上打开同样的菜单，请执行游戏玩法追踪，并将阻挡命中和选项传递给 **Show Context at Hit**。如果处理程序需要，请在调用的蓝图中保留命中或材质插槽。此菜单报告空的区域 ID。它跟随命中的组件或骨骼，沿撞击法线朝向，并起始于距表面 0.5 cm 处。**Surface Menu Scale** 设置每设计单位对应的厘米数。目标缺失、起点穿透、法线无效或列表中没有可用 ID 时，操作会失败且不会替换现有菜单。每个组件拥有一个菜单。调用 **Dismiss Context** 可显式关闭它。

<a id="update-zones-at-runtime"></a>

## 在运行时更新区域

C++ 项目将 `DreamGUIExtensions` 添加到模块依赖项，并包含 `Extensions/DreamSpatialInteractionComponent.h`。此处 `Spatial` 是 Actor 的交互组件，`Mesh` 是目标场景组件。

```cpp
Spatial->TargetComponent = Mesh;
FDreamSpatialZone Paint;
Paint.Id = TEXT("Paint");
Paint.Label = NSLOCTEXT("Workshop", "Paint", "Paint");
Paint.Anchor.SocketName = TEXT("PaintPoint");
Paint.Anchor.Scale3D = FVector(0.1);
auto& Ocean = Paint.ContextActions.AddDefaulted_GetRef();
Ocean.Id = TEXT("Ocean");
Ocean.Label = NSLOCTEXT("Workshop", "Ocean", "Ocean");
Ocean.Color = FLinearColor(0.015f, 0.24f, 0.48f);
Spatial->UpsertZone(Paint);
```

- **Upsert Zone** 按 ID 添加或替换一个条目。**Remove Zone** 释放其面板。使用 **Set Zone Enabled** 可让面板保持可见同时禁用输入。**Set Zones Visible** 隐藏或显示该组，并在隐藏时关闭任何已打开的菜单。
- 该组件在物理之后解析 [锚点](spatial-anchors.md)。插槽缺失或表面不可用时会隐藏面板，直到再次成功解析。直接更改锚点在下一个 tick 生效。**Set Zone World Transform** 将世界姿态转换回现有附加关系并更新活动面板。
- 直接编辑数组、控件类、标签或字体后，调用 **Refresh Zones**。它会保留 ID 和类相同的现有实例，关闭区域菜单，并将嵌套的刷新请求合并到下一个 tick。停用和销毁会释放生成的面板。专用服务器不会创建任何面板。
- **Hit Test Zones** 沿世界射线返回在给定厘米范围内的最近的已启用且可见的矩形。它忽略场景遮挡和子可视形状。使用常规 DreamGUI 世界射线投射器进行指针分发，使用 [表面拾取器](spatial-anchors.md#pick-with-a-pointer-or-aim-ray) 处理网格体三角形。
- 每个区域拥有一个世界画布。使用 [空间布局](spatial-layouts.md) 进行放置，并在添加大量被动标记之前查阅 [世界性能](world-performance.md)。
