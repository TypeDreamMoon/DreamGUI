---
title: 空间布局
description: 在网格、弧线、球体、螺旋、样条线或网格体上排列 DreamGUI 交互区域。预览所有放置结果，并一起应用。
---

<a id="make-a-curved-menu"></a>

## 制作弧形菜单

在 Actor 上添加一个 **Dream Spatial Interaction Component**。为其设置五个具有不同 ID 的区域，并为每个区域分配标签和操作。将该 Actor 置于观看弧线的中心。观察者沿目标的局部 +X 轴方向观看。

在 **DreamGUI 3D Designer** 中，选择该 Actor 并展开 **Arrange all zones**。选择 **Cylinder** 并输入下方数值。**Preview** 会在关卡视口中显示参考线，**Clear preview** 会将其移除，而 **Apply to all** 会在单个撤销事务中写入放置结果。

要在蓝图中排列同一菜单，请使用 **DreamGUI → Spatial → Layout** 下的节点。

1. 创建一个 **Dream Spatial Layout Settings** 值。选择 **Cylinder**，将 **Radius** 设为 480，**Start Angle** 设为 −60，**Sweep Angle** 设为 120。若要生成一行，请将 **Columns** 保留为零。
2. 调用 **Compute Spatial Layout**，传入该组件和这些设置。在每个返回的世界位置绘制调试点。中间面板位于目标前方 480 cm 处，两端面板分别位于两侧 60 度处。
3. 调用 **Apply Spatial Layout**，传入相同的输入。根据其返回值进行分支。失败时，显示 **Out Error**。诸如 `Zone [3]` 之类的投影错误会标识第四个数组条目。

两个调用都会按顺序使用组件现有的 `Zones` 数组，包括已禁用的区域。为每个区域提供唯一且非空的 ID，以便交互组件可以显示它。应用会一起替换所有锚点并刷新组件。它会保留每个区域的世界缩放、尺寸、ID、控件、标签、颜色、操作和启用状态。应用新布局会替换之前的插槽、骨骼和表面绑定。

<a id="choose-a-shape"></a>

## 选择形状

面板的正面为 −X，右侧为 +Y，顶部为 +Z。**Flip Facing** 会绕面板自身的上轴将其翻转。除样条线外，**Center** 是沿解析后的目标未缩放轴以厘米为单位的偏移，而 **Rotation** 则围绕该中心旋转布局。在放置时，半径和间距均以世界空间厘米为单位，即使目标已缩放也是如此。间距按中心到中心测量。请为缩放后的区域宽度和高度留出空间。

| 布局 | 放置和朝向 |
| --- | --- |
| Grid | 行沿 −Z 向下排列。列沿 +Y 方向排列。Spacing X 和 Y 设置两个节距。较短的最后一行保持居中。 |
| Radial | 位于 YZ 平面内的直立菜单。零度为 +Y，90 度为 +Z。所有面板均面向 −X。 |
| Cylinder | 每一行从 +X 向 +Y 绕 Z 轴环绕。面板面向轴线。Spacing Y 设置行距。 |
| Sphere | 各行围绕赤道跨越指定的 Latitude Span。每一行跨越水平弧段。面板朝向中心。 |
| Helix | 面板朝向 Z 轴，每步按 Spacing Y 上升。720 度的扫掠形成两圈，并包含处于不同高度的两端。 |
| Spline | 沿样条线按距离采样。面板的右侧沿切线方向。Center 在样条线坐标系中偏移每个点，Rotation 则在局部调整其面板。 |
| Mesh Surface | 沿网格体的 +X 轴投影网格。面板朝向入射射线，并遵循表面法线。 |

**Columns** 为零时，对于网格、网格体投影和球体，会选择区域数量平方根的上取整值。圆柱体默认使用一行。每个弯曲行会将其自身的条目分布在整个弧段上。负扫掠会反转顺序。开放弧段包含两个端点，单个条目则位于中点。整圆和闭合样条线会省略重复的端点。对于具有多行的球体，请使用严格介于 0 和 180 度之间的纬度跨度。

<a id="attach-to-a-spline-or-mesh"></a>

## 附加到样条线或网格体

对于样条线，将交互组件的 **Target Component** 设置为该样条线本身，以使每个锚点保持附加在其采样距离处。更改样条线长度后重新应用，以再次均匀分布区域。样条线至少需要两个点以及正长度。

对于刚性表面，将 **Target Component** 设置为静态网格体组件。从小于可见面的网格开始。每条射线从单元格后方半个 **Projection Range** 处出发，延伸到前方相同距离处。它取最近的三角形，并沿法线向入射侧移动 **Surface Offset** 厘米。默认间隙为 1 cm。翻转面板后，间隙仍保持在相同一侧。

- 未设置 **Surface Snapshot** 时，投影会在每次布局调用时读取驻留且可供 CPU 访问的 LOD 0。对于烘焙构建，请在网格体上启用 **Allow CPU Access**。
- 对于程序化表面，构造一个 `Dream Spatial Surface Snapshot`，并使用局部顶点和从零开始的索引三元组调用 **Build Triangles**。将 **Surface Snapshot** 设置为该对象。也可以使用 **Build Static Mesh** 缓存静态 LOD。当快照相对于单独的网格体组件为局部空间时，提供 **Surface**。否则，其坐标相对于交互目标为局部坐标。
- 同一目标上的命中会存储三个三角形位置和重心权重。它会跟随组件的刚性运动。更改几何体后，请重新构建快照并重新应用。

显式指定的样条线或表面优先。若未指定，则布局使用兼容的目标或所有者上的第一个兼容组件。存在多个候选时，请显式设置来源。当由单独的组件提供样条线或网格体时，结果会相对于交互目标进行烘焙。移动该单独来源需要再次应用。

<a id="c-and-undo"></a>

## C++ 与撤销

从 `DreamGUIExtensions` 模块中包含 `Extensions/DreamSpatialLayout.h`。本示例使用一个带有现有区域的组件。

```cpp
bool ArrangeMenu(UDreamSpatialInteractionComponent* Menu, FString& Error)
{
    FDreamSpatialLayoutSettings Settings;
    Settings.Layout = EDreamSpatialLayout::Cylinder;
    Settings.Radius = 480.;
    Settings.StartAngle = -60.;
    Settings.SweepAngle = 120.;
    return UDreamSpatialLayoutLibrary::ApplySpatialLayout(Menu, Settings, Error);
}
```

请使用游戏线程和 1–4096 个区域。每个之前的锚点都必须能够解析，以便保留其缩放。无效设置、不可用的来源或任何未命中的射线都会使所有锚点保持不变。失败的 C++ 预览也会使之前的输出数组保持不变。对于编辑器操作，请开始一个 `FScopedTransaction`，在应用前对事务性组件调用 `Modify()`，失败时取消，并在成功时通知编辑器 `Zones` 更改。
