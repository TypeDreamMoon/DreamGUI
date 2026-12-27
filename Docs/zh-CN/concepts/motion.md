---
title: 动效
description: 弹簧偏移、FLIP 重排、池化行、屏幕与世界共享元素、交错入场、遮罩和材质参数，支持蓝图与 C++。
---

每个页面或列表使用一次 **Create Dream Motion**。将其返回值保存在蓝图变量中。时钟控件选择屏幕或世界的[暂停和时间膨胀设置](animation.md)。活跃的轨道共用一个 DreamTween 更新。当最后一条轨道结束时驱动器停止。使用 **Is Running** 判断是否还有轨道在运行。

在 C++ 中，将 `DreamGUI` 添加到模块依赖项，包含 `Animation/DreamMotion.h` 和 `Core/Components/DreamWidget.h`，并将 `UPROPERTY(Transient) TObjectPtr<UDreamMotion> Motion;` 保留在页面上。

```cpp
Motion = UDreamMotion::Create(Menu);
Motion->StaggerIn(Menu, FVector2D(0, -24), 0.30f, 0.04f);
Motion->Reveal(Title, EDreamClipMaskPattern::Linear, 0.36f);
```

`Menu` 的每个直接活跃子项起始时向下偏移 24 单位且透明。每个子项在其前一个之后 40 ms 开始。在其自身入场进行到 300 ms 时，子项恢复其原始不透明度和渲染偏移。偏移使用控件的局部平面，Y 轴正方向向上。持续时间为正数秒。延迟和交错步长可接受零。

<a id="steer-a-spring"></a>

## 控制弹簧

```cpp
const FDreamSpringParams Feel(1.f, 220.f, 24.f);
Motion->SpringOffset(Cursor, FVector2D(96, 0), Feel);
// A new selection, even while the cursor is still moving.
Motion->SpringOffset(Cursor, FVector2D(48, -40), Feel);
```

**Spring Offset** 接受一个绝对渲染偏移。在同一控制器上，第二次调用会保留两个轴上的当前位置和速度。可通过 **Get Spring Velocity** 查看速度，单位为每秒。深度保持不变。[DreamTween 弹簧](animation.md#springs-no-duration-and-a-retarget-keeps-the-velocity) 使用质量、刚度、阻尼和两个静止阈值。质量和刚度必须为正。阻尼为零可能使弹簧无限运行。静止时偏移保持在请求的目标值。

<a id="animate-a-rearrangement"></a>

## 为重新排列添加动画

1. 在旧布局仍可见时调用 **Capture Children**。
2. 编辑模型、移动子项或调整面板大小，然后在共同父项上调用 **Force Layout Prepass**。
3. 在下一次绘制之前调用 **Play Children**。

```cpp
Motion->CaptureChildren(Grid);
SortInventory();
Grid->ForceLayoutPrepass();
const int32 Moving = Motion->PlayChildren(Grid, 0.28f, 0.025f);
```

这就是 FLIP（First、Last、Invert、Play）。每个直接子项的首次绘制矩形通过 `WidgetGuid` 与新矩形配对。重建的子项可以通过保留其 GUID 来接管。没有 GUID 的运行时控件使用其自身的对象标识。重复的 GUID 会被跳过。新插入或移除的子项没有配对。返回值统计正在移动的子项数量。交错顺序遵循它们新的同级顺序。

只有渲染偏移和缩放会变化。锚点、布局缩放、槽位、渲染枢轴和深度保持其值。播放期间再次捕获会从当前绘制开始。如果播放期间可用空间发生变化，最后绘制的矩形将成为剩余时间的新起点。此效果应使用共同父项和平面行。在无关父项之间移动时，请使用共享元素。

<a id="virtual-lists-and-recycled-cells"></a>

### 虚拟列表与回收的单元格

排序后，池中的槽位可能显示不同的物品。可通过唯一且稳定的物品栏键（**Capture Item**、**Play Item**）或对象标识（**Capture Model**、**Play Model**）来捕获已实现的行。例如，在固定大小的装备窗口中使用来自 `DreamGUIControls` 的 `UDreamListView`：

```cpp
Motion->ClearCaptures();
for (int32 Index : VisibleIndicesBefore)
{
    Motion->CaptureModel(List->GetItemAt(Index), List->GetRowWidget(Index));
}
List->SetItemObjects(SortedItems);
List->ForceLayoutPrepass();
for (int32 Index : VisibleIndicesAfter)
{
    Motion->PlayModel(List->GetItemAt(Index), List->GetRowWidget(Index), 0.25f);
}
Motion->ClearCaptures();
```

每次成功查找都会消耗一个快照。在批次边界清除未使用的捕获。键持有弱引用。表示同一物品的替换对象需要一个持久名称键。切勿将显示索引或行指针用作物品 ID。

原生列表及其平铺和树形变体，以及 `UUIListEntry`，会在槽位更换物品时调用 **Recycle**。自定义池在重新绑定之前也应调用 `UDreamMotion::Recycle(Row)`。它会取消旧行整个子树中的动效，释放其覆盖值，并移除该槽位的自动子项捕获。显式的物品捕获会保留下来，以便同一物品可以移动到另一行。

<a id="share-an-element-between-pages"></a>

## 在页面之间共享元素

准备一个与图标使用相同图像的独立代理。将其放在两个页面之上，置于平坦的屏幕叠加层下，且位于任何滚动裁剪之外。保持其激活、排列大小非零、不旋转，初始为 **Hidden** 或渲染不透明度为零。在飞行期间保持两个页面控件存活并完成排列。由页面所有者决定落地后显示哪个页面。

```cpp
if (!Motion->SharedElement(InventoryIcon, DetailIcon, OverlayIcon, 0.35f, Player))
{
    // Neither end can be left hidden by an invalid initial projection.
    ShowDetailImmediately();
}
```

**Project Bounds** 将四个角投影到视口像素。屏幕画布提供其缩放和分屏原点。世界画布使用提供的玩家控制器或控件所属玩家。对于共享的世界面板，请显式传入本地玩家。任何位于相机之后的角、缺失的视图、渲染目标端点或缺失的屏幕叠加层都会阻止飞行。代理会跟随投影后的轴对齐边界。它不会重现透视失真，也不会捕获任一端点的纹理。

**Shared Element** 会使两端透明，并在移动期间抑制指针命中。代理从第一个投影矩形移动到实时目标，因此会跟随移动的相机或调整大小的目标。在同一代理上再次开始会从其当前位置接管。完成、取消、失去投影、回收或注销端点时，会恢复存留控件的可见性、不透明度以及代理的渲染变换。

<a id="material-and-mask-tracks"></a>

## 材质与遮罩轨道

- **Material Scalar** 和 **Material Vector** 会更新动态材质实例上已有的命名参数。传入拥有该效果的控件以及已分配给其视觉的实例。每个独立动画的视觉都应使用单独的实例。缺失的参数返回 false。完成时保留目标值，取消时恢复起始值。
- **Reveal** 驱动程序化裁剪遮罩（包括遮罩命中测试），然后将其释放回创作时设定的裁剪。可选择 Linear、Radial、Angular、Diamond、Blinds、Checker 或 Noise。已由其他行为驱动的裁剪不会被改动。柔和度被限制在 0 到 0.5 之间。

```cpp
Motion->MaterialScalar(Card, CardMaterial, TEXT("Glow"), 1.f, 0.2f);
Motion->MaterialVector(Card, CardMaterial, TEXT("Tint"), FLinearColor(0.3f, 0.8f, 1.f), 0.3f);
Motion->Reveal(Card, EDreamClipMaskPattern::Radial, 0.35f, 0.02f);
```

<a id="ownership-and-previews"></a>

## 所有权与预览

**Cancel** 停止使用指定控件的轨道。**Cancel All** 恢复临时覆盖值并清除快照。注销时钟控件会取消该组。每个动画属性只保留一个写入者。同一控制器上的布局移动、弹簧、入场或飞行会替换该控件上先前的移动。当外层行正在执行 FLIP 时，请将悬停缩放放在内部视觉上。

对于手动预览，请调用 `UDreamMotion::Create(Panel, false)`，保留返回的对象，并在游戏线程上调用 `Motion->Advance(DeltaSeconds)`。在释放手动预览之前，请调用 **Cancel All**。自动控制器需要一个带有 DreamTween 管理器的游戏实例。启动失败时返回 false 或计数为零。运行 `DreamGUI.Motion.` 进行无头测试，并在 Pie 预设中运行 `DreamGUI.Pie.MotionProjectsAWorldElementThroughTheLocalPlayerIntoAScreenOverlay` 以测试玩家摄像机路径。
