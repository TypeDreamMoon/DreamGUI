---
title: "把设计器搭建的控件蓝图转换成 .dui"
description: "本页说明如何把在 DreamGUI 设计器里手工搭好层级的控件蓝图导出成 .dui，包括入口、预检、备份、有损边界与转换后的验证。"
---

**Convert to Text** 与 `DreamUIConvertBlueprints` 把一个在 DreamGUI 设计器里手工搭好层级的控件蓝图，变成由 `.dui` 文本描述层级的类。它处理的是 DreamGUI 自己的 `UDreamWidgetBlueprint`——不是 UMG 的 `UWidgetBlueprint`。转换不可撤销，所以文件里装不下的内容会先列出来，确认后才会继续；开始前还会在资产旁边留一份备份。

<a id="scope"></a>

## 它转换什么、不转换什么

| 对象 | 能否转换 | 说明 |
| --- | --- | --- |
| 在 DreamGUI 设计器里搭好层级、尚未指向 `.dui` 的 `UDreamWidgetBlueprint` | 能 | 父类要求见下文；转换后类以 `.dui` 为层级来源 |
| 已经指向 `.dui` 的 `UDreamWidgetBlueprint` | 不能 | 报 “authored in … already”；直接编辑现有源文件或换源文件 |
| 引擎 UMG 的 `UWidgetBlueprint` | 不能 | 它不在转换器的过滤与实现范围内，传进来会按“不是 DreamUI 控件蓝图或加载失败”跳过 |
| 把 UMG 控件放进 DreamGUI 画面 | 不适用 | 用 `UDreamNativeWidgetHost` 把 UMG 渲染成 DreamGUI 画面里的一个洞，见[在 DreamGUI 中嵌入 UMG](../features/umg-interop.md) |

转换后保留在蓝图里的东西：事件图、函数和变量。写进 `.dui` 的东西：层级、非默认值、行为与面板、`<-` 属性绑定、`->` 事件路由、`viewmodels` 声明，以及资产中拥有的动画（作为 `timeline Name external` 列出）。节点 id 直接使用编译器给控件起的变量名，所以事件图里引用的控件、变量、绑定键与动画都能按名字对上。见下面的[会写进文件的内容](#what-gets-written)。

<a id="preconditions"></a>

## 转换的前提

预检会逐项检查；以下任一不满足都会拒绝转换（不会改动资产与文件）：

- 蓝图有可转换的层级：`WidgetTree` 有效且有根控件。没有层级时报 “the Blueprint has no hierarchy to convert”。
- 蓝图当前**没有** `.dui` 来源。已经有源文件时报 `it is authored in '<file>' already`。
- 父类必须是 `UDreamUserWidget` 或派生自 `UDreamTextUserWidget`：
  - 父类正好是 `UDreamUserWidget` 时，转换会自动把父类改为 **`UDreamTextUserWidget`**（它的子类，事件图不受影响）。
  - 父类已经派生自 `UDreamTextUserWidget` 时直接通过。
  - 其他父类一律拒绝。先让那个 C++ 基类改为继承 `UDreamTextUserWidget`，再回来转换。
- 目标文件**不存在**。转换器绝不覆盖已有文件。

目标路径的算法是 `<项目源根>/<挂载点下的路径>/<资产名>.dui`。例如 `/Game/UI/WBP_Login` 会写成 `DreamSource/UI/UI/WBP_Login.dui`（注意 `/Game/` 之后的 `UI` 子目录会保留）。项目改了源目录设置时，目标落在当前配置的源根里；源目录与路径解析见[管理源目录与旧 DUI 目录](../start/source-directory.md)。

转换前把蓝图纳入版本控制，或至少确认备份位置可写。转换本身不可撤销，备份是唯一的退路。

<a id="entry-points"></a>

## 三种入口

| 入口 | 适用 | 说明 |
| --- | --- | --- |
| 设计器工具栏的 **Convert to Text** | 单个蓝图 | 只对没有 `.dui` 的蓝图显示 |
| 内容浏览器右键 **Convert to Text (.dui)** | 可多选一次处理多个 | 逐个预检、逐个确认 |
| `DreamUIConvertBlueprints` commandlet | 批量、脚本、CI | 无编辑器界面；按参数决定是否允许有损 |

<a id="in-the-editor"></a>

### 编辑器里的转换

1. 选中一个或多个控件蓝图，执行上述菜单。
2. 每个蓝图先预检。若文件装不下某些内容，会逐个弹出确认窗，列出 `not in the file` 清单，说明会丢失什么；选择继续才会转换该蓝图，取消则该蓝图跳过。
3. 转换完成后弹出汇总：转换了几个、跳过了几个，以及每个蓝图的报告（目标文件、无法写入的项、备份路径、编译后差异）。
4. 转换后的蓝图会被标记为已修改、父类可能已改变并已重编译；记得保存资产。备份资产也在同一操作中生成，需要一并保存。

<a id="commandlet"></a>

### 命令行批量转换

```text
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Path=/Game/UI -DryRun
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Path=/Game/UI -AllowLoss
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Assets=/Game/UI/WBP_A,/Game/UI/WBP_B
```

参数与行为：

- **`-Assets=<逗号列表>` 或 `-Path=<目录>` 必须给一个**；两者都没给时输出 `Nothing to convert: pass -Assets=... or -Path=...` 并返回 1。`-Path` 会递归收集该目录下所有 `UDreamWidgetBlueprint` 资产；`-Assets` 是逗号分隔的资产路径列表。
- **`-DryRun`**：只做预检、打印报告，不改任何东西。预检发现残留时，需要和 `-AllowLoss` 一起给才会被算作“可继续”；否则该蓝图按跳过计。
- **`-AllowLoss`**：允许转换继续进行并丢弃报告列出的残留内容。
- 真正转换时会保存每个转换后的蓝图**和**它的备份；任何蓝图被跳过或失败，命令返回 1，全部成功返回 0。
- 传入的路径不是 `UDreamWidgetBlueprint` 或加载失败时，该条被跳过并计入失败。
- 每个蓝图的报告按“蓝图路径 -> 目标文件、`cannot convert:`、`not in the file:`、`differs after compiling:`、`backup:`”的格式写进日志；末尾一行是 `DreamUIConvertBlueprints: <转换数> converted, <跳过或失败数> skipped or failed, of <总数>`（`-DryRun` 另标 `(dry run)`）。

建议批量转换总是先跑 `-DryRun` 看报告，再决定是否加 `-AllowLoss`。

<a id="what-gets-written"></a>

## 会写进文件的内容

转换器不另写一套打印器，而是复用设计器写回 `.dui` 的同一套代码：先造一个只有根节点的文件，再把蓝图当前树当成“设计器刚编辑过的树”交给写回，随后把绑定与路由写成语句、把动画列成 `timeline Name external`。所以转换得到的文件和之后设计器写回的文件遵循同一套规则，不会出现“转换器写一套、设计器写另一套”。

| 内容 | 写进文件的形式 |
| --- | --- |
| 层级 | 节点树，含每个控件的位置与尺寸、面板、`+` 行为组件 |
| 值 | 每个与默认值不同的属性值，写成它持有的那一行 |
| 绑定 | 每个属性绑定写成 `Property <- Function()` 语句 |
| 路由 | 每个事件路由写成 `Event -> Handler` 语句 |
| 视图模型 | 有 `ViewModelSlots` 时写一个 `viewmodels { … }` 块，按类与名字列出 |
| 动画 | 资产中的动画按名字列成 `timeline Name external`；动画本体留在资产里，继续由 Sequencer 编辑 |
| 节点 id | 用编译器给控件的变量名，写回前先把控件按该名字重命名，以便编译时按名字把动画等带过去 |

事件图、函数和变量本身不复制进 `.dui`，它们仍在蓝图里；`class` 行指向这个蓝图，编译时把文本构建成同一棵类树。绑定、路由的写法与语义见[事件路由、绑定与 ViewModel](bindings.md)。

<a id="backup-and-rollback"></a>

## 备份与回退

真正改动前会先把原蓝图复制一份备份资产，默认名是 `<AssetName>_PreDui`，放在同一目录（若该名字已被占用，会取唯一的资产名，以报告里的 `backup:` 路径为准）。

发生顺序是：预检 → 检查错误与残留 → 生成备份资产 → 创建目标目录、写 `.dui`（不覆盖已有文件）→ 按节点 id 重命名控件 → 必要时改父类并重编译 → 把类指向 `.dui` 并编译 → 把重建出的树与转换前的树对比，报告 `differs after compiling`。任何一步失败都会在报告里说明。

- 转换**不能被撤销**（不在事务里）；备份是回退手段。确认转换结果无误后，自行删除 `_PreDui` 备份。
- 备份是在任何修改之前做的；如果生成备份失败，转换会停止，不会继续写文件。
- 目标文件已存在时在预检就拒绝，所以不会覆盖你已有的 `.dui`。
- 命令行为你保存转换后的蓝图与备份；编辑器里转换后请自行保存资产。

<a id="lossy-boundaries"></a>

## 有损边界与确认

`.dui` 是文本，有些资产状态没有对应的行或字面量。预检把这些东西逐条收集为**残留（residue）**，转换在默认情况下遇到残留就拒绝；编辑器里由你在逐个蓝图弹出的确认窗中决定，命令行必须显式给 `-AllowLoss`。被丢弃的内容不可恢复（除备份回退）。

预检报告里 `not in the file:` 的典型来源：

- **写不出的值**。值为非有限浮点数，或对象引用带子对象路径、指向另一个文件层级内部的对象等，`.dui` 没有字面量拼法。
- **找不到对应行的节点或绑定**。某个属性、行为或节点在生成的文本里没有可写入的行；某个绑定或路由无法被放到文件里的相应语句上。
- **写在资产上的 `each` 绑定**。报告会写 `an 'each' binding authored on the asset: write it as an 'each' block by hand`；这类绑定不会自动变成 `each` 块，需要转换后手工改写。
- **视图模型类缺失**。声明的视图模型槽没有类可写时逐条报告。
- **转换前后树的差异**。预检会从生成的文本重建一棵树并与原树比较，形状、值或不可写属性的不同都会进入残留清单；如果生成的文本根本建不出树，则是错误而不是残留。

另一类是**错误**，意味着这个蓝图根本无法转换：没有层级、已经由 `.dui` 描述、父类不被允许、目标文件已存在、层级无法复制、生成的文本无法构建等。错误不会被 `-AllowLoss` 放行。

转换后编译时还会做一次“重建树与转换前树”的对比，不一致的项以 `differs after compiling:` 写进报告（例如形状不同、某个属性文件里写的是另一个值、某值在 `.dui` 里没有拼法）。这些不阻断转换，但说明转换没有完整保留原树，应逐条检查或回退备份。

处理建议：能在转换前修的先修（让 C++ 基类继承 `UDreamTextUserWidget`、补齐视图模型类、去掉无法拼写的引用、把 `each` 绑定按语言改写成 `each` 块）；确实要接受损失时再确认或加 `-AllowLoss`。写回本身的拒绝规则（DUI7003、DUI7004）与可写范围见[设计器与文本双向编辑](designer.md)。

<a id="after-conversion"></a>

## 转换之后

转换成功的类从此以 `.dui` 为层级唯一来源：

- 类默认值里的 `SourceFile` 指向新文件，层级从文件构建；工具栏的 **Convert to Text** 不再显示。
- 设计器变成文件的图形前端：属性、结构、绑定、路由的编辑写回文件；文件装不下的编辑会在动手前被拒绝。见[设计器与文本双向编辑](designer.md)。
- 在外部编辑器保存 `.dui` 会重新编译已加载的类；批量重建可用 **Tools ▸ Rebuild DUI** 或 `DreamUICompileWidgets`。
- 资产里的动画现在以 `timeline Name external` 列在文件里，动画本体仍由资产与 Sequencer 持有；这与手工写出的文件自有 timeline 不同。

验证一次转换：

1. 查看报告：`cannot convert:` 与 `not in the file:` 为空，或你已确认接受了损失；`differs after compiling:` 为空。
2. 打开蓝图，确认层级与转换前一致（节点名就是编译器变量名，不是原来的显示名）；编译无错误。
3. 触发一遍事件路由与绑定，确认处理函数与变量仍然连着；如需动画，用 `PlayAnimation` 或 Sequencer 验证 `timeline ... external` 项仍在。
4. 检查目标 `.dui` 能被语言编译器接受，并按[用 .dui 文本编写界面](dui.md)的入口继续编辑；把 `.dui` 与蓝图资产一起提交版本控制。
5. 确认无误后删除 `_PreDui` 备份；若发现不可接受的问题，用备份恢复资产并删除生成的 `.dui`。

<a id="troubleshooting"></a>

## 常见问题

| 现象 | 原因与处理 |
| --- | --- |
| 命令行报 `not a DreamUI Widget Blueprint, or it did not load` | 传入了 UMG 的 `UWidgetBlueprint`、路径写错或资产加载失败；本命令只处理 `UDreamWidgetBlueprint`。UMG 互操作见[在 DreamGUI 中嵌入 UMG](../features/umg-interop.md) |
| 报 `it is authored in '…' already` | 该蓝图已经有 `.dui` 源文件；不需要再转换，直接编辑源文件或换源文件 |
| 报父类既不是 `UDreamUserWidget` 也不是 `UDreamTextUserWidget` | 让该 C++ 基类改为继承 `UDreamTextUserWidget` 后重试；纯 `UDreamUserWidget` 会被自动改父类 |
| 报 `'…' exists already, and a conversion never writes over a file` | 默认目标路径上已有文件；移动或改名既有文件，或检查 `SourceDirectory` 是否指向了你预期的位置 |
| 残留里出现 `each` 绑定 | 转换器不会自动生成 `each` 块；先接受损失，再按[用 .dui 文本编写界面](dui.md)手写 `each` 块，或转换前先调整原蓝图 |
| `-Path` 什么都没找到并返回 1 | 路径下没有 `UDreamWidgetBlueprint`，或者写成了别的资产类型；先用 `-DryRun` 确认报告 |
| commandlet 已经转了几个却仍返回 1 | 只要有蓝图被跳过或失败就返回 1；看末尾汇总和每个蓝图的 `cannot convert` / `not in the file` |
| 转换后报告 `differs after compiling` | 有值或结构没有完整保留；对照报告逐条检查，必要时用 `_PreDui` 备份回退 |
| 报 `converted, but the packages could not be saved` | 资产包只读或被占用；解决保存问题后重跑（目标文件可能已存在，先确认状态） |
| 报 `the class could not be pointed at the file; set it with Set Source File...` | 写文件成功但设置 `SourceFile` 失败；在蓝图设计器里手动执行 Set Source File... 指向生成的 `.dui` 并编译 |
