---
title: "XR 面板、指针与交互"
description: "用 DreamGUIXR 的 Panel、Pointer、Surface 三类组件在头显里挂面板、接射线/指尖/注视输入并绘制到曲面或立体层，同时了解默认值、指针 ID、深度回退与设备验证范围。"
---

`DreamGUIXR` 是随 DreamGUI 一起发行的运行时模块（加载阶段 `Default`），提供三类组件：把控件树放到世界里的 XR 面板（`UDreamXRPanelComponent`）、把控制器/手指/视线接入 DreamGUI 输入的 XR 指针（`UDreamXRPointerComponent`），以及把界面画到平面、圆柱、网格或立体层上的 XR 表面（`UDreamXRSurfaceComponent`）。它使用引擎的追踪接口，不创建任何自动指针，也**不会**在桌面项目里替项目启用 OpenXR、头显驱动或厂商插件；这些要由 XR 项目自己接好。

C++ 使用这些类型时，把 `DreamGUIXR` 加入游戏模块的 `Build.cs`，分别包含 `DreamXRPanelComponent.h`、`DreamXRPointerComponent.h`、`DreamXRSurfaceComponent.h`。蓝图项目只要插件启用就能在组件列表里找到它们。模块分工见[安装插件与配置项目](../start/install.md)。

| 想要的结果 | 使用的组件与设置 |
| --- | --- |
| 装在载具上的仪表、墙上的开关 | [世界控件](world-space.md)，配所需渲染后端 |
| 停在打开位置的世界里的物品栏 | `UDreamXRPanelComponent`，`Floating` |
| 玩家转开后再次回到视野的菜单 | `UDreamXRPanelComponent`，`SoftFollow` |
| 抬起手腕时出现的手表 | `UDreamXRPanelComponent`，`Wrist` |
| 曲面仪表板或带 UI 材质的物理网格 | `UDreamXRSurfaceComponent`，`Plane`、`Cylinder` 或 `StaticMesh` |
| 独立的世界锁定合成器四边形 | `UDreamXRSurfaceComponent`，`StereoLayer` |

面板的可视组件和输入射线是两个独立组件；一个页面实例同时服务两只眼睛。射线、指尖和注视由下面的指针组件接入。先按本节在关卡里摆好，再按[项目接入与设备验证](#project-setup-and-validation)接输入和设备。

<a id="xr-panel-component"></a>

## 面板组件与 Placement

`UDreamXRPanelComponent` 继承 `UDreamWorldWidgetComponent`，所以世界控件的属性（`WidgetClass`、`Backend`、`DrawSize`、`Pivot`、`SortOrder`、`TraceChannel` 等）它都有，另外增加了摆放方式与腕部追踪。默认 `Placement` 是 `Floating`。

| `Placement` | 行为 |
| --- | --- |
| `World` | 沿用编辑时设置的变换；适合不需要头部追踪的静止物体，普通世界控件也可以用 World LOD |
| `Floating` | 悬停在视野前方；`DistanceMetres` 决定距离，`WidthMetres` 决定物理宽度（0 表示保留组件缩放）。物理尺寸使用世界的 WorldToMeters 设置 |
| `SoftFollow` | 在锥体内的小变化不移动锚点；视线离开锥体时采样一个新目标，并在约 `FollowSeconds` 秒内插值过去。被抓住时用 `HoldPanelPose(true)` 冻结，松开和取消时都传 `false` |
| `Wrist` | 跟随手腕关节。`bRightWrist` 选左右手；手腕关节由运行时或 `SetWristSource` 提供 |

| 属性 | 默认值 | 作用 |
| --- | --- | --- |
| `Placement` | `Floating` | 上面的四种摆放方式 |
| `DistanceMetres` | `1.2` | `Floating` 的放置距离 |
| `WidthMetres` | `0` | `Floating` 的物理宽度；0 使用组件自身缩放 |
| `bStartOpen` | 开 | 开始时面板是否处于打开状态 |
| `FollowConeDegrees` | `40` | `SoftFollow` 的锥体半角 |
| `FollowSeconds` | `0.25` | `SoftFollow` 离开锥体后的插值时间 |
| `WristConeDegrees` | `45` | 手腕面板进入视锥的角度 |
| `WristHysteresisDegrees` | `10` | 退出角比进入角大多少；默认进入 45°、退出 55° |
| `bGateWristByFacing` | 开 | 是否同时检查视线方向与表盘轴的对齐 |

常用蓝图 API：`SetViewSource`（桌面预览时传入摄像机或其他场景组件作为视图来源；XR 追踪时留空）、`SetWristSource`（传入被追踪的手腕组件；对骨骼插槽可以先挂一个场景组件再传入）、`SetPanelOpen`、`RecenterPanel`（在视野前方找新的姿态）、`IsPanelPresented`、`HoldPanelPose`、`RefreshPanel`，以及 `OnPresentationChanged` 通知。`SetPanelOpen(true)` 打开，关闭会隐藏并停用页面；`RecenterPanel` 只重新放置，不改变开关状态。

**视线与朝向。** 本地 +X 是视线射线方向，所以 `SetViewSource` 传入的来源应在面板自身子树之外。手腕面板的本地 Y 为横向、Z 为上、+X 指向远离读者；进入视锥时视线方向与表盘轴都要与从眼睛到手表的那条线对齐。`WristOffset` 旋转表盘以适配被追踪关节的轴向，它的平移以米为单位。追踪姿态丢失会隐藏手表；如果游戏通过 `SetWristSource` 提供通用变换，这条路径不携带追踪置信度，游戏要在外部来源丢跟踪时自己关闭手表。

面板在 `SoftFollow` 时，锥体内的小幅变化不会动锚点，离开锥体才采样新姿态；抓取时 `HoldPanelPose(true)` 冻结软跟随，而手腕追踪始终实时。想暂停世界控件的更新，使用[世界 LOD](world-space.md#world-lod-and-performance)；面板的页面树与普通世界控件一样，需要按填满父级来写根节点。

<a id="xr-surface-component"></a>

## 表面组件：平面、圆柱、网格与立体层

`UDreamXRSurfaceComponent` 为单个控件树提供渲染目标，并按所选模式把结果映射到一块几何上。`SetSurfaceSettings` 会验证配置；`GetGeometry`、`GetInteraction`、`GetRenderTarget`、`GetStereoLayer`、`IsUsingStereoLayer` 用来检查结果。

| 属性 | 默认值 | 说明 |
| --- | --- | --- |
| `Mode` | `Plane` | `Plane`、`Cylinder`、`StaticMesh`、`StereoLayer` |
| `Resolution` | `1024 × 512` | 渲染目标像素尺寸 |
| `Width` | `100` | 平面的本地宽度；圆柱模式下是弧长 |
| `CylinderArcAngle` | `60` | 圆柱弧度，单位为度 |
| `bInteractive` | 开 | 表面是否接收命中 |
| `TraceChannel` | Visibility | 命中测试使用的通道 |
| `UpdateMode` | `Automatic` | `Automatic` 实时刷新；`WhenRequest` 等 `RequestRedraw` |
| `LayerPriority` | `0` | 立体层的优先级 |
| `bSupportsDepth` | 关 | 向合成器请求深度支持 |

- **Plane 与 Cylinder** 使用本地宽度和像素分辨率；圆柱的宽度是弧长。可以从 `1024 × 512`、宽度 100 世界单位、60° 弧度开始，重点检查靠近两条水平边缘的命中。
- **StaticMesh** 使用材质槽 0。要让命中生效，网格要有碰撞和 UV0，宿主项目里启用 **Support UV From Hit Results**，并让碰撞通道与世界射线检测器匹配。没有可用 UV 的表面仍能显示页面，只是命中拿不到纹理坐标。
- **StereoLayer** 在可用时使用引擎的世界锁定四边形；没有可用图层时会退回到重合的平面，这个平面仍响应输入并显示纹理。`bSupportsDepth` 只是向合成器请求深度支持，实际遮挡和排序由运行时决定，必须在目标设备上验证。
- **更新模式**：实时面板用 `Automatic`；用 `WhenRequest` 时改内容后调用 `RequestRedraw`。只移动宿主可能复用之前的图像；静态目标不重绘会保留过时的悬停与动画帧。

`Mode` 为 `StaticMesh` 且开启材质覆盖时，运行时只在游戏运行中把材质实例放进静态网格组件的槽 0；在编辑器里不再临时替换槽位。表面拥有单个控件树与渲染目标，命中测试和控件内部坐标都基于这张目标。

<a id="xr-pointer-component"></a>

## 指针组件：控制器、指尖、注视

`UDreamXRPointerComponent` 继承 `UDreamWorldSpaceRaycaster`，是一个世界射线检测器，按所选模式从控制器 Aim、食指指尖或头部视线发射或检测接触。把它加到本地控制的 Pawn 上。

最小验证场景可以这样搭：在本地玩家前方约 120 个世界单位处放一个带按钮的[世界控件](world-space.md)，给按钮加一个可见的点击计数器，让面板与指针使用同一个 `TraceChannel`（默认 Visibility）。世界画布直接接受射线；渲染目标面板还需要 Actor 上的碰撞表面和一个 `UDreamUIRenderTargetInteraction`。

| `Mode` | 姿态来源 | 触发方式 | `PointerID = -1` 时的自动 ID |
| --- | --- | --- | --- |
| `Controller` | 所选控制器的世界空间 Aim 姿态 | `SetTriggerPressed` | 左 2000、右 2001 |
| `Fingertip` | 食指指尖，方向从 `IndexDistal` 指向 `IndexTip` | 穿透面板并退回 | 左 2002、右 2003 |
| `Gaze` | HMD 中心与朝向 | 在控件上停留 `DwellSeconds` | 2004 |

默认 `Mode = Controller`、`Hand = Right`、`PointerID = -1`。额外指针要提供互不相同且不小于 1000 的 ID；重复 ID 无法占用已有指针。被 XR 指针占用的射线不会再被鼠标、触摸和通用屏幕射线检测器使用；被追踪的指针不会取代普通世界射线检测器，鼠标与触摸仍可以用它。`ProvidesDefaultWorldPointer` 为 `false`，所以它不会替代自动创建的默认世界指针；自定义的通用世界射线检测器仍可取代自动创建的那个。

| 属性 | 默认值 | 作用 |
| --- | --- | --- |
| `Mode` | `Controller` | 上面的三种模式 |
| `Hand` | `Right` | 控制器/指尖用哪只手 |
| `PointerID` | `-1` | 自动选择上表的 ID |
| `RayLength` | `1000` | 控制器或凝视射线可达距离，世界单位 |
| `HoverDistance` | `8` | 短手指探测在指尖前方延伸的距离 |
| `ProbeDepth` | `5` | 探测从指尖后方多远处开始 |
| `PressDepth` | `0.15` | 按下时指尖必须越过表面的深度 |
| `ReleaseDistance` | `0.6` | 松开时指尖需退到表面前方的距离 |
| `DwellSeconds` | `0.85` | 凝视按下前在单个控件上停留的实际时间 |
| `HapticScale` | `1` | 触觉输出的缩放 |

常用 API：`SetPoseComponent`、`SetTrackingValid`、`RefreshPointer`、`SetTriggerPressed`、`Scroll`、`CancelPointer`、`GetPointerHit`、`GetDwellProgress`、`GetRayOrigin`、`GetRayDirection`、`OnPointerEvent`、`PressHaptic`，以及 `GetXRPointerID` 读取解析后的 ID。`RefreshPointer` 立即采样并返回是否取得 ID，真正的射线检测发生在下一个 DreamGUI 输入帧。

**姿态与追踪。** 组件在通常的 motion-controller tick 之后、DreamGUI 输入帧之前采样姿态；没有设置覆盖时查询当前活动的 UE XR 系统。对 Pawn 中的运动控制器，把 Motion Source（`LeftAim` 或 `RightAim`）对应的姿态组件传给 `SetPoseComponent`；其 +X 是射线方向，原点是射线起点或指尖位置。偏移的子组件也可以。父运动控制器丢失追踪会取消这个指针；被追踪的眼睛或自定义手部骨架这类来源，需要游戏在世界空间更新场景组件，并用 `SetTrackingValid(false)` / `SetTrackingValid(true)` 传递置信度变化，因为普通场景组件无法报告冻结的姿态。销毁这个覆盖会取消追踪，故意传 `null` 则恢复自动姿态。

自动指尖输入要求追踪器能提供关节位置并把双手报告为已追踪；使用 UE OpenXR 时检查 **OpenXRHandTracking** 扩展插件和运行时是否支持 `XR_EXT_hand_tracking`。头部凝视只依赖头部姿态即可工作；眼动凝视需要项目提供自己的姿态来源。普通场景组件不能报告“丢失追踪”，所以游戏在外部来源不可用时也要调用 `SetTrackingValid(false)`。

**接触与凝视。** 两个接触阈值 (`PressDepth`、`ReleaseDistance`) 用来避免在表面附近小幅抖动产生重复点击。指尖拖动使用接触时捕获的平面；探测是短的方向性射线，要让指尖朝面板内部，快速移动在两次采样之间跳过了整个探测范围就可能漏检。距离按游戏的世界缩放调整。凝视在下一次射线检测时按下并松开，要点击某个控件就需要在松开过程中持续注视它，移开视线会重新预备；`GetDwellProgress` 返回 0 到 1，可以画进度环。控制器在按下与松开之间保持按住；沿被按下的平面移动超过 `DragThreshold`（默认 1 个世界单位）开始拖动，嵌套的渲染目标屏幕使用自己的画布空间阈值。滚轮的 X 为水平、Y 为垂直。

**反馈与事件。** 激光从 `GetRayOrigin` 画到 `GetPointerHit` 返回的点，未命中时画到 `GetRayOrigin + GetRayDirection * RayLength`。被墙挡住时返回一次命中但控件为空；嵌套表面返回物理世界坐标和纹理内部的控件。绑定 `OnPointerEvent`，检查 `EventType`、`UserIndex`、`PointerID` 才能知道实际派发。为选中的手分配一个短的 `PressHaptic` 资源和 `HapticScale`；触觉输出取决于运行时和设备。

<a id="enhanced-input"></a>

## 接入 Enhanced Input 与桌面验证

UE 5.8 的 OpenXR 项目通过 Enhanced Input 驱动扳机。一个可用的最小接线：

1. 在游戏 `Content` 里创建两个布尔 Input Action（例如 `IA_UI_Left`、`IA_UI_Right`）和一个 Input Mapping Context（例如 `IMC_UI_XR`），把动作映射到所测控制器的数字扳机键；用普通按住式按钮，让动作覆盖整个按下过程。
2. 在 **Project Settings → Engine → Enhanced Input** 启用 **Enable Default Mapping Contexts**，把该上下文加入 **Default Mapping Contexts**，并启用 **Add Immediately**，这样 OpenXR 输入插件构建动作集时能看到这些绑定，本地玩家也会激活它。改绑定后重启 XR 会话；由游戏自己管理会话创建时，在附加会话映射时加上这个上下文，并在该玩家的 Enhanced Input 子系统上激活。
3. 另一只手的组件加到同一个 Pawn 上，每个动作只连到对应手的组件。每个扳机只保留一条路径——把同一个扳机同时映射成模拟鼠标点击，会额外驱动游戏的鼠标输入。

| 动作事件 | 在对应指针上调用 |
| --- | --- |
| Started | `SetTriggerPressed(true)` |
| Completed | `SetTriggerPressed(false)` |
| Canceled | `CancelPointer()` |
| Axis2D 摇杆动作，Triggered | `Scroll(Axis * StepsPerSecond * DeltaSeconds)`（过死区之后） |
| 摇杆回中 | `Scroll((0, 0))` |

桌面检查不需要头显：在本地控制 Pawn 上挂一个场景组件，让它本地 +X 指向按钮，在 Begin Play 时用该组件调用 `SetPoseComponent`，再把一个备用键盘键绑到同一个按下动作。运行后检查 `IsPointerTracked` 与 `GetPointerHit`：瞄准、按下、松开，计数器加一次，普通鼠标点击不会以 XR 的 ID 再生成一次事件。这些检查不能代替头显上的追踪与合成器行为。

<a id="input-ownership"></a>

## 输入归属、取消与追踪丢失

每个 ID 对每个玩家只属于一个指针。丢失追踪、停用组件或调用 `CancelPointer` 都会注销该指针：平衡未完成的按压，结束拖拽但不触发放下（不会产生 Drop），退出悬停，并丢弃待处理的边缘事件与滚动；另一只手保持活动。用 `SetTrackingValid(false)` 可以让指针保持关闭直到来源再次有效；一次性取消后，下一个已追踪帧就允许重新悬停。游戏在控制器和手部追踪之间切换时，禁用不用的来源，以免出现两个独立的选择。

**取消与重新进入的期望行为**（自动化 `DreamGUI.XRPointer.` 用场景组件在没有头显的情况下驱动）：双手分别按住两个按钮时，释放其中一个并用另一个滚动；拖拽过程中调用 `SetTrackingValid(false)` 应得到一次 Up 和一次 EndDrag、没有 Click 或 DragDrop，恢复追踪后悬停恢复且不重放扳机事件；在表面接触带内来回摆动指尖只应得到一次点击；短暂注视后移开、再停留两倍阈值时间，也只得到一次点击。真实追踪丢失要在设备上重复这些步骤。

<a id="stereo-depth-fallback"></a>

## 双眼渲染、深度与回退

原生世界渲染器和合成器图层走不同的提交路径。DreamGUI 的视图扩展对每只眼睛各绘制一次。Instanced Stereo 下引擎可以对场景做实例化，而 UI 仍分别记录每个视图；打包目标或 Mobile Multi-View 的纹理数组上，扩展会在采样背景、解析 UI MSAA 或编码 HDR 之前隔离当前活动眼睛。深度使用原始渲染矩形，输出使用实际输出矩形；每次眼睛复制都会增加带宽与临时存储。每个眼睛使用自己的深度与视口。

该扩展要求颜色目标可读取、已解析，纹理数组要能单独绑定切片。通不过检查的目标会被跳过并给出警告，以保护另一只眼睛；缺少可读取的深度和深度辅助数据会让 UI 失去场景遮挡。如果扩展在某个设备上画不出来，比较 `UERenderer` 后端或平面表面作为回退。在游戏里启用某种配置之前，要在实际头显上分别检查两只眼睛。`StereoLayer` 表面在没有可用立体层时也有重合平面作为回退；`bSupportsDepth` 只请求深度，不保证遮挡。

<a id="project-setup-and-validation"></a>

## 项目接入与设备验证

**项目先接好 XR。** `DreamGUIXR` 不替项目开启 OpenXR 或任何厂商插件。项目至少需要启用引擎的 OpenXR 插件、所用头显的运行时/驱动与厂商插件、Enhanced Input；手部追踪需要 `OpenXRHandTracking` 扩展插件和运行时支持 `XR_EXT_hand_tracking`，眼动凝视需要项目自己的姿态提供者。桌面项目里启用 DreamGUIXR 不会自动产生指针，也不会开启这些插件。

**开发测试面板。** 使用专用测试地图，或配合 `/Engine/Maps/Entry` 使用最小的测试宿主。向编辑器构建传 `-game -DreamXRSmoke` 即可启动；专用 Development 包可在 `Config/DefaultEngine.ini` 中打开：

```ini
[DreamGUI.XRSmoke]
Enabled=True
```

这个可选场景提供自己的摄像机与世界画布，使用本地视图目标；只在 Development 中存在，Shipping 被禁用，不要留在生产项目里。XR 设备上可以用控制器 Aim 和持续一秒的头部注视停留；扳机输入取决于宿主是否映射了 Oculus Touch 扳机键。桌面模拟用 `-game -NoHMD -DreamXRSmoke`，方向键转相机；`-DreamXRSmokeCapture` 会在第二次报告后请求对桌面预览截图，并在下一次报告后退出。它不会给受追踪的头显截图。日志类别 `LogDreamXRSmoke` 记录立体与追踪是否可用、扳机/注视来源、累计命中与点击次数、平均应用帧间隔；设备证据应包含 `stereo=1 hmdTracked=1 preview=0`，并验证每个预期来源的点击。仅凭启动事件不能证明这些检查通过。

**验证范围。** 官方发布目标是 Win64 上的 UE 5.8；Android arm64 与 Quest 3 只有 Development 构建的冒烟记录，Shipping 和完整自动化没有验证。XR 相关的自动化筛选器 `DreamGUI.XR.` 与 `DreamGUI.XRPointer.` 在无头显时用场景组件驱动输入，合成像素测试需要真实 RHI；它们都不能替代追踪和合成器在设备上的测量。`Tools/Tests/Test-DreamGUIQuestPackage.ps1` 只做 APK 文件的静态检查（签名、名称、Activity、清单、arm64 库、嵌入的游戏数据），不连接设备。

做 Quest 测试宿主时，项目要启用 OpenXR、**Start in VR**、arm64、Vulkan 和 **Package for Meta Quest**，并使用单独的应用 ID 与包含游戏数据的单个 APK；安装前可用上面的脚本做只读检查，再在断开 Link 的情况下测试。

设备验收至少覆盖：

| 配置 | 检查 |
| --- | --- |
| PC OpenXR，Instanced Stereo 关/开 | 从物理遮挡物边缘向外看，文字、墙体和射线命中点在双眼中一致；在两个屏幕百分比下重复 |
| Android Vulkan（Quest），Mobile Multi-View 关/开 | 检查双眼切片、深度和回退平面，查看设备日志里被拒绝的目标，并测帧时间 |
| 两个控制器 | 同时拖动相互独立的控件；中断追踪、释放、恢复后不应残留待处理的点击、被捕获的项或过期悬停 |
| 手腕与手部追踪 | 转动手腕越过两个阈值、移开手、恢复追踪，检查第一次按压 |
| Quad 图层 | 确认运行时创建了图层、回退平面不造成重影、移动父项时命中平面保持对齐 |

记录结果时同时记下头显、运行时、RHI、刷新率、像素密度、抗锯齿和热状态；90 Hz 下整个应用每帧有 11.11 ms 的预算，分别比较 GPU 与 CPU 并报告丢帧。项目接入的其余设置见[打包、平台与已知限制](../troubleshooting/platforms.md)，世界控件本身见[空间 UI、世界空间与屏幕标记](world-space.md)。
