---
title: "控件树、停放与宿主"
description: "控件树怎样用扁平 outer 持有层级、父子动词与停放状态怎样配合、宿主和呈现器组件各自负责什么，以及控件生命周期的固定步骤和常见误读。"
---

一个 DreamGUI 控件不是孤立的对象：它属于一条 `UDreamWidgetTree`，由宿主持有，靠 `Parent` / `Children` 串成层级，并且有一个常被误读的中间状态——停放（parked）。本页把树、父子动词、停放、宿主契约、生命周期和呈现器基类放在一起讲。`.dui` 里节点树的写法见[用 `.dui` 文本编写界面](dui.md)，控件本身见[DreamUI 控件库](controls.md)，屏幕与世界空间里的放置分别见[布局容器、锚点与枢轴](layout.md)和[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。

<a id="what-the-tree-is"></a>

## 控件树是什么

`UDreamWidgetTree` 是一个 `UObject`，职责只有一句：拥有一条控件层级，并作为这条层级里每个控件的 `Outer`。层级本身由 `RootWidget` 和每个控件自己的 `Children`（两者都是 `Instanced`）表达。

所有控件都**扁平地** outer 到树上，而不是逐层嵌套在父控件下面。这与 UMG 的 `UWidgetTree` 一致：`FObjectInstancingGraph` 沿 `Instanced` 属性进入，不沿 outer 链，所以扁平 outer 没有实例化代价；重新挂父级时也不必移动 outer，`UObject::Rename`（对象开始销毁后不安全）不会出现在挂接路径上。

早期 DreamUI 把控件直接 outer 到 `UWorld`，层级只存在 prefab 的二进制块里，加载时再重建。那样没有可供引擎序列化、复制或实例化的对象图，树也就没法待在类模板上；树补上的正是这个锚点。

有两个刻意的边界：

- **作为类模板持有的树不触达关卡。** `GetWorld()` 返回空，不经过 `PostInitProperties` 注册，也不 tick；注册只由显式的 `OnRegister` 调用发生。这也是原型树和预览树不会自己跑起来的原因。
- **`Parent` 指针不参与序列化。** 序列化只保存 `Children`，`PostLoad` 会调用 `RebuildParentLinks` 把父指针恢复。任何绕过挂接函数产出树的路径（类模板实例化、子树复制等），在注册之前也必须调用 `RebuildParentLinks`。`.dui` 构建器与生成类的实例化路径都会这么做。

<a id="parent-and-child-verbs"></a>

## 父与子：四个动词

父子操作都在 `UDreamWidget` 上，所有面板共用同一个 `UDreamPanelSlot`，所以 `AddChild` 直接返回槽位：

| 调用 | 做什么 | 边界 |
|---|---|---|
| `AddChild(Child, InSiblingIndex = -1)` | 挂上一个子节点，返回它的 `UDreamPanelSlot*`。 | 返回空不一定是拒绝：父节点没有布局容器时仍能接子节点，只是没有槽；真正拒绝（面板已满、成环、参数为空）时子节点留在原处。传入已经是自己子节点的控件表示调整顺序，槽和槽上的设置保留。 |
| `RemoveChild(Child)` / `RemoveChildAt(Index)` | 摘下子节点，控件仍然存活、仍然注册、子树完整。 | 回到“创建后尚未加入”的状态（停放）：不绘制，行为停用；所有权交回调用方，之后必须另挂或销毁。槽不保留，重新加入后要重设 `Padding` 等槽属性。 |
| `DestroyChild(Child)` | 摘下并销毁子节点及其整棵子树。 | 之后 `IsValid` 为 false。 |
| `DestroyAllChildren()` | 销毁全部子节点及其子树。 | 与 UMG `ClearChildren` 只摘不销毁不同。 |
| `RemoveFromParent()` | 从子节点一侧把自己摘下来。 | 本来没有父级时返回 false；状态变化与 `RemoveChild` 相同。作为屏幕页管理的控件应从屏幕子系统的移除入口走，让页面名也一并释放。 |

查找和结构查询：`FindChildByDisplayName(Name, IncludeChildren = false)`、`FindChildArrayByDisplayName`、`GetChildIndex`、`HasChild`、`HasAnyChildren`、`HasPanelSlots`、`GetChildren`、`GetChildrenCount`。默认的 `FindChildByDisplayName` 只找直接子节点，要递归传入 `true`。

`AddChild` 查找失败、拒绝或 `RemoveChild` 摘错对象都返回 false / 空。一个控件在已注册状态下被摘下时，还会由管理器的 `FreeRoots` 池接手（见下文“两张表”）。

<a id="hosts"></a>

## 宿主：谁拥有一条树

真正拥有树的是**宿主**。宿主实现 `IDreamWidgetTreeHost`（对应的 `UInterface` 是 `UDreamWidgetTreeHost`，不能在蓝图里实现）。现成的宿主包括世界空间控件组件、屏幕层与弹窗层、持有自己控件的输入服务以及设计器预览。

宿主身份决定了两件事：

- **它是每条树的 `Outer`。** 树的 outer 链必须能触达宿主所在的 `UWorld`，控件才能通过 outer 链找到自己的世界（`UDreamWidget::GetWorld`）。
- **它用 `Transient`、`DuplicateTransient`、`TextExportTransient` 属性持有树。** 保存、复制或拷贝宿主都不会顺手带走这棵树；关卡留下的只是“用哪个类建树”的信息。

管理器只**观察**注册的树，不替宿主持有它们。一棵已注册、却失去宿主的树是应当被报告出来的 bug，而不是等 GC 静默收拾的对象：世界拆除或关卡移除时，管理器先请宿主 `ReleaseHostTrees`；如果之后仍有树被宿主攥着，会触发 ensure 报告 `the tree ... outlived its host ...`，再把已注册的树逐个销毁。

宿主接口只有三个方法：

| 方法 | 做什么 |
|---|---|
| `GetTreeOuter()` | 返回它每棵树的 `Outer`；其 outer 链必须触达宿主所在的 `UWorld`。 |
| `ReleaseTree(Reason)` | **立刻**拆除当前的树；幂等，没有树时什么都不做。 |
| `RebuildTree()` | 在一次不是销毁的释放之后，按类重新建树。 |

`Reason` 的类型是 `EDreamTreeReleaseReason`：

| 原因 | 含义 | 之后 |
|---|---|---|
| `Recompile` | 树所属的类正在重新编译。 | 宿主按新类重建。 |
| `Undo` | 撤销或重做改变了宿主展示的东西。 | 宿主重建。 |
| `LevelRemoved` | 关卡离开世界：被流式卸载，或在编辑器里隐藏。 | 不重建。 |
| `HostDestroyed` | 宿主自身正在销毁。 | 不重建。 |

自定义宿主需要把自己登记进管理器（`RegisterTreeHost` / `UnregisterTreeHost`，弱引用且幂等）；世界拆除和关卡移除靠这份登记找到并通知宿主。

<a id="queries-and-names"></a>

## 树上的查询与命名

| 成员 | 做什么 |
|---|---|
| `RootWidget`（`Instanced`） | 层级的根；`FObjectInstancingGraph` 从这里进入树。 |
| `GetRootWidget()` | 蓝图可读的根控件；空树返回空。 |
| `ForEachWidget(Predicate)` | 访问树里每个控件，根在前、父先于子，不跳过任何控件。 |
| `GetAllWidgets()` | 同一趟遍历的蓝图面，返回数组；对应 UMG 的 `UWidgetTree::GetAllWidgets`。 |
| `CountWidgets()` | 控件总数，含根。**每次调用都遍历，不缓存。** |
| `FindWidgetByVariableName(Name)` | 按变量名找第一个匹配的控件；对应 UMG 的 `GetWidgetFromName`，比较不区分大小写。 |
| `BuildVariableNameIndex(Out)` | 生成“每个变量名第一个匹配”的快照（弱引用）；层级或名字变了要重建。 |
| `MakeWidgetVariableName(Widget)` | 控件绑定的成员变量名：把显示名净化为标识符。 |
| `MakeAnimationVariableName(Animation)` | 同一套规则，用于动画变量名；编译器和运行时共用。 |
| `SanitizeIdentifier(Raw)` | 保留字母、数字、下划线和 ASCII 以外的字符（非 ASCII 原样保留，所以中文显示名可用）；其余 ASCII 字符改成 `_`；首字符是数字时前面补 `_`；空名变成 `Element`。 |

**命名契约是运行时的一套规则。** 控件按**显示名**命名，不是按对象名（对象名是生成的）。`MakeWidgetVariableName` 把显示名净化成成员变量名：编译器用它声明变量，运行时用它解析绑定，两边都调用同一个函数，结果一致就是全部契约。编辑器侧若另存一份“略有不同”的净化副本，就会出现“绑定报告成功、运行时却拿到空”。`.dui` 的节点 id 就是显示名：它本身必须是 C++ 标识符（允许非 ASCII，不能以数字开头，`DUI3002`），文件内不区分大小写唯一（`DUI3001`）。`.dui` 构建器还会用节点 id 派生稳定的 `FGuid` 传给 `ConstructWidget`，因此同一文件重新编译后同一节点仍是同一个身份。

<a id="parked"></a>

## 停放：创建了，但还没有父级

停放（parked）描述的不是生命周期阶段，而是**挂接位置**：控件已经创建、等待一个父级。它由三样东西组成：

| 部件 | 位置 | 作用 |
|---|---|---|
| `bParked` | `UDreamWidget` 的位域，默认 false，不序列化；与 `Lifecycle` 并列 | 控件自己的“等待父级”位。 |
| `FDreamParkedWidgetEntry` | `DreamUIManager.h` | 一条登记：控件指针加 `ParkedAtSeconds`（世界时间，秒）。 |
| `ParkedWidgets` | `UDreamUIManagerWorldSubsystem` | 管理器持有的登记表，是停放控件的强引用和 GC 锚点。 |

**为什么是独立的位。** 如果借用 `bWidgetActive`，调用方在“创建后、挂上之前”配置控件的窗口里调用 `SetWidgetActive` 会静默失效。分开之后，`bWidgetActive` 仍归调用方，挂接后照常生效。停放中的控件**已经注册**；世界进入运行后它也已经 `BeginPlay`（Create 路径先注册、按需 BeginPlay，再停放）。“还没挂上”不等于“还没活”。

**1.1.0 里在哪里进入停放：**

- UMG 风格的创建入口：`UDreamUIBPLibrary::ConstructWidget`、`CreateDreamWidgetOfClass`（`Create Dream Widget` 节点），以及分两段的 `BeginDeferredCreateDreamWidget` / `FinishDeferredCreateDreamWidget`。它们注册控件、在世界已运行时调用 `BeginPlay`，然后把控件交给管理器停放。
- `RemoveChild` / `RemoveFromParent` 摘下子级时。**刻意不放在通用 detach 路径里**：在两个父级之间移动也会中途 detach，在那里停放会把行为在“并非移除”的操作里关掉一瞬。
- `UDreamWidgetTree::ConstructWidget` 只 `NewObject` 并按需写入传入的 GUID，它不注册、不停放；注册由之后的宿主或屏幕挂接完成。

**离开停放**由挂接触发：`OnAttachedToParent` 每次都调用 `UnparkWidget`，对从未停放过的控件返回 false——这是常态（`.dui` 建出来的子树走挂接路径，本来就没停放过）。`AddChild`、`TrySetParent`、屏幕子系统、`AttachWidgetToSceneComponent` 等挂接路径都会移除停放标记。蓝图里可用 `IsWidgetParked` 查询，C++ 里是 `IsParked()` 或管理器的 `IsWidgetParked`。

**停放期间的效果**归结于活动判定：`CalculateWidgetActive` 遇到 `!bWidgetActive || bParked` 就判为不活动，整棵子树都算不活动，于是不绘制、不参与布局，行为收到 `OnDisable`，`GetWidgetActiveInHierarchy()` 为 false。

<a id="parked-vs-free-roots"></a>

### `ParkedWidgets` 与 `FreeRoots` 不是一回事

管理器里有两张相关的表，回答的问题不同：

| 表 | 装什么 | 谁清 |
|---|---|---|
| `ParkedWidgets` | 创建后还没挂上的控件，以及被 `RemoveChild` / `RemoveFromParent` 摘下来的控件；它们处于“等待父级”的停放状态。 | 挂接时 `UnparkWidget`；注销或销毁时；世界拆除；或启用的超时清扫。 |
| `FreeRoots` | 已注册、但除了管理器没有任何宿主持有的**层级根**：以创建路径造出且没有父级的根，或在已注册状态下被摘下来的控件。 | 挂接时；销毁时；世界拆除。池里的条目**不算泄漏**。 |

一个刚创建、尚未挂接的根控件通常**同时**在两张表里：它既在停放，也是一棵没有宿主的已注册根的占位。排查“某控件为什么还活着”时先分清看的是哪张表：`ParkedWidgets` 回答“它是不是还没挂上”，`FreeRoots` 回答“它没有宿主，是谁在让它不被 GC”。

<a id="parked-lifetime-probe"></a>

### 泄漏探针

`UDreamUISettings::ParkedWidgetLifetimeSeconds` 默认 `0.0f`，`0` 关闭检查。它位于 Project Settings ▸ Plugins ▸ DreamUI，配置写入 `Config/DefaultEngine.ini`。启用后，`SweepExpiredParkedWidgets` 在每帧 `TickDreamUI` 的最前面运行：发现停放时间达到阈值的控件后先打一条 Warning（写明创建后多久、没有加到哪里），再调用 `DestroyWidget()` 主动销毁。

这是一台**开发期泄漏探测器，不是寿命策略**。一个正当的慢路径（例如等异步加载再挂接）看起来和泄漏一模一样；发布时开着它会把这类控件误杀。清扫必须用 `DestroyWidget()` 而不是单纯丢引用：控件仍然注册着，交给 GC 会在无关的调用栈上打出 “not destroyed by its owner”，按正确顺序注销并结束 play 才不会留下注册态对象。

<a id="lifecycle"></a>

## 生命周期：四站与五步

`UDreamWidget` 用一个 `EDreamWidgetLifecycle` 记录走到了哪里，`GetLifecycle()` 可读：

```text
Constructed → Registered → BegunPlay → Destroyed
```

| 步骤 | 迁移 | 入口 |
|---|---|---|
| Register | `Constructed` → `Registered` | `OnRegister` |
| BeginPlay | `Registered` → `BegunPlay` | `BeginPlay` |
| EndPlay | `BegunPlay` → `Registered` | `EndPlay` |
| Unregister | `Registered` → `Constructed` | `OnUnregister` |
| Destroy | 任意状态 → `Destroyed`，先补上欠下的 EndPlay，再 Unregister | `DestroyWidget` |

每一步都是幂等的；在 `Destroyed` 上再请求 Register 是会被报告的误用。父节点先于子节点注册，也先于子节点注销；EndPlay 会先走完整棵树再开始注销。在 EndPlay 或注销过程中把控件移到另一个父级，不会改变它下一步该到哪个状态——决定状态的是被请求的步骤，不是当时挂在哪里。`HasRegistered()`、`HasBegunPlay()`、`GetLifecycle()` 是查询入口。

把这些动作放在一起看：

| 动作 | 注册 | BeginPlay | 停放 |
|---|---|---|---|
| 通过 Create 路径创建（`ConstructWidget`、`CreateDreamWidgetOfClass` 等） | 注册 | 世界已运行则立即 | 进入 |
| `AddChild` / 其他挂接（含 `AttachWidgetToSceneComponent`） | 不变 | 不变 | 解除 |
| `RemoveChild` / `RemoveFromParent` | 保持注册 | 不结束 | 进入 |
| `DestroyChild` / `DestroyWidget` | 注销 | 结束 | 清除 |

<a id="presenter-base"></a>

## 呈现器基类

`UDreamWidgetPresenterComponentBase` 继承 `USceneComponent` 并实现 `IDreamWidgetTreeHost`，声明为 `UCLASS(Abstract, ClassGroup=DreamGUI, Blueprintable, BlueprintSpawnableComponent)`。它不是拿来直接添加的：`LoadWidget()` 是 `PURE_VIRTUAL`，这个类的实例一注册就会断言；`Abstract` 让它不出现在添加组件列表里。要加的是具体子类 `UDreamWorldWidgetComponent`（显示名 “DreamUI World Widget”），用法见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。

它把宿主契约落成了 `OwnedTree`：

- 属性标记为 `Transient, NonTransactional, DuplicateTransient, TextExportTransient`。
- `NonTransactional` 也有理由：事务连 transient 属性都会记录，一次把组件带回来的 undo/redo 会写回它编辑当时持有的树，可能是一棵已经销毁的树，也可能本来是活的却写成空。哪棵树归组件自己管，不归 undo 管。
- `GetTreeOuter()` 返回组件自身；`RootCanvas` 与 `LoadedWidget` 是弱引用，分别用 `GetLoadedCanvas()`、`GetLoadedWidget()` 读取。编辑器里 `ReloadWidget()` 触发重建。

两条判断决定它会不会建树、要不要重建：

| 判断 | 回答什么 | 为什么存在 |
|---|---|---|
| `IsLoadedWidgetCurrent()` | 已经装着的树是不是此刻会重建出来的那一棵。默认返回 false，表示“无法比较，重建”。 | 编辑器里修改宿主 Actor 的任意属性都会触发一次重新注册，而重新注册不是拆除；能比较的宿主才不该白白丢掉正在使用的树。 |
| `IsInAWorldThatRunsTrees()` | 此刻建出来的树会不会落在一个真的跑树的世界里。 | `Inactive` 或无类型的世界是在制造或预加载的包（关卡编辑器正在创建、脚本填充后待保存、提前加载的地图）。在那里建的树没有管理器接管，拆除时会被收集器发现仍处于注册态。 |

<a id="presenter-animation"></a>

### 呈现器级动画前向

`WidgetOpacity`、`WidgetOffset`、`bWidgetVisible` 是暴露给关卡序列的整树参数，三者都标了 `Interp`，可以直接在 Level Sequence 里打点，不必绑定任何控件：

| 属性 | 默认值 | 写到哪里 |
|---|---|---|
| `WidgetOpacity` | `1.0`（UI 范围 0 到 1） | 根控件的 `RenderOpacity`；子控件按乘法继承。 |
| `WidgetOffset` | `(0, 0, 0)` | 渲染专用的平移，不进入布局。 |
| `bWidgetVisible` | `true` | 根控件的显隐。 |

setter 写穿到根控件；重新载入一棵树时，非默认的前向值会重放到新树上。因为透明度和偏移都只走渲染状态，这两项不碰布局。树载入完成后，`NotifyWidgetLoaded` 会通知世界里每个关卡序列播放器重新解析绑定——一个在树存在之前求值的自定义控件绑定，否则会一直失败，因为解析只在显式失效时重跑。

<a id="common-misreads"></a>

## 常见误读

| 说法 | 实际 |
|---|---|
| 停放是生命周期的第三个状态。 | 停放是与 `Lifecycle` 并列的独立位，只表示还在等父级；停放的控件已经注册，世界运行后也已 `BeginPlay`。 |
| 停放的控件是未注册的、不占资源的。 | 已注册且在 `ParkedWidgets` 里有强引用；创建后未挂接的根同时还在 `FreeRoots` 里。 |
| `RemoveChild` 会注销或销毁控件。 | 不会。控件保持注册、子树完整，只是进入停放；所有权交回调用方，必须另挂或销毁，槽不保留。 |
| 父指针会随资产保存。 | `Parent` 是 transient；`PostLoad` 和各构建路径用 `RebuildParentLinks` 从 `Children` 恢复。 |
| `UDreamWidgetTree::ConstructWidget` 建出来就能显示。 | 它只创建对象，不注册、不停放；要挂到宿主、加到视口或场景组件后才注册并离开停放。 |
| 导出的蓝图变量名就是对象名。 | 变量名是显示名按 `SanitizeIdentifier` 净化后的结果；对象名是生成的，与绑定无关。 |
| `CountWidgets` 有缓存。 | 每次调用都遍历；热路径要自己缓存结果。 |
| 可以直接把呈现器基类加到 Actor 上。 | `LoadWidget` 是 `PURE_VIRTUAL`，实例一注册就断言；用 `UDreamWorldWidgetComponent` 或其他具体子类。 |
| `ParkedWidgetLifetimeSeconds` 是控件寿命上限。 | 默认关闭的开发期泄漏探针；慢路径会被误杀，发布时不要开。 |
| 宿主丢失的树会由 GC 收拾。 | 管理器只观察；世界拆除时宿主没放手会被 ensure 报告，随后树被逐个销毁。 |
