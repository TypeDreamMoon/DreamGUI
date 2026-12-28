---
title: "设计器与文本双向编辑"
description: "本页说明把 `.dui` 指给控件蓝图后，设计器与文本如何双向编辑：写回哪些行、编译何时触发、哪些改动被 DUI7004 拒绝，以及验证步骤。"
---

打开一个 DreamGUI 控件蓝图（`UDreamWidgetBlueprint`）会进入 **DreamUI Designer**。它有两个模式：*Designer*（画布、调色板、层级、细节面板、动画编辑器）和 *Graph*（蓝图事件图）。设计器编辑的是这个类的一个预览实例，改动直接写回**类**，所以没有“应用”这一步，也没有逐实例覆盖列表要对账。

一旦类默认值里的 `SourceFile` 指向一个 `.dui`，文件就是这个类层级的唯一真相，设计器是它的图形前端：读取文件、把编辑写回文件、在文件变化时重新编译。写不回的编辑会在动手之前说明原因。文件的语法与各块含义见[用 `.dui` 文本编写界面](dui.md)；把已搭好的设计器蓝图转成 `.dui` 是另一件事，见[把设计器搭建的控件蓝图转换成 `.dui`](convert-to-dui.md)。

<a id="opening-and-source-file"></a>

## 入口：设计器与源文件菜单

层级来自 `.dui` 的前提是类派生自 `UDreamTextUserWidget`（或其 C++ 派生类）。源文件路径保存在类默认值的 `SourceFile` 上，它是仅编辑器数据，烘焙时剥离；相对路径以项目的源文件夹为根，通常就是 `DreamSource/UI/`。源目录和路径解析见[管理源目录与旧 DUI 目录](../start/source-directory.md)。

工具栏的 **DreamUI Source** 下拉菜单管理这件事：

| 菜单项 | 作用 |
|---|---|
| `Create Source File...` | 写一个起步用的 `.dui`，让类指向它并编译；只在类还没有源文件时提供。 |
| `Set Source File...` | 选一个已有的 `.dui` 作为这个类的层级来源，然后重新编译。 |
| `Open in Default Editor` | 用系统关联 `.dui` 的程序打开。 |
| `Show in Explorer` | 在文件浏览器里选中这个文件。 |
| `Reveal in VS Code` | 在 VS Code 里打开并定位（层级面板的右键菜单里也有，会定位到节点所在行）。 |

第一次使用的步骤：

1. 用 Add 菜单或内容浏览器创建一个 `DreamGUI Widget`，父类选 `DreamUI Text User Widget`（即 `UDreamTextUserWidget`）；也可以把一个已有控件蓝图的父类改成它。创建方法见[创建第一个文本控件蓝图](../start/first-widget.md)。
2. 打开蓝图，在工具栏的 **DreamUI Source** 里选 `Create Source File...` 或 `Set Source File...`。没有指定过源文件的类，工具栏会显示 *No Source File*。
3. 编译。编译成功后，设计器的层级替换为文件构建的树，每个带 id 的节点成为类的成员变量。
4. 在外部编辑器改 `.dui` 并保存，或继续在设计器里改；两者操作的是同一个类。

`Create Source File...` 写出的起步文件包含 `class` 行、带锚点的 `Widget Root`、一个 `+ Overlay`，以及一个居中、`FontSize` 为 24 的 `Text`（带两条居中对齐的 `@slot` 行），可以直接编译。`Set Source File...` 会先把路径转成可移植写法（源根内的相对路径、`Plugin.X:` 路径或源根外的绝对路径），再开一个事务把路径写到生成类 CDO 的 `SourceFile` 上，随后标记蓝图结构化修改并立即编译。类没有生成类 CDO 时这个调用直接返回 false，也不会改写父类的默认值。`class` 行指向的蓝图与实际编译的类不一致时只警告 `DUI6003`，不阻止编译。

<a id="edits-in-the-designer"></a>

## 设计器里的编辑

设计器按控件**矩形**拾取，而不是按渲染出来的三角形，所以只做布局、没有网格的面板也能点中并放入子节点。画布上可以直接完成的操作包括：

- 拖动移动控件；旋转手柄；按轴的缩放手柄；锚点徽章显示并调整锚点。
- 框选、在空白处拖出选框；把控件拖进另一个容器（拖动重挂）；从内容浏览器把资产拖到画布上。
- 吸附与网格参考线；*Arrange* 菜单里对齐选中的兄弟节点、均分间距。
- 选中内容自带的视口手柄（变形的晶格点、路径点、渐变、阴影、遮罩、玻璃等），**Tab** 在种类间轮换或切到“关”，一次拖动一步撤销，**Esc** 还原。
- 层级面板的右键菜单：`Wrap With...`（用新容器包住选中项）、`Unwrap`、`Replace With...`（只换布局容器，控件的名字、位置、槽、组件和子节点不动）、`Show / Hide in Designer`、`Lock / Unlock`、`Find References`、`Focus Selection`、`Reveal in VS Code`。
- 命名、删除、复制粘贴、调整顺序、增删行为、替换视觉或面板类、在类选择器里换类。

这些手势在设计器里都是一步撤销；对以 `.dui` 为源的类，改动在松开鼠标或提交操作时写进文件。

<a id="designer-surfaces"></a>

### 设计器界面速览

| 区域 | 要点 |
|---|---|
| 视口工具栏 | *Screen Size*（预览设备分辨率、翻转方向、分辨率参考线）、*Size Rule*（Custom / Fill Screen / Desired）、*Zoom*、标尺与参考线、*Layout Debug*、*Safe Zone*、*Respect Locks*、*Designer Chrome*、*Preview DPI*、*Preview Language*、*Screen Space / Canvas Eye*。 |
| 调色板 | 分组与 UMG 调色板一致（Basic、Panels、Common、Input、Lists、Scrolling、Containers、Primitive、Shapes、Effects、Components、Modifiers、Advanced、User Created、Legacy）；*Legacy* 放的是被控件库取代的旧行为和预设，默认折叠；支持收藏和搜索。项目注册的控件分类名来自 `DreamUIPaletteCategory`。 |
| 层级与细节面板 | 细节面板按一个控件的构成排列（Layer、Slot、Canvas、Layout、Visual、Panel、Self Layout、Appearance、Behavior、Render Transform，以及 Perspective、Navigation、Accessibility、Localization）。*Add Component* 只列出该控件支持的组件，规则在 `FDreamUIComponentSupport`。 |
| 图层样式 | 图形编辑器式对话框：混合选项与效果列表，改一个描边、投影或外发光；`OK` 时把样式写到控件上、记一步撤销并写进 `.dui`，`Cancel` 恢复预览且不改文件。图层样式可以复制粘贴，剪贴板里就是 `.dui` 的几行。项目预设（渐变、样式、效果参数）也在这里套用。 |
| 内容浏览器 | Add 菜单顶层的 **DreamGUI Widget** 与下面的 **DreamGUI** 子菜单（Basic、Fonts、Graphics、Rich Text）；控件蓝图的缩略图会按资产里的界面重建并绘制，旧缩略图保留到下次保存。 |

<a id="colors-presets-and-component-rules"></a>

### 颜色、预设与组件规则

- **吸管与项目色板。** 细节面板里每个颜色行（`FLinearColor`、`FColor` 和图层样式里的颜色）旁边都有吸管和项目色板。吸管在视口上读画出来的像素（自身效果、图层样式和混合都已算进去），在屏幕别处读屏幕像素；取色保留该行原来的 alpha，算一步撤销。色板来自项目设置 *Dream GUI ▸ Editor ▸ Palette* 的 `ProjectSwatches`（存在 `DefaultDreamGUI.ini`），项目成员共用一套。渐变的每个色标也有吸管。
- **预设库。** *Presets* 标签页（也在 Window 菜单里）分 Gradients、Styles、Effects 三栏，列出项目设置里的文本预设与资产（`UDreamGradientAsset`、`UDreamLayerStylePreset`）：渐变按 CSS 写（`linear-gradient(90deg, #FF8A5B, #2B5FD9)`），样式是图层样式粘贴时用那几行，效果参数是一个效果节点或行为的一行。双击、*Apply to Selection* 或拖到某个控件上即可套用，每次一步撤销并写进 `.dui`；*Apply as a Copy* 写入值而不是继续跟随资产，*Save Selection* 把当前选择存成新预设。样式预设可带图层的混合选项（`bIncludeBlending`）。
- **可加组件的规则。** `Add Component` 只列当前控件支持的组件：网格修改器要求有会建网格的视觉，`UISpriteSequencePlayer` 要求 Sprite，`UISpriteSheetTexturePlayer` 要求 Texture，`UITextHyperlink` 和文字动画要求 Text，`UDreamUMGWidgetInteraction` 要求 UMG Widget 视觉，`UDreamRetainerBox` / `UDreamInvalidationBox` 要求控件已有画布；画布、导航、动画组件、命名槽、内容控件、Retainer Box、Invalidation Box 每个控件只能一个，可选择对象族和滚动视图族也各只能一个，内容控件不提供给有多个子节点的控件。规则由 `FDreamUIComponentSupport`（`DreamGUIEditor`）定义，项目可以在自己的编辑器模块里用 `RequireVisual`、`RequireComponent`、`OnePerWidget`、`AddRule` 注册；粘贴和拖入的组件资产同样受检，被拒的拖放会说明原因。

<a id="what-the-designer-writes-back"></a>

## 写回：哪些改动回到文本

写回的核心规则是**比较值，而不是比较文本的拼写**。一次 flush 会用编译器自己的 `FDreamUITextBuilder` 从当前文本重建一棵参考树，再和设计器当前持有的树比较；`(400,240)` 与 `(400, 240)` 是同一个值，所以没有变化的行不会被动到。写回只会改持有该值的那一行，或在节点其他行之后新增一行，其余内容逐字节保持原样。

| 设计器里的动作 | 写进文件的形式 |
|---|---|
| 改属性值 | 数字、字符串、元组、颜色、枚举、资产引用写成语言能读的字面量。列表或 Set 写成 `[a, b]`，Map 写成 `{ key: value }`；只是返回顺序不同不算改动。 |
| 结构体属性 | 指定了主字段（`DreamGUI_PrimaryField`）的结构体写成字段映射（例如环形菜单的条目）；其余结构体写成带引号的引擎文本形式，因为线性颜色之类的字段会经十六进制量化。 |
| 移动、旋转、缩放控件 | 移动重算并写回 `AnchorData.*`；旋转写 `RelativeRotationEuler = (Pitch, Yaw, Roll)`；缩放写 `RelativeScale`。 |
| 从样式组件里取到的值 | 节点自己写一条 `+ Component { … }` 覆盖行，共享的 `style` 不动。 |
| 改 `Tags` | 写成节点的 `@tag` 行（合并或删除名称，空行去掉）；写了 `Tags = [...]` 的节点保留并重写那一行；两种写法同时存在的节点拒绝写回（`DUI7004`）。 |
| 槽位最小和最大期望尺寸相等 | 重写为 `@slot Size = (w, h)`；不相等时改写成 `@slot MinDesiredSize = …` 与 `@slot MaxDesiredSize = …`。 |
| 修改由样式提供的值 | 不改节点的 `: A : B` 子句；样式提供的值发生改动时，写节点自己的行覆盖。 |
| 创建、删除、复制、粘贴、移动、重排、重命名 | 用该文件会使用的类型（有别名用别名，排布子节点的普通控件用容器类型）；删除删整块；移动提起文本放到新兄弟之前；重命名写成新 id 加 `(was: OldId)`，下次编译把变量、绑定、动画路径和本地化键带过去。`rows` 行可以删除、在表内移动和复制。 |
| 行为与容器 | 增删和移动 `+` 行；换面板或视觉类会改写节点类型或 `+` 行，新类没有的属性行被删掉。 |
| 绑定与路由 | Bind 写成 `Property <- Function()`，已有该属性的行就替换；Remove Binding 删掉这一行（控件上通过 `OnValueChangedBP` 报告值的，还会提供 `Property <-> Variable` 的双向写法，类型必须精确匹配）；来自 Events 面板的路由写成 `Event -> Handler`，写在节点自己的行上或该节点自己的 `+ Component` 块里。 |
| `rows` 表格 | 一行就是一行文本：删除、移动、复制都是对那一行的操作；副本的 key 会加编号。 |

设计器从不覆盖在磁盘上已经变化的文件；这种情况报 `DUI7002`，不写入任何内容。

<a id="the-text-document"></a>

### 文本保存在哪里

文本保存在 `UDreamUIDocument` 里——一个位于 `DreamGUIEditor` 的瞬态 `UObject`，一个文件只有一份文档，按规范化后的绝对路径注册，用 `FDreamUIDocumentHandle` 持有。用 `UObject` 保存文本，是为了让 Unreal 的事务系统能撤销它：如果文本在事务之外，`Ctrl+Z` 可能恢复了控件，文件里却留下新值。

调用方要守三条契约：

1. **调用方拥有事务。** `SetContent` 会调用 `Modify()`，但从不开事务；没有事务时它会报告，而不是悄悄做一次不可撤销的编辑。
2. **内存是权威，磁盘可能滞后。** 文件只读且尚未签出时，编辑留在内存里并报告失败，之后的 flush 会重试。
3. **`FlushToDisk` 从不替调用方清只读位。** 请通过源代码控制签出文件，不要绕过源代码管理把它改成可写。

一次 flush 就是一步撤销；没有任何变化时不调用 `SetContent`，也不创建空事务。撤销会让树在下一个 tick 重新生成。

<a id="unwritable-edits"></a>

## 写不回去的编辑与拒绝

设计器里有些属性行是灰的，并在提示里说明原因：文件用绑定写它（写一个字面量会删掉绑定）、它由循环展开而来（副本没有逐个实例的值）、它不在写回的可写集合里、它的值在 `.dui` 里没有写法（例如指向另一个文件层级内部对象的引用）。这些值即使出现在预览里也不会进文件，下一次编译改动就没了；设计器会把它标成灰的，免得留下一个看似保存了的编辑。

有些编辑在动手前直接拒绝：

**`DUI7004`（`PatchSyntaxNotWritable`）**——没有哪一行能表达这次编辑：

- 由 `if` 决定显示或隐藏的控件的可见性：改条件，或把控件移出分支。
- 写在前端生成（而非读到）的行上的绑定或路由。
- 删除 `for` / `each` 的模板或把它移出循环。
- `rows` 表格：给一行改名、给它加 `+` 块、把它移出表格，或把节点放在表格旁边。
- 对同时写成 `@tag` 行和 `Tags = [...]` 行的节点改标签；或者向已有标签行的节点添加 `@tag` 行放不下的名称（含空格、以数字开头）；没有标签行的节点会改用 `Tags = [...]` 写。
- 动画编辑器里带自定义切线或阶梯插值的关键帧。

**其他写回诊断**：

| 代码 | 含义 |
|---|---|
| `DUI7001` | 一个在文件里没有归属的修改：未知节点、一个绑定的属性，或一个没有块的槽。 |
| `DUI7002` | 文件在一个待处理的修改之下发生了变化；没有写入任何内容。 |
| `DUI7003` | 其值在语言里写不出来（目前只有非有限浮点数）；所在行保持不变。 |
| `DUI7004` | 对没有哪一行写着它的东西的修改，见上。 |
| `DUI7005` | 修改的值来自样式的 `+` 行，而调用方又不写覆盖行；设计器会改为在节点上写一条 `+` 行，脚本需自己加这一行或改样式。 |
| `DUI6023` | 文件写不进去（例如只读且未签出），编译时重试 flush 仍失败；当前层级和内存里的编辑保留。签出文件或解决写入失败后重新编译。 |

<a id="animation-and-visual-states"></a>

### 动画时间线与视觉状态面板

视觉状态面板是另一种节奏：它在面板里暂存编辑，按 **Apply** 才校验；对文本类，状态声明的写回与写树在同一事务里完成，随后编译蓝图（保存蓝图仍需另行操作）；`Reload` 丢弃暂存。具体步骤见[视觉状态入口](bindings.md#visual-states)。

**动画时间线的口径差异。** 官方文档有两处说法不同：工作流页说文件拥有的 `timeline` 在动画编辑器里只读、要交给 Sequencer 必须写 `external`；语言时间线页与设计器页说编辑器可以编辑并逐项写回（自定义切线或阶梯插值的关键帧被拒）。源码里的 `FDreamUITimelineWriteBack::CanWriteBack` 对**文本化、且编辑器可写该 `.dui`** 的类允许写回，所以按可写回处理；如果你的 `.dui` 不是编辑器可写的（例如只读），或只想要 Sequencer 的完整能力，就写 `timeline Name external`。见[动画](../features/animation.md)。

<a id="compile-triggers"></a>

## 编译什么时候发生

| 触发 | 行为 |
|---|---|
| 在设计器里改动 | 值或结构先写回文件（或会话内存中的文档），再编译；失败保留当前层级。 |
| 在外部编辑器保存 `.dui` | 由该文件构建的**已加载**类重新编译；改动先收集 0.75 秒（外部编辑器保存一次会写多次文件）。 |
| 失败通知 | 带 **Open the file** 链接的通知；诊断在 MessageLog 与 `Intermediate/DreamSource/ui.db` 的 `diagnostics` 表里。 |
| 一次改动超过 8 个文件 | 不自动编译（切换分支、批量重写会这样）；通知提供 **Rebuild them now**，文件保留不丢。 |
| 源文件被删除或改名 | 通知列出失去来源的类。 |
| **Tools ▸ Rebuild DUI** | 先询问，再重新编译项目中所有文本控件蓝图，并加载尚未加载的。 |
| `DreamUICompileWidgets` commandlet | 无编辑器时做同样的事；见下。 |
| 加载蓝图 | 构建它时的源文件内容指纹（`.dui`、它 `use` 的每个文件、Source File 路径，以及构建器、插件、引擎版本）仍匹配时，保留随资产保存的层级而不重新构建；文件变了才在加载时构建。显式请求的编译总是构建。 |

编译一个以文本为来源的类时，先从生成类 CDO 的 `SourceFile` 读路径（没有生成类 CDO 时回退父类 CDO），路径为空则整个文本流程直接返回，不介入普通控件蓝图的编译。随后：

- 打开的文档还有未落盘写回（`HasUnflushedWrite`）时，先重试 `FlushToDisk`；仍失败报 `DUI6023`，保留当前层级和编辑。
- 源文件不存在或不可读报 `DUI6001`，消息给出写法的路径、解析后的路径和搜索过的源根。
- 解析失败直接返回，保留上一棵层级，错误已经在诊断里。
- `class` 行不匹配只警告 `DUI6003`。
- 解析成功但构建不出有效的树或根，且没有其他错误时，报 `DUI6002`。
- 事件路由的解析发生在类构建之后；处理函数不在类上或签名不符是 `DUI6004` / `DUI6005`（见[事件路由](bindings.md#event-routes)）。

诊断统一写成 `File.dui(line,col): error DUIxxxx: …`，会进入蓝图编译结果、MessageLog、`Intermediate/DreamSource/ui.db` 的 `diagnostics` 表（VS Code 的 Problems 和 DreamMCP 的 `diagnostics` 读同一份）以及 [`/docs/diagnostics`](../diagnostics/index.md)。

在无编辑器环境里编译：

```text
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -Manifest=Tools/widgets.json [-Only=WBP_A,WBP_B]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -All [-Path=/Game/UI]
```

```json
{ "widgets": [
    { "asset": "/Game/UI/WBP_Row",    "parent": "/Script/MyGame.MyRow", "source": "UI/Row.dui" },
    { "asset": "/Game/UI/WBP_Screen", "parent": "/Script/MyGame.MyScreen", "source": "UI/Screen.dui" } ] }
```

必须给 `-Manifest=<json>` 或 `-All`，否则退出 1。清单相对工程目录解析，需要有 `widgets` 数组，每项的 `asset` 非空；`parent` 缺省为 `UDreamTextUserWidget`，`source` 指定 `.dui`；`-Only` 按资产名过滤。缺失的蓝图会用该父类创建，已有蓝图父类不同则重设父类，然后逐个指向文件、编译并保存；任一失败退出码非零。提供清单时先编译组件、再编译使用它们的屏幕。

<a id="verification"></a>

## 验证步骤

1. **确认来源。** 打开控件蓝图，确认工具栏显示源文件而不是 *No Source File*；在层级里改一个属性（例如某段文本的 `Text`），保存后在外部编辑器打开 `.dui`，只应看到持有该值的行发生变化。
2. **确认反向编辑。** 在外部编辑器改另一个属性的值并保存，等待收集时间（约 0.75 秒）；已加载的类应重编译并刷新设计器预览。编译失败时查看通知里的 **Open the file** 和 MessageLog 的行列号。
3. **确认批量。** 一次改动超过 8 个文件（例如切分支）时，确认收到 **Rebuild them now** 通知；或者用 **Tools ▸ Rebuild DUI** 全量重建。
4. **确认结构操作。** 在层级里重命名节点、用 `Wrap With...` 包一层、再 `Unwrap`；查看 `.dui` 出现 `(was: OldId)`、新容器节点和恢复后的原结构，且编译后蓝图图表引用仍能解析。
5. **确认拒绝面。** 对一个由 `if` 显示/隐藏的控件改可见性，或在 `for` 模板上删除/移出循环；设计器应在改动前拒绝并给出 `DUI7004`，而不是改了之后在下次编译时悄悄消失。
6. **确认只读文件。** 把 `.dui` 设为只读（或让它处于未签出状态），在设计器里改一个值；编辑应保留在内存、文件不更新，编译报 `DUI6023`。通过源代码控制签出文件，再编译即可落盘。

自动化和 CI 里的验证方式与 `DreamUICompileWidgets` 相同；`.skill/dui.ps1` 也能经 DreamMCP 做 `check` / `compile` / `layout`，但这是工具链约定，入口见[6.2](../tools/mcp-scripting.md)。设计器本身的回归由自动化测试套件的 `Designer` preset 覆盖，预设与 runner 见[运行自动化测试与提交前检查](../tools/automation-tests.md)。
