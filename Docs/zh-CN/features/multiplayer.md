---
title: "多人游戏与本地 UI"
description: "说明在单机、监听服务器、专用服务器和 PIE 联机模式下，DreamGUI 界面应该在哪一端创建、UIManager 何时存在，并给出创建、复制状态更新和验证的步骤。"
---

DreamGUI 的界面属于正在看它的那台机器。控件不会被复制：每个客户端构建自己的界面，不参与游玩的服务器不构建任何界面。理解这条规则之后，联机 UI 的问题通常会归结为两个判断——这段创建代码在哪些机器上运行，以及它使用的世界有没有 UI 管理器。这一页先给出规则和入口，再给出在 PIE 中逐项验证的步骤。

界面本身的创建与显示入口见[创建第一个文本控件蓝图](../start/first-widget.md)；每个本地玩家各自的输入、焦点与文本目标见[输入、焦点导航、拖放与弹层](input.md)。

<a id="not-replicated"></a>

## 规则：UI 不复制

`UDreamWidget` 及其子树是本地对象，不参与网络复制。每个客户端自己加载、构建并绘制界面；服务器只有在同时作为本地玩家时才有要显示的东西。因此：

- 不要把“服务器把 UI 创建出来，客户端就能看到”当作同步方式——客户端看不到服务器上的控件。
- 不要让服务器用 RPC 去要求客户端修改界面；应该复制游戏状态，由客户端根据自己的状态更新自己的界面。
- 服务器上是否存在 UI 管理器由世界类型决定，而不是由是否调用了创建函数决定。

<a id="manager-presence"></a>

### UI 管理器在哪些世界存在

`UDreamUIManagerWorldSubsystem` 的 `ShouldRunForWorld` 与 `ShouldCreateSubsystem` 决定一个世界是否有管理器：除 `NM_DedicatedServer` 外，所有网络模式都有管理器；如果当前进程本身是专用服务器进程（`IsRunningDedicatedServer()` 为 true），不论世界自己的网络模式是什么，都按 `NM_DedicatedServer` 处理。

| 世界 | 有 UI 管理器 | 在那里创建的控件 |
| --- | --- | --- |
| 单机、客户端 | 有 | 正常布局、绘制、接收输入和 tick |
| 监听服务器（主机也参与游玩） | 有 | 正常显示在主机屏幕上 |
| 专用服务器 | **没有**，这是设计使然 | 不布局、不绘制、不 tick、不接收输入；请求管理器的代码得到 null |

专用服务器的世界没有玩家观看，因此不会创建管理器，也不会有绘制数据、渲染资源或绘制行。关卡中本来就持有的控件树仍会在那里构建（与 commandlet 中的情况类似），但不会产生画面；自己的代码在那里请求管理器要按“可能为 null”处理。六个交互子系统也会在服务器进程中拒绝创建（`ShouldCreateSubsystem` 返回 false），在 PIE 服务器世界中找不到管理器时会让位。1.1.0 中，专用服务器世界包括编辑器里启动的服务器；UI 管理器同样不会在其中启动。

<a id="where-to-create"></a>

## 在哪里创建界面

<a id="by-player-controller"></a>

### 按玩家控制器创建

玩家控制器的 `BeginPlay` 会在**每一台持有该控制器的机器**上运行，而服务器为每个加入的玩家都持有一个控制器。所以无条件的创建会运行在多个地方：

- 在**专用服务器**上，控件不显示，只为该服务器世界触发一次警告；
- 在**监听服务器**上，每个加入的玩家都会让主机屏幕上多出一份界面，因为服务器也是本地机器，有 UI 管理器。

把创建放到“这是不是本机玩家”的判断之后：

```cpp
// 在 PlayerController::BeginPlay 里
Super::BeginPlay();

if (!IsLocalController())
{
    return;
}

// 再用 Create Dream Widget 创建，并把 Owning Player 设为 this，
// 然后把返回的控件 Add to Viewport / Add to Player Screen。
```

`Create Dream Widget`（1.1.0 起取代旧节点 **Create Dream Widget Of Class**）在创建时会把控件指向传入的 `Owning Player`，并且**拒绝非本地控制器**，此时返回 null，行为与 UMG 的 Create Widget 一致。因此，即使漏写了 `Is Local Controller` 判断，只要传的是 Owning Player，专用服务器和远程玩家的控制器也不会得到界面；显式判断仍更清楚，也避免了无意义的创建调用。如果还要支持分屏，每个本地玩家分别创建自己的一份，不要共用一个控件实例。

<a id="by-hud"></a>

### 在 HUD 中创建

`AHUD` 只会为本地玩家生成，不会为服务器上远程玩家的控制器生成。因此 HUD 的 `BeginPlay` 里构建的 UI 已经位于正确的机器上，也不需要再判断控制器是不是本地控制器：

```text
AHUD::BeginPlay
  └─ Create Dream Widget（Owning Player 传 HUD 所属的本地 PlayerController）
       └─ Add to Viewport / Add to Player Screen
```

如果界面需要知道它属于哪个玩家（例如分屏、多个本地玩家、输入路由），显式把所属的 `PlayerController` 作为 Owning Player 传入最稳妥。不要使用服务器端共享的“当前玩家”或默认玩家索引来猜测归属。

<a id="creation-entry"></a>

### 创建入口与参数

| 入口 | 作用 |
| --- | --- |
| `UDreamUIBPLibrary::GetOrCreateScreenSpaceUIRoot` | 取得（必要时创建）当前世界的屏幕空间根画布 |
| `UDreamUIBPLibrary::AddWidgetOfClassToViewport` | 实例化一个控件类并放到屏幕根，可带 `SortOrder` |
| `UDreamScreenUISubsystem::AddToViewport`、`AddToPlayerScreen`、`RemoveFromViewport` | 按本地玩家把页面加到屏幕或从屏幕移除 |
| `Create Dream Widget`（蓝图节点） | 创建控件并指定 Owning Player；非本地控制器返回 null |

屏幕 UI 的根画布由 `UDreamScreenUISubsystem` 按本地玩家按需创建；分屏时每个本地玩家有各自的根画布、屏幕射线器和页面栈。屏幕页面的排序见[渲染、混合、遮罩、渐变与效果](rendering.md)，世界空间画布的排序见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。专用服务器上这些入口不会产生管理器，所以不要把“取根画布再创建”当作在服务器上准备界面的方式。

<a id="servers"></a>

## 专用服务器与监听服务器

<a id="dedicated-server"></a>

### 专用服务器：没有管理器，也没有画面

在专用服务器世界里注册控件时，DreamGUI 会记录一条日志，每个世界只记录一次：

```text
<widget>: created in <world>, a dedicated server's world. A dedicated server has no DreamUI manager by design ...
```

它会点名第一个被创建的控件；同一世界中之后创建的控件不再重复报告。这是一条警告，不是错误：控件留在那里无害，只是无用。1.1.0 修正了这一行为，使同一世界只警告一次。另一方面，一个**本应有管理器却没有**的世界——客户端、单机、编辑器世界——仍会触发 ensure，因为那属于 DreamGUI 需要解释的状态。

在专用服务器上不要尝试绕过这一限制：没有管理器就不会有布局、绘制、输入或 tick，创建出来的控件不会因为服务器多做几步而出现在任何客户端上。需要服务器的状态参与 UI 时，复制状态即可（见下一节）。

<a id="listen-server"></a>

### 监听服务器：主机也是玩家

监听服务器有 UI 管理器，主机屏幕属于本地玩家，因此主机的界面正常显示。但监听服务器进程还持有每个远程玩家的 `PlayerController`：

- 无判断地在每个 `PlayerController::BeginPlay` 中创建 UI，会让主机为每个加入的玩家各画一份相同的界面；
- 远程玩家的 UI 应在远程玩家自己的客户端上创建，主机屏幕上只需要主机自己的那一份；
- 用 `Is Local Controller` 判断，或者只经由 HUD 创建，就能自然地区分这两种情况。

<a id="level-held-widgets"></a>

### 服务器上的 Widget 树

在关卡里摆放或由关卡持有的 DreamGUI 控件树在专用服务器上仍会构建，只是没有管理器让它运行；这与 commandlet 中构建控件树的情况类似。不要依赖这些关卡对象在服务器上执行 UI 的初始化逻辑或业务逻辑，也不要因为“客户端上也有这棵树”就假设它们是同步的。

<a id="replicated-state"></a>

## 用复制状态驱动界面

服务器负责改变游戏状态，客户端负责把状态画出来。界面更新应该建立在复制属性或 `RepNotify` 上，而不是从服务器发送“把文字改成……”这类 UI 指令：

1. **在服务器上修改复制属性。** 属性放在复制的 Actor、Component 或 PlayerState 上，由服务器写入。
2. **在客户端接收变化。** 用 `RepNotify` 函数在客户端收到新值时读取它；或者在本地逻辑中读取复制后的属性。界面操作只在本机玩家与本地 UI 存在时执行，不要把它放在服务器端路径上。
3. **更新本地控件。** 在客户端把值写到控件的属性、ViewModel 或绑定的数据源上。只读 FieldNotify 变量可以在赋值并广播后驱动绑定更新，细节见[事件路由、绑定与 ViewModel](../authoring/bindings.md)；如果用的是 `.dui` 绑定，不要把具体更新代码写在服务器端。
4. **不要回传 UI 状态。** 滑块、开关等交互先修改本地控件，再把结果作为游戏意图发送给服务器（例如通过 RPC 修改服务器状态）；服务器确认后由复制状态回流。否则服务器和客户端会各自维护一份 UI 状态，最终不一致。

1.1.0 起 `Create Dream Widget` 的创建引脚会显示可在创建时设置的属性（包括 `.dui` 的 `props`），可以在客户端创建时一次性传入初始数据；创建完成后仍应以复制状态为准，而不是把初始值当成同步机制。

<a id="pie"></a>

## 在 PIE 中验证

<a id="pie-modes"></a>

### 三种联机模式

| PIE 联机模式 | 世界结构 | UI 出现在哪里 |
| --- | --- | --- |
| Play Standalone | 一个单机世界 | 有，且只有一份 |
| Play As Listen Server | `UEDPIE_0` 是主机，其余是客户端 | 每个本地窗口各自显示自己玩家的 UI |
| Play As Client | `UEDPIE_0` 是**专用服务器**，客户端从 `UEDPIE_1` 开始 | 只在客户端窗口；服务器窗口没有 UI |

`Play As Client` 就是在编辑器中模拟专用服务器的模式。启用 *Run Under One Process* 时，服务器在编辑器进程里运行；关闭时，它会作为独立的服务器进程运行。无论哪种方式，`UEDPIE_0` 都没有 UI 管理器，只能在日志和 ensure 层面看到服务器侧的行为。

<a id="verification-steps"></a>

### 验证步骤

1. 在编辑器里把 Play 的 Number of Players 设为 2，并选择一种联机模式。先跑 **Play Standalone** 作为基线：确认界面只在本地窗口中显示一份，再进入联机模式。
2. 选 **Play As Listen Server**。分别在主机窗口和客户端窗口触发同一入口（例如进入游戏、打开菜单）。预期：主机窗口只显示主机自己的界面，客户端窗口显示客户端自己的界面；监听服务器不会为远程玩家在主机屏幕上多创建一份。如果主机窗口出现每个玩家一份的重复界面，回到[按玩家控制器创建](#by-player-controller)检查 `Is Local Controller` 与 Owning Player。
3. 选 **Play As Client**。预期：客户端窗口正常显示界面；`UEDPIE_0` 的专用服务器日志出现一次关于该世界没有 DreamUI 管理器的警告，而不是每个控件都刷一条；客户端与单机世界不应出现“本应有管理器”的 ensure。若服务器侧代码需要管理器，应检查是否对 null 做了处理。
4. 检查专用服务器上的关卡持有控件：它们不布局、不绘制、不接收输入；如果服务器业务逻辑依赖了它们，把逻辑改到复制状态或真正的服务器对象上。
5. 修改一次复制状态（例如在服务器上改玩家名称、生命值或开关），确认客户端通过 `RepNotify` 更新自己的界面，而不是等待服务器的 UI 指令；再断线重连，确认客户端重新构建自己的界面后能读到当前状态。

<a id="logs-and-platforms"></a>

### 日志与平台边界

联机相关日志使用 `DreamGUI` 类别；注册在专用服务器世界中的警告是普通警告，不是 error。日志、控制台与排错入口见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)。1.1.0 的发布与验证目标是 Win64，专用服务器目标没有构建或运行过；因此上面的联机规则来自文档与子系统条件，平台状态以[打包、平台与已知限制](../troubleshooting/platforms.md)为准。

<a id="common-mistakes"></a>

## 常见错误

| 现象 | 原因与处理 |
| --- | --- |
| 监听服务器上主机出现多份界面 | 在 `PlayerController::BeginPlay` 中无判断创建；用 `Is Local Controller` 或改在 HUD 中创建，并传入正确的 Owning Player |
| 专用服务器日志反复出现“no DreamUI manager” | 服务器侧每个玩家、每个控件都尝试创建 UI；放到本地判断之后，必要时接受一次警告即可 |
| 客户端看不到服务器创建的界面 | UI 不复制；服务器应复制状态，由客户端自己创建并更新界面 |
| 客户端界面更新滞后或回退 | UI 状态由服务器 RPC 直接改写；改为复制属性 + RepNotify 驱动本地界面 |
| 服务器侧访问 UI 管理器崩溃 | 专用服务器没有管理器；请求结果可能为 null，必须判空 |
| 分屏时两位玩家看到同一份状态 | 共用了控件实例或默认玩家；按本地玩家分别创建，传各自的 Owning Player，并使用每个玩家独立的输入与焦点 |
