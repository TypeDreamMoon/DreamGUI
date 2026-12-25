---
title: 屏幕空间标记
description: UDreamScreenWidgetComponent 和 ADreamScreenWidgetActor —— 一个屏幕空间的 DreamUI 层级，每帧跟随一个世界位置，支持所属玩家的分屏、手动指定的页面几何布局，以及可选的 ViewModel 目标绑定。
---

目标上方的标记、名牌、路径点指示器：一种在屏幕上保持固定大小的小型 UI，追踪世界中的一个点，并始终朝向相机。与 [世界空间 UI](world-space.md) 将面板绘制*到*关卡中不同，屏幕空间标记绘制*在*屏幕上，并且每帧都由一个世界位置投影而来。

<a id="adding-one"></a>

## 添加一个

两种做法，结果一样：

- 从放置 Actor 面板中放置一个 **DreamUI Screen Widget Actor**（`ADreamScreenWidgetActor`）—— 其根组件是一个单独的 `UDreamScreenWidgetComponent`；
- 或者将 **DreamUI Screen Widget**（`UDreamScreenWidgetComponent`）添加到你自己任意一个 Actor 上。它是一个 `USceneComponent`，因此它自己的 `GetComponentLocation()` 就是标记所追踪的世界点。移动或附加该组件，以跟随你想要标记指向的任何对象。

将 `WidgetClass` 设置为一个 `UDreamUserWidget` 蓝图（由 `.dui` 编译出的类也可以）。默认情况下，在 `BeginPlay` 时，组件会在所属玩家的屏幕根上创建该层级；在 `EndPlay` 时，它通过 `RemoveFromViewport` 将其移除，这也会销毁这棵树。

<a id="properties"></a>

## 属性

| 属性 | 默认 | 作用 |
| --- | --- | --- |
| `WidgetClass` | — | 要呈现的控件蓝图。修改它只在重建时生效 |
| `SortOrder` | `0` | 屏幕页面之间的绘制顺序，传递给 `AddToPlayerScreen` |
| `MarkerSize` | `(256, 256)` | 标记在画布单位下的屏幕尺寸，通过 `SetDesiredSizeInViewport` 应用 |
| `bFollowTarget` | 开启 | 每帧从 `GetComponentLocation()` 刷新锚定位置 |
| `bHideWhenProjectionFails` | 开启 | 当目标位于相机后方或投影失败时折叠该控件（见下文） |
| `PlayerIndex` | `0` | 哪个本地玩家拥有该页面**并且**定义投影相机 |
| `ViewModelName` | `None` | `WidgetClass` 上的 Viewmodel 条目，用于接收此组件作为其目标；按名称选择启用 |
| `TargetSetterFunctionName` | `SetTarget` | 在该 viewmodel 上调用的函数，用于把此组件传递给它 |
| `LoadedWidget` | — | 所创建的屏幕页面。托管页面可能处于待处理或池化状态（只读） |

在运行时，`RefreshScreenPosition()` 重新计算一次位置（Tick 会调用它），而 `GetLoadedWidget()` 返回活动页面。

<a id="how-it-places-the-page"></a>

## 它如何放置页面

通过普通视口路径添加的页面是全铺满的，而屏幕栈会在刷新时重新应用全铺满的几何布局。这会重置标记的位置。此组件显式退出该行为：

1. 在 `UDreamScreenUISubsystem::GetOrCreateScreenRoot(OwningPlayer)` 上创建控件，并用 `AddToPlayerScreen(LoadedWidget, OwningPlayer, SortOrder)` 注册它；
2. 为其提供手动指定的几何布局——点锚点 `(0.5, 0.5)`–`(0.5, 0.5)`（与 `ProjectWorldToAnchoredPosition` 的原点，即画布中心相匹配）、居中的轴心 `(0.5, 0.5)`，以及通过 `MarkerSize` 显式指定的 `SetDesiredSizeInViewport`；
3. 设置 `SetPageHasCustomPlacement(LoadedWidget, true)`，这样屏幕栈的全铺满刷新就不会改动标记的几何布局。

每帧，`RefreshScreenPosition()` 调用 `UDreamCanvas::ProjectWorldToAnchoredPosition(Player, GetComponentLocation(), AnchoredPosition)`，并用 `SetPositionInViewport` 写入结果。标记保持固定的屏幕尺寸，且没有 3D 变换。

**将 `.dui` 根控件制作为填满其父级**——锚点 `(0, 0)`–`(1, 1)` 和零 `SizeDelta`——这样 `MarkerSize` 就是标记矩形框的唯一依据。如果根控件还固定了自身的大小和轴心，它会在页面内被再次放置，最终按差值产生偏移，与 [世界空间面板](world-space.md#the-components-properties) 的情况相同。

<a id="split-screen"></a>

## 分屏

`PlayerIndex` 为这两部分工作指定**一个**本地玩家：页面通过 `GetOrCreateScreenRoot(OwningPlayer)` / `AddToPlayerScreen` 在该玩家的屏幕根上创建，而同一玩家的 `APlayerController` 驱动 `ProjectWorldToAnchoredPosition`。因此页面的视口与投影相机始终属于同一个玩家，即使在使用 `PlayerIndex > 0` 时也是如此。

<a id="binding-a-viewmodel-target"></a>

## 绑定 ViewModel 目标

对于距离读数，请为页面提供一个带有 `SetTarget(USceneComponent*)` 函数的视图模型。将 `ViewModelName` 设为条目名（例如 `TargetVM`）。默认值 `None` 会使绑定保持禁用状态。使用 `TargetSetterFunctionName` 可以选择其他函数。

在页面初始化期间，标记会在页面解析完其视图模型之后、在其 `OnInitialized` 和首次属性绑定求值之前，将自身传给 setter。通用的注册前回调运行得更晚，在该求值之后。仅在初始化之后才提供的视图模型无法接收这次一次性调用。请用 `IsValid` 保护 getter，并为模板、预览和未绑定的目标提供安全的默认值。

setter 必须是实例函数，只有一个按值传递、能接受此标记的场景组件对象输入参数，没有输出或引用参数，也没有返回值。例如，相机组件参数无法接受屏幕标记。缺少条目时会在 `Verbose` 级别记录日志。setter 缺失或不兼容时会记录警告。两者都会留下普通标记。

<a id="managed-markers"></a>

## 托管标记

对于大量被动标签，请启用 `bManagedMarker` 和 `bFollowTarget`。调度器会在 actor tick 之后接管更新，并为每个本地玩家共享一次投影。它遵循玩家的投影覆盖设置和画布坐标转换。位于视口外、相机后方或超出 `MaxDisplayDistance`（零表示不限制）的标签会被隐藏。现有的非托管标记保留即时创建和手动刷新 API。

托管页面在可见并拥有创建槽位之前可能为 null。使用 `OnMarkerPresented(Page, GroupSize)` 在分配时以及组大小变化时提供标签数据。`DisplayPriority` 较高者优先。非空的 `ClusterGroup` 会合并同一玩家屏幕上该组中重叠的矩形。优先级相同时按注册顺序处理。未指定名称的组不处理重叠。

`UDreamScreenMarkerSubsystem::SetMarkerLimits` 设置每帧允许的新页面数量以及空闲池上限（默认分别为 16 和 64）。创建槽位为零时仍允许复用。`bPoolPresentation` 允许具有相同类、玩家和排序顺序的**无状态**页面被重新分配。请在呈现回调中重置所有可见状态。带有命名 ViewModel 的页面会保留其原始目标。隐藏的私有页面会被停用并保留，直到其所有者结束播放。检查 `GetMarkerStats` 或 `DreamUI.WorldStats` 以了解积压和复用情况。

<a id="immediate-markers-and-projection-failure"></a>

## 即时标记与投影失败

当 `ProjectWorldToAnchoredPosition` 返回 `false` 时（目标位于相机后方或世界到屏幕的转换失败），如果 `SetShown(false)` 处于开启状态，`bHideWhenProjectionFails` 会折叠该控件。对于位于相机前方的点，即使它投影到视口矩形之外，API 仍返回 `true`，因此**该标志不会剔除屏幕外的目标**；针对刚刚离开边缘的目标的标记仍会显示在其投影位置。如果需要边缘钳制或屏幕外剔除，请在控件中实现相应逻辑。

<a id="automated-verification"></a>

## 自动化验证

`Source/DreamGUITests` 中的 `DreamGUI.ScreenWidget.*` 使用编译好的 `.dui` 夹具、游戏实例上真实的本地玩家以及由 `NewObject` 创建的组件，覆盖上述四项约定：

- `SplitScreenOwnershipAndHandPlacedGeometry` —— `PlayerIndex=1` 使页面归属于玩家 1 的所属控制器和屏幕根，点锚点 / 居中轴心 / `MarkerSize` 在屏幕栈压入和弹出后保持不变，首个 getter 和层级注册都能看到目标，`SetTarget` 已运行一次，并且 `EndPlay` 会移除该页面。
- `SetterSignatureIsCheckedAndDefaultSkipsBinding` —— 默认的 `ViewModelName=None` 不会发起绑定调用，而 `WrongArity`、`WrongReturn`、`WrongType`、`WrongComponent` 以及缺失的函数都会被拒绝且不会被调用；匹配的 `SetTarget` 会被调用一次。
- `ProjectionFailureRespectsHideFlagOnly` —— 投影失败时，如果 `bHideWhenProjectionFails` 开启则折叠该页面，如果关闭则保持显示。

使用以下命令运行它们：`UnrealEditor-Cmd.exe <project>.uproject -ExecCmds="Automation RunTests DreamGUI.ScreenWidget" -unattended -nopause -NullRHI -TestExit="Automation Test Queue Empty"`
