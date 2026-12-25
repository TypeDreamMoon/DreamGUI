---
title: 世界 UI 性能
description: 决定何时更新世界面板，对重复的条形和图标进行分组，测量指针查询，并在同一项目中比较工作负载。
---

<a id="choose-a-representation"></a>

## 选择一种表示方式

| UI | 起点 | 需要检查的开销 |
| --- | --- | --- |
| 少量可交互的页面树 | [World Widget](../concepts/world-space.md) | 每棵树内部的布局、输入、文本和绘制调用 |
| 许多仅在近距离才需要细节的面板 | 使用 `WorldLODSettings.bEnabled` 的 World Widget | 逐面板分类、绑定轮询，以及溢出几何体周围的空白区域 |
| 密集的条形或图集图标集合 | 一个共享控件上的 `UDreamWorldBatch` 视觉元素 | 更新的块数量、共享裁剪和绘制顺序 |
| 本地玩家视口中固定大小的标签 | [托管标记](../concepts/screen-space-markers.md#managed-markers) | 可见实例、簇密度、分配预算 |
| 很少变化的曲面仪表板 | 使用 WhenRequest 的 [XR 表面](xr-panels.md) | 纹理内存、刷新开销和命中精度 |

<a id="control-the-cost-of-a-whole-panel"></a>

## 控制整个面板的开销

在 DreamUI World Widget 上设置 **World LOD Settings**。现有面板上该设置默认关闭。面板会在管理器轮询绑定之前检查所有本地视图，包括双眼。没有可用透视数据的视图会使面板保持完整细节。当前的聚焦、悬停、按压或拖动也会请求完整细节。`SetWorldInteractionPriority(true)` 可以在脚本化交互之前固定面板。使用后释放该固定。

| 状态 | 绘制和输入 | 调度的工作 |
| --- | --- | --- |
| 完整 | 作者设定的设置 | 正常轮询，以及每个 UI tick 一次内容回调 |
| 精简 | 作者设定的设置 | 进入时以及 ReducedRefreshInterval 之后，默认 0.1 秒 |
| 休眠 | 布局可见性被抑制，无命中 | 没有调度的内容回调或轮询的绑定求值 |

移动以全速跟随父级。调度的刷新控制轮询和 `OnWorldContentRefresh`。FieldNotify 事件、自定义游戏 tick、补间动画和外部代码仍可能执行工作。将开销大的汇总逻辑移入回调中。`RequestWorldContentRefresh()` 会请求一次完整更新，包括处于休眠状态的面板。

- 距离测量到根包围球体的近边缘。角度阈值使用其以度数为单位的直径。任一阈值都可能触发降级。设为零则禁用该阈值。
- 最近的相关视图决定层级。默认的精简阈值为 1500 单位或 3 度。按距离和角度大小休眠默认关闭。在所有视图之外时，休眠前有 0.2 秒的延迟。10% 的滞后带有助于防止在边缘附近反复切换。
- 对于超出边界的子级、效果和跟踪运动，增大 BoundsPadding。对于场景捕获或延伸任意远的几何体，禁用视图外休眠或保持面板不受管理。
- 对于 .dui 屏幕，使用 `UDreamWorldWidgetUserWidget` 作为页面父级。使用 `Shown <- ShowWorldDetails` 绑定细节组，使用 `Shown <- ShowWorldSummary` 绑定紧凑组。两者都是通知字段。现有类可以改为监听 `OnWorldLODChanged`。

<a id="submit-repeated-geometry"></a>

## 提交重复几何体

在一个画布下创建 `UDreamWorldBatch` 视觉元素。将带有唯一整数 ID 的 `FDreamWorldBatchItem` 记录发送到 `SetItems`。将中心放在 LocalTransform 中，宽度放在局部 Y 上，高度放在 Z 上。对于条形，指定 TrackColor、Color 和归一化的 Progress。对于图标，将 Shape 设为 Icon 并提供 UVMin 和 UVMax。使用 `SetAtlas` 时，将 WhiteUV 指向白色色块的中心，以获得纯色条形。没有图集时颜色为纯色。对稳定的 ID 使用 `SetProgress`、`SetItemTransform` 和 `RemoveItem`。

该视觉元素保持插入顺序。每个网格段最多打包 2048 项，并将连续的静态记录按 128 一组分组，变化的记录按 8 一组分组。一次变更可以只修补受影响的块。`GetBatchStats` 报告提交和区段修补情况。对不同的裁剪、纹理或必须交错的内容使用不同的视觉元素。这些被动项没有单独的聚焦或指针命中。普通控件树保留其现有的绘制顺序和材质。

<a id="use-hardware-instances-instead"></a>

## 改用硬件实例

将 **Dream World Instances Component** 添加到场景 Actor。其 `SetItems`、`SetItemTransform`、`SetProgress` 和 `RemoveItem` 调用使用与批处理视觉元素相同的 ID 和项数据。它不需要画布。三个 UE 实例化静态网格体流分别保存条形轨道、非空填充和图标。使用 `GetInstanceStats` 检查这些计数。默认的引擎立方体和基础材质无需自定义美术资源即可显示进度。

对于自定义美术资源，使用居中的网格体调用 `SetAppearance`，沿 Y 宽 100 单位，沿 Z 高 100 单位，朝向 −X。默认深度 100 单位会变为 0.1 局部单位。使用支持实例化静态网格体的不透明或遮罩材质。实例顺序由引擎控制。与画布视觉元素不同，这些网格体没有 DreamGUI 裁剪、单独输入或稳定的半透明顺序。

| PerInstanceCustomData | 值 |
| --- | --- |
| 0–3 | 线性红、绿、蓝、alpha |
| 4–7 | 材质图集的 UV 最小值和最大值 |
| 8 | 填充的进度，否则为 1。填充已从其左边缘开始缩放。 |
| 9 | 0 轨道，1 填充，2 图标 |

<a id="pointer-cost"></a>

## 指针开销

`r.DreamUI.WorldRayIndex` 选择一个由世界指针共享的保守空间索引。将其设为 0 可与全量扫描进行比较。少量移动的根可以重新拟合边界。大量变更会重建索引。查询始终包含命中范围未知的根。它在窄相位测试之前恢复注册顺序，实时读取通道并保留世界遮挡。对于频繁变化的内容，既要测量节省的候选测试，也要测量维护开销。

在大型画布内部，`r.DreamUI.CanvasRayIndexMinVisuals` 会在达到 512 个视觉元素时启用单独的本地索引。设为零则保持扫描。居中的平面内旋转和缩放可以复用保守边界。索引会对小幅编辑重新拟合，并在批量布局变更时回退到扫描。范围未知的自定义几何体仍然适用。精确命中测试、原始注册顺序和世界遮挡仍决定最终结果。

对于一个测量区间，用两个 `UDreamBaseRaycaster::GetCanvasRaycastStats()` 快照相减。比较 `VisualsTested` 与 `Visuals`，并检查 `IndexBuilds`、`IndexReuses` 和 `IndexRefits`。`GatherCycles` 包含索引维护和候选收集。并行根各自贡献其经过的周期，因此请使用挂钟帧时间来判断总体收益。同时测试静止和移动的指针，包括指针保持不动时未命中变为命中的情况。

<a id="inspect-in-play"></a>

## 在运行时检查

在 Development 构建或 PIE 中运行这些控制台命令。它们在 Shipping 中不存在。

| 命令 | 结果 |
| --- | --- |
| `DreamUI.WorldStats` | 当前世界计数、LOD 轮询、标记池、稀疏上传，以及每个射线投射器的最后一次查询。进程计数器单独标注。 |
| `DreamUI.WorldStats csv` | 在日志中输出表头和一条样本。不会清除渲染计数器。 |
| `DreamUI.WorldDebug 1` | 最多 256 个世界面板和 256 个表面的边界。Full 为绿色，reduced 为黄色，sleeping 为红色，surface 为青色。 |
| `DreamUI.WorldDebug 2` | 还会显示缓存的射线和候选数量，以及 XR 命中点和法线。 |
| `DreamUI.WorldDebug 0` | 停止绘制叠加层。 |
| `DreamUI.Stats` | 各阶段耗时和渲染计数器。 |
| `DreamUI.Binding.Dump` | 哪些绑定被轮询以及原因。 |

相邻的材质、混合、纹理和遮罩差异是检查批次边界的线索。MeshRectCoveragePct 会累加裁剪后的局部矩形。使用 GPU 捕获来获取实际的过度绘制、着色开销和立体传输带宽。有关对比，请参见[可重复的 CPU 工作负载](../tools/bench.md#generated-world-workloads)。
