---
title: "视觉状态"
description: "在控件蓝图上编辑、预览并绑定独立的状态组。以可逆的过渡一起切换多个节点。"
---

<a id="visual-states"></a>

## 视觉状态

状态描述一组控件共同呈现的外观。一张装备卡可以同时处于悬停、选中和锁定状态。为每个判断条件分配各自的状态组，并让每个属性只有一个所属者。将状态组放在卡片的源文件中文件作用域内。每个实例启动时都拥有自己的状态游标副本。

```
class /Game/UI/WBP_EquipmentCard

states Interaction {
    state Normal {}
    state Hover {
        Card.RenderScale = (1, 1.05, 1.05)
        Title.Color = #FFD67A
    }
    state Pressed {
        Card.RenderScale = (1, 0.97, 0.97)
        Title.Color = #FFAA40
    }

    transition Normal -> Hover = 0.18 ease OutCubic
    transition Any -> Pressed = 0.07 ease OutQuad
    transition Any -> Any = 0.12 ease InOutQuad
    on Equip.OnHovered -> Hover
    on Equip.OnUnhovered -> Normal
    on Equip.OnPressed -> Pressed
    on Equip.OnReleased -> Hover
}

states Selection {
    state Off {}
    state On { Badge.RenderOpacity = 1 }
    transition Any -> Any = 0.15
    on Equip.OnClicked -> Next
}

VerticalBox Card {
    Native.Button Equip {
        Text Title { Text = "Silver bow" }
    }
    Text Badge {
        Text = "Equipped"
        RenderOpacity = 0
    }
}
```

每个组的第一个状态是它的默认状态。空状态恢复原始值。省略某个属性时只恢复该属性。卡片的缩放和标题颜色可以变化，而徽标独立淡出。

<a id="edit-and-preview"></a>

### 编辑与预览

在 Designer 中打开控件蓝图，选择 **Window → Visual States**。该面板与 Animations 停靠在一起。

1. 使用 **+ Group** 创建带全配对过渡的 Normal/Active 对。在细节区域展开 **Groups** 可以重命名、重新排序或删除组，添加状态并编辑规则。组名必须唯一。状态名在其组内唯一。`Any`、`Next` 和 `None` 是保留的状态名。
2. 点击状态按钮。在层级中选择一个或多个控件，然后点击 **Capture selection** 下的某个属性。这会将其当前值添加到该状态。在面板中编辑生成的覆盖行。对于颜色，请选择带有视觉元素的控件。目标是控件的节点 id，仅在本组件内有效。
3. 点击不同组中的状态可将它们组合。在过渡中途再次点击可反向或重定向。清除 **Animate** 可直接跳到终点。**Stop preview** 恢复视口。更改工作副本会结束当前预览。
4. **Apply** 验证组定义并编译蓝图。对于以文本编写的控件，同一事务会将声明写入源文件。照常保存蓝图。**Reload** 丢弃面板中待处理的编辑。关闭面板前执行 Apply 以保留这些编辑。

在 Apply 之前，面板将其编辑单独保存。在面板外对状态的第二次编辑可能使该副本过期。再次应用之前，先编译当前源文件并 Reload。写入源文件使用文档常规的撤销/重做支持。编辑单个覆盖会保留无关的行和注释。重命名状态或更改组头可能重新生成相应的块。

<a id="values-and-ownership"></a>

### 值与所有权

| 属性 | 示例 | 含义 |
| --- | --- | --- |
| `RenderOpacity` | `0.4` | 局部不透明度，从 0 到 1 |
| `RenderScale` | `(1, 1.1, 1.1)` | 深度、右向和上向缩放 |
| `RenderTranslation` | `(0, 8, -4)` | 深度、右向和上向位移 |
| `RenderRotation` | `(0, 0, 15)` | 俯仰、偏航和翻滚，单位为度 |
| `Color` | `#FFAA44CC` | 视觉元素的 sRGB 颜色，在线性空间中插值 |
| `Shown` | `false` | 在终点处离散切换 Visible/Collapsed。基础状态保留原始可见性模式。 |

同一组的两个状态可以设置同一属性。两个组在同一目标上写入同一属性会构成编译错误。匹配的 `<-` 属性绑定也是冲突。将不相关的时间轴动画和游戏逻辑补间放在不同属性或父节点上。将布局移动与状态缩放组合时，为每一层分配一个变换。

<a id="transitions-and-events"></a>

### 过渡与事件

过渡接受以秒为单位的时长和一个可选的 [timeline ease](timelines.md)。源文件中的默认缓动为 Linear。时长为零或没有匹配的规则时会立即切换。优先顺序为

1. 有向对，例如 `Normal -> Hover`
2. 反向播放的相反配对
3. `Any -> Hover`
4. `Normal -> Any`
5. `Any -> Any`

在未中断的过渡完成之前返回，会在已用时间内沿其曲线回溯。切换到第三个状态时会采样当前渲染值并从那里开始新的过渡。过渡一开始，目标状态就是当前状态。

`on` 行监听指定控件上可蓝图赋值的无参数多播事件。`Next` 按声明顺序循环切换状态。当事件和模型驱动的状态都需要保持激活时，请使用单独的组。

<a id="blueprint-and-c"></a>

### 蓝图与 C++

在 Dream User Widget 上，**Set Visual State** 接受组、目标和 **Animate** 标志。如果名称无法解析，则返回 false。**Get Visual State Groups** 和 **Get Visual States** 枚举可选项。**Get Visual State** 报告目标状态，**Is Visual State Transitioning** 报告该组的时钟是否正在运行。

```cpp
Card->SetVisualState(TEXT("Interaction"), TEXT("Hover"));
Card->SetVisualState(TEXT("Selection"), TEXT("On"), false);
```

运行时通过现有的事件桥推进活动过渡，而不启用控件自身的 Tick 事件。在游戏世界之外的自定义编辑器预览可以每帧调用一次 `AdvanceVisualStates(DeltaTime)`。

<a id="view-models"></a>

### 视图模型

组可以读取控件上蓝图可见的属性，或通过 [view model](viewmodels.md) 的点分对象路径读取。例如，某个 `EquipmentVM` 类公开了名为 `bLocked` 的 FieldNotify bool，则将这些声明添加到卡片，并添加一个 `Text LockLabel` 子项。

```
viewmodels { EquipmentVM Equipment }

states Availability <- Equipment.bLocked {
    state Ready  { LockLabel.Shown = false }
    state Locked { Card.RenderOpacity = 0.5 }
    transition Any -> Any = 0.12 ease OutQuad
}
```

bool 在 false 时选择第一个状态，在 true 时选择第二个状态。它要求恰好有两个状态。名称、字符串或枚举按名称选择状态。对象缺失或值不匹配时回退到第一个状态。每一跳都有 FieldNotify 可获得即时更新并跟随替换的对象。路径中包含不发出通知的成员时，在控件处于活动状态期间进行轮询。宿主通过 **Set View Model** 提供声明的视图模型。

**DUI2025** 指出格式错误的状态语法。**DUI5026** 标识无效的状态声明、目标、所有权冲突和不兼容的模型路径。**DUI5027** 对与时间轴共享的属性发出警告。无效值和未知缓动使用该语言现有的诊断。
