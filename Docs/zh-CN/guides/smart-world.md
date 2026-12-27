---
title: Smart World 标记
description: 在详细世界控件、共享条和图标几何体以及不透明硬件实例之间传递稳定的标记 ID。
---

<a id="smart-world-markers"></a>

# Smart World 标记

一支巡逻队可能有数千个生命条，而只有少数附近目标带有名称和按钮。将 **Dream Smart World Component** 添加到它们的公共场景 Actor。它会在一个 tick 中评估该集合。对于具有持久化树的单个面板，请参见 [世界 LOD](world-performance.md#control-the-cost-of-a-whole-panel)。

<a id="set-up-a-collection"></a>

## 设置集合

1. 为每个接触目标赋予一个稳定的整数 `Marker.Id`。将游戏状态保存在该键下。渲染器索引和活动控件可能在任意一次评估后发生变化。
2. 使用 `Dream Smart World Item` 调用 **Set Item** 或 **Set Items**。使用组件的局部空间。标记的中心是其变换原点。宽度沿 Y 轴，高度沿 Z 轴，其正面指向 −X。调用方提供旋转和缩放，包括任何 billboard 行为。
3. 仅当可接受内置的不透明外观时，才设置 **Allow Instances**。否则远距离路径会将标记保留在共享画布中。对于自定义 **Widget Class**，仅当简单的条或图标能在远距离传达所有必需信息时，才启用 **Allow Widget Summary**。
4. 使用 **Set Progress**、**Set Item Transform** 或另一个 **Set Item** 编辑现有标记。最后一个有效值生效。无效的大小、变换和非有限值会保留之前的记录不变。**Remove Item** 会立即停用某个键。**Clear Items** 还会释放所有池化和共享的呈现器。

示例使用 `DreamGUIExtensions` 模块以及名为 `Markers` 的已注册组件。

```cpp
#include "Extensions/DreamSmartWorldComponent.h"

FDreamSmartWorldItem Contact;
Contact.Marker.Id = 42;
Contact.Marker.LocalTransform.SetTranslation(FVector(600., 30., 180.));
Contact.Marker.Size = FVector2D(100., 8.);
Contact.Marker.Progress = 0.72f;
Contact.bAllowInstances = true;
Markers->SetItem(Contact);

// Later, when damage arrives
Markers->SetProgress(42, 0.45f);
```

默认 tick 在 Post Update Work 中运行。它使用最近的本地相机原点，包括分屏玩家和立体眼。距离以世界单位测量到标记中心。缺失或不完整的透视数据会请求完整细节，但仍受预算约束。要手动调度，请禁用组件 tick，并在移动相机后调用 **Refresh**，或使用所有相关的世界空间原点调用 **Refresh For Views**。空列表遵循缺失相机规则。该组件不执行线条追踪或游戏性剔除。当游戏逻辑或遮挡查询决定其应消失时，在记录上设置 **Visible**。

<a id="read-a-transition"></a>

## 解读过渡

| 距离递增，默认设置 | 请求的表示形式 | 渲染内容 |
| --- | --- | --- |
| 不超过 1,000 | 控件 | 带有自身画布和用户控件树的 [世界控件](../concepts/world-space.md) |
| 高于 1,000 至 3,000 | 批处理 | 一个用于被动条和图标的 [共享视觉](world-performance.md#submit-repeated-geometry) |
| 高于 3,000 | 允许时使用实例 | 用于轨道、非空填充和图标的 [UE 实例化网格体](world-performance.md#use-hardware-instances-instead) |

在 10% 迟滞下，返回的标记必须分别越过 2,700 和 900。距离与经过预算后保留下来的表示形式无关。远处的记录绝不会仅因附近接触目标借用了其槽位而振荡。Batch Distance 被钳制为至少等于 Full Distance。

**Full Budget** 默认为 24。锁定和必需的控件会优先占用槽位，且可能超出预算。可选槽位分配给 Priority 最高者，然后是最短距离，最后是最低 ID。超出的附近接触目标会保留批处理摘要。池化的内置呈现器在重新绑定之前会抑制渲染和输入。默认池可容纳八个。自定义树在降级时销毁，在升级时重新创建。

<a id="preserve-interaction-and-appearance"></a>

## 保留交互与外观

- 对活动根节点的聚焦、悬停、按下或拖动会保留它，即使可见性发生变化也是如此。在脚本化交互之前使用 **Set Interaction Lock**，之后释放它。在立即命中测试之前调用 **Refresh**。显式移除和拆卸始终优先。
- **Requires Input**、**Requires Material**、**Requires Clip**、**Requires Order** 以及任何非零的 **Sort Order** 都要求使用控件。即使没有这些标志，自定义控件也会以这种保守模式启动。这些标志描述需求。项目控件提供其材质、输入行为和裁剪。被动摘要无法与各个控件交错，无法保留私有裁剪，也无法接受输入。
- 对于自定义树，在评估后按 ID 读取 **Get Full Widget**。当返回的根节点发生变化时绑定数据，并按需更新项目的字段。根节点的大小设置为 `Marker.Size`。只有内置控件会自动绑定进度、色调和 UV。将其子级树视为归组件所有。对于按 ID 的回调或额外子级，请使用自定义类。
- **Set Atlas** 接收一个纹理以及用于实心条几何体的白色色块 UV。图集图标和半透明颜色会保留在画布上。内置实例网格使用三种固定颜色。如果精确色调很重要，请保持实例禁用。缺少实例流时会回退到共享批处理。
- 在刷新或拆卸回调之外的游戏线程上应用编辑。拒绝可重入的修改。隐藏整个组件、取消注册它或结束播放会释放所有呈现器，包括共享批处理树。记录会保留到下一次可见刷新。Actor 级别的隐藏在刷新期间检查。

<a id="inspect-the-result"></a>

## 检查结果

**Get Path** 描述某个 ID 的最新提交。未知和隐藏的 ID 都会报告 Hidden。使用 **Get Item** 区分两者。**Get Last Stats** 报告一次已完成的评估。

| 计数器 | 含义 |
| --- | --- |
| Items | Full + Batched + Instanced + Hidden + Failed |
| Locked, Forced Full | 交互保持和其他必需根节点，单独计数 |
| Budget Demotions, Instance Fallbacks | 降低细节或让标记保留在画布上的决策 |
| Transitions | 发生变化的路径，包括初始呈现 |
| Created, Reused, Pooled | 本次评估按来源统计的呈现器获取数以及当前非活动池的大小 |

C++ 调用方在检查指针后可以检查 `GetBatch()->GetBatchStats()` 和 `GetInstances()->GetInstanceStats()`。这些计数器描述游戏线程的记录和提交。实际绘制调用和时间需要 GPU 捕获。编辑器自动化过滤器 `DreamGUI.SmartWorld.` 涵盖迁移、指针捕获、池化、5,000 条记录的工作负载以及单次稀疏填充编辑。
