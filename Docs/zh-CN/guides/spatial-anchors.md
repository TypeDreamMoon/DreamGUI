---
title: 空间锚点与表面拾取
description: 将 DreamGUI 面板附加到组件、骨骼、样条线或三角形上。使用世界射线拾取刚性表面，或复用物理命中结果。
---

将 `FDreamSpatialAnchor` 与面板保存在一起，并在目标每次移动时将目标组件传递给 **Resolve Anchor**。**Resolve Actor Anchor** 使用 Actor 的根组件。如果 Actor 的网格是子组件，请直接传入该网格。C++ 调用方从 `DreamGUIExtensions` 包含 `Extensions/DreamSpatialAnchor.h`，并调用 `Anchor.Resolve(Target, World)`。仅当调用返回 true 时才使用结果。

<a id="choose-the-attachment"></a>

## 选择附加方式

| 模式 | 目标与输入 | 跟随目标的内容 |
| --- | --- | --- |
| 组件 | 任意场景组件。留空 `SocketName` 表示本地点，或指定插槽或骨骼名称。 | 组件或插槽变换，包括缩放。 |
| 样条线 | 样条线组件和以 cm 为单位的 `SplineDistance`。 | 切线坐标系，限制在样条线两端。点缩放被忽略。 |
| 三角形 | 组件和三个本地位置 `LocalA`、`LocalB`、`LocalC`。 | 所选面的刚性副本。 |
| 静态网格三角形 | 普通静态网格组件、`LODIndex` 和 `TriangleIndex`。 | 从所请求的渲染 LOD 读取的三个位置。 |
| 蒙皮三角形 | 蒙皮网格组件和相同的两个索引。 | 在 CPU 上根据当前骨骼姿势蒙皮的三个顶点。 |

所有三角形模式均按 A、B、C 顺序使用 `Barycentric`。例如，`(0.5, 0.5, 0)` 选择 AB 的中点。权重必须非负且总和为一。对于渲染 LOD，三角形 7 使用其索引缓冲区的条目 21、22 和 23。请保持此 LOD 固定。更改资产、拓扑或 LOD 可能使同一索引具有新的含义。

面板正面为本地 **−X**。在三角形上，它朝向绕序法线，当设置了 `bFlipNormal` 时反向。本地 **+Y** 沿 AB 方向。该坐标系由变换后的边构建，因此即使组件被不均匀缩放，其法线仍保持垂直。三角形偏移以世界厘米为单位，缩放独立于网格缩放。将 `LocalPosition.X` 设为 −1 可获得 1 cm 的间隙。`LocalRotation` 和 `Scale3D` 在附加坐标系中生效。在 C++ 中，`Anchor.SetFromWorld(Target, World)` 会更新三个偏移字段，同时保留附加关系。

<a id="pick-with-a-pointer-or-aim-ray"></a>

## 使用指针或瞄准射线拾取

1. 在蓝图中，使用 **Construct Object from Class** 并选择 **Dream Spatial Surface Snapshot**，然后将该对象保存在变量中。对于刚性网格，调用一次 **Build Static Mesh**。对于程序化网格，将组件局部位置和从零开始的索引三元组传递给 **Build Triangles**。可选的整数标签每个三元组取一个值。
2. 对玩家指针执行反投影，或使用控制器的瞄准位置和前向向量。使用组件、世界原点、世界方向和以 cm 为单位的最大距离调用 **Trace**。方向可以是任意非零长度。
3. 成功时，保存返回的锚点。最近的面从任一侧胜出，面板朝向射线原点。命中结果包含标签、原始三角形索引、权重、局部点、世界点、法线和距离。如有需要，请单独测试其他对象以进行遮挡检查。
4. 在目标移动后解析存储的锚点。更改几何体后，重建快照并重新拾取。仅移动不需要重建。重建失败时保留上一个可用的快照。

对于偶尔进行的拾取，**Trace Static Mesh** 在一次调用中构建并追踪临时快照。两种追踪路径都返回刚性 **Triangle** 锚点。要在每次解析时再次采样静态渲染缓冲区，请将返回的模式更改为 **Static Mesh Triangle**。对于程序化快照，调用方负责维护从源索引到渲染三角形的映射。

```cpp
FDreamSpatialAnchor Pick;
FDreamSpatialHit Hit;
if (Snapshot->Trace(Target, Origin, Direction, 1500., Pick, Hit))
{
    Pick.LocalPosition.X = -1.;
    FTransform World;
    if (Pick.Resolve(Target, World))
    {
        Panel->SetWorldTransform(World);
    }
}
```

如果游戏逻辑已经有阻塞性的 `FHitResult`，请调用 **Anchor From Hit** 并针对命中组件进行解析。它保留相对于命中骨骼或组件的撞击点和表面法线。起点穿透和缺少法线会失败。碰撞面编号可能与渲染三角形索引不同，因此此路径忽略它们。

<a id="data-and-timing"></a>

## 数据与时机

- 在游戏线程上使用这些 API。对于骨骼目标，在姿势更新后解析。对于移动的角色，插槽或骨骼是最经济的选项。蒙皮三角形仅使用骨骼权重。布料、变形目标、材质置换和 GPU 变形器不在此计算范围内。
- 对于静态快照和实时网格三角形，请在烘焙前在网格或所请求的 LOD 上启用 **Allow CPU Access**。所请求的 LOD 必须已驻留，并具有可供 CPU 读取的位置、索引和任何所需的蒙皮权重。在编译或流送期间以及缺少所需缓冲区时，这些函数返回 false。它们绝不会强制进行 GPU 回读或更改网格的 CPU 访问设置。
- 静态网格拾取使用 CPU 上可用的渲染索引缓冲区，对于 Nanite 它可能是回退网格。实例化网格组件和样条线网格组件需要调用方提供的、经过变换的三角形才能准确拾取。
- 无效目标、缺少插槽、奇异变换、空样条线或退化三角形会导致解析失败。C++ 解析失败时保留之前的输出不变。请决定是隐藏面板还是在下次更新时重试。关于调度大量面板组，请参见 [world performance](world-performance.md)。
