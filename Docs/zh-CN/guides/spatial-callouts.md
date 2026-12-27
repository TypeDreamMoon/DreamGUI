---
title: 空间标注
description: 让标签避开其他面板，将邻近目标分组，并在共享画布上绘制实线或虚线引导线。
---

使用 `UDreamSpatialCalloutSolver` 处理同一视图中一组投影点，例如爆炸视图模型上的零件。你的应用程序提供可见目标、测量得到的标签尺寸以及任何遮挡结果。求解器返回标签矩形和引导线几何体。控件、其文本及其交互由你负责。对于具有自动投影和页面池化的被动标记，请参见 [托管标记](../concepts/screen-space-markers.md#managed-markers)。

<a id="set-up-a-view-in-blueprint"></a>

## 在蓝图中设置视图

1. 使用 **Construct Object from Class** 创建 **Dream Spatial Callout Solver**。将其保存在视图的一个变量中。为每个本地玩家使用不同的求解器。
2. 在玩家的屏幕根画布上，为每个目标调用 **Project World to Anchored Position**。跳过失败的投影，包括位于相机后方的点。成功的位置以画布单位表示，从中心起算，Y 轴向上为正。为每个点分配一个稳定的整数 `Id` 和一个足够容纳最终标签（包括任何聚簇计数）的 `Size`。
3. 使用 **Make Box 2D** 构建 `SafeRect`。对于居中的 1,920 × 1,080 画布和 24 单位边距，使用最小值 (−936, −516) 和最大值 (936, 516)。以这些相同的坐标将现有面板添加到 `Reserved`。视图变化时更新两者。
4. 每个视图向 **Solve** 传递一次数组、设置和以秒为单位的帧时间。对于每个返回的 `Id`，将其中心锚定控件的锚定位置设为 `Center`，应用 `Size` 和 `Opacity`，并在 `Count` 大于 1 时显示它。隐藏结果中缺失的 ID 对应的控件。
5. 为标签后方的一个居中控件提供其单独的无纹理 [World Batch](world-performance.md)。在求解器上调用 **Make Leader Items**，使用正厚度、可见着色、零原点和关闭的 **Flip Y**。如果项目数量减少，调用 **Clear Items**，然后调用 **Set Items**。该批次会更新匹配的 ID，并保留缺失的 ID，直到你将其移除。

如果源使用左上角坐标且 Y 轴向下，则将所有求解器输入保持在该空间中。要在居中的批次上绘制，请传递画布大小的一半作为 `Origin` 并启用 `bFlipY`。将标签中心写入中心锚定控件时，应用相同的转换。

<a id="placement-rules"></a>

## 放置规则

- 较大的 `Priority` 优先，其次是较小的 `Id`。对于重复的 ID，按此顺序的第一个符合条件的条目胜出，并列时按输入顺序决定。为选中的项目赋予更高的优先级以保护其空间。
- 首选位置是 `Anchor + PreferredOffset`。求解器尝试反射偏移和附近位置，使每个矩形保持在 `SafeRect` 内并避开其自身的锚点。`Padding` 将标签彼此之间以及与保留区域分隔开。缩小 `SafeRect` 以获得外部边距。
- 保留的标签会首先尝试其相对于当前锚点的先前位置。`Response` 控制中心和透明度的指数平滑。将其设为零可实现即时运动。发生碰撞的阻尼位置会跳到其无遮挡的目标位置。在镜头切换时调用 **Reset**。
- 求解器每个标签最多检查 16 个位置，若没有一个合适则丢弃该标签。空间网格将矩形检查限制在邻近占用者，大型保留面板单独测试。引导线从 `Anchor` 经过 `Elbow` 延伸到标签边界上的 `Port`。它们可以穿过其他引导线或保留区域。将其绘制在标签和面板的后方。

<a id="distance-visibility-and-groups"></a>

## 距离、可见性与分组

| 设置 | 效果 |
| --- | --- |
| `bClampOffscreen` | 将安全中心到投影点的射线与安全边缘相交，并设置 `bOffscreen`。禁用则丢弃这些目标。 |
| `CompactDistance` | 达到或超过此距离时使用 `CompactSize`。使用 `bCompact` 将控件切换为图标或短文本。零则保留完整细节。 |
| `MaxDistance`, `FadeDistance` | 在最后 `FadeDistance` 个单位内淡出，然后在 `MaxDistance` 处丢弃标签。最大值为零则同时禁用两者。使用与输入 `Distance` 相同的单位。 |
| `OccludedOpacity`, `bDashOccluded` | 如果提供的 `bOccluded` 为 true，则乘以不透明度，并可选择将引导线设为虚线。不透明度为零会在打包前移除该目标。 |
| `ClusterRadius` | 当以设计单位计的正半径时，合并到第一个已放置的、具有相同非空 `Group` 且其显示锚点在范围内的代表项中。代表项保留其自身数据。 |

聚簇只计入其代表项。成员不会扩展半径。因此，随着视图移动，聚簇可能会拆分。要单独显示某个成员，请在求解前清除其 `Group`。

<a id="c-integration"></a>

## C++ 集成

将 `DreamGUIExtensions` 添加到模块依赖项中。在视图所有者上保留一个 `UPROPERTY(Transient) TObjectPtr<UDreamSpatialCalloutSolver> Solver;`，并在创建视图时赋值 `Solver = NewObject<UDreamSpatialCalloutSolver>(this);`。此辅助对象在所有标签之间共享一条引导线，并将它们的放置结果返回给调用方。

```cpp
#include "Extensions/DreamSpatialCallouts.h"

TArray<FDreamSpatialPlacement> UpdateCallouts(UDreamSpatialCalloutSolver& Solver,
    UDreamWorldBatch& Lines, const TArray<FDreamSpatialCallout>& Inputs,
    const FDreamSpatialCalloutSettings& Settings, float DeltaSeconds)
{
    auto Placed = Solver.Solve(Inputs, Settings, DeltaSeconds);
    FDreamWorldGuide Guide;
    for (const auto& Label : Placed)
    {
        Label.AppendLeader(Guide, 1.5, FColor::White);
    }
    if (Lines.GetBatchStats().ItemCount > Guide.GetItems().Num())
    {
        Lines.ClearItems();
    }
    Lines.SetItems(Guide.GetItems());
    return Placed;
}
```

`AppendLeader` 将放置不透明度应用于着色。单独对标签应用不透明度。对于密集视图，检查 `GetLastOverlapTests()` 以获取最近一次求解中精确矩形比较的次数。自动化筛选器 `DreamGUI.Spatial.Callouts` 涵盖打包、聚簇、运动、边缘投影、引导线几何和稀疏布局。
