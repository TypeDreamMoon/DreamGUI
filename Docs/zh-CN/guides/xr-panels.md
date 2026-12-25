---
title: 空间面板与立体输出
description: 在固定位置、可触及的手部范围内、曲面上或 XR 合成器中显示 DreamGUI 页面。分别验证两只眼睛的图像。
---

<a id="pick-the-host"></a>

## 选择宿主

所有四种宿主都接受 DreamGUI 控件类。在[设计器或 .dui](../getting-started/workflow.md)中创作的页面，当其根节点填满宿主时可以原样使用。向使用 C++ 中 XR 组件的游戏模块添加 `DreamGUIXR`。此运行时模块随 DreamGUI 一同发布。它使用 UE 追踪接口，不创建任何自动指针，也不会在桌面项目中启用 OpenXR、头显驱动或厂商插件。

| 预期结果 | 组件与设置 |
| --- | --- |
| 安装在载具上的仪表、墙壁开关 | [Dream World Widget](../concepts/world-space.md)，配合所需的渲染后端 |
| 留在打开位置的世界中的物品栏 | `UDreamXRPanelComponent`，Floating |
| 玩家转开后重新回到视野中的菜单 | `UDreamXRPanelComponent`，SoftFollow |
| 转动手腕时出现的手表 | `UDreamXRPanelComponent`，Wrist |
| 曲面仪表板或带有 UI 材质的物理网格 | `UDreamXRSurfaceComponent`，Cylinder 或 StaticMesh |
| 独立的世界锁定合成器四边形 | `UDreamXRSurfaceComponent`，StereoLayer |

使用[XR 指针](xr-input.md)处理控制器 Aim、触摸和注视。在本地 Pawn 上测试。面板可视组件与输入射线是两个独立的组件。单个页面实例同时服务两只眼睛。

<a id="place-a-floating-menu"></a>

## 放置浮动菜单

1. 将 **DreamUI XR Panel** 作为关卡中某个 Actor 的可移动子项添加。选择控件类并设置 `Placement = Floating`、`DistanceMetres = 1.2`、`WidthMetres = 0.65`。宽度为零时保持组件缩放。物理尺寸使用世界的 WorldToMeters 设置。
2. 使用 XR 追踪时，将视图源留空不设置。要在桌面上预览，可将摄像机或其他场景组件传给 `SetViewSource`。视线射线为本地 +X。请将源设置在面板自身子树之外。
3. 用 `SetPanelOpen(true)` 打开菜单。转动 45 度。菜单仍停留在其世界锚点处。`RecenterPanel` 会在视野前方找到新的姿态。关闭会隐藏并停用页面。
4. 尝试 SoftFollow。锥体内的小幅变化不会移动锚点。离开锥体时，组件会采样一个目标，并在约 `FollowSeconds` 内插值到该姿态。抓取时调用 `HoldPanelPose(true)`、释放**及取消**时传入 false，以保持被拖拽的项目静止。

在 World 放置模式下，组件遵循其编辑时设置的变换。对于不需要头部追踪的静止物体，保持该模式。普通的世界控件也可以使用[距离 LOD](world-performance.md)。

<a id="raise-a-watch"></a>

## 抬起手表

使用 Wrist，用 `bRightWrist` 选择一只手，并设置较小的物理宽度，例如 0.12 米。若要自动追踪，运行时必须提供手腕关节。也可以通过 `SetWristSource` 传入一个被追踪的组件。对于骨骼插槽，在那里附加一个场景组件并传入该组件。`WristOffset` 会旋转表盘以适配被追踪关节的轴向。其平移以米为单位。

面板的本地 Y 为横向，Z 为上，+X 指向远离读者的方向。进入视锥时，视线方向和表盘轴都必须与从眼睛到手表的那条线对齐。退出角度比进入角度大 `WristHysteresisDegrees`。默认进入为 45 度、退出为 55 度。切换 `bGateWristByFacing` 可检查放置情况。观察手表出现或消失时的 `OnPresentationChanged`。追踪姿态丢失会隐藏手表。游戏提供的通用变换不携带追踪置信度，因此游戏应在该外部源丢失时关闭手表。

<a id="draw-to-a-surface"></a>

## 绘制到表面

XR 表面拥有单个控件树和渲染目标。`SetSurfaceSettings` 会验证配置。使用 `GetGeometry`、`GetInteraction`、`GetRenderTarget` 和 `IsUsingStereoLayer` 检查结果。

- Plane 和 Cylinder 接受本地宽度和像素分辨率。圆柱的宽度是弧长。从 1024 × 512、宽度 100 世界单位、弧度 60 度开始。检查靠近两条水平边缘的命中情况。
- StaticMesh 使用材质槽 0。若要支持命中，请使用带有碰撞和 UV0 的网格，并在宿主项目中启用 **Support UV From Hit Results**。对照世界射线检测器检查其碰撞通道。没有可用 UV 的表面仍可显示页面。
- StereoLayer 在可用时使用引擎的世界锁定四边形。如果没有可用的图层，重合的平面会继续响应输入并显示该纹理。`bSupportsDepth` 向合成器请求深度支持。实际遮挡和排序取决于运行时。请在目标设备上验证它们。
- 对于实时面板使用 Automatic。使用 WhenRequest 时，在更改内容后调用 `RequestRedraw`。仅移动宿主可能会复用之前的图像。静态目标如果不重绘，也会保留过时的悬停和动画帧。

<a id="render-the-two-eyes"></a>

## 渲染两只眼睛

原生世界渲染器和合成器图层使用不同的提交路径。DreamGUI 的视图扩展对每只眼睛各绘制一次。在 Instanced Stereo 中，引擎可以对场景做实例化，而 UI 仍分别记录每个视图。对于打包目标或 Mobile Multi-View 纹理数组，扩展会在采样背景、解析 UI MSAA 或编码 HDR 之前隔离当前活动眼睛。深度使用原始渲染矩形。输出使用实际输出矩形。每次眼睛复制都会增加带宽和临时存储。

该扩展需要可读取、已解析的颜色目标，以及对于数组可单独绑定的切片。未通过这些检查的目标会被跳过并给出警告，以保护另一只眼睛。缺少可读取的深度和深度辅助数据会使 UI 失去场景遮挡。在扩展无法绘制的设备上，请对比 UE 渲染器后端或平面表面。在游戏中启用某种配置之前，请在实际头显上检查两只眼睛。

<a id="launch-the-development-test-panel"></a>

## 启动开发测试面板

使用专用测试地图，或配合 `/Engine/Maps/Entry` 使用最小的[测试宿主](../tools/tests.md#the-test-host)。向编辑器构建传递 `-game -DreamXRSmoke`，或为专用的 Development 包将以下内容添加到 DefaultEngine.ini。

```ini
[DreamGUI.XRSmoke]
Enabled=True
```

此可选启用的场景提供自己的摄像机与世界画布。它获取本地视图目标。在生产项目中请保持关闭。该子系统在 Shipping 中被禁用。XR 设备可使用控制器 Aim 和持续一秒的头部注视停留。扳机输入取决于宿主是否映射了相应的 Oculus Touch 扳机键。指向 LEFT、GAZE 或 RIGHT，等待填充完成，然后移开视线再回来。被选中的图块会改变颜色，并在每次停留时恰好将其计数器加一。

桌面模拟请使用 `-game -NoHMD -DreamXRSmoke`。方向键用于转动相机。`-DreamXRSmokeCapture` 还会在第二次报告后请求对**桌面预览**截图，并在下一次报告后退出游戏进程。它不会对受追踪的头显截图。日志类别 `LogDreamXRSmoke` 记录立体和追踪的可用性、扳机或注视来源、累计命中与点击次数，以及平均应用帧间隔。计时涵盖整个应用。设备证据请查找 `stereo=1 hmdTracked=1 preview=0`，然后验证来自每个预期来源的一次点击。仅凭启动事件无法确立上述任何检查。

对于 Android 测试宿主，请在宿主中启用 OpenXR、Start in VR、arm64、Vulkan 和 **Package for Meta Quest**。使用单独的应用 ID 和内含游戏数据的单个 APK。安装前可进行仅针对文件的检查。

```powershell
pwsh -NoProfile -File Tools/Tests/Test-DreamGUIQuestPackage.ps1 -Apk '<path to development APK>' -Package '<test application id>'
```

该检查会读取包签名、名称、Activity、清单文件、arm64 库和嵌入的游戏数据。它从不连接设备。在运行桌面自动化套件之前，请恢复常规宿主设置。

<a id="verify-a-device-build"></a>

## 验证设备构建

运行 `DreamGUI.XR.` 和 `DreamGUI.XRPointer.` 自动化筛选器。合成像素测试夹具需要真实的 RHI。它渲染两种不同的眼睛颜色，测试边缘隔离，并在打包布局和数组布局中采样深度。输入夹具使用场景组件。这两项测试都不能替代追踪或合成器测量。

| 配置 | 验收检查 |
| --- | --- |
| PC OpenXR，Instanced Stereo 关闭与开启 | 从物理遮挡物的每条边缘向外看。文本、墙体和射线命中点在双眼中保持一致。在两个屏幕百分比下重复此操作。 |
| 独立 Android Vulkan，Mobile Multi-View 关闭与开启 | 验证双眼切片、深度和回退平面。检查设备日志中是否有被拒绝的目标。在设备上测量帧时间。 |
| 两个控制器 | 同时拖动相互独立的控件。中断追踪、释放，然后恢复。不应残留待处理的点击、被捕获的项或过期的悬停。 |
| 手腕与手部追踪 | 转动手腕越过两个阈值，移开手，恢复追踪并检查第一次按压。 |
| Quad 图层 | 检查运行时是否创建了图层、回退平面是否不会造成图像重叠，以及移动父项时命中平面是否保持一致对齐。 |

在记录计时的同时记录头显、运行时、RHI、刷新率、像素密度、抗锯齿和热状态。在 90 Hz 下，整个应用每帧有 11.11 ms。分别比较 GPU 和 CPU，并报告丢帧情况。
