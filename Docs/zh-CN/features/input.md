---
title: "输入、焦点导航、拖放与弹层"
description: "DreamGUI 的按玩家输入模型：事件系统、射线器与输入模块，焦点与 Tab/手柄导航，模态与弹层，tooltip、拖放、动作路由和输入模式入口。"
---

DreamGUI 的输入在核心之上的 `DreamGUIInput` 模块中，按**本地玩家**隔离：每个本地玩家有自己的指针、焦点、文本目标和弹层栈，分屏里的第二个玩家不会借用第一个玩家的输入状态。这一页是输入层的参考；键盘字符如何接入、UI-only 输入模式该配哪个视口客户端，见[配置键盘字符输入与输入模式](../start/keyboard-input.md)。

<a id="pieces"></a>

## 输入系统的组成

| 部分 | 代表类型 | 作用 |
| --- | --- | --- |
| 世界输入子系统 | `UDreamUIInputSubsystem` | 每个世界一个。为每个本地玩家持有 `UDreamUIInputUser`，并在 `TG_PostPhysics` 中按玩家推进一帧；暂停时也运行，位置在玩家控制器处理完输入之后、UI 布局与绘制之前 |
| 玩家事件系统 | `UDreamEventSystem` | 某个玩家在关卡里的“门面”：细节面板保存该玩家的设置，函数读写该玩家状态，委托转发该玩家的事件 |
| 事件系统预设 Actor | `ADreamEventSystemActor`、`ADreamStandaloneInputEventSystemActor`、`ADreamEnhancedInputEventSystemActor` | 承载事件系统与输入绑定。`EventSystemActorClass` 默认指向 `/Script/DreamGUIInput.DreamStandaloneInputEventSystemActor`；场景里没有放置时由输入子系统按该类生成 |
| 输入模块 | `UDreamPointerInputModule`、`UDreamStandaloneInputModule` | 把原始按键、指针、触摸与导航输入变成 DreamUI 指针事件和导航动作 |
| 射线器 | `UDreamScreenSpaceRaycaster`、`UDreamWorldSpaceRaycaster` | 屏幕空间与世界空间的命中测试，每个玩家一套 |
| 交互服务 | `UDreamUINavigationStack`、`UDreamUIPopupLayer`、`UDreamUIModalSubsystem`、`UDreamUITooltipSubsystem`、`UDreamUIDragDropSubsystem`、`UDreamUIVirtualCursorSubsystem`、`UDreamUIActionRouter` | 作用域栈、弹层、模态、提示、拖放、虚拟光标和动作路由 |

用 `UDreamEventSystem::GetDreamEventSystemInstance(WorldContextObject, UserIndex)` 可以按玩家取事件系统；`GetPlayerControllerForUser` 和 `GetLocalPlayerForUser` 是同一个 `UserIndex` 到本地玩家的统一映射。`UserIndex=0` 在没有注册本地玩家时会回退到第一个玩家控制器，让单人项目在本地玩家就绪前也能工作。

插件自带两个预设 Actor：`ADreamStandaloneInputEventSystemActor` 用引擎旧的按键绑定直接收输入，项目不必先配映射；`ADreamEnhancedInputEventSystemActor` 只把鼠标按键与滚轮换成 Enhanced Input 动作，导航和触摸仍走继承来的绑定，对应蓝图 `/DreamGUI/Blueprints/DreamEventSystemActor_EnhancedInput`。使用 Enhanced Input 预设时，暂停帧里的点击要求动作开启 `bTriggerWhenPaused`；插件自带的 `IA_*` 动作已开启。

输入来源也可以换成 Slate：`UDreamGUISettings::bUseSlateInputSource` 默认 `false`，打开后 `FDreamUISlateInputSource` 作为输入预处理器先于游戏视口收到鼠标、键盘、摇杆和触摸，预设 Actor 同时退下。它在任意输入模式（包括 UI-only）下都有效，但不会接管 UMG 覆盖层上的指针，也不会在 UMG 持有键盘焦点时抢键。`SlateInputConsumePolicy` 默认 `Never`，另有 `WhenOverUI` 和 `WhenHandled`；具体配置见[配置键盘字符输入与输入模式](../start/keyboard-input.md)。

<a id="per-player"></a>

## 每个本地玩家：UserIndex、指针与事件

`UserIndex` 是贯穿全局的玩家编号，事件系统、指针事件、射线器、动作栏、弹层、模态、输入模式和动作触发器都以它区分玩家。控件上的 `UserIndex = -1` 通常表示“跟随拥有该控件的玩家”，例如 `UDreamUIActionBar`、`UDreamUIActionTrigger` 和 `UDreamUINavigationScope`。

**指针 id 有三段固定区间：** 鼠标以及替代它的虚拟光标是 `0`，手指是 `100 + 序号`（用 `DreamUIPointerIds::ForTouch` 取得），项目或测试自建的指针从 `1000` 开始。`DreamUIPointerIds::IsTouch` 只把 `[100, 1000)` 当作触摸。这样鼠标、第一根手指和导航指针不会再争用同一个 `0` 号指针。

每个玩家的 `UDreamUIInputUser` 还保存自己的文本输入目标（`GetTextTarget` / `SetTextTarget`）和当前输入设备；正在编辑的文本框属于哪个玩家，平台的字符事件就路由到那个玩家。分屏里两个玩家可以各自编辑自己的字段，不会互相插入字符；字符如何从视口送进 DreamUI 的配置见[配置键盘字符输入与输入模式](../start/keyboard-input.md)。

按下落在哪个控件由指针命中决定；抬起会发给接住按下的控件，并在满足点击判定时发出点击。`UDreamPointerEventData` 同时记录 `UserIndex`、`PointerID`、悬停栈、按下控件、世界点与法线、滚轮轴、拖拽状态、拖拽操作以及双击计数；`UDreamKeyEventData` 用 `bHandled` 表示“已有人处理”，默认 `false`，并带 `FocusedWidget`、修饰键和 `AnalogValue`；`UDreamGestureEventData` 携带 `Pinch` 或 `Swipe`。三类事件都派生自 `UDreamBaseEventData`。

指针事件从命中的控件沿父链向上冒泡，直到某个处理者返回 `false`；`UDreamUserWidget::bAllowEventBubbleUp` 默认开启。按键事件用 `bHandled` 停止冒泡，这是按键“有没有人接住”和指针“能不能继续冒泡”的语义差异。`DoubleClickTime` 默认 `0.3` 秒，`LongPressTime` 默认 `0.5` 秒。

三个指针时间戳（`PressTime`、`ReleaseTime`、`ClickTime`）都取自 `UDreamEventSystem::GetPointerClockSeconds` 的**指针时钟**：这是世界的真实时间，不随暂停停止，也不随时间膨胀拉伸。暂停菜单里的长按和双击因此仍按真实秒数判断；需要比较时间时不要用游戏时钟。

<a id="focus"></a>

### 焦点

焦点按玩家保存。`UDreamWidget` 提供 `SetFocus(UserIndex, PointerId)`、`HasFocus`、`ClearFocus`，以及 UMG 命名的 `SetKeyboardFocus`、`SetUserFocus`、`ClearKeyboardFocus`、`HasKeyboardFocus`、`HasUserFocus`、`HasFocusedDescendants`、`SupportsKeyboardFocus`。`SetKeyboardFocus` / `HasKeyboardFocus` 使用控件**所属玩家**的索引；`SetUserFocus` / `HasUserFocus` 使用传入的 `PlayerController` 所对应的本地玩家索引。它们都不是对“当前第一个控制器”发问。

取焦点需要控件可聚焦（`bIsFocusable=true`，或由可选择控件行为提供焦点）；关掉 `bIsFocusable` 会让该控件已有的焦点失效。隐藏或不可交互的控件不能取焦点；通过导航聚焦时，`FocusSelectable` 还会拒绝当前不可导航的可选择控件。`bFocusVisibleOnlyFromKeys` 默认开启，行为类似 CSS 的 `:focus-visible`：只有键盘、方向键或手柄把焦点移过去时才画 Focused 外观和焦点环，鼠标点击不会把焦点外观留在按钮上。焦点环由 `NavigationSelectionClass` 指定的控件类绘制，其默认值是 `/DreamGUI/Controls/BP_NavigationSelectionInputHandler`，把该设置留空就不画；`UUISelectable::SetUseFocusRing(false)` 可让自带焦点外观的控件拒绝焦点环。

<a id="raycasters-and-modules"></a>

## 射线器与输入模块

命中测试由「射线器」完成。屏幕空间射线器从指针位置投影到画布；世界空间射线器由该玩家的视角发出。两者的关键默认值如下：

| 属性 | `UDreamScreenSpaceRaycaster` | `UDreamWorldSpaceRaycaster` |
| --- | --- | --- |
| `RayLength` | `100000` | `100000` |
| `DragThreshold` | `5`，按目标局部空间的画布单位计，运行时按画布缩放换算 | `5`，同样按目标局部空间计 |
| `bHoldToDrag` / `HoldToDragTime` | `false` / `0.5` 秒 | `false` / `0.5` 秒 |
| 指针来源 | 指针屏幕位置 | `PointerSource` 默认 `Mouse`，可设 `ScreenCenter` 作为第一人称准星 |
| 世界遮挡 | — | `bOccludeByWorld=true`，默认走 `Visibility` 通道 |

拖拽阈值和双击距离使用同一个度量：移动够远才算拖拽，两次按下离得太远就不算双击。世界空间射线器是**每个玩家一个，而不是每个面板一个**；世界空间根只要 `TraceChannel` 与它一致就会被命中，增删、移动面板不需要通知射线器。没有手动放置时，输入子系统会在一个临时的 `DreamInteractionHost_P*` Actor 上创建。`bOccludeByWorld` 开启时，最近的那个阻挡命中既是遮挡物也是目标；关闭它，或放置一个带 `UserIndex` 的自己的世界射线器，可以改变这一点。

命中形状由视觉组件的 `RaycastType` 决定：`Rect`（默认）、`Mesh`、`VisiblePixel`、`Custom`。`VisiblePixel` 读取主贴图像素，阈值由 `VisiblePixelThreshold` 控制（默认 `0.1`），只适用于能从贴图读像素的视觉；使用动态图集的精灵、动态字体绘制的文本不支持，会退回几何命中。`Custom` 可挂 `UDreamVisualCustomRaycast`；环形菜单使用的 `UDreamRingSectorRaycast` 按十二点顺时针的环形扇区命中，`OuterRadius <= 0` 表示无界。

`UDreamPointerInputModule` 是指针输入模块的抽象基类，`UDreamStandaloneInputModule` 提供鼠标、触摸、滚轮、键盘导航和虚拟光标的入口，例如 `InputScroll`、`TapNavigation`、`SetOverridePointerPosition`。Enhanced Input 预设只替换鼠标按键和滚轮的来源，导航、触摸仍由该模块处理。射线器的粗筛、树求解和精确命中分三步进行：候选粗筛可在线程上运行，树合并与精确测试回到游戏线程，并按绘制顺序排序。

<a id="navigation"></a>

## 焦点与导航

<a id="tab"></a>

### Tab 与 Shift+Tab

项目设置（*Project Settings ▸ Plugins ▸ Dream GUI*）里的导航默认值：

| 设置 | 默认 |
| --- | --- |
| `bTabNavigation` | `true` |
| `TabOrder` | `Hierarchy`（深度优先，兄弟按 `TabIndex`）；`LegacyGeometric` 保留旧的几何顺序 |
| `bTabWrapsAtScreenEnd` | `true` |
| `bTabStartsTextEdit` | `true`，Tab 落到文本框上即开始编辑 |
| `bFocusVisibleOnlyFromKeys` | `true` |
| `bUsePlatformAcceptBack` | `true`，运行时加入平台自己的确认/返回键 |
| `InputModeWithoutScope` | `All` |

每个控件的 Tab 相关属性默认是 `bIsTabStop=true`、`TabIndex=0`、`TabNavigation=Continue`。`TabNavigation` 的五种取值分别是：`Continue` 就地走完再往后走；`Cycle` 在内部循环；`Contained` 到头停住；`Once` 整块只算一个停靠点，Tab 从选中行或 `ResolveTabEntry` 指定的位置进入、下一次 Tab 离开；`None` 内部没有停靠点，但方向键、指针和代码仍能到达。列表、平铺列表和树视图是 `Once`。滚出视野的停靠点会被滚进来；tooltip、弹出面板和滚动条永远不是停靠点；模态、调暗背景的对话框和循环弹层会把 Tab 关在里面。

导航键在项目设置里成表配置：方向键默认是方向键、手柄十字键和左摇杆；确认键默认 `Enter`、`SpaceBar`、`Gamepad_FaceButton_Bottom`；返回键默认 `Escape`、`Gamepad_FaceButton_Right`；翻页键是 `PageUp`/`PageDown` 和左右扳机；`Home`/`End` 用于滚到两端；左右肩键默认切换当前 `IDreamUITabSwitchTarget` 的标签。改键后下一次按键即生效。玩家有 DreamGUI 焦点或 Tab 停靠点时，Slate 从裸视口发起的 Tab/方向键导航会被拦下，不会把焦点移进 UMG。

<a id="directional-navigation"></a>

### 方向键、手柄与导航规则

方向导航默认按控件位置和 `DirectionKeys` 找落点。`UDreamWidget::GetOrCreateNavigation()` 可以给任意控件挂 `UDreamWidgetNavigation`，其中 `Up`、`Down`、`Left`、`Right`、`Next`、`Previous` 六个方向各有规则：`Escape`（默认，交给全局扫描）、`Stop`、`Wrap`、`Explicit`、`Custom`、`CustomBoundary`。`SetRule`、`SetExplicitTarget`、`SetCustomDelegate`、`SetAllNavigationRules` 是常用入口。`bCanNavigateHere` 默认允许作为落点，但仍要与可聚焦、可见、可交互一起判断。

`bRestrictNavigationArea` 默认为 `false`；打开后，方向导航被限制在该控件的子树内。走到边界时由 `NavigationBoundaryRule` 决定：`Stop`（默认，停在原地）、`Wrap`（从同一区域另一边接上）或 `Escape`（交给外层，像列表把移动交还给页面）。列表和网格可用规则把内部逐行移动和边界翻页分开。

<a id="scopes"></a>

### 导航作用域与输入模式

`UDreamUINavigationScope` 代表一个界面、面板或对话框：它入栈时拿焦点，出栈时焦点归还，记住上次交出去时焦点在哪。`UDreamUINavigationStack` 按推入顺序而不是控件树顺序排列作用域，所以从页面里打开的对话框无论挂在何处都在页面前面。作用域可设置 `ConfineNavigation`（是否把方向键关在里面）、`DesiredFocusTarget`、`RestoreLastFocus`、`CloseOnBack` 和 `InputMode`。

`InputMode` 有三档：

| 值 | 含义 |
| --- | --- |
| `All` | 内置导航、确认、返回、翻页、切标签都有效；游戏听到 UI 没留下的按键 |
| `Menu` | UI 行为与 `All` 相同，但项目自己的玩法输入应询问 `GetEffectiveInputMode`，看到 `Menu` 就忽略该玩家 |
| `Game` | 对该玩家关闭内置的导航、确认和返回，HUD 按钮不会被手柄十字键走到，也不会被跳跃键按下；控件显式注册的绑定、指针和打字仍然有效 |

没有活动作用域时使用 `InputModeWithoutScope`（默认 `All`）。没有作用域也没有焦点时，导航键只在该玩家自己的屏幕空间画布上找落点。`UDreamUINavigationStack` 的 `HandleBack` 顺序是：正在编辑的文本框先取消编辑，然后是玩家最上层的弹层，最后才逐个询问作用域。

<a id="action-router"></a>

## 动作路由与 Action Bar

`UDreamUIActionRouter` 决定“哪个界面的动作听哪个键”。动作是一行数据表记录（`FDreamUIInputActionData`），带显示名、键盘/手柄键、修饰键要求、键帽图标、可选的 `InputAction`、`HoldTime` 和 `bDisplayInActionBar`。`RegisterAction(Scope, Action, Callback, UserIndex=0, bDisplayInActionBar=true)` 注册一个绑定，`UnregisterAction` 注销；只有最上层作用域拿到按键，显式注册为全局（Scope 为空）的绑定优先级更低。按住动作在路由器里推进，路由器在游戏暂停时也 tick。

`UDreamUIActionTrigger` 把按钮或任意控件绑定到一个动作，使“界面的确认键”和“界面上的确认按钮”成为同一条绑定。它默认绑定在控件所属玩家的当前作用域上（`UserIndex=-1` 跟随拥有者），`bBindGlobally` 默认关闭。触发时控件被当作被点击，并广播 `OnActionTriggered`；隐藏、禁用或销毁时绑定随之撤销。

`UDreamUIActionBar` 是底部提示栏，但它不是被动接收字符串，而是直接读路由器：`EntryClass` 为空时什么也不显示，`GetPrompts` 仍可读到当前解析好的提示；`UserIndex` 默认 `-1`（拥有该控件的玩家），`MaxEntries` 默认 `8`。它只在绑定增删、玩家切换输入设备或更换手柄型号时重建。条目里有按钮时，按钮会执行自己显示的 action；禁用的条目按钮不可点，手柄也会跳过。屏幕有可切换的标签视图时，末尾还会追加左右肩键的“上一个/下一个标签”提示。

<a id="popups-modals-tooltips-drag"></a>

## 弹层、模态、提示与拖放

<a id="popups"></a>

### 弹层

`UDreamUIPopupLayer` 每个玩家一层。菜单、下拉列表等控件通过 `Push(FDreamPopupParams)` 抬到该玩家的屏幕根（世界空间界面则抬到其所在画布的树顶），保持世界位置，不参与祖先裁剪与布局，并在打开期间跟随开者移动。`Elevate` / `Restore` 只做“搬上去、搬回来”；`Push` / `Dismiss` 在搬运之外还提供焦点归还、点外部关闭、Back、菜单嵌套和跟随。

`FDreamPopupParams` 的默认值：`OutsideClick=Consume`、`bFocusOnOpen=true`、`bRestoreOnDismiss=true`、`TabBehavior=Cycle`；`InitialFocus` 为空时取弹层里第一个可导航控件。`EDreamPopupOutsideClick` 有三档：`Consume` 关闭且吃掉这次按下；`PassThrough` 关闭后让按下继续落到下方控件；`Ignore` 什么都不做。1.1.0 起，菜单和下拉列表的外部点击默认是 `PassThrough`（项目设置 `bMenusConsumeOutsideClick=false`），所以菜单开着时点到别处会关闭菜单并完成原本的点击；设为 `true` 恢复“只关菜单并吞掉按下”，单个下拉仍可用 `bUseInteractionBlock` 强制消费。

关闭原因由 `EDreamPopupDismissReason` 告知拥有者：`Explicit`、`OutsideClick`、`Back`、`ParentClosed`、`Replaced`、`OpenerLost`、`WorldTeardown`、`Tab`。`DismissAll(UserIndex, Reason)` 自新到旧关闭某玩家全部弹层。`Push` 返回 `true` 只表示**调用返回的那一刻**弹层还开着：焦点迁入时如果某个处理器又把弹层关了，`Push` 会返回 `false`，拥有者应以自己的 `OnDismissed` 为准。`GetHomeSlot` 返回的是原槽位副本，写入不会传回控件。

<a id="modals"></a>

### 模态

`UDreamUIModalSubsystem` 提供 `ShowModal(DialogClass, OnResult, UserIndex=0)`、`CloseTopModal(Result, UserIndex)`、`CloseAllModals`、`IsModalActive`、`IsAnyModalActive`、`GetModalDepth`、`GetActiveModalWidget`。模态按玩家保存，可以嵌套；遮罩吃掉该玩家的指针事件，导航作用域把焦点关在对话框里，关闭后恢复；Back 以“Back”结果关闭。打开模态前先关闭该玩家原有的弹层，避免弹层接走模态的第一下点击或 Back。

`OnResult` 恰好触发一次，包括没有对话框类、没有屏幕根、类无法实例化三种失败；失败时结果为 `Invalid`。`UDreamDialogScope` 只用于“对话框作为普通控件摆进 .dui、上方没有模态子系统”的独立场景；用 `ShowModal` 打开时不要再叠一个 `UDreamDialogScope`，否则 Back 的返回结果会被改写。

<a id="tooltips-and-drag-drop"></a>

### 提示与拖放

每个控件有 `ToolTipText` 和 `ToolTipWidgetClass`。两者都设时类优先：气泡出现时实例化，消失时销毁。`UDreamUITooltipSubsystem` 每个玩家维护自己的气泡，画在独立画布上，整条射线被关闭，不会抢走指针。项目设置默认 `TooltipDelaySeconds=0.5`、`TooltipOffset=(18, -22)`、`TooltipMaxWidth=420`、`TooltipFontSize=14`。**手指永远不会触发气泡**：点按、长按、手指拖入都不会显示提示；手指按下只会收起已经显示的气泡并重启停留计时。需要在触屏长按时显示提示，应在自己的长按处理器里调用 `ShowTooltipFor(Source)`。

拖放分三层：`UDreamDragDropOperation` 承载载荷、标签和拖拽视觉；`UDreamUIDragDropSubsystem` 按玩家和指针跟踪拖动、悬浮反馈与拖拽视觉；`UDreamUIDragSource` 与 `UDreamUIDropTarget` 是两端。源在拖动开始时创建 operation 并写到指针事件上；目标按 `RequiredTag`、`RequiredPayloadClass` 过滤，接受后标记已处理并广播 `OnDropAccepted`，拒绝则继续向上冒泡。没有拖拽源时拖动只是几何移动。列表行拖放复用这套路径，列表自身默认 `bAllowDragging=false`、`bAllowDragDrop=false`（两者故意分开），手指拖动默认是滚动列表；要拿起行需把 `FingerDrag` 设为 `PickUpRow`。

<a id="input-modes"></a>

## 输入模式与虚拟光标

`UDreamUIInputModeLibrary` 是按 `UserIndex` 处理输入模式和光标的入口：

| 函数 | 默认与要点 |
| --- | --- |
| `SetInputModeUIOnly(WorldContext, InWidgetToFocus=nullptr, UserIndex=0, MouseLockMode=LockInFullscreen, bFlushInput=false)` | 只让 UI 听输入。需要项目使用 `UDreamGameViewportClient`（或派生类），否则游戏视口会吞掉输入，DreamGUI 收不到任何事件并告警一次 |
| `SetInputModeGameAndUI(WorldContext, InWidgetToFocus=nullptr, UserIndex=0, MouseLockMode=DoNotLock, bHideCursorDuringCapture=true, bFlushInput=false)` | 游戏与 UI 同时收输入，HUD 可点击部分的常用模式 |
| `SetInputModeGameOnly(WorldContext, UserIndex=0, bFlushInput=false)` | 只有游戏收输入，光标隐藏并锁定 |
| `SetShowMouseCursor`、`GetShowMouseCursor`、`SetMouseLockMode`、`GetPlayerControllerForUser` | 光标、锁定和玩家映射的独立入口，不必重置整个输入模式 |

UI-only 模式下，`bHideCursorOnGamepad` 默认开启，玩家用手柄时隐藏光标、回到鼠标或键盘时再显示。`UDreamUIVirtualCursorSubsystem` 为没有指针的玩家提供虚拟光标：它把左摇杆积分成屏幕位置，通过该玩家输入模块的覆盖缝顶替鼠标，并把确认键当作左键；射线、悬停、点击、拖拽和提示都辨认不出区别。`bAutoVirtualCursorOnGamepad` 默认关闭，`VirtualCursorSpeed` 默认 `1200` 像素/秒；可以用 `ActivateVirtualCursor` / `DeactivateVirtualCursor`（以及 `ForUser` 版本）显式开关。虚拟光标按玩家各有一个，各画在自己的屏幕上，暂停时也运行。

屏幕空间 UI 默认不受游戏暂停和时间膨胀影响（`bScreenSpaceUIAffectByGamePause=false`、`bScreenSpaceUIAffectByTimeDilation=false`）；世界空间 UI 默认受两者影响（对应两个设置为 `true`）。UI 输入子系统在暂停帧仍推进玩家输入，`UDreamUIActionRouter` 也在暂停时推进按住进度，这是暂停菜单里的点击、导航和“按住退出”能够工作的前提。

<a id="failures"></a>

## 失败面与排查

- **UI-only 收不到任何输入**：项目仍使用默认 `UGameViewportClient`。切换到 `UDreamGameViewportClient`，或按[键盘字符输入配置](../start/keyboard-input.md)接入；日志会说明一次。
- **非美式键盘打错字符**：文本框退回的 `FKey` 到字符表只对 US QWERTY 正确，首次编辑时告警一次；这是视口字符路由问题，不是导航问题，仍见[配置键盘字符输入与输入模式](../start/keyboard-input.md)。
- **弹层点了外面没反应，或点击被吃掉**：检查 `OutsideClick` 和 `bMenusConsumeOutsideClick`；默认 1.1.0 是穿透，旧项目可能依赖旧的吞掉行为。
- **模态的 `OnResult` 没有结果**：确认是否在回调里再次打开了模态，或调用的是 `CloseTopModal` 时玩家索引不对；失败路径会以 `Invalid` 回调，不会完全不回调。
- **`Push` 返回 `false`**：可能没有屏幕根可抬，也可能焦点在打开过程中被控件处理链关掉；记录弹层是否打开应以 `OnDismissed` 和自身状态为准。
- **提示在触屏上不出现**：这是设计行为，使用 `ShowTooltipFor` 主动显示。
- **焦点动不了**：目标可能隐藏、禁用、不在可导航到达范围内，或被一个作用域的 `ConfineNavigation` / `Game` 模式挡住；检查 `GetEffectiveInputMode` 与 `FindConfiningScopeFor`。

运行时想追一次点击到底命中了哪个控件、走了哪些事件和绑定，可用[编辑器调试工具](../tools/editor-debugging.md)中的 Runtime Inspector；游戏暂停时点击、按住和长按异常，先核对项目 `bScreenSpaceUIAffectByGamePause` 与暂停帧的输入设置。诊断码全集和日志类别见[诊断与日志](../troubleshooting/diagnostics.md)。
