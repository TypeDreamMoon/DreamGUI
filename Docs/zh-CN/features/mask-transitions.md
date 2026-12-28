---
title: "遮罩转场"
description: "用移动的遮罩显示或隐藏控件子树：十种预设与默认参数、Tween／属性轨道／蓝图驱动、交叉淡化与整屏转场、它驱动的裁剪遮罩、开销与边界，以 1.1.0 的实现为准。"
---

`UDreamMaskTransition`（显示名 *Mask Transition*，`DreamGUIExtensions`）是一个行为组件：它给控件及其整棵子树挂上一条随 `Progress` 移动的遮罩，把显现或隐藏做成擦除、开合、溶解或按纹理顺序展开。1.1.0 新增的裁剪遮罩形状、纹理与程序图案由它按进度自动驱动；静态遮罩本身见[裁切遮罩](rendering.md#clip-masks)，1.1.0 的变化见[1.1.0 的变化](../changelog/release-1-1-0.md)。

`Progress` 从 `0`（隐藏）走到 `1`（显示）；组件的默认值是 `1`，所以刚加上的转场不会藏住控件，要自己播放或设进度。`bInvert` 把含义反过来：`0` 显示、`1` 隐藏。它不修改控件自己的 `ClipMask`，而是在运行期通过 `UDreamWidget::SetDrivenClipMask` 驱动一份临时遮罩，停止驱动后控件回到自己的裁剪设置。

<a id="presets-and-parameters"></a>

## 预设与参数

<a id="presets"></a>

### 十种预设

| 预设 | 显示方式 | 读取的设置 |
| --- | --- | --- |
| `Wipe`（擦除，默认） | 一条直边从左向右扫过 | `Angle`（顺时针） |
| `Clock`（时钟） | 指针从十二点方向顺时针扫过 | `Centre`、`Angle` |
| `Iris`（圆形开合） | 圆从 `Centre` 张开；在任何宽高的控件上都是正圆 | `Centre` |
| `Diamond`（菱形） | 菱形从 `Centre` 张开 | `Centre` |
| `Blinds`（百叶窗） | `Count` 条百叶，每条从自己的左边打开 | `Count`、`Angle` |
| `Checker`（棋盘） | 横向 `Count` 格的棋盘，两色格子先后擦入 | `Count` |
| `Dissolve`（溶解） | 遍布各处的斑点，每个约 `Grain` 像素宽 | `Grain`、`Seed` |
| `Ink`（墨迹） | 一团墨从 `Centre` 晕开，边缘参差 | `Centre`、`Seed` |
| `Shatter`（碎裂） | `Count` 块碎片逐个出现，靠近 `Centre` 的先出现 | `Centre`、`Count`、`Seed` |
| `Texture`（纹理） | 按纹理某个通道给出的顺序：暗的先、亮的后，铺满矩形 | `Texture`、`Channel` |

`Wipe`、`Clock`、`Iris`、`Diamond`、`Blinds` 与 `Dissolve` 用程序图案；`Checker`、`Ink`、`Shatter` 先用代码生成一张顺序纹理，再以纹理模式读取，`Texture` 直接读你给的纹理。

<a id="parameters"></a>

### 公共参数

| 属性 | 默认 | 说明 |
| --- | --- | --- |
| `bEnabled` | `true` | 关闭后不管进度是多少都完整显示，用来对比有无转场。带 `DreamGUI_LayerToggle`，设计器层级和图层区里的“眼睛”也开关它（见[属性的 meta 标签](../tools/property-meta.md)）。 |
| `Progress` | `1.0` | 0 隐藏、1 显示（`bInvert` 时相反）；范围 0…1，带 `Interp`，可打关键帧。 |
| `Preset` | `Wipe` | 上表的预设。 |
| `Softness` | `0.08` | 移动边缘的宽度，占整个扫过范围的比例，0…0.5；`0` 是硬边。 |
| `bInvert` | `false` | 反相：随 `Progress` 增大按同一形状隐藏。显示时先出现的地方，在这里先消失；两种状态逐像素互补。 |
| `bReverse` | `false` | 反向走同一形状：擦除从右边开始、时钟逆时针、圆形从边缘向中心收拢。 |
| `Centre` | `(0.5, 0.5)` | 控件矩形内的相对坐标，`(0,0)` 左上、`(1,1)` 右下；供 `Clock`、`Iris`、`Diamond`、`Ink`、`Shatter` 使用。 |
| `Angle` | `0` | 顺时针角度（度），供 `Wipe`、`Clock`、`Blinds`；编辑器范围 −360…360，用 `AngleWheel:CW`。 |
| `Count` | `8` | 1…256：`Blinds` 的条数、`Checker` 的列数、`Shatter` 的碎片数。 |
| `Grain` | `4` | `Dissolve` 中一个斑点的像素宽度，最小 1。 |
| `Seed` | `0` | `Dissolve`、`Ink`、`Shatter` 的随机种子，最小 0。 |
| `Texture` | 空 | `Texture` 预设读取的顺序纹理；为空时 `MakeMask` 会把它当成 `Wipe`（见限制）。 |
| `Channel` | `Red` | 读纹理的哪个通道（`Alpha`、`Red`、`Green`、`Blue`、`Luminance`）。 |
| `bHitTestMask` | `true` | 中间状态是否按遮罩形状命中；只对程序图案的预设生效（见下）。 |

<a id="order-textures"></a>

### 自带生成的顺序纹理

`Ink`、`Shatter`、`Checker` 的纹理由组件自己生成，不拷任何外部素材；它们是 `PF_R16F` 单通道半精度浮点纹理，存在组件的 `OrderTexture`（`Transient`，`GetOrderTexture()` 可读取）：

| 预设 | 尺寸 | 采样 | 内容 |
| --- | --- | --- | --- |
| `Ink` | 256×256 | 双线性、钳制 | 多倍频噪声边缘的墨迹，从 `Centre` 晕开；取决于控件宽高比、`Centre`、`Seed`。 |
| `Shatter` | 512×512 | 双线性、钳制 | 抖动网格的 Voronoi 碎片，每块一个顺序值，靠近 `Centre` 的更低；取决于宽高比、`Centre`、`Count`、`Seed`。 |
| `Checker` | 64×64 | 最近邻、平铺 | 固定的两格瓦片；`Count` 只改平铺缩放，不重生成纹理。 |

只有这些影响内容的输入变化时才重建（宽高比按 0.01、`Centre` 按 0.001 取整做键）；纹理随组件存活，只在需要时生成一次。

<a id="driving"></a>

## 驱动方式

<a id="progress-tweens"></a>

### 设置与补间

- `Progress` 是 `Interp` 属性，可以直接在控件动画里打关键帧、用补间驱动，或者在蓝图里调用 `SetProgress`（钳到 0…1）。直接改字段后需要生效时调用 `Refresh()`；蓝图 setter 会自动 `Refresh`。
- `PlayForward(Duration = 0.5, Ease = InOutSine)` 把进度补到 `1.0`；`PlayBackward(...)` 补到 `0.0`；`PlayFromTo(From, To, Duration = 0.5, Ease = InOutSine)` 从指定的 `From` 补到 `To`。三者都返回 `UDreamTweener*`，可以用 `OnComplete` 接后续；新的 `PlayFromTo` 会先停掉上一个；`Stop()` 停掉正在播放的补间，进度停在当前位置。
- 注意 `PlayForward` / `PlayBackward` 的目标是固定的 `1` / `0`，不理会 `bInvert`：开了 `bInvert` 后，`PlayForward` 实际是在“隐藏”方向走，要显示控件用 `PlayBackward` 或直接 `PlayFromTo`。
- 世界里没有补间管理器（没有对象在跑 `UDreamTweenManager`）时，`Play*` 直接把进度设到终点并返回空指针。
- `bEnabled = false` 时组件立即停止驱动，控件完整显示；补间不受影响但看不出效果。重新打开后会按当前进度再建遮罩。

<a id="crossfade"></a>

### 交叉淡化

静态函数 `UDreamMaskTransition::CrossFade(From, To, Preset = Dissolve, Duration = 0.5, Ease = InOutSine)` 让 `From` 通过同一种形状让位给 `To`，返回推进两者的 `UDreamTweener*`：

- 两个控件没有转场组件就各自补一个（`FindOrAdd`）；两个都设成传入的 `Preset`。
- `From` 复制 `To` 的形状设置（`Softness`、`bReverse`、`Centre`、`Angle`、`Count`、`Grain`、`Seed`、`Texture`、`Channel`），所以两边逐像素对齐；`bHitTestMask` 不复制。
- `From` 设为 `bInvert = true`、`To` 设为 `bInvert = false`，两者进度都从 0 起；补间把两者同时推向 1。结束后 `From` 完全隐藏、`To` 完全显示。
- 返回值是推进两者的补间（挂在 `To` 上，`To` 为空则挂在 `From` 上）；`To` 恰好在 `From` 隐藏的地方显示。

<a id="screen-transition"></a>

### 整屏转场

`PlayScreenTransition(WorldContext, Preset, CoverSeconds, HoldSeconds, UncoverSeconds, OnCovered, OnFinished, Colour = 黑, InSortOrder = 900)` 用一层颜色盖住屏幕再揭开：

1. 在当前世界的屏幕 UI 上创建一个 `UDreamTexture` 遮盖控件（名字 `ScreenTransition`），铺满屏幕，默认排序 `900`，盖在普通页面之上。
2. `Progress` 从 0 起，按 `Preset` 用 `CoverSeconds` 盖住屏幕；遮罩完全盖住后调用 `OnCovered`，这里用来加载下一关、切换界面。
3. `OnCovered` 返回后把遮盖层改为 `bInvert = true`、进度归 0，再按同一形状用 `UncoverSeconds` 揭开；启动前有一个 `HoldSeconds` 的延迟。
4. 揭开完成，把遮盖控件从屏幕移除，调用 `OnFinished`。

返回遮盖层的 `UDreamMaskTransition*`，停留期间还能改它的预设或参数；没有可用的世界或屏幕 UI 子系统时返回空。`InColour` 只写进 `UDreamTexture` 的颜色。蓝图版本用两个动态委托；C++ 版本重载接受 `TFunction<void()>`，可以直接写 lambda。

<a id="cpp-example"></a>

### 在 C++ 里起一次转场

```cpp
UDreamMaskTransition* Transition = Card->GetComponent<UDreamMaskTransition>();
if (Transition == nullptr)
{
    Transition = Card->AddComponent<UDreamMaskTransition>();
}
Transition->SetPreset(EDreamMaskTransitionPreset::Iris);
Transition->SetProgress(0.0f);
Transition->Refresh();
Transition->PlayForward(0.6f);   // 结束时调用方自己接 OnComplete 或轮询 IsFullyShown()
```

<a id="what-it-drives"></a>

## 它驱动什么

- **只驱动遮罩，不改 `ClipMask`**：驱动期间 `UDreamWidget::SetDrivenClipMask(this, &DrivenMask)` 把 `FDreamClipMask` 交给控件；这份遮罩不保存进资产、不显示在细节面板，也不写回 `.dui`。`GetEffectiveClipMask()` 返回实际用于绘制与点击检测的那份。
- **驱动期间强制有裁剪层**：原本不裁到自身边界的控件也会开始裁剪——`Inherit` 按 `ClipToBounds`、`Disabled` 按 `ClipToBoundsWithoutIntersecting`。因此转场没有完全显示时，控件矩形之外的内容会被裁掉；完全显示后恢复原来的裁剪策略。
- **完全显示时放手**：`Refresh` 一旦发现 `IsFullyShown()` 或 `bEnabled == false`，就停止驱动；这时没有它自己的遮罩层，也不产生遮罩开销。`IsFullyShown()` / `IsFullyHidden()` 会考虑 `bInvert`。
- **完全隐藏时点不到**：进度走到隐藏端后，组件给控件挂一张阈值 4、`HitTest = Mask` 的隐藏遮罩，控件及其子树既看不见也命中不了。
- **中间状态的命中**：`bHitTestMask = true` 时，程序图案预设（`Wipe`、`Clock`、`Iris`、`Diamond`、`Blinds`、`Dissolve`）在 CPU 上按遮罩值判定点击；读顺序纹理的预设（`Checker`、`Ink`、`Shatter`、`Texture`）以及 `bHitTestMask = false` 时，按整个矩形命中，直到完全显示后恢复普通点击。
- **尺寸变化**：控件宽高变化会触发 `Refresh()`；`Ink`、`Shatter` 的纹理依赖宽高比，可能需要重建。在非完全显示状态下，零尺寸控件算不出遮罩，会被当成隐藏处理。

<a id="crossfade-and-screen-notes"></a>

## 交叉淡化与整屏转场的注意点

- `CrossFade` 会把 `From` 的形状设置整体换成 `To` 的；若 `From` 原先有自己调好的角度、种子或纹理，会丢。要在两边设成一样，就在调用前先配置好 `To`。
- 软边交叉淡化时，两半各自盖在已有内容上：在两者都只盖住一半的像素上，后面的内容会透出一点，两个一半不等于一个整体。硬边（`Softness = 0`）没有这个问题；把交叉淡化放进带不透明底的隔离[图层组](rendering.md#layer-groups)里也没有。
- `PlayScreenTransition` 的遮盖层是一张铺满屏幕的 `UDreamTexture`，默认是射线目标，所以在它存在期间会挡住指针。页面栈的排序从 `StackBaseSortOrder`（1000）起；`InSortOrder` 默认 900，若用页面栈展示了排序更高（大于等于 1000）的页面，这些页面会盖在遮盖层上。需要盖住它们时给 `InSortOrder` 传更大的值。
- 整屏转场在没有补间管理器时不会停留在中途：它会立刻触发 `OnCovered`、移除遮盖层并触发 `OnFinished`，然后返回空。
- 遮盖层的颜色是 `FLinearColor`，写入 `UDreamTexture` 的颜色；没有额外背景或模糊。需要别的画面，自己创建控件并调用 `CrossFade` 或组合 `PlayFromTo`。

<a id="cost"></a>

## 开销

- 一层带遮罩的裁剪就是一条裁剪层的开销：每层多占四个 texel，且只有被它裁剪的像素会读取这些数据（见[纹理遮罩与限制](rendering.md#texture-masks)）。
- `Checker`、`Ink`、`Shatter`、`Texture` 会占掉一条裁剪链上仅有的两个纹理遮罩槽之一；不同纹理遮罩下的内容不会合进同一个绘制调用。把两个互不相关的大子树都套上纹理转场，可能同时占满两个槽。
- 自带生成的三张纹理分别只有 256×256、512×512、64×64 个半精度像素；只有输入变化才重建，不会每帧生成。
- 完全显示后不再驱动遮罩，由控件自己的 `Clipping` / `ClipMask` 决定开销；一直停在中间状态才会持续承担上面的裁剪开销。

<a id="limits"></a>

## 限制与排错

- 遮罩是控件矩形范围内的裁剪：转场没结束前，子树会被裁到控件矩形，伸出控件的内容会一起被裁掉。
- 自定义材质只有在通过 `MF_DreamUI_Shade` 着色（并把 alpha 当作不透明度）时才会随遮罩移动；否则子树其余部分被逐步显示出来时，它会整块留在原处。相关说明见[自定义着色器与顶点约束](rendering.md#vertex-format)与[纹理遮罩与限制](rendering.md#texture-masks)。
- `Preset = Texture` 而 `Texture` 为空时不会报错：`MakeMask` 会把形状降级成 `Wipe`。要纹理顺序，记得同时设 `SetTexture(Texture, Channel)`。
- `CrossFade` 的软边会漏底；处理办法见上。`bInvert` 与 `bReverse` 可以叠加：反相把显示与隐藏对调，反向再把源顺序调头；两者不是一回事。
- `Progress` 初值是 1，加完组件看不到变化是正常的：先设 0 或调用 `PlayBackward` / `PlayFromTo`。`PlayForward` / `PlayBackward` 的目标固定为 1 / 0，开 `bInvert` 时要反着用。
- `bEnabled = false` 时无论进度如何都完整显示；`IsFullyShown()` 只看进度、不看 `bEnabled`，要判断“当前是否完整显示”得同时检查两者。
- 控件尺寸为 0 时遮罩无法构造，组件直接挂隐藏遮罩；先确保宽高非零再播。
- 整屏转场的遮挡范围受 `InSortOrder` 和页面栈排序影响；在它停留期间想响应输入，要等揭开或自己处理输入模式。
