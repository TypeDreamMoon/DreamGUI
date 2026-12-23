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

将 `WidgetClass` 设置为一个 `UDreamUserWidget` 蓝图（由 `.dui` 编译出的类也可以）。在 `BeginPlay` 时，组件会在所属玩家的屏幕根上创建该层级；在 `EndPlay` 时，它通过 `RemoveFromViewport` 将其移除，这也会销毁这棵树。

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
| `LoadedWidget` | — | 所创建的屏幕页面，在 `BeginPlay` 与 `EndPlay` 之间有效（只读） |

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

标记自身的世界位置是层级所声明的任何数据绑定的天然“目标”——例如距离读数。如果 `WidgetClass` 声明了一个名为 `ViewModelName` 的 viewmodel 条目，并带有一个函数 `TargetSetterFunctionName`（默认为 `SetTarget`），该函数接收一个 `USceneComponent` 派生类型的对象参数且无返回值，那么组件会在 `CreateDreamWidget` 的**创建回调中**将自身传递给它——在 `Initialize` 之后（此时 viewmodel 已解析）但在 `RegisterDreamWidgetHierarchy` 之前，因此也在任何行为的 `Awake` 或首次绑定求值之前。读取目标的绑定永远不会看到未设置的值。

该绑定是尽力而为且基于反射的：

- `ViewModelName` 默认为 `None`——普通控件会跳过该绑定，且不会产生日志噪音。将其设置为条目名称（例如 `ScreenSpaceIndicator` 示例中的 `"TargetVM"`）即可选择启用。
- 在 `ProcessEvent` 之前会检查 setter 的**完整参数签名**（无返回值、恰好一个按值传递的 `USceneComponent` 派生类对象参数、无输出或引用参数），因此配置错误的 `TargetSetterFunctionName` 无法破坏参数帧。
- 缺少 viewmodel 时记录 `Verbose`；viewmodel 存在但 setter 缺失或不匹配时记录 `Warning` 并跳过绑定。无论哪种情况，组件都能作为普通标记继续工作。

由于绑定取决于 setter 的签名，绑定到 viewmodel 字段的层级仍应对其 getter 做空目标防护（例如 `IsValid` + 一个安全的默认值）——`ScreenSpaceIndicator` 示例中的 `VM_IndicatorTarget.GetTargetLocation` 就是这样做的，因此 CDO 以及组件回调之前求值的任何绑定也都是安全的。

<a id="projection-failure-and-off-screen-targets"></a>

## 投影失败与屏幕外目标

当 `ProjectWorldToAnchoredPosition` 返回 `false` 时（目标位于相机后方或世界到屏幕的转换失败），如果 `bHideWhenProjectionFails` 处于开启状态，`SetShown(false)` 会折叠该控件。对于位于相机前方的点，即使它投影到视口矩形之外，API 仍返回 `true`，因此**该标志不会剔除屏幕外的目标**；针对刚刚离开边缘的目标的标记仍会显示在其投影位置。如果需要边缘钳制或屏幕外剔除，请在控件中或 `RefreshScreenPosition()` 的子类中实现。

<a id="automated-verification"></a>

## 自动化验证

`Source/DreamGUITests` 中的 `DreamGUI.ScreenWidget.*` 使用编译好的 `.dui` 夹具、游戏实例上真实的本地玩家以及由 `NewObject` 创建的组件，覆盖上述四项约定：

- `SplitScreenOwnershipAndHandPlacedGeometry` —— `PlayerIndex=1` 使页面归属于玩家 1 的所属控制器和屏幕根，点锚点 / 居中轴心 / `MarkerSize` 在屏幕栈压入和弹出后保持不变，VM 目标在层级注册时已绑定，`SetTarget` 已运行一次，并且 `EndPlay` 会移除该页面。
- `SetterSignatureIsCheckedAndDefaultSkipsBinding` —— 默认的 `ViewModelName=None` 不会发起绑定调用，而 `WrongArity`、`WrongReturn`、`WrongType` 以及缺失的函数都会被拒绝且不会被调用；匹配的 `SetTarget` 会被调用一次。
- `ProjectionFailureRespectsHideFlagOnly` —— 投影失败时，如果 `bHideWhenProjectionFails` 开启则折叠该页面，如果关闭则保持显示。

使用以下命令运行它们：`UnrealEditor-Cmd.exe <project>.uproject -ExecCmds="Automation RunTests DreamGUI.ScreenWidget" -unattended -nopause -NullRHI -TestExit="Automation Test Queue Empty"`
