---
title: "事件路由、绑定与 ViewModel"
description: "本页说明怎样把控件接到代码上：事件路由与 `EventBindings`、`<-` 属性绑定与 FieldNotify 订阅、`<->` 写回、`viewmodels` 来源，以及视觉状态入口。"
---

`.dui` 用三种箭头把控件树接到类上：`<-` 让属性跟随表达式或成员；`<->` 在属性与变量之间双向镜像；`->`、`+=`、`=` 把事件路由到处理函数。控件还通过 `viewmodels` 块共享视图模型，通过 `states` 声明视觉状态。本页讲这些机制的解析、更新与失败面；`.dui` 的写法位置与组件声明见[用 `.dui` 文本编写界面](dui.md#bindings-viewmodels-and-visual-states)。

<a id="event-routes"></a>

## 事件路由

```dui
OnClicked -> HandleConfirm
OnClick -> emit Picked(ValueIndex)
OnClicked += Settings.Apply()
OnValueChanged += Settings.SetVolume(Value)
OnValueChanged += Settings.SetVolume
OnInit = HandleInit
```

左边是控件、它的视觉或某个行为上的事件：一个 `BlueprintAssignable` 多播委托、一个 `DreamUIEventDelegate` 属性，或一个单播委托。运算符说明这个事件的其他监听者怎么办：

| 运算符 | 含义 | 用于 |
|---|---|---|
| `+=` | 在其他监听者旁边再加上这一个。 | 多播委托或 `DreamUIEventDelegate`。 |
| `=` | 这就是事件唯一的监听者。 | 单播委托。 |
| `->` | 按事件的种类，等价于二者之一。 | 任何事件。 |

在单播委托上写 `+=`，或在多播事件上写 `=`，都是 `DUI5025`。左边不是事件是 `DUI5010`。

右边是下面三种之一：

- 类上的一个函数，不写括号（`HandleConfirm`）：它接收事件发出的参数。
- `emit` 本类声明的事件，带参数（`emit Picked(ValueIndex)`）；`events` 块与 `emit` 的规则见[组件](dui.md#components)。
- 类持有的某个对象上的函数，经过一条成员路径（`Settings.Apply`）。带括号时括号里是类上的表达式，事件自己的参数按名字可用（`Settings.SetVolume(Value)`）；不带括号时，函数要么什么都不收，要么恰好收事件发出的那些参数。对象没设好时什么也不调用。对象上没有这个函数是 `DUI6018`；实参对不上是 `DUI6019`。

<a id="event-bindings"></a>

### 编译成 `EventBindings`，运行时绑定

编译器把每条路由解析进 `UDreamWidgetBlueprint::EventBindings`（作者写下的列表），在类构建之后的 `CompilePropertyBindings` 里解析处理函数：

- 处理函数在已构建的类上不存在：`DUI6004`（`EventHandlerNotFound`），带 `.dui` 里的位置。
- 处理函数存在但签名与事件不匹配：`DUI6005`（`EventHandlerSignatureMismatch`）。多播、单播委托用签名兼容性检查，`DreamUIEventDelegate` 用 `IsStillSupported`。
- 两者都是错误，会让蓝图编译失败；通过的写入生成类的 `SetEventBindings`。

`UDreamUserWidget::BindEventBindings` 在 Initialize 时从生成类链上收集 `EventBindings` 并挂到运行中的委托上：`FDreamUIEventDelegate` 走 `AddRuntimeRoute`，单播委托走 `BindUFunction`，多播委托走 `AddDelegate`；目标控件或处理函数在运行时找不到就跳过。属性绑定和事件路由沿继承链**累积**：子类没有新增绑定也保留父类的，新增的不会替换它们。

编译只检查处理函数是否存在、签名是否匹配。**如果目标控件名或事件属性在类上不存在，编译器只写一条 MessageLog，不产生 `DUI6004`/`DUI6005`**；运行时找不到目标就跳过。排查时先看 MessageLog 和 `.dui` 里那个事件名是否拼对。

<a id="events-panel"></a>

### 设计器里的 Events 面板

选中控件时，细节面板的 **Events** 一节列出它能发出的事件。`+`（*Add Event Handler*）会创建一个签名正确的自定义事件，**并且**在 `EventBindings` 里加一条指向它的路由——和在 `.dui` 里写 `OnClick -> HandleConfirm` 是同一件事。已经有处理函数时，同一个按钮打开它。*Remove Event Route* 去掉路由；在由 `.dui` 支撑的类上，路由就是那一行（节点自己写的 `+ Component` 行为写进该块），删除与处理函数在同一个事务里；处理函数本身留在事件图里。

`FDreamUIEventDelegate` 自己的逐实例事件列表是遗留的、只读的：存在里面的绑定照常触发，也能从面板删掉，但不能在那里新建——那种绑定是用字面量参数调用任意对象上的函数，UMG 没有对应物，`.dui` 也没有语法。打开含有这种绑定的面板会打一条警告点名它。请改写成路由（调用用户控件上的处理函数）。

<a id="property-bindings"></a>

## 属性绑定：`<-`

```dui
Text <- GetTitle()
RenderOpacity <- Fade() * 0.8
Shown <- Count() > 0 && !IsLocked()
```

右边是一个表达式：

- 对类上函数的调用：`Func()` 或 `Func(a, b)`。
- 类上的变量：`Volume`（包括 `props` 条目和 `viewmodels` 条目）。
- 经过一个对象变量的成员路径：`Player.Name`、`Player.Stats.Title`，或末端带一次调用的路径 `Player.FormatGold(Player.Gold)`。
- 字面值：数字、字符串、`true`、`false`，或 `@Resource`。
- 运算符，从松到紧：`||`；`&&`；`==` `!=`；`<` `<=` `>` `>=`；`+` `-`；`*` `%`；前缀 `!` 和 `-`。括号分组。没有 `/`（它属于路径和注释），也没有 `?:`；除法和二选一写成一个函数。

一个裸的 `Func()` 直接绑定那个函数；更复杂的表达式会被编译成一个构造函数。绑定只能落在控件、它的视觉或某个行为上的**整个**属性（`DUI5008`）：不能绑槽位属性，也不能绑结构体里的某个字段。属性需要有 setter（`DUI5005`）；唯一的例外是组件的 `props` 条目（一个没有 setter 的蓝图变量，只接受单向 `<-`，见[组件](dui.md#props)）。类上没有的函数是 `DUI5004`；表达式无法下降低为生成函数是 `DUI5011`；路径里有一段不存在或对蓝图不可见是 `DUI5023`；路径越过一个不是对象的值是 `DUI5024`。路径上某个对象没设好时，绑定不求值，属性保留原值。

<a id="when-a-binding-updates"></a>

### 绑定什么时候更新

编译器记录表达式读到的每个变量与成员。更新方式由依赖决定：

- **订阅（`Subscribed`）**：每个依赖都是 FieldNotify——这个类上的变量是 FieldNotify，路径上每个对象实现了 `INotifyFieldValueChanged` 且每个成员是 FieldNotify——绑定只在其中之一宣布变化时更新，变化之间没有开销。
- **每帧轮询**：有任一依赖不满足上面的条件时，每帧读一次。带实参的调用（`Format(Gold)`）可能读到任何东西，所以含它的绑定总是轮询；让视图模型把格式化好的值作为成员提供，就能避免轮询。
- **常量**：依赖记录完整但为空时，只求值一次。

1.1.0 起，只读 FieldNotify 成员的绑定在蓝图重编译后会转成订阅，不再每帧轮询，**包括 C++ 用户控件上的成员**。这意味 C++ 里的 setter 必须广播变化：

```cpp
void SetHealth(float InHealth) { DREAM_VM_SET(Health, InHealth); }
// 由其他值算出来的成员，在来源变化时手动广播：
BroadcastFieldValueChanged(GoldText);
```

在 1.1.0 之前，不广播的 setter 可能因为每帧轮询而“看起来能用”；现在它不会更新。`DREAM_VM_SET(Member, Value)` 在值变化时赋值并广播；蓝图视图模型里 FieldNotify 变量的 Set 节点自动广播。`DreamUI.Binding.ForcePoll 1` 把所有绑定改回每帧轮询，用来区分“没人宣布的变化”和“写错的绑定”；`DreamUI.Binding.Dump` 列出每个存活控件的绑定：多少在变化时更新、多少在轮询，以及原因。两个命令都是排查入口，见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)。

<a id="two-way-and-shown"></a>

## 双向镜像：`<->` 与 `Shown`

```dui
Value <-> Volume
Value <-> Settings.MasterVolume
```

属性跟着变量走，控件自己产生的变化再写回变量。变量必须是这个类的 FieldNotify 变量，或者类持有的某个对象上的成员。写回一个成员时，如果对象的类上有 `BlueprintCallable` 的 `Set<Member>` 就调用它，否则直接写成员并在那个对象上广播变化；两种方式都写不了的成员是 `DUI6020`。设计器里，通过 `OnValueChangedBP` 报告值的控件（滑块、数值框、开关）会多一项 **Two-Way Bind to Variable**：候选是类自己的变量和视图模型成员，类型必须和事件给出的完全一致，写成 `Value <-> Variable`。

编译会为双向绑定记录 `NotifyField`。向控件推送值时，如果目标控件上有 `SetXWithoutNotify`，绑定改用这个静默 setter，避免控件的事件再回灌一次。绑定 `props` 只能用 `<-`，不能 `<->`。

`Shown` 是每个控件都有的显隐绑定：`true` 是 `Visible`，`false` 是 `Collapsed`。它自己不存值——读它就是读 `Visibility`，写它就是写 `Visibility`；`if` 分支就是靠它工作的。一个 `Hidden` 或命中测试不可见但仍算显示的控件保持那个状态。

<a id="view-models"></a>

## ViewModel

视图模型是一个持有界面状态和命令的对象，和显示它的控件分开；控件绑定到它，它不引用控件。一个视图模型可以服务多个界面，也可以脱离 UI 测试。

```dui
viewmodels {
    PlayerVM    Player                   // 宿主传入
    SettingsVM  Settings = new           // 控件自己创建
    InventoryVM Inventory = global       // 从游戏注册表按类共享
    InventoryVM Stash = global "Stash"   // 按类和名字共享
    PartyVM     Party = parent           // 最近外层用户控件的 PartyVM
}

VerticalBox Root {
    Text Name { Text <- Player.Name }
    Native.Slider Volume { Value <-> Settings.MasterVolume }
    Native.Button Apply { OnClicked += Settings.Apply() }
}
```

类型是一个类：反射名（C++ `UPlayerVM` 写 `PlayerVM`）、完整路径（`/Script/MyGame.PlayerVM`、`/Game/UI/BP_PlayerVM`），或由 `use /Script/MyGame.PlayerVM as PlayerVM` 给出的名字。找不到类或找到多个是 `DUI6015`；同名条目是 `DUI3024`；名字已被类的其他成员占用是 `DUI6016`；对抽象类写 `= new` 是 `DUI6017`。

每个条目成为类的一个变量——那个类的对象引用、FieldNotify、Expose on Spawn、位于 *ViewModels* 分类下。凡是能设置变量的地方都能把视图模型交给控件。对象在 `OnInitialized` 运行之前、在任何绑定第一次取值之前就已经就位；宿主已经设过的条目保留它被交到的对象。

<a id="where-the-object-comes-from"></a>

### 对象从哪里来

| 写法 | 含义 |
|---|---|
| `PlayerVM Player` | 由宿主交给它：**Create Dream Widget** 节点上的引脚、C++ 或 Blueprint 里的 `SetViewModel(Name, Object)`、对该变量的 Blueprint Set，或宿主 `.dui` 里的设值。**Create Dream Widget** 会为每个 Expose on Spawn 属性生成引脚（`.dui` 的每个 `props` 和 `viewmodels` 条目各一个），引脚在控件初始化前赋值。 |
| `= new` | 未被提供实例时，控件自己创建一个、以自身为 outer。设计器预览中也会创建，于是预览显示默认值；这样的实例 `IsDesignTimeInstance()` 为 true。 |
| `= global`、`= global "Name"` | `UDreamViewModelSubsystem`（每个 game instance 一个）：`Register(Object, Name)` 共享一个对象，条目按类填充，写了名字就按类和名字填充。还没有合适对象时条目等待，注册进来时再填。设计器里是空的。 |
| `= parent`、`= parent "Name"` | 最近一层外层用户控件上、类合适（写了名字还要同名）的那个条目，并且跟着它变化。组件不必被交到对象，也能共用宿主视图模型。 |

<a id="writing-a-view-model"></a>

### 写一个视图模型

任何 `UObject` 类都可以。实现 `INotifyFieldValueChanged` 的类——`UDreamViewModel` 是方便用的基类，UE 的 `UMVVMViewModelBase` 用法相同——会在字段变化时通知绑定，经过它的绑定只在通知时更新；未实现的类每帧读取。

```cpp
UCLASS()
class UPlayerVM : public UDreamViewModel
{
    GENERATED_BODY()
public:
    void SetHealth(float InHealth) { DREAM_VM_SET(Health, InHealth); }

    UFUNCTION(BlueprintCallable, Category = "Player")
    void Heal(float Amount) { SetHealth(Health + Amount); }

protected:
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Player")
    float Health = 100.f;
};
```

- 绑定读取的成员必须对蓝图可见：`BlueprintReadOnly` / `BlueprintReadWrite` 属性，`BlueprintCallable` / `BlueprintPure` 函数（不可见是 `DUI5023`）。
- 用 `DREAM_VM_SET(Member, Value)` 在变化时赋值并广播；蓝图视图模型的 FieldNotify 变量由 Set 节点自动广播。由别的值算出来的成员（`Gold` 算出 `GoldText`）在来源变化时用 `BroadcastFieldValueChanged` 广播。
- 想在 UI 通过 `<->` 写回值时做出反应的视图模型，提供 `Set<Member>`（`BlueprintCallable`，一个参数）；`<->` 会调用它，而不是直接写属性。
- 没有转换器：需要把值格式化显示时，由视图模型提供一个现成的成员，别在绑定里调 `Format(Gold)`——带实参的调用会轮询。

视图模型在 1.1.0 加入；与它一起加入的还有 FieldNotify 订阅，所以 1.1.0 之前靠轮询工作的自定义视图模型可能需要补上广播。

<a id="visual-states"></a>

## 视觉状态入口

视觉状态（visual states）在 1.1.0 加入：在一份控件源文件中，把焦点、选中、锁定这些彼此独立的维度写成状态组，每组只描述自己拥有的属性；切状态时做可逆的过渡。

```dui
states Interaction {
    state Normal {}
    state Hover {
        Card.RenderScale = (1, 1.05, 1.05)
        Title.Color = #FFD67A
    }
    state Pressed {
        Card.RenderScale = (1, 0.97, 0.97)
    }

    transition Normal -> Hover = 0.18 ease OutCubic
    transition Any -> Pressed = 0.07 ease OutQuad
    transition Any -> Any = 0.12 ease InOutQuad
    on Equip.OnHovered -> Hover
    on Equip.OnPressed -> Pressed
}
```

- `states` 写在文件作用域，与 `style`、`timeline` 同级。每组第一个状态是默认状态；空状态恢复原值，省略某个属性就只恢复那个属性。每个实例启动时都有自己的一份状态游标。
- 可覆盖的属性只有 `RenderOpacity`、`RenderScale`、`RenderTranslation`、`RenderRotation`、`Color`、`Shown`。同一组的两个状态可以设置同一属性；两个组对同一目标写同一属性，或者与匹配的 `<-` 绑定冲突，是编译错误 `DUI5026`；与 `timeline` 共用属性是警告 `DUI5027`。
- `transition A -> B = 秒 [ease X]` 的 ease 名称取自时间线缓动；源文件默认 `Linear`。时长为 0 或没有匹配规则时立即切换。匹配优先级：指定方向 → 反向播放的配对 → `Any -> To` → `From -> Any` → `Any -> Any`。
- `on Widget.Event -> State` 监听指定控件上可蓝图赋值的**无参数多播**事件；`Next` 按声明顺序循环。事件和模型驱动的状态要同时活跃时，用不同的组。
- 模型驱动：`states Availability <- Equipment.bLocked`。bool 值在 false 时选第一态、true 时选第二态，要求恰好两个状态；名称、字符串或枚举按名字选择状态；对象缺失或值不匹配时回到第一态。路径上每一跳都 FieldNotify 时立即跟随（包括对象被替换），否则在控件活动期间轮询。语法格式错误是 `DUI2025`。

在 **Window → Visual States** 面板里，可以用 **+ Group** 创建带全配对过渡的组，点状态按钮后在层级里选控件、点 **Capture selection** 的属性把当前值加进状态；点不同组的状态可以组合它们，过渡中途再点可反向或重定向。**Apply** 验证组定义、编译蓝图；对文本化控件，同一事务会把状态声明写回 `.dui`，之后要另行保存蓝图资产。**Reload** 丢弃面板里的暂存；在 Apply 之前，面板的编辑是独立副本，若在面板外又改了同一份源文件，要先编译源文件再 Reload；关闭面板前要 Apply 才会保留编辑。对文本化类的写回入口见[设计器与文本双向编辑](designer.md)。

运行时入口在 `UDreamUserWidget` 上：`SetVisualState(Group, State, bAnimate)`、`GetVisualState`、`GetVisualStateGroups`、`GetVisualStates`、`IsVisualStateTransitioning`、`AdvanceVisualStates(DeltaTime)`。名称无法解析时 `SetVisualState` 返回 false；目标不存在或正在应用时也返回 false。未中断的过渡在完成前反向，会沿它已采样的缓动曲线回退；切到第三个目标时从当前渲染值起步。游戏世界里过渡由现有的事件桥推进，不开启控件自身的 Tick；游戏世界之外的自定义编辑器预览可以每帧调一次 `AdvanceVisualStates`。

动画、Tween 与 Motion 的完整说明见[动画：Tween、Timeline、Motion、视觉状态](../features/animation.md)。

<a id="runtime-binding-and-responsive"></a>

## 运行时反射绑定与响应式外观

`.dui` 的箭头是语言构造，由编译器记录依赖；另外还有两条运行时组件路径：

**`UDreamDataBinding`**——`DreamGUI` 模块里的一个 `UDreamUIBehaviour`，按属性名连接两个 `UObject` 上兼容的 `UPROPERTY`。它不要求 `.dui` 编译器知道类型。字段：`SourceObject` / `SourceProperty`（读哪个对象、哪个属性，默认空）、`TargetObject` / `TargetProperty`（写给谁；`TargetObject` 不填时为拥有这个组件的控件，默认空）、`UpdateMode`（`EDreamBindingUpdateMode`：`OnAwake` 默认、`EveryFrame`、`Manual`）。`ApplyBinding()` 是 BlueprintCallable，通过反射解析命名的属性并返回是否应用成功。这条路径有字符串属性名和反射类型的代价，不是编译器的 FieldNotify 订阅。

**`UDreamResponsiveBehaviour`**——使用父级尺寸（在根上则用控件自己的尺寸）应用**第一个匹配的断点规则**。每条 `FDreamResponsiveRule` 有 `Name`、`MinWidth` / `MinHeight`（默认 0）、`MaxWidth` / `MaxHeight`（默认 0，表示无上限）、`Visibility`（默认 `Visible`）和 `RenderOpacity`（默认 1）；最小和最大都含边界。规则是对控件编写时外观的覆盖；没有规则匹配时恢复第一次覆盖前的外观，而不是把上一条规则的可见性和不透明度留在原处。`EvaluateResponsiveRules()` 是 BlueprintCallable，`GetActiveRule()` 报告生效的规则名（`ActiveRule` 是 `Transient`）。

两者都在 `Source/DreamGUI/Public/Interaction/DreamResponsiveBinding.h`；文件名同时涵盖运行时绑定和响应式规则。

<a id="failures"></a>

## 失败面与排查

| 现象 | 代码 | 处理 |
|---|---|---|
| 处理函数不在类上 | `DUI6004` | 在用户控件（这棵树编译成的类）上实现它；设计器 Events 面板的 `+` 会建好签名和路由。 |
| 处理函数签名与事件不符 | `DUI6005` | 按事件参数改正；多播/单播/`DreamUIEventDelegate` 各有自己的检查。 |
| 目标控件或事件属性不存在 | 仅 MessageLog | 检查 `.dui` 里的事件名和节点 id；运行时找不到目标会跳过。 |
| 运算符与事件种类不符 | `DUI5025` | 单播用 `=`，多播/`DreamUIEventDelegate` 用 `+=` 或 `->`。 |
| 左边不是事件 | `DUI5010` | 检查属性名；事件必须在控件、视觉或行为上。 |
| 成员路径函数不存在、实参不匹配 | `DUI6018`、`DUI6019` | 检查对象上的函数名与参数（不带括号时要么无参、要么接住事件参数）。 |
| 属性没有 setter、不是整个属性、函数缺失 | `DUI5005`、`DUI5008`、`DUI5004` | 属性要在控件/视觉/行为上整项可写；槽位属性和结构体字段不能绑；`props` 只可单向 `<-`。 |
| 表达式无法编译、路径不可见、越过非对象 | `DUI5011`、`DUI5023`、`DUI5024` | 简化表达式；让成员对蓝图可见；检查路径每一段都是对象。 |
| 双向变量不能写回 | `DUI6020` | 变量要是 FieldNotify 成员，或对象提供 `BlueprintCallable` 的 `Set<Member>`（否则直接写成员并广播）。 |
| ViewModel 类型找不到/重名/抽象类 `new` | `DUI6015`、`DUI6016`、`DUI6017`、`DUI3024` | 用完整类路径或 `use … as`；避免与类成员或同名条目重名；不要对抽象类 `= new`。 |
| 视觉状态冲突或语法错误 | `DUI5026`、`DUI5027`、`DUI2025` | 同一属性只让一个组或一个绑定写入；与时间线共用属性时改用不同目标或分开播放。 |

排查步骤：

1. **路由。** 写 `OnClicked -> HandleConfirm`，确保 `HandleConfirm` 存在于这棵树编译出的用户控件类上；编译。若报 `DUI6004`/`DUI6005` 按提示的行列改；若没报错但点了没反应，查 MessageLog 里是否有目标控件/事件属性找不到，以及子类是否让路由沿继承链累积到了意外的地方。
2. **属性绑定。** 编译后运行，用 `DreamUI.Binding.Dump` 看当前绑定是订阅还是轮询；如果预期订阅却在轮询，检查路径成员的 `FieldNotify`、`INotifyFieldValueChanged` 实现，或者先用 `DreamUI.Binding.ForcePoll 1` 排除“没人宣布变化”的问题。C++ setter 记得广播。
3. **双向绑定。** 确认变量的 FieldNotify 与 `Set<Member>`；设计器的 **Two-Way Bind to Variable** 只列类型完全匹配的变量。控件属性变化后变量没动静时，看它是不是由控件事件回写的 `OnValueChangedBP` 路径。
4. **ViewModel。** 声明后编译：`DUI6015`/`DUI6016`/`DUI6017` 在编译期暴露。用 **Create Dream Widget** 的引脚或在 `OnInitialized` 之前用 `SetViewModel` 交对象；`= global` 需要 `Register` 之后才会填上；在属性绑定的 `DUI5023` 里能看到不可见的成员。
5. **视觉状态。** 在 Visual States 面板里编辑后 **Apply** 并保存蓝图；运行时调 `SetVisualState`，返回 false 说明组名或状态名解析失败，或这个组正在应用过渡。`.dui` 写回的冲突由 `DUI5026`/`DUI5027` 在编译时报告。

诊断的完整列表见[诊断](../diagnostics/index.md)；绑定相关的调试器入口见[使用编辑器调试工具](../tools/editor-debugging.md)。
