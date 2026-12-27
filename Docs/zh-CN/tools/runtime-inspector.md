---
title: 运行时检查器与输入路由
description: 选取一个活动的 DreamGUI 控件，定位其源文件，并追踪指针从射线检测经过处理程序、焦点到捕获的全过程。
---

<a id="pick-a-live-widget"></a>

## 选取活动控件

在 Unreal Editor 中，选择 **Window → DreamGUI Profiler → Inspect → Enable Ctrl+Shift+I**。启动 PIE，在游戏视口内单击并将指针移到控件上。按 **Ctrl+Shift+I** 打开 **DreamUI Inspector**。无需录制。**Inspect** 菜单还有一个 **Pointer ID** 字段，用于被追踪的射线。完成后选择 **Disable Ctrl+Shift+I**。该快捷键设置应用于当前进程中的所有 PIE 窗口。

要在 PIE 仍在运行时检查已录制的行，请选中该行并选择 **Inspect → Open live widget in Inspector**。当控件已消失或该行没有控件链接时，此命令处于禁用状态。

PIE 或 Development 游戏中的控制台也可以用 `DreamGUI.Inspect.Hotkey 1` 启用该快捷键。将焦点放在游戏视口上，指向 UI 并按 **Ctrl+Shift+I**。该快捷键跟随与 Slate 用户关联的本地玩家，默认使用该玩家的鼠标。一条持续五秒的屏幕消息会显示控件路径、大小和最近的用户控件类。用 `DreamGUI.Inspect.Hotkey 0` 禁用该快捷键。它默认关闭。

要指定玩家或追踪的控制器，请在拥有该 UI 的世界中使用控制台。`DreamGUI.Inspect 2 1023` 检查用户 2、指针 1023。两个参数默认均为零。`DreamGUI.Inspect.Pointer 1023` 更改快捷键使用的指针。请使用分配给自己的射线指针的 ID。恢复 `0` 以使用鼠标选取。抬起的手指或已失效的射线没有实时命中。

选取器读取该指针处理的上一次命中，包括覆盖在启用的父控件之上的禁用控件。它不会发送点击、创建指针，也不会在猜测的屏幕位置重新执行射线检测。游戏暂停时，上一次处理的命中可能比可见光标更早。未命中的射线会将其清除。检查器独立于录制工作。Shipping 构建会省略该命令、快捷键和 JSON 写入器。导出捕获的调用会返回 false。

<a id="follow-a-gamepad-action"></a>

## 追踪手柄操作

在 **Events** 上查找 `Action.<row name>` 和指针 `-1`。目标是获胜作用域的控件，全局绑定则为空。处理程序是回调接收者。操作可以先开始按住，然后在释放时被取消而不执行。获得焦点的控件会先于命名操作接收按键。被消耗的焦点路由可以解释操作为何从未执行。按键条目只记录按下或抬起。追踪不存储物理按键名称、输入的字符或操作显示文本。

<a id="find-the-source-in-pie"></a>

## 在 PIE 中查找源

一次选取会在被选取的世界中打开 **DreamUI Inspector**，并在其层级和详细信息中选中该控件。当控件仍处于注册状态时，还可以在[Profiler 面板](profiler-panel.md)的 **Widgets**、**Invalidations**、**Bindings**、**Hits** 或 **Events** 上双击已链接的控件。仅凭保留的录制无法重新打开已销毁的实例。

源栏首先使用该实例的所属树，因此命名插槽可以显示来自另一个蓝图的子项。对于文本编写的控件，检查器会解析当前文件并查找区分大小写的控件 ID。**Reveal .dui** 通过编辑器桥接将其行和列发送给 DreamGUI VS Code 扩展。请在扩展运行的情况下打开项目工作区以接收。如果 ID 不存在，源栏会标识该文件，请求则指向开头。**Open Blueprint** 在 Unreal 中打开该资产。没有所属蓝图的原生控件会显示其类路径。烘焙构建没有创作文件路径。

<a id="follow-a-click"></a>

## 追踪一次点击

1. 在 **Window → DreamGUI Profiler** 中于玩家的世界开始录制，单击一次并暂停录制。
2. 选择一个帧并打开 **Events**。搜索 `U2 P1023` 以追踪一条射线，或搜索 `U0 P0` 以追踪第一个鼠标。清除画布筛选以包含未命中、已分离的目标和世界 Actor。
3. 按录制顺序读取各行。选择一行以查看其目标、处理程序和射线检测器路径。如果按下和释放落在不同的帧中，请使用时间线箭头追踪第二条边。

| 阶段 | 含义 |
| --- | --- |
| 已禁用 | 顶层控件与允许接收该事件的目标不同。 |
| 命中或未命中 | 指针管线确定了一个目标或空白区域。Press、Hold、Release 和 Hover 描述触发方式。缓存结果可以在没有新的射线相交的情况下产生命中。 |
| 路由 | 实际分派路径上的控件或 Actor。只有分派到达父项时，父项才会出现。 |
| 处理程序 | 调用了某个行为、Actor 或组件，并允许继续传播。 |
| 已消耗 | 处理程序返回 false，阻止向父项传播。同一对象上的其他处理程序仍可运行。弹出窗口拦截会显示为单独的 Popup 事件。 |
| 焦点 | 玩家选中的控件发生了更改。焦点丢失或获得的行会在回调运行之前记录该分配。 |
| 捕获 | 按下目标被获取、释放或取消。这描述 DreamGUI 的按下所有权。 |

**Hits** 仍显示路由之前的各个 UI 射线相交结果。**Events** 包含通过同一指针管线的导航，以及手势的第一个指针 ID。它不捕获按键值、字符、文本字段内容、绑定值或剪贴板数据。对象名称、显示路径和资产路径可能包含项目特定信息。在共享导出之前请检查它们。

录制每个样本最多保留 1,024 行事件。**TRUNCATED** 标志也涵盖此上限。JSON 在 `frames[].events` 中保留时间顺序。每行包含 `userIndex`、`pointerId`、`stage`、`event`、`target`、`handler`、`raycaster`、`widgetIndex` 和 `canvasIndex`。缺失的索引为 −1。

<a id="diagnose-work-caused-by-the-interaction"></a>

## 诊断交互引起的工作

- 在 **Invalidations** 上，当发出通知时，检查最内层观察到的 setter 的 `dirtySources`。这些作用域涵盖常见的大小、锚点、变换、可见性和不透明度 setter 以及轮询的属性写入。位于这些作用域之外的通知仍会有原因和计数。同一个 setter 可以使多个后代变脏。
- 在 **Bindings** 上，比较目标控件上的 `pollCount`、`pollMs` 和 `pollSources`。这些计数统计属性轮询循环的尝试次数，包括因依赖不完整而跳过的尝试。耗时包含 getter 和 setter 中的同步工作。来源标识 getter、目标以及选择轮询的原因。字段通知和一次性求值不计入。每个控件上每个类别最多保留八个不同来源。如需更深入的审计，请使用 `DreamUI.Binding.Dump`。
- 在 **Batches** 上，选择一个绘制项。**Batch search** 报告工作线程创建该批次时捕获的最终决策，例如重叠的不兼容绘制项、3D 屏障或搜索耗尽。保留的绘制项可能携带来自更早帧的决策。`searchStop` 为空表示不可用，包括结构性标记以及在记录之前构建的绘制项。**Split vs previous** 单独比较最终的相邻绑定键。
- 字体批次显示 `fontAsset`、累计 `fieldHits`、`fieldMisses` 和 `bakedGlyphs`，以及当前 `pendingGlyphs`。跨帧比较同一字体。多个绘制项和世界可以共享同一资产，因此对各行求和会造成重复计算。
