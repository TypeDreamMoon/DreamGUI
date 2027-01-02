---
title: "动画：Tween、Timeline、Motion、视觉状态"
description: "DreamGUI 运动系统参考：DreamTween 属性补间、UDreamWidgetAnimation 与 .dui timeline、PlayAnimation 播放接口、UDreamMotion 布局过渡，以及视觉状态的状态组、过渡和绑定。"
---

DreamGUI 把“动起来”分成几种不同的东西：代码里即时启动的属性补间、嵌入控件类的动画资产、由 `.dui` 拥有的时间线、按布局与页面身份编排的 Motion，以及由状态组驱动的视觉状态。它们的写入对象、所有权和失败方式不同，先按用途选路径：

| 你要做的 | 用哪条路径 | 入口 |
| --- | --- | --- |
| 悬停、按压、数值变化、临时入场 | Tween | `DreamTween` 模块，控件/视觉上的 `*To` 函数，`UDreamTweener` |
| 在 Sequencer 里逐帧编排设计动画 | 控件动画 | `UDreamWidgetAnimation`、`UDreamWidgetAnimationComponent`、`PlayAnimation` |
| 让动画跟着 `.dui` 版本一起写、一起审 | `.dui timeline` | 文件作用域的 `timeline` 块 |
| 排序后重排、列表项移动、共享元素、交错入场、遮罩或材质参数 | Motion | `UDreamMotion` |
| 悬停/选中/锁定等多个独立状态组合 | 视觉状态 | `states` 组、`SetVisualState`、Visual States 面板 |

补间只改属性本身；需要动画布局（FLIP、共享元素、弹簧偏移）时用 Motion。视觉状态也不是时间线：它记录的是一组离散状态，运行时在状态之间过渡，适合“同一张卡同时处于悬停、选中和锁定”的场景。

<a id="tween"></a>

## Tween：代码驱动的属性补间

`DreamTween` 是独立底层模块。`RenderOpacityTo`、`RenderOffsetTo` 等属性动词都返回 `UDreamTweener`，可以继续链式调用。控件补间的默认参数是**时长 `0.5` 秒、延迟 `0`、`OutCubic`**；每个补间默认 `bAutoKill=true`，正常结束后句柄退役；需要反复播放就在开始前 `SetAutoKill(false)`，或在该补间自己的 `OnComplete` 里 `Restart`。`EDreamTweenEase` 有 28 个命名缓动加一个 `CurveFloat`（需要 `SetCurveFloat` / `SetRuntimeCurveFloat`）；循环模式有 `Once`、`Restart`、`Yoyo`、`Incremental`，循环次数 `-1` 表示无限。

常用链式入口包括 `SetEase`、`SetDelay`、`SetLoop`、`SetTimeScale`、`SetAutoKill`、`SetCurveFloat`，回调包括 `OnStart`、`OnUpdate`、`OnCycleStart`、`OnCycleComplete`、`OnComplete`、`OnKill`；控制入口有 `Pause`、`Resume`、`Restart`、`Goto`、`ForceComplete`、`Kill`。补间结束后还要再播一次，就在开始前 `SetAutoKill(false)`，或在该补间自己的 `OnComplete` 里 `Restart`；对已退役的补间调用 `Kill`、`ForceComplete`、`Goto` 没有效果，`Restart` 只会告警。

<a id="render-transforms"></a>

### 只动渲染变换，不动布局

面板会在下一轮布局中写回子控件的锚定位置和尺寸。对已经被面板摆放的控件使用 `AnchoredPositionTo`、`LocalPositionTo`、`SizeDeltaTo` 之类，会和布局来回打架。要让控件在面板里运动，改**绘制内容**：

| 补间 | 作用 |
| --- | --- |
| `RenderTranslationTo(FVector)` | 本地空间平移：X 为深度，Y 向右，Z 向上 |
| `RenderOffsetTo(FVector2D)` | 画布平面平移：X 向右，Y 向上，深度保持不变 |
| `RenderScaleTo(FVector)` | 围绕 `RenderTransformPivot` 缩放 |
| `RenderAngleTo(float)` | 平面内角度；正值在屏幕上看是顺时针 |
| `RenderRotationTo(FRotator)` | 整体渲染旋转，包含平面外旋转；俯仰、偏航、翻滚从当前值分别走到目标 |
| `RenderPoseTo(FVector, FRotator)` | 平移和旋转共用同一个时钟与缓动 |

这些补间只改渲染变换，不改变相邻控件的布局；持续变化的控件会被画布放入渲染层并在 GPU 上移动。`SetRenderOffset` / `GetRenderOffset` 是同一移动的普通读写入口。文本还有 `UDreamTextPaintLibrary` 的 `PaintPhaseTo`、`PaintAngleTo`、`PlayShimmer`，它们改的是文本 paint 表，不重排也不重绘字形。

```cpp
// 卡片在 VerticalBox 里：移动被绘制的内容，而不是移动槽位
Card->SetRenderOpacity(0.0f);
Card->SetRenderOffset(FVector2D(0.0, -40.0));
Card->RenderOpacityTo(1.0f, 0.25f);
Card->RenderOffsetTo(FVector2D::ZeroVector, 0.35f, 0.0f, EDreamTweenEase::OutCubic);

// 同时并存的呼吸缩放和悬停缩放
Icon->RenderScaleTo(FVector(1.15, 1.15, 1.0), 0.6f, 0.0f, EDreamTweenEase::InOutSine)
    ->SetLoop(EDreamTweenLoop::Yoyo, -1)
    ->SetReplacesEarlierTweens(false);
```

控件、视觉、文本 paint 和通用蓝图库都能启动补间：`UDreamVisual` 有 `ColorTo`、`AlphaTo`、`ColorFrom`、`AlphaFrom`；矩形块、圆环/多边形、线条渲染器有各自的颜色、角度、线宽等属性补间；`UDreamTweenBPLibrary` 提供 `FloatTo`、`Vector3To`、`ColorTo`、`MaterialScalarParameterTo`、`DelayCall`、`SpringFloat` 和一组 `UMG_*` 补间。`UDreamTweenManager` 和 `UDreamTweenBPLibrary` 创建的通用补间不绑定属性通道，不参与属性替换。

<a id="tween-replacement"></a>

### 1.1.0：同一属性只留一个补间

1.1.0 起 `bReplacesEarlierTweens` 默认为 `true`。带属性通道的补间（属性动词，或调用过 `SetExclusive(Target, ChannelBits)` 的自定义补间）启动时，会停掉**同一对象、同一属性通道**上更早创建或已经开始的补间：

- 判断的是“同一属性”，不是“同一个动词”。`RenderOffsetTo` 与 `RenderTranslationTo` 都写画布平面上的渲染平移，互相替换；`RenderOffsetTo` 与 `RenderScaleTo` 不冲突；`ColorTo` 涵盖 alpha，会替换 `AlphaTo`；`BorderAlphaTo` 与 `BorderColorTo` 同类；`RenderAngleTo` 与 `RenderRotationTo` 在角度上重叠。
- 更晚创建但还没开始的补间不受影响：一个延迟 1.5 秒的淡出排在淡入之后，淡入开始时它还没开始，就不会被停掉；轮到它开始时，它会停掉较早的那个。
- 被替换的旧补间如果 `bAutoKill=true`，以 `Kill(false)` 结束，只触发 `OnKill`，不触发 `OnComplete`；如果调用过 `SetAutoKill(false)`，则停在当前位置。
- `UDreamTweenerSequence` 的子补间不参与替换，也不会被替换；序列自己负责调度。
- 调用 `SetReplacesEarlierTweens(false)` 后，该补间既不停止别人，也不会被别人停止，可以与同属性补间并行，例如悬停缩放和循环呼吸同时运行时。

<a id="tween-clock"></a>

### 暂停、时间膨胀与最大步长

控件补间遵循项目设置：屏幕空间 UI 默认不受暂停和时间膨胀影响（`bScreenSpaceUIAffectByGamePause=false`、`bScreenSpaceUIAffectByTimeDilation=false`）；世界空间 UI 默认受两者影响（对应两个设置为 `true`）。布局动画和嵌入的 UMG 控件遵循同样的规则。控制台变量 `DreamTween.MaxStepSeconds` 默认 `0`（关闭）；设为正数时，每帧推进世界 tick 补间的步长不会超过它，卡顿后入场动画从原位置继续，而不是跳到结尾。手动 tick 永远不受该上限限制。拥有者被销毁的补间会被丢弃，不触发回调。

<a id="springs-and-playtween"></a>

### 弹簧与可复用补间

`UDreamTweenerSpring` 没有时长和缓动，按弹簧参数拉向目标，静止即完成。`FDreamSpringParams` 默认 `Mass=1.0`、`Stiffness=100.0`、`Damping=10.0`、`RestDistance=0.01`、`RestVelocity=0.01`，用闭式解推进，任何步长都稳定。`SetTarget` 在飞行中重定目标会保留速度，`FDreamSpring::Step` 与 `UDreamSpringLibrary::StepSpring` / `IsSpringAtRest` 可脱离控件单独计算；弹簧默认 `SetAutoKill(false)`（静止后保留句柄，方便重定目标），不再需要时 `Kill`。静止参数、零阻尼等边界会造成长时间不收敛或无限运行，需要设置合理的刚度与阻尼。

要保存在资产里、由细节面板调整的补间，用 `UDreamUIPlayTween`：`Duration=0.5`、`LoopCount=1`、`EaseType=Linear`、`StartDelay=0`，`bAffectByGamePause` 与 `bAffectByTimeDilation` 默认都是 `false`；它们固定按这两个字段走，不会像控件属性补间那样在创建时读取项目的屏幕空间/世界空间暂停设置。它只创建播放器，真正启动时由 `Start` 建立 tweener；`LoopCount` 从旧默认 `-1` 改成 `1`，避免选择循环后永不结束。十个类型化子类（`Float`、`Double`、`Color`、`Int`、`LinearColor`、`Quaternion`、`Rotator`、`Vector2`、`Vector3`、`Vector4`）各带 `From` / `To` 和 `OnUpdateValue`。`UDreamUIPlayTweenComponent`（`bPlayOnStart` 默认 `true`）与 `UDreamUIPlayTweenSequenceComponent` 负责把它挂进控件树。

`DreamTween` **不会被引擎自动 tick**。自动播放依赖 `UDreamTweenManager`，由 `UDreamTweenTickHelperComponent`（有控件可挂时）或 `UDreamTweenTickHelperWorldSubsystem` 驱动；没有挂接管理器时，补间不会前进。

<a id="widget-animation"></a>

## 控件动画与 PlayAnimation

`UDreamWidgetAnimation` 继承 `UMovieSceneSequence`，嵌在控件类里，挂在层级的 `UDreamWidgetAnimationComponent` 上。它像其他 UMG 动画一样有类成员变量，在 Sequencer 动画编辑器里编辑。轨道能驱动带 `Interp` 标记的属性：控件上的 `RenderTranslation`、`RenderRotation`、`RenderScale`、`RelativeLocation`、`RelativeRotationEuler`、`RelativeScale`、`PerspectiveFieldOfView`、`PerspectiveOrigin`；视觉的 `Color`；文本的 `FacePaintPhase` / `OutlinePaintPhase` / `OverlayPaintPhase` 和 `PaintAngleOffset`。锚点结构体没有属性轨道，控件用 `AnimatableWidth`、`AnimatableHeight`、`AnimatableAnchorLeft` 等镜像参与动画。`DreamUI Event` 轨道上的关键帧在播放经过时通过 `OnAnimationEvent` 广播。

只在代码里声明“类里要有一个同名动画”可用 `meta=(BindDreamWidgetAnim)`，编译时要求层级中存在；`BindDreamWidgetAnimOptional` 允许缺失而不报编译错误。只含普通属性轨道的动画由 DreamGUI 自己的播放器直接从通道求值，不经过 Sequencer 实体系统；控制台变量 `DreamUI.Animation.DirectEvaluation` 与 `DreamUI.Animation.LitePlayer` 默认都是 `1`，可分别关闭直接求值和轻量计时器来排查问题。

<a id="play-animation"></a>

### 播放入口

`UDreamUserWidget` 上沿用 UMG 命名的入口：

| 入口 | 默认值或行为 |
| --- | --- |
| `PlayAnimation(Animation, StartAtTime=0, NumLoopsToPlay=1, PlayMode=Forward, PlaybackSpeed=1, bRestoreState=false)` | 返回 `FDreamUIAnimationHandle`。`NumLoopsToPlay=0` 表示无限循环；`PlayMode` 为 `Forward` / `Reverse` |
| `PlayAnimationByName` | 同上，用动画显示名查找；能用动画变量时优先用变量 |
| `PlayAnimationForward` / `PlayAnimationReverse` | 有活动实例时把它从当前位置转向，否则从开头（反向则从末尾）新建实例 |
| `PlayAnimationTimeRange(Animation, StartAtTime=0, EndAtTime=0, ...)` | `EndAtTime <= 0` 表示播放到动画自身结尾 |
| `QueuePlayAnimation` / `QueuePlayAnimationTimeRange` | 延迟到本帧序列求值末尾执行，适合在动画自身的 Started / Finished / 事件回调里再次播放；另有 `QueueStopAnimation`、`QueueStopAllAnimations`、`QueuePauseAnimation` |
| `PauseAnimation(Handle)` / `ResumeAnimation` / `StopAnimation` / `ReverseAnimation` | `PauseAnimation` 返回暂停时刻（秒），可回填 `PlayAnimation` 的 `StartAtTime`；`StopAnimation` 结束实例并触发 Finished |
| `IsAnimationPlaying`、`IsAnimationPaused`、`IsAnimationPlayingForward`、`GetAnimationCurrentTime`、`SetAnimationCurrentTime`、`SetNumLoopsToPlay`、`SetPlaybackSpeed`、`FindAnimationInstance`、`HasPlayingAnimation` | 查询和控制活动实例 |
| `BindToAnimationStarted` / `BindToAnimationFinished`、`OnAnimationEvent`、`FlushAnimations`、`GetAnimationByName`、`StopAnimationsOf`、`PauseAnimationsOf`、`StopAllAnimations` | 事件、刷新与批量控制 |

句柄只在对应实例存活期间有效；实例自然结束或被 `StopAnimation` 结束后，句柄失效，不要把它保存到下一次播放。`PlayAnimationByName` 和 `GetAnimationByName` 对嵌入动画按显示名查找，对独立序列资产按资产名查找。所有入口转发到拥有该序列的动画组件，不需要手动查找组件。

<a id="dui-timeline"></a>

## .dui timeline

文件里的 `timeline` 块定义一个由 `.dui` 拥有的控件动画：

```dui
timeline Pulse {
    duration = 0.6
    loop     = PingPong

    Icon.RenderScale            : 0.0 = (1, 1, 1), 0.3 = (1.25, 1.25, 1) ease InOutQuad, 0.6 = (1, 1, 1)
    Row/Title.RenderTranslation : 0.0 = (0, -40, 0), 0.2 = (0, 0, 0) ease OutCubic
    @0.3 -> Landed
}

timeline Celebrate external
```

每条轨道占一行：`节点路径.属性 : 时间 = 值 [ease 缓动名]`；路径是节点 id 的 `/` 分隔链，无路径时驱动动画所在的控件。键之间用逗号分隔，缓动名来自 `EDreamTweenEase`，不写切线；`@时间 -> 事件名` 是事件轨道上的键。`duration` 省略时取最后一个关键帧时间；`loop` 取 `Once`、`Loop`、`PingPong`。轨道只能驱动带 `Interp` 标记的属性。`timeline Name external` 不生成内容，只是声明一个由资产持有、交给 Sequencer 编辑的动画。

块在编译时变成根层级动画组件上的一个 `UDreamWidgetAnimation`，有类成员变量，走同一套 `PlayAnimation` 入口，也会在事件键处广播 `OnAnimationEvent`。因为文件是它的所有者，**每次编译都会从文本重建**；`external` 动画则归资产所有，不随文本重建。

在由 `.dui` 提供层级的类上，动画编辑器可以打开这种文件拥有的动画并把编辑写回块内：关键帧时间、值、缓动、事件键、`duration`，以及添加或删除一条轨道；没有改动的轨道保持原文本。带自定义切线或阶梯插值的键没有 `.dui` 拼写，会被拒绝；重命名动画也要求直接改块。没有写回能力的类只读打开。要把所有权永久交给 Sequencer（例如需要自定义切线），把块写成 `timeline Name external`。写回细节见[设计器与文本双向编辑](../authoring/designer.md)。

<a id="material-tracks"></a>

### 为材质参数制作动画

指定材质，在 Sequencer 中选中该控件，然后选择 **Add Track → Materials**。在 visual 或 behaviour 上选择插槽，然后向轨道添加标量、向量或颜色参数。对于在 `.dui` 中编写的控件，请使用 `timeline Name external`，让 Sequencer 拥有该材质轨道。

| 组件 | 要指定的材质 |
| --- | --- |
| Image | 笔刷资源中的材质 |
| Text、Texture、Sprite、PostProcessRenderElementText | `OverrideMaterial` |
| StaticMesh | `ReplaceMaterial` 或 [网格缓存材质](sprites-and-meshes.md#static-mesh-cache) |
| CanvasRenderTargetPreviewer、PostProcessRenderElement | `Material` |
| RetainerBox | `EffectMaterial` |

播放时会创建一个动态材质实例，或复用 visual 绘制所用的那个实例。启用 **Restore State** 后，停止播放会恢复之前的材质和参数值。没有显式覆盖的网格会重新跟随其缓存。对于后处理 visual，请将 [捕获纹理与变换参数](rendering.md#post-process-material) 留给 visual 处理。

<a id="material-slot-registry"></a>

### 为自定义组件注册材质槽

`FDreamUIMaterialSlots` 把材质槽暴露给 Sequencer 的材质轨道。它只供 C++ 使用，声明在 `DreamGUI` 模块的 `Animation/DreamUIMaterialSlots.h` 中，并且必须在游戏线程调用。内置槽位在首次使用时自动注册；扩展模块在 `StartupModule` 中为自己的类注册槽位，并在 `ShutdownModule` 中用 `FDreamUIMaterialSlots::Unregister` 注销。

一个槽位包含稳定的 `FName` 标识、**Add Track → Materials** 菜单里显示的名称、读取器、写入器，以及一个可选的“当前是否继承材质”判断。示例里的 `UMyVisual` 代表你自己的 visual 或 behaviour 类。读取器返回对象当前正在使用的材质；写入器通过组件自己的访问器赋值，这样组件才能把几何标脏并刷新渲染段。

```cpp
#include "Animation/DreamUIMaterialSlots.h"
#include "Materials/MaterialInterface.h"

FDreamUIMaterialSlots::Register(
    UMyVisual::StaticClass(), TEXT("MyMaterial"),
    FText::FromString(TEXT("My material")),
    [](UObject* Object) -> UMaterialInterface*
    {
        return CastChecked<UMyVisual>(Object)->GetMyMaterial();
    },
    [](UObject* Object, UMaterialInterface* Material)
    {
        CastChecked<UMyVisual>(Object)->SetMyMaterial(Material);
    },
    [](UObject* Object)
    {
        return CastChecked<UMyVisual>(Object)->UsesDefaultMaterial();
    });
```

- `Register` 会忽略空类、空槽位 id，以及缺少读取器或写入器的调用。对同一个类和槽位 id 再次注册会替换原注册；子类用同一槽位 id 注册时，子类实例使用子类的注册。
- `Unregister(Class)` 只移除注册在该类本身上的槽位；子类上的注册保留。
- `GetSlots(Object, OutSlots)` 按对象类列出每个可用槽位一次，最派生的注册优先。
- 可选的继承判断告诉 Sequencer 该槽位当前是否回退到另一个材质。它返回 `true` 时，停止播放会清空槽位而不是恢复缓存的材质；`ReplaceMaterial` 为空的网格就属于这种情况。
- `HasSlot`、`GetMaterial`、`SetMaterial` 和 `IsInherited` 可以直接在 C++ 里查询或驱动注册表。
- 材质轨道保存的是槽位 id。重命名槽位或注销对应的类后，已有轨道会指向不存在的槽位，并在求解时发出警告。

保持槽位 id 稳定，并在拥有组件类的模块中成对注册和注销。

<a id="motion"></a>

## Motion：布局过渡与页面编排

`UDreamMotion` 是页面或列表级的一次性控制器。在 Blueprint 里调用 **Create Dream Motion** 并保存返回值；在 C++ 里把它放进 `UPROPERTY(Transient)`，时钟控件决定使用屏幕空间还是世界空间的暂停/时间膨胀设置。活动轨道共享一次 DreamTween 更新，最后一条结束后驱动停止；`IsRunning()` 查询是否还有活动轨道。

```cpp
Motion = UDreamMotion::Create(Menu);
Motion->StaggerIn(Menu, FVector2D(0, -24), 0.30f, 0.04f);
Motion->Reveal(Title, EDreamClipMaskPattern::Linear, 0.36f);
```

主要入口及默认值：

| 入口 | 默认参数 | 用途 |
| --- | --- | --- |
| `Create(ClockWidget, bAutoTick=true)` | 自动 tick | 手动预览传 `false`，之后每帧调用 `Advance` |
| `PlayChildren(Panel, Duration=0.28, Stagger=0)` | 每个子项 0.28 秒，无交错 | FLIP 重排；先 `CaptureChildren`，改布局并 `ForceLayoutPrepass`，再调用它 |
| `PlayItem(Key, Widget, Duration=0.28, Delay=0)` / `PlayModel(Item, Row, ...)` | 0.28 秒、无延迟 | 虚拟列表按稳定物品键或对象身份播放位置变化 |
| `StaggerIn(Panel, Offset, Duration=0.3, Stagger=0.04)` | 0.3 秒、40 ms 交错 | 让直接子项从偏移处淡入并移动回原位 |
| `SharedElement(From, To, Proxy, Duration=0.35, Player=nullptr)` | 0.35 秒 | 在屏幕叠加层代理上飞两个端点的投影矩形 |
| `Reveal(Widget, Pattern, Duration=0.35, Softness=0.03, Delay=0)` | 0.35 秒、柔和度 0.03 | 用临时程序遮罩揭示子树，然后恢复原裁剪 |
| `MaterialScalar` / `MaterialVector(..., Duration=0.3, Delay=0)` | 0.3 秒 | 补动态材质实例上已有命名参数；完成保留目标值，取消恢复起始值 |
| `SpringOffset(Widget, Target, Spring)` | 无时长 | 绝对渲染偏移弹簧，重定目标保留速度；`GetSpringVelocity` 读取速度 |

`PlayChildren` 是 FLIP：首次绘制矩形通过 `WidgetGuid` 与新矩形配对；只有渲染偏移和缩放变化，锚点、槽位、渲染枢轴和深度不变。重建的子项可保留 GUID 接管；没有 GUID 的运行时控件按对象身份配对，重复 GUID 会被跳过。`StaggerIn` 中偏移使用控件局部平面，正 Y 向上；所有时长为正，延迟和交错步长可以为 `0`。虚列表或回收单元格在重绑前调用 `UDreamMotion::Recycle(Row)` 清理旧行的覆盖值；显式物品捕获会保留，可跟到新行。

`SharedElement` 的代理要放在两个页面之上的平坦屏幕空间叠加层，避开滚动裁剪，保持活动、非零布局尺寸、无旋转，初始隐藏或渲染不透明度为 `0`；飞行期间两个端点控件必须保持存活并完成布局。端点投影失败、任一角在相机后、没有屏幕叠加层、或使用渲染目标端点时返回 `false`；屏幕画布用其缩放和分屏原点，世界画布使用传入的玩家控制器或控件所属玩家。飞行中端点透明且不接收指针，完成、取消、投影丢失或端点回收时恢复可见性、不透明度和代理变换。

Motion 的失败条件是显式的：时长必须有限且大于 `0`，延迟必须有限且不小于 `0`，否则返回 `0` 或 `false`；`Reveal` 的柔和度在运行时限制在 `0..0.5`；`MaterialScalar` / `MaterialVector` 找不到已分配的材质实例或参数时返回 `false`。同一个控制器上每个属性只有一个写入者：新的布局移动、弹簧、入场或共享元素飞行会替换同一控件上旧的移动；做 FLIP 的行若同时要悬停缩放，把缩放放到内部视觉上。`Cancel` 取消涉及该控件的轨道，`CancelAll` 释放临时覆盖值并清空快照；销毁时钟控件会取消整组。手动预览用完同样要 `CancelAll`；自动控制需要带 `DreamTween` 管理器的游戏实例，启动失败返回 `false` 或 `0`。

<a id="visual-states"></a>

## 视觉状态

视觉状态把同一组控件的外观拆成独立的组，每组有若干状态、过渡和触发器；每个实例在启动时持有自己的状态游标。一个装备卡可以同时在 `Interaction` 组处于 `Hover`，在 `Selection` 组处于 `On`，在 `Availability` 组处于 `Locked`。可覆盖的属性只有六种：`RenderOpacity`（0–1）、`RenderScale`、`RenderTranslation`、`RenderRotation`、`Color`（sRGB，在线性空间插值）和 `Shown`（在终点离散切换 Visible/Collapsed，基础状态保留原始可见性模式）。

```dui
states Interaction {
    state Normal {}
    state Hover {
        Card.RenderScale = (1, 1.05, 1.05)
        Title.Color = #FFD67A
    }
    state Pressed {
        Card.RenderScale = (1, 0.97, 0.97)
        Title.Color = #FFAA40
    }
    transition Normal -> Hover = 0.18 ease OutCubic
    transition Any -> Pressed = 0.07 ease OutQuad
    transition Any -> Any = 0.12 ease InOutQuad
    on Equip.OnHovered -> Hover
    on Equip.OnPressed -> Pressed
}
```

<a id="states-and-transitions"></a>

### 组、状态与过渡

每组第一个状态是默认状态；空状态恢复原值，状态里省略某个属性只恢复该属性。同组两个状态可以写同一个属性；**两个组写同一目标的同一属性**、或该属性同时被 `<-` 属性绑定写入，是编译错误（`DUI5026`）。`Any`、`Next`、`None` 是保留状态名；`Next` 按声明顺序循环。时间线与视觉状态写不同属性、或写不同节点时可以并行；写同一属性时会收到 `DUI5027` 警告，应拆到不同属性或不同父节点。

`FDreamVisualTransition` 的结构默认值是 `From=Any`、`To=Any`、`Duration=0.2` 秒、`Ease=OutCubic`；`.dui` 的 `transition` 行不写 `ease` 时用 `Linear`。时长 `0` 或没有匹配规则时立即切换。匹配优先级从高到低：

1. 明确方向对，如 `Normal -> Hover`；
2. 相反方向对，按反向播放；
3. `Any -> Hover`;
4. `Normal -> Any`;
5. `Any -> Any`.

一条未被打断的过渡在完成前反向切换时，会沿已采样的缓动曲线在已用时间内退回；切到第三个状态时，则从当前渲染值采样并开始新的过渡。过渡一开始，目标状态就成为当前状态。零时长或没有匹配规则时立即切换，不留下运行中的过渡。

触发器写作 `on Widget.Event -> State`，监听指定控件上可蓝图赋值的无参多播事件；`FDreamVisualTrigger` 的默认字段是 `Event=OnClicked`、`To=Next`。事件触发和模型驱动的状态都要长期生效时，放在两个独立的组里，不要指望一个组同时承担两者。

<a id="state-viewmodels"></a>

### 绑定 FieldNotify 与 viewmodel

组可以在组名后加 `<-` 绑定到一个控件属性或 viewmodel 的点分路径：

```dui
viewmodels { EquipmentVM Equipment }

states Availability <- Equipment.bLocked {
    state Ready  { LockLabel.Shown = false }
    state Locked { Card.RenderOpacity = 0.5 }
    transition Any -> Any = 0.12 ease OutQuad
}
```

`bool` 值要求组恰好有两个状态：`false` 选第一个，`true` 选第二个。名称、字符串或枚举按状态名选择；对象缺失或值不匹配时回到第一个状态。路径上每一跳都能 FieldNotify 时，值变化立即更新并跟随替换后的对象；含有不广播变化的成员时，控件在活动期间每帧轮询。宿主用 `SetViewModel` 提供声明的 viewmodel；声明与绑定规则见[事件路由、绑定与 ViewModel](../authoring/bindings.md)。

<a id="states-runtime-and-editor"></a>

### 运行时与编辑器

`UDreamUserWidget` 暴露 `SetVisualState(Group, State, bAnimate=true)`、`GetVisualState`、`IsVisualStateTransitioning`、`GetVisualStateGroups`、`GetVisualStates`；Blueprint 对应 **Set Visual State**、**Get Visual State**、**Is Visual State Transitioning** 等节点。组或状态名解析不到时 `SetVisualState` 返回 `false`。过渡由现有事件桥推进，不需要打开控件自己的 Tick；游戏世界之外的自定义预览可以每帧调用 `AdvanceVisualStates(DeltaTime)`。

编辑器里从 **Window ▸ Visual States** 打开面板，它与 Animations 停靠在一起：

1. **+ Group** 创建一对 Normal/Active 状态及全配对的过渡。组名在整个控件内唯一，状态名在组内唯一；在细节区可改组名、增删状态和规则。
2. 点中某个状态，再在层级里选中一个或多个控件，从 **Capture selection** 捕获属性当前值作为覆盖，直接在面板里改值。目标就是节点 id，只在本组件内有效。
3. 点击不同组的状态可组合预览；再次点击可反向或重定向，清除 **Animate** 会直接跳到终点，**Stop preview** 恢复视口。
4. **Apply** 先校验，再编译蓝图；对于文本编写的控件，同一事务会把 `states` 声明写回 `.dui` 源文件。**Reload** 丢弃面板里尚未 Apply 的编辑。面板打开期间如果源码又被改动，先编译当前源码并 Reload，再 Apply，否则面板工作副本可能过期；写完照常保存 Blueprint。

格式错误报 `DUI2025`；无效声明、目标、所有权冲突或不兼容的模型路径报 `DUI5026`；与时间线共用属性只警告 `DUI5027`。无效值和未知缓动走语言原有的诊断。

<a id="combining-and-troubleshooting"></a>

## 组合使用与排错

- **同一属性有多个写入者**：补间用属性通道、视觉状态用组内属性、时间线用轨道，谁最后写就归谁。一个属性只交给一种机制；要叠加位移和缩放，分到父节点与子节点或不同的渲染通道。
- **`SetVisualState` 返回 `false`**：组名或状态名不存在，或调用发生在状态应用过程的重入路径里；先用 `GetVisualStateGroups` / `GetVisualStates` 核对声明，再看 `DUI5026`。
- **动画播完再播没反应**：`FDreamUIAnimationHandle` 在实例结束后失效；重新调用 `PlayAnimation`，不要复用旧句柄。
- **补间被吞掉或只剩淡出**：1.1.0 默认替换同属性旧补间；并行的悬停/呼吸补间显式 `SetReplacesEarlierTweens(false)`，不要在补间结束后继续持有已退役的句柄。
- **重排时布局抖动或替换后卡片消失**：Motion 与视觉状态应写不同的属性层；FLIP 只改渲染偏移/缩放，把悬停缩放放到内部视觉，并在 `Recycle` 前清理旧行。
- **`.dui timeline` 编辑后编译消失**：文件拥有它，Sequencer 里的编辑只有写回 `.dui` 才保留；要自由编辑切线或脱离文件，写成 `timeline Name external`。
- **自动控制器完全不动**：`DreamTween` 需要 `UDreamTweenManager`，没有 tick helper 或世界子系统时不会推进；手动预览则要保留 `UDreamMotion` 并每帧 `Advance`。

接下去查阅：`.dui` 的时间线与其他语言结构见[用 .dui 文本编写界面](../authoring/dui.md)，State 相关的绑定与 FieldNotify 见[事件路由、绑定与 ViewModel](../authoring/bindings.md)，项目暂停与时间膨胀设置见[配置 Project Settings 与默认资源](../start/settings.md)，运行时诊断与日志入口见[诊断与日志](../troubleshooting/diagnostics.md)。
