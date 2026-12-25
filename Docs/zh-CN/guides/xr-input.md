---
title: 世界空间中的 XR 指针
description: 在 UE 5.8 中将控制器的 Aim、指尖接触和凝视接入 DreamGUI。连接 Enhanced Input，测试双手，并检查 PC 与 Quest 上的追踪丢失情况。
---

<a id="start-with-one-button"></a>

## 从一个按钮开始

在玩家前方约 120 个世界单位处放置一个带有按钮的[世界空间控件](../concepts/world-space.md)。为按钮添加可见的点击计数器。让面板和指针使用同一个 `TraceChannel`（默认为 Visibility）。世界空间画布可以直接接受射线。渲染目标面板还需要在其 Actor 上有碰撞表面和一个 `UDreamUIRenderTargetInteraction`。

1. 将 **Dream XR Pointer Component**（`UDreamXRPointerComponent`）添加到本地控制的 Pawn 上。对于 C++，将 `DreamGUIXR` 添加到游戏模块依赖项中，并包含 `DreamXRPointerComponent.h`。
2. 选择 `Mode = Controller`、`Hand = Right` 和本地玩家的 `UserIndex`（通常为 0）。将 `PointerID` 保留为 -1。
3. 在 OpenXR 游戏中，启用引擎的 OpenXR 和 Enhanced Input 插件并使用下面的映射。若要进行桌面检查，添加一个 Scene Component，让其本地 +X 指向按钮，并在 Begin Play 时用该组件调用 `SetPoseComponent`。将一个备用键盘按键绑定到同一个按下动作。
4. 游戏运行后，检查 `IsPointerTracked` 和 `GetPointerHit`。瞄准按钮，按下并松开。计数器应增加一次。普通鼠标点击绝不应以 XR id 生成第二个事件。

<a id="choose-a-pose-and-a-trigger"></a>

## 选择姿态和触发方式

该组件在通常的 motion-controller tick 之后、DreamGUI 的输入帧之前采样姿态。未设置覆盖时，它会查询当前活动的 UE XR 系统。`RefreshPointer` 会立即采样，并返回指针是否获取到其 id。下一个输入帧执行射线检测。

| 模式 | 自动来源 | 触发方式 | 自动指针 ID |
| --- | --- | --- | --- |
| `Controller` | 所选控制器的世界空间 Aim 姿态 | `SetTriggerPressed` | 左 2000，右 2001 |
| `Fingertip` | 食指指尖，方向从 `IndexDistal` 指向 `IndexTip` | 穿透面板并撤回 | 左 2002，右 2003 |
| `Gaze` | HMD 中心与朝向 | 在控件上停留 `DwellSeconds` | 2004 |

对于 Pawn 中的运动控制器，选择 `LeftAim` 或 `RightAim` 作为其 Motion Source 并传给 `SetPoseComponent`。偏移的子组件也可以。其 +X 提供方向，其原点提供射线起点或指尖位置。父运动控制器失去追踪会取消该指针。对于其他来源，例如被追踪的眼睛或自定义手部骨架，请在世界空间中更新场景组件，并通过 `SetTrackingValid(false)` 和 `SetTrackingValid(true)` 传递置信度变化。普通场景组件无法报告冻结的姿态。销毁覆盖会取消追踪。故意传入 null 可恢复自动姿态。

自动指尖输入需要能够提供关节位置并将手部报告为已追踪的追踪器。使用 UE OpenXR 时，请检查 **OpenXRHandTracking** 扩展插件以及运行时是否支持 `XR_EXT_hand_tracking`。头部凝视模式仅依靠头部姿态即可工作。眼动凝视装置需要自己的姿态提供者。

<a id="bind-enhanced-input-in-ue-58"></a>

## 在 UE 5.8 中绑定 Enhanced Input

1. 在游戏的 `Content` 下，创建两个布尔 Input Action（例如 `IA_UI_Left` 和 `IA_UI_Right`）以及一个 Input Mapping Context（例如 `IMC_UI_XR`）。将这两个动作映射到所测试控制器配置对应的数字扳机键。使用普通的按住式按钮，使动作覆盖整个按下过程。
2. 在 **Project Settings → Engine → Enhanced Input** 中，启用 **Enable Default Mapping Contexts**，将该上下文添加到 **Default Mapping Contexts**，并启用 **Add Immediately**。这样 UE 的 OpenXR 输入插件在构建动作集时就能看到这些绑定，并为本地玩家激活该上下文。更改绑定后请重启 XR 会话。如果游戏自行管理会话创建，请在附加会话映射时包含此上下文，并在玩家的 Enhanced Input 子系统上激活它。
3. 将另一只手的组件添加到同一个 Pawn。将每个动作连接到各自的组件。每个扳机只保留一条路径。将同一扳机映射为模拟鼠标点击也会驱动游戏的鼠标输入。

| 动作事件 | 在对应指针上调用 |
| --- | --- |
| Started | `SetTriggerPressed(true)` |
| Completed | `SetTriggerPressed(false)` |
| Canceled | `CancelPointer()` |
| 可选的 Axis2D 摇杆动作，Triggered | `Scroll(Axis * StepsPerSecond * DeltaSeconds)`，在死区之后 |
| 摇杆回中 | `Scroll((0, 0))` |

控制器在按下与松开之间保持按住状态。沿被按下的平面移动超过 `DragThreshold`（默认为 1 个世界单位）即开始拖动。嵌套的渲染目标屏幕使用其自身的画布空间拖动阈值。滚轮的 X 为水平方向，Y 为垂直方向。指尖和凝视会根据派发事件的同一次射线检测计算各自的边界。

<a id="contact-dwell-and-feedback"></a>

## 接触、凝视停留与反馈

| 设置 | 默认值 | 效果 |
| --- | ---: | --- |
| `RayLength` | 1000 | 控制器或凝视射线的可达距离，以世界单位计 |
| `HoverDistance` | 8 | 短手指探测在指尖前方延伸的距离 |
| `ProbeDepth` | 5 | 探测从指尖后方多远处开始 |
| `PressDepth` | 0.15 | 按下时指尖必须越过表面的深度 |
| `ReleaseDistance` | 0.6 | 松开时指尖需退回表面前方的距离 |
| `DwellSeconds` | 0.85 | 凝视按下前在单个控件上所需的持续实际时间 |

这两个接触阈值可避免在表面附近的小幅移动产生重复点击。手指拖动使用接触时捕获的平面。这是一种较短的方向性探测，因此要让手指朝向面板内部。如果快速移动在两次采样之间跳过了整个探测范围，就可能漏检。请根据游戏的世界缩放调整这些距离。

凝视会在下一次射线检测时按下并松开。要点击控件，需在松开期间持续注视它。移开视线可重新预备。可使用 `GetDwellProgress`（0 到 1）绘制进度环。

对于激光，从 `GetRayOrigin` 绘制到 `GetPointerHit` 返回的点。未命中时，使用 `GetRayOrigin + GetRayDirection * GetRayLength`。阻挡的墙壁会返回一次命中，但控件为 null。嵌套表面返回其物理世界坐标以及纹理内部的控件。绑定 `OnPointerEvent` 并检查 `EventType`、`UserIndex` 和 `PointerID` 以了解实际派发情况。为所选手上的控件按下分配一个简短的 `PressHaptic` 资源和 `HapticScale`。触觉输出取决于运行时和设备。

<a id="ownership-and-cancellation"></a>

## 所有权与取消

每个 id 对每个玩家只属于一个指针。`GetXRPointerID` 报告解析后的 id。对于额外的指针，请提供至少为 1000 的不同 id。重复的 id 无法占用已有指针。对于已被占用的射线，会跳过鼠标、触摸和通用屏幕射线投射器。被追踪的指针会让普通世界射线投射器仍然可供鼠标和触摸使用。自定义的通用世界射线投射器仍然可以取代自动创建的那个。

丢失追踪、停用组件或调用 `CancelPointer` 都会注销该指针。它会平衡未完成的按压、结束拖拽而不触发放下操作、退出悬停并丢弃待处理的边缘事件和滚动。另一只手保持活动。使用 `SetTrackingValid(false)` 可使指针保持关闭，直到来源再次有效。一次性取消会允许在下一个已追踪帧进行悬停。如果游戏在手部和控制器之间切换，请禁用未使用的来源，以避免出现两个独立的选择。

<a id="verification-checklist"></a>

## 验证清单

使用 [automation runner](../tools/tests.md) 运行 `DreamGUI.XRPointer.` 筛选器。这些测试使用场景组件在没有头显的情况下驱动游戏输入管线。然后在每个目标平台上重复以下检查。

1. 用双手分别瞄准不同的按钮。同时按住两个按钮，释放其中一个并用另一个滚动。检查每个按钮的 id 和点击计数。在世界面板和渲染目标表面上分别拖拽一个滑块。
2. 在控制器和面板之间放置一个阻挡 Visibility 的盒子。确认准星停在盒子处且计数器保持不变。清除该路径并重复。
3. 在拖拽过程中调用 `SetTrackingValid(false)`。检查是否只有一次 Up 和 EndDrag，没有 Click 或 DragDrop。恢复追踪并检查悬停是否恢复且不重放触发器事件。用实际的追踪丢失重复此操作。
4. 让指尖刚好穿过表面，在接触带内来回摆动然后撤回。预期产生一次点击。短暂注视凝视目标，移开视线，然后停留两倍于阈值的时间。预期仅产生一次点击。
5. 记录头显型号、运行时、构建、活动输入配置以及哪些功能可用。检查每只眼中的指针对齐、手部追踪、触觉反馈以及摘下头显后的恢复情况。

**PC OpenXR** — 选择预期的活动 OpenXR 运行时并使用 VR Preview。通过 [Meta Horizon Link](https://developers.meta.com/vr/documentation/unreal/unreal-link/) 连接的 Quest 可验证 PC 构建。

**独立 Quest** — 使用项目的 Quest 配置[在头显上构建并启动 Android 包](https://developers.meta.com/vr/documentation/unreal/unreal-ide-guide-android/)。在断开 Link 的情况下测试。检查打包后的应用是否具有所需的运行时扩展、输入上下文和触觉资源。在设备渲染负载下重复这些检查。

这些是验收步骤。桌面自动化结果或手机构建无法验证 Quest 和 PC 头显行为。请参阅 [platform status](platforms.md) 了解分别的构建和设备记录。
