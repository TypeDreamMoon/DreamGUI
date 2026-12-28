---
title: "诊断、日志与排错入口"
description: "把 DUI1xxx–DUI8xxx 诊断按阶段读懂，知道诊断输出在哪里查看、日志类别与关键调试命令是什么，并快速定位缺字、绑定不更新、菜单点击、属性 tween 等常见故障。"
---

排错从诊断码开始。DreamGUI 针对每个 `.dui` 给出的消息都带一个稳定的 `DUInnnn` 编码：一种原因对应一个编码，编码永不重编号或复用，措辞可以改进而编码不变，测试断言的是编码而不是措辞。完整的逐码含义、触发条件和修法在[诊断](../diagnostics/index.md)；本页给阶段分段、查看位置、主要编码、日志类别、关键命令与常见故障的入口。

<a id="the-eight-families"></a>

## 八个诊断家族

输出形式是 `File.dui(line,col): error DUI3001: …`：先文件名、从 1 开始的行与列、严重级别、编码，以及一句指出问题文本的说明；没有位置时退化为 `severity DUIxxxx: …`。第一位数字表示拒绝发生的阶段：

| 家族 | 阶段 | 含义 | 编码数 |
| --- | --- | --- | --- |
| `DUI1xxx` | 词法分析器 | 不能作为任何 token 开头的字符 | 7 |
| `DUI2xxx` | 解析器 | 无法组成语法的标记 | 25 |
| `DUI3xxx` | 含义 | 语法正确，但树不成立：重复 id、未知类型等 | 25 |
| `DUI4xxx` | 值 | 值与写入的属性不匹配 | 9 |
| `DUI5xxx` | 构建树 | 反射拒绝写入，或目标对象不存在 | 27 |
| `DUI6xxx` | 编译进蓝图 | `.dui` 无法附加到其蓝图 | 25 |
| `DUI7xxx` | 写回 | 设计器无法把编辑写进文本 | 5 |
| `DUI8xxx` | 布局 | 编译通过的屏幕在某个视口尺寸下布局后显示问题；只由 DreamMCP 的 `layout` 与 `preview` 报告，永不使编译失败 | 10 |

大多数编码是错误，错误会使编译失败；**解析失败保留 Blueprint 上一次的层级，不会清空**。少数是警告。文档概述列了六个警告：`DUI3008`、`DUI3013`、`DUI3023`、`DUI3025`、`DUI5007`、`DUI6003`；同一组文档的逐码表还把 `DUI5027`（视觉状态与时间轴重叠）、`DUI6024`（译文放不下）、`DUI6025`（译文含缺字）标为警告。这里以逐码表与源码枚举为准，概述清单是漏列。`DUI8xxx` 只有警告与信息，配置了 DreamLoc 时 `DUI6024`/`DUI6025` 才会出现。

<a id="where-to-read-diagnostics"></a>

## 诊断在哪里查看

- **蓝图编译结果与 MessageLog**：编译时，整次读取收集到的诊断先写进 Blueprint 的编译结果，并投递到诊断信箱；MessageLog 行本身带有可双击跳转的 `file(line,col)`。
- **诊断信箱与 `Intermediate/DreamSource/ui.db`**：诊断信箱就是该 SQLite 数据库的 `diagnostics` 表，每个编译过的 `.dui` 一行，每次编译后整体重写；干净编译写空数组，以清除外部编辑器（如 VS Code）的波浪线。VS Code 的 Problems 面板和 DreamMCP 的 `diagnostics` 动作读同一张表。VS Code 的符号补全读同一数据库的 `symbols` 表；旧插件布局则会回退到 `DUI/.dui-symbols.json`、`DUI/.dui-diagnostics.json` 与 `Saved/DreamGUI/Bridge/`。
- **VS Code 扩展**：单个文件能自行确定的问题（词法、括号、重复名称等）在你输入时检查；其余问题在 Unreal 编辑器编译后经 `ui.db` 的 `diagnostics` 表进入 Problems 面板。扩展报告相同的编码与措辞、链接到[诊断](../diagnostics/index.md)，编译器始终是权威。没有符号时状态栏会明确说明，而不是静默降级。
- **DreamMCP**：`check` 报告 DUI1xxx–5xxx（只解析和建树，不写入）；`compile` 才会报 DUI6xxx；`diagnostics` 读取上次 `check`/`compile` 的结果；`layout` 与 `preview` 报告 DUI8xxx。路径与限制见 [DreamMCP、脚本与 VS Code 工作流](../tools/mcp-scripting.md)。
- **命令行 `.skill/dui.ps1`**：`check` / `compile` / `layout` 打印同样的诊断，末行是 `RESULT=OK` 或 `RESULT=FAILED`，退出码 `0`（没有错误）、`1`（有错误）、`2`（被拒或无法执行）。
- **设计器**：结构或属性改动在动手之前就可能被拒绝（`DUI7002`、`DUI7003`、`DUI7004`）；视口工具栏的 **Layout Debug** 显示选中控件的测量、排列、槽位与裁剪诊断。设计器与工具入口见[使用编辑器调试工具](../tools/editor-debugging.md)。

<a id="major-codes"></a>

## 主要错误码速查

逐码表和完整修法在[诊断](../diagnostics/index.md)，这里列最常见的编码与要点：

| 编码 | 名称 | 要点 |
| --- | --- | --- |
| `DUI1001` | `UnexpectedCharacter` | 字符不能作为任何 token 的开头 |
| `DUI1002` | `UnterminatedString` | 到达行尾仍未闭合的字符串 |
| `DUI1003` | `UnterminatedComment` | `/*` 没有对应的 `*/` |
| `DUI1004` | `MalformedNumber` | 两个小数点、末尾的点、粘着单位（如 `24px`） |
| `DUI1005` | `MalformedHexColor` | 颜色位数不是 3、4、6 或 8 |
| `DUI1006` / `DUI1007` | `IdentifierTooLong` / `AssetPathTooLong` | 超出 `FName` 能容纳的长度 |
| `DUI2001` | `UnexpectedToken` | 语法期望其他内容处出现该标记；消息会同时指出两者 |
| `DUI2002` / `DUI2003` | `UnclosedBlock` / `UnclosedTuple` | `{` 或 `(` 未闭合 |
| `DUI2004` / `DUI2005` | `MissingNodeId` / `MissingPropertyValue` | 节点既无 id 又无块，或属性没有值 |
| `DUI2006` | `MalformedRoot` | 编译进类的文件没有根节点或有多个根（空 `.dui` 走这里，不是 `DUI6002`） |
| `DUI2007` / `DUI2016` / `DUI2017` | `MalformedClassDeclaration` / `MalformedPropsBlock` / `MalformedEventsBlock` | `class`、`props`、`events` 块写法错误 |
| `DUI2012` | `ImportFailed` | `use` 的文件不存在、读不了、解析失败或存在循环 |
| `DUI2018` / `DUI2024` | `MalformedConditional` / `MalformedTag` | `if`/`else` 结构错误；`@tag` 行无法解析或位置不对 |
| `DUI2020` / `DUI2021` | `MalformedRows` / `MalformedViewModelsBlock` | `rows` 表或 `viewmodels` 行写法错误 |
| `DUI2025` | `MalformedVisualState` | `states` 声明、过渡或事件触发器不完整 |
| `DUI3001` / `DUI3002` | `DuplicateNodeId` / `InvalidNodeId` | 节点 id 重复；id 不是标识符、以数字开头或是关键字 |
| `DUI3003` | `UnknownNodeType` | 不是标签、容器、别名、已注册控件或类路径 |
| `DUI3004` / `DUI3005` | `UnknownStyle` / `DuplicateStyle` | 文件内看不到的样式；同名样式 |
| `DUI3006` | `UnknownBehaviourClass` | 指向控件无法携带之物的 `+ Name` |
| `DUI3008` / `DUI3013` | `ShadowedLoopVariable` / `RenameGraphReferenceAmbiguous` | 警告：循环变量遮蔽；旧 id 同时是另一个成员的名字 |
| `DUI3018` | `AliasShadowsBuiltIn` | `use … as` 的名字与标签或容器同名 |
| `DUI3023` / `DUI3025` | `DuplicateRowKey` / `StyleAlreadyApplied` | 警告：`rows` 首值生成同一 id；同一样式在同一子句里重复应用 |
| `DUI4001` | `UnknownProperty` | 属性不存在；`@slot Size <- …` 也落在这里，因为 `Size` 是简写，不能绑定 |
| `DUI4003` | `ValueTypeMismatch` | 值的形状不能成为该属性类型 |
| `DUI4005` | `UnknownEnumValue` | 属性的枚举没有该词 |
| `DUI4006` | `PropertyNotWritable` | transient、已弃用、对象图成员、委托等不能从文本写 |
| `DUI4007` / `DUI4008` | `UnknownResource` / `ResourceTypeMismatch` | `@Name` 没有对应资源；值或用法与声明的资源类型不符 |
| `DUI4009` | `ContainerTypeMismatch` | 列表/Map 写错属性或形状 |
| `DUI5001` | `AssetNotFound` | 加载不出来的资产或类路径 |
| `DUI5002` / `DUI5003` | `NoVisualForProperty` / `NoPanelSlotForProperty` | 节点类型没有该视觉对象；父节点不布局面板却写了 slot 行 |
| `DUI5004` / `DUI5005` | `BindingFunctionNotFound` / `BindingTargetHasNoSetter` | 类里没有该绑定函数（或绑定函数带参数）；被绑定属性没有 setter |
| `DUI5006` | `NotAUserWidgetClass` | 节点类型不是具体的 DreamUI 用户控件 |
| `DUI5008` | `BindingTargetNotSupported` | 绑定落在 slot、布局容器或结构体字段等无法命名的东西上 |
| `DUI5010` / `DUI5012` / `DUI5014` | `EventNotFound` / `EachMisplaced` / `LoopBodyBindingUnsupported` | 事件不是目标上的事件；`each` 位置或模板错误；循环体里有表达式或 `<->` |
| `DUI5018` / `DUI5019` / `DUI5020` | `ComponentAliasUnresolved` / `SlotFillOutsideComponent` / `UnknownSlotToFill` | 组件别名解析不到；槽位填充不在组件实例下；填充未声明的 slot |
| `DUI5022` | `SecondLayoutContainer` | 一个节点上有第二个布局容器 |
| `DUI5023` / `DUI5024` | `MemberPathNotFound` / `MemberPathThroughNonObject` | 成员路径某段不存在或 Blueprint 不可见；路径越过了非对象 |
| `DUI5025` / `DUI5026` / `DUI5027` | `RouteOperatorMismatch` / `InvalidVisualState` / `VisualStateTimelineOverlap` | 单播用 `+=` 或多播用 `=`；状态组无效或两个写入者声明同一属性；警告：时间轴与视觉状态可能写同一属性 |
| `DUI6001` | `SourceFileUnreadable` | Source File 指向的文件不存在或读不出来；消息给出作者写法、解析路径和搜索过的源根 |
| `DUI6002` | `EmptyTree` | 文件解析完成却没产生树，且没有其他错误说明原因 |
| `DUI6003` | `ClassPathMismatch` | 警告：`class` 行指向另一个蓝图，不影响编译成功 |
| `DUI6004` / `DUI6005` | `EventHandlerNotFound` / `EventHandlerSignatureMismatch` | 路由的处理函数不存在；参数与事件签名不符 |
| `DUI6006` / `DUI6007` | `EachSourceNotFound` / `EachSourceNotObjectArray` | 循环来源找不到；来源不是对象数组 |
| `DUI6008` / `DUI6009` / `DUI6013` | `PropTypeUnknown` / `PropNameTaken` / `PropDefaultInvalid` | `props` 类型无对应引脚；名字被占用或与控件 id 相同；默认值类型不符 |
| `DUI6010` / `DUI6011` / `DUI6012` | `EmitUnknownEvent` / `EmitArgumentMismatch` / `EmitRouteUnsupported` | `emit` 未声明的事件、实参不匹配、不能生成处理函数（如循环体内） |
| `DUI6014` | `EventNameTaken` | `events` 名字被类的另一个成员占用 |
| `DUI6015` / `DUI6016` / `DUI6017` | `ViewModelClassUnknown` / `ViewModelNameTaken` / `ViewModelSourceInvalid` | 视图模型类找不到或有歧义；名字被占用；对抽象类 `= new` |
| `DUI6018` / `DUI6019` / `DUI6020` | `RouteMemberFunctionNotFound` / `RouteArgumentMismatch` / `TwoWayTargetReadOnly` | 成员函数不存在或 Blueprint 不可调用；实参不符；`<->` 目标写不回 |
| `DUI6021` / `DUI6022` | `LoopItemMemberNotFound` / `LoopItemRouteMismatch` | 循环项元素类没有该成员；`Item.Func` 不存在或参数不符 |
| `DUI6023` | `SourceFileWritePending` | 文档有尚未落盘的写回，因此拒绝编译较旧的文件；保留当前层级与编辑 |
| `DUI6024` / `DUI6025` | `TranslationDoesNotFit` / `TranslationGlyphsMissing` | 警告（配置 DreamLoc 时）：译文被截断或排出框；译文含字体所有字面都没有的字符 |
| `DUI7001` | `PatchTargetNotFound` | 设计器的一次编辑在文件里找不到落脚处 |
| `DUI7002` | `SourceFileChangedUnderEdit` | 文件在一次待写入的编辑底下被改动，因此什么都没写入 |
| `DUI7003` | `PatchValueNotRepresentable` | 语言写不出来的值（如非有限浮点数） |
| `DUI7004` | `PatchSyntaxNotWritable` | 没有行可写的编辑：由 `if` 决定的可见性、循环行、无法容纳的 `Tags` 改动等 |
| `DUI7005` | `PatchStyleComponentNotWritable` | 对样式 `+` 行给节点的值做编辑；设计器会改为在节点上写覆盖行 |
| `DUI8001`–`DUI8010` | 布局诊断 | 越界（8001）、文本溢出（8002）、太小（8003）、可按下控件重叠（8004）、近乎对齐（8005）、在其他尺寸下出问题（8006）、低对比度（8007）、超出框架（8008）、覆盖文本（8009）、分布失衡（8010）。全部是警告/信息，详情与阈值见[诊断](../diagnostics/index.md) |

上面是排错时最常遇到的编码；其余编码（例如 `DUI2019`、`DUI2022`、`DUI4002`、`DUI5015` 等）按家族列在[诊断](../diagnostics/index.md)里，每条都有含义、触发条件与修法。

<a id="log-categories"></a>

## 日志类别

| 类别 | 谁写 |
| --- | --- |
| `DreamGUI` | 核心以及输入、控件、扩展、示例模块；核心运行日志的类别名就是 `DreamGUI`，不是 `LogDreamUI` |
| `LogDreamGUIRenderer` | 渲染器，包括 PSO 预缓存（首次绘制到某种格式/采样数的目标时打印 `Precaching N DreamGUI graphics pipelines…`） |
| `DreamTween` | Tween |
| `DreamGUIEditor` | 设计器与资产工具（文本编译、写回、桥） |
| `DreamGUIK2Nodes` | Blueprint 节点 |
| `LogDreamGUIReferenceDocs` | 参考文档 Commandlet |
| `LogDreamGUIMCP` | DreamMCP 端点；启动失败会在该类记 Error |
| `LogDreamPsdCommandlet` | `DreamPsdImport` 命令行 |

用引擎自己的方式调详细程度：命令行 `-LogCmds="DreamGUI Verbose"`，或控制台 `Log DreamGUI Verbose`。Headless DreamMCP 宿主在 `-DreamMCPStartupTimeout` 秒（默认 600）内没有开始应答时，watchdog 会记错误并以退出码 `3` 退出。

<a id="commands-and-cvars"></a>

## 命令与 CVar 速查

完整工具说明在[使用编辑器调试工具](../tools/editor-debugging.md)，这里只列排错时最常用的。默认值就是出厂行为。

| 命令或变量 | 默认 | 作用 |
| --- | --- | --- |
| `DreamUI.Stats` | — | 打印自上次调用以来各阶段（`ManagerTick`、`CanvasUpdate`、`Batching`、`DrawCallSubmit`、`RenderRecord`）的每帧毫秒数、计数与批处理/文字计数器，然后重新开始计数 |
| `DreamUI.Capture [Directory]` | 目录 `Saved/DreamUI/Captures` 下带时间戳的新目录 | 把当前世界的 UI 写成 PNG：视口一张，每个渲染到渲染目标的根画布各一张 |
| `DreamGUI.Memory` / `Json` / `File=<path>` | — | 每个字体的字形图集（切片、GPU/CPU 字节、格子、字形）、精灵图集页和画布网格分段；`Json` 输出 JSON，`File=` 写到相对 `Saved` 的路径 |
| `DreamGUI.Profile Start [frames] [threshold]` | 120 帧、阈值 0 | 录制帧历史；`Freeze`/`Status`/`Pause`/`Resume`/`Stop`/`Export` 控制会话 |
| `DreamUI.Binding.Dump` | — | 列出每个带属性绑定的 user widget：订阅/每帧/常量/旧格式各多少，以及每个轮询绑定因哪个成员留在轮询上 |
| `DreamUI.Binding.ForcePoll` | `0` | 设为 `1` 后初始化的 widget，所有按依赖订阅的绑定改回每帧读；用来区分“没人宣布变化”和“它从没变” |
| `DreamGUI.Inspect <UserIndex> <PointerID>` | 两个参数 0 | 检查该用户、该指针最后处理的命中；`DreamGUI.Inspect.Hotkey` 与 `DreamGUI.Inspect.Pointer` 默认都是 `0`（关闭、鼠标）；只在非 Shipping 构建中存在 |
| `DreamGUI.Scroll.SkipUnseenLines` | `1` | 固定尺寸长跳时只绑定目标项；设 `0` 保留逐行回调；循环视图仍逐行访问 |
| `DreamGUI.Scroll.SnapToDevicePixels` | `0` | 2D 画布的滚动视图按整设备像素移动内容 |
| `DreamGUI.Text.IncrementalLayout` / `IncrementalParse` / `IncrementalMeasure` / `InPlaceDisplayList` | `1` / `1` / `1` / `1` | 文本增量布局、局部重读、局部整形测量、原地改写显示列表 |
| `DreamGUI.Text.VerifyIncremental` | `0`（仅非 Shipping 编译） | 每次基于保留状态的布局再从头布一次并比较，第一处差异写日志并采用新结果 |
| `DreamGUI.Text.ShapeCache` / `ShapeCacheKB` | `1` / `4096` | 复用整形过的词；预算约 15000 个词，改后清空缓存；`DreamGUI.Text.ShapeCacheFlush` 手动清空 |
| `DreamGUI.Text.SmallTextCoverage` / `SmallTextMaxPixelSize` / `SmallTextOnMove` | `-1` / `0` / `0` | 小字是否从 hinted coverage 字形画（-1 跟随项目设置）；覆盖小字像素上限；小字移出像素网格时的重绘策略 |
| `dreamgui.PSOPrecache` | `1` | DreamGUI 把自己的图形管线交给引擎 PSO 预缓存；`0` 关闭，`2` 额外记录为每个目标预缓存的管线；`r.PSOPrecaching` 为 0 时引擎不预缓存任何内容 |
| `r.DreamUI.VerifyPartialPrepare` / `r.DreamUI.VerifyKeptPointers` | `0` / `0` | 增量准备对比全量准备、保留对象再次查找；不一致时 ensure。测试宿主会把它们打开，基准测试会关闭 |
| `dreamgui.LayoutTrace` / `dreamgui.ScrollBoxTrace` / `dreamgui.DumpMaterialDraws` | `0` / `0` / `0` | 打开后往日志写面板排列矩形、滚动框拖动增量与 tick、屏幕空间材质绘制走的分支（直到设回 0） |
| `DreamUI.ExportSymbols` | — | 重写 `Intermediate/DreamSource/ui.db` 的符号表；项目有源文件夹时编辑器启动也会写 |
| `DUI8xxx` 布局诊断 | — | 在 DreamMCP 的 `layout`/`preview` 里给出；`@tag Bleed` 可豁免 DUI8008/DUI8009 |

在 Unreal Insights 里，阶段作用域以 `DreamUI_` 开头；细粒度的逐画布/逐控件作用域在 `DreamUIDetail` 通道，默认关闭，用 `-trace=default,DreamUIDetail` 或 `Trace.Enable DreamUIDetail` 打开。`stat DreamGUI` 是插件的 stat 组。

<a id="common-faults"></a>

## 常见故障与排错入口

| 现象 | 先查什么 | 去哪里 |
| --- | --- | --- |
| 中文、日文或韩文显示方框或空白；缺字日志出现 `has no glyph for U+4E2D` | 字体没有该字形，DreamGUI 每个字体只警告一次并给码点；默认字体有 `DefaultFont_DistanceField_CJK`（DroidSansFallback）覆盖中日韩；自备字体需在 `Fallbacks` 中提供回退，或另跑 `DreamGlyphBake`；打包时 ICU 预设必须带 CJK 词典 | [文本排版、字体与富文本](../features/text.md)、[字形包、字体排查与打包](../features/glyph-packs.md)、[打包、平台与已知限制](platforms.md) |
| 属性改了但绑定的控件不更新（1.1.0） | 重编译后，只读 FieldNotify 的绑定改为订阅字段变化；C++ setter 必须用 `DREAM_VM_SET` 或 `BroadcastFieldValueChanged` 广播；用 `DreamUI.Binding.Dump` 看每个绑定是订阅还是每帧轮询；用 `DreamUI.Binding.ForcePoll 1` 把轮询放回来区分“没人宣布变化”和“从未变化”；无 setter 的绑定目标会报 `DUI5005`，`<->` 写不回会报 `DUI6020` | [事件路由、绑定与 ViewModel](../authoring/bindings.md) |
| 点菜单/下拉框外部关闭时，下方按钮也被按到（1.1.0） | 新默认 `bMenusConsumeOutsideClick = false`：外部点击关闭菜单后把那次 press 透传给下方控件，按钮会被按下、输入框开始编辑；在 Project Settings ▸ Plugins ▸ DreamGUI 里设 `true` 可恢复“只关闭并吞掉”；单个下拉框还受 `bUseInteractionBlock` 控制；菜单自身触发的那次点击不会重新打开 | [输入、焦点导航、拖放与弹层](../features/input.md) |
| 同一属性的 tween 互相打断、闪烁或结束得不对（1.1.0） | 默认 `bReplacesEarlierTweens = true`：同目标、属性位有交集的新 tween 会停掉更早的 tween（被停掉的走 `OnKill`，不走 `OnComplete`）；要共存调用 `SetReplacesEarlierTweens(false)`（仍需先用属性动词或 `SetExclusive` 设过属性位）；`UDreamTweenerSequence` 内的子 tween 不参与替换。数值上的突变也可能是被替换的 `bAutoKill` tween 被 `Kill(false)`，或 `SetAutoKill(false)` 的 tween 被暂停保留 | [动画：Tween、Timeline、Motion、视觉状态](../features/animation.md) |
| 面板里的控件不会被 `AnchoredPositionTo` 挪走，或动画后位置弹回 | 面板会把位置写回布局。动画应改渲染变换：`RenderOffsetTo`、`RenderScaleTo`、`RenderRotationTo`、`RenderPoseTo` | [动画：Tween、Timeline、Motion、视觉状态](../features/animation.md) |
| 文本标签收不到悬停或点击（1.1.0） | 新建 `UDreamText` 默认 `bRaycastTarget = false`；`.dui` 里自己处理按下的标签要显式写 `bRaycastTarget = true`；旧版本保存的文本资产按对象版本仍为 `true`。在 `Widget` 节点上写 `bRaycastTarget` 是错的，它属于视觉对象 | [用 .dui 文本编写界面](../authoring/dui.md)、[输入、焦点导航、拖放与弹层](../features/input.md) |
| 非美式键盘打错字，或 UI-only 模式下完全收不到输入 | 没接 `UDreamGameViewportClient` 时，文本字段退回自带的 `FKey`→字符表，只在 US QWERTY 上正确，首次编辑时警告一次；在 `DefaultEngine.ini` 设置 `GameViewportClientClassName=/Script/DreamGUIInput.DreamGameViewportClient`，或从它派生、在自有 `InputChar` 中调用 `RouteViewportCharacter`；UI-only 下不接它会听不到 UI 输入 | [配置键盘字符输入与输入模式](../start/keyboard-input.md) |
| `.dui` 改了但界面没变，或编译报 `DUI6001`、`DUI6003`、`DUI6023` | 检查 `SourceFile` 与源根；`DUI6001` 表示文件不可读，消息会给出作者写法、解析路径和搜索过的源根；`DUI6003` 只是 `class` 行警告；`DUI6023` 表示写回尚未落盘，先解决写回再编译；解析失败不会清空旧层级。外部保存后变化会先收集 0.75 秒，一次超过 8 个文件不自动编译，用 Rebuild DUI | [管理源目录与旧 DUI 目录](../start/source-directory.md)、[用 .dui 文本编写界面](../authoring/dui.md) |
| 设计器拒绝添加、删除或重命名 | `.dui` 支撑的类以文件为层级唯一真相：`DUI7002` 文件在编辑底下被外部改，`DUI7003` 值无法写成字面量，`DUI7004` 的编辑没有可写的行（`if` 决定的可见性、`for`/`each` 模板、另一文件组件内部、无人写过的行等）；结构编辑在动手前就被拒绝并说明原因 | [设计器与文本双向编辑](../authoring/designer.md) |
| 点击事件或路由不触发 | `DUI6004`（处理函数不存在）、`DUI6005`（参数与事件签名不符）；处理函数只能放在用户控件上，目标控件的缺失事件只会写 MessageLog；旧的 `FDreamUIEventDelegate` 逐实例事件列表是只读遗留，不能在那里新建，请改写成路由 | [事件路由、绑定与 ViewModel](../authoring/bindings.md) |
| 样式或样式变体没生效 | `StyleSource` 默认 `ProjectStyleSheet`；`.dui` 里 `Style.X = v` 只有 `StyleSource = Inline`（或项目样式表覆盖）时才起作用；无样式表或变体名不存在时退回控件自身 `Style`；`StyleVariant` 名拼写错误不会报错，只会回退 | [控件样式与样式表](../authoring/styles.md) |
| 世界空间面板偏离 Actor，或本应朝向屏幕中央却背对中央 | Pivot 和尺寸设在用户控件上，根节点锚定 `(0, 0)`–`(1, 1)` 且不给自身尺寸；正 Yaw 让右边缘更近，所以左侧面板用负 Yaw、右侧用正 Yaw 才朝向中央，后仰的平面用负 Pitch；`layout`/`preview` 会逐面说明朝向哪边 | [空间 UI、世界空间与屏幕标记](../spatial/world-space.md) |
| 模糊在淡出或遮罩容器里变成平灰；自定义材质无视裁剪、渐变；像素化淡出先快后慢 | `GroupOpacity`/`GroupMask` 组会隔离绘制，组内背景效果只能看到该组，把模糊放到组外并用 `StrengthMap` 塑形；自定义材质必须走 `MF_DreamUI_Shade` 才参与裁切、遮罩与渐隐；像素化强度不是块大小 | [渲染、混合、遮罩、渐变与效果](../features/rendering.md) |
| 专用服务器里没有 UI，或只出现一条警告 | 设计如此：专用服务器没有 UI 管理器，控件不布局、不绘制、不 tick、不接收输入；在专用服务器世界注册的控件每个世界只警告一次（点名第一个控件），是警告不是错误。只在本地玩家所在处创建 UI：检查 `Is Local Controller`、用 `AHUD` 或在客户端读复制状态 | [多人游戏与本地 UI](../features/multiplayer.md) |
| 打包后 UI 空白或默认资源丢失 | 缺了 `/DreamGUI` 的 cook 依赖：插件 `Config/Game.ini` 把 `/DreamGUI` 加进 `DirectoriesToAlwaysCook`；`Config/FilterPlugin.ini` 负责把 Game.ini、Docs、DreamSource 等内容打进 BuildPlugin 包；用打包文本冒烟验证 | [打包、平台与已知限制](platforms.md) |
| 打包后换行、文化切换或文本和编辑器不同 | 编辑器始终带全部 ICU 数据，包由 `InternationalizationPreset` 决定（默认 English）；含中文/日文/韩文请用 `EFIGSCJK`，含泰/老挝/高棉/缅甸文用 `All`；English 下无法切到中日文化且丢失断行词典；`PhraseWrap` 只在该预设带 CJK 词典时生效 | [打包、平台与已知限制](platforms.md) |
| 文本每行只显示一个字母、窄盒里被截断，或屏幕在 1280×720 下整体放大 | 水平框沿自身轴测量换行文本时只给单行宽度，请显式设 `WrapTextAt`；垂直框中 `SizeDelta` 宽为 0 的行会按 0 宽测量，给它 `@slot HorizontalAlignment = Fill` 或宽度；围绕 1920×1080 画布的 `ScaleBox` 还需要给画布 `@slot Size = (1920, 1080)` | [布局容器、锚点与枢轴](../authoring/layout.md)、[文本排版、字体与富文本](../features/text.md) |
| 首次打开界面卡顿（手机/Quest） | 第一次绘制到某个目标时才收集并请求 DreamGUI 管线，`dreamgui.PSOPrecache` 默认开（1），`r.PSOPrecaching` 为 0 或该 RHI 不预缓存时不生效；第一帧本身需要的管线来不及完成；用打包的管线缓存覆盖 | [打包、平台与已知限制](platforms.md) |
| 录屏比例不对，或两次录制互相覆盖 | 同时传 `-ForceRes` 和 `-ResX/-ResY`；一次只录一个，两个录制会写同一个共享输出目录 | [使用编辑器调试工具](../tools/editor-debugging.md) |
| 以为可以输入 `DreamUI.Memory`，却没有该命令 | 内存报告命令名为 `DreamGUI.Memory`；`DreamUI.Stats` 和 `DreamUI.Capture` 是另外两条 | [使用编辑器调试工具](../tools/editor-debugging.md) |
| VS Code 里没有补全或诊断 | 项目要有源文件夹（`DreamSource/UI/` 或旧 `DUI/`）；用 Unreal 编辑器打开一次项目，或在编辑器里运行 `DreamUI.ExportSymbols`；符号在 `Intermediate/DreamSource/ui.db`；从编辑器生成的 `DreamUI.code-workspace` 打开以获得跨文件解析；一个项目同时只开一个编辑器 | [DreamMCP、脚本与 VS Code 工作流](../tools/mcp-scripting.md) |
| `layout` 报了一堆 `DUI8xxx` | 这些是布局发现，不是编译错误；读每个发现附带的提示、路径和生成该节点的行；有意越界的装饰写 `@tag Bleed`；用小屏幕/多尺寸的 `sizes` 检查 DUI8006；完整阈值见[诊断](../diagnostics/index.md) | [使用编辑器调试工具](../tools/editor-debugging.md)、[诊断](../diagnostics/index.md) |

<a id="changes-in-1-1-0"></a>

## 1.1.0 的行为变化与排错

升级后先检查下面这些默认行为，它们经常是“以前好好的，现在不对了”的来源：

- **源目录**：默认改为 `DreamSource/UI/`；只有 `DUI/` 的项目仍可读取，两者并存时只读新目录；编辑器符号与诊断移入 `Intermediate/DreamSource/ui.db`，桥接移入 `Intermediate/DreamSource/UI/Bridge/`。步骤见[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)与[管理源目录与旧 DUI 目录](../start/source-directory.md)。
- **绑定**：只读 FieldNotify 变量的绑定在 Blueprint 重编译后改为订阅变化，不再每帧轮询；C++ setter 必须广播，否则依赖旧轮询的代码会表现为“不更新”。排查用 `DreamUI.Binding.Dump` 与 `DreamUI.Binding.ForcePoll 1`。
- **菜单与下拉框**：外部点击默认穿透到下方控件；恢复旧行为用 `bMenusConsumeOutsideClick = true`，单个 dropdown 用 `bUseInteractionBlock`。
- **Tween**：同一属性上的新补间默认替换旧补间；要并存调用 `SetReplacesEarlierTweens(false)`；序列内的补间仍保留自身时序。
- **文本**：新建文本默认 `bRaycastTarget = false`；需要自己接收按下的 `.dui` 标签显式设 `true`。另外，可见文本首次绘制即显示字形，后台再精修（`bImmediateGlyphPreview` 默认开）；Android 的 `AndroidAsyncGlyphSyncBudgetPerFrame` 默认 `0`，桌面 `AsyncGlyphSyncBudgetPerFrame` 默认 `24`。
- **滚动**：固定尺寸列表的大跳默认跳过不可见行（`DreamGUI.Scroll.SkipUnseenLines` 默认 1）；如果需要逐行赋值回调，设 `0`；循环视图仍逐行访问。
- **列表与触摸**：多选 list/tile/tree 中鼠标普通点击单选、Ctrl/Cmd 切换、Shift 连续选择；手指在 Multi 下只加选、没有 Ctrl/Shift 语义；手指拖动默认滚动列表，要拖行需 `FingerDrag = PickUpRow`；触摸不触发 tooltip；禁用控件上的按下会传给父级。
- **视觉状态**：文件自有 `timeline` 与视觉状态可以写同一属性时只报警告 `DUI5027`，播放时请分开或换目标；在 `if` 分支内的 `Visibility`/`Shown` 编辑仍被拒绝（`DUI7004`）。
- **脚本与资产**：`Create Dream Widget Of Class` 不再出现在 Blueprint 菜单与 Python（旧图仍可编译；脚本改用 `add_widget_of_class_to_viewport` 或自建 C++ 函数）；palette 分类名改为读 `DreamUIPaletteCategory`。

完整发行说明见[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)与[更新日志](../changelog/index.md)。

<a id="where-to-start"></a>

## 从哪里开始排

1. **把现象落成证据**：记下 DUI 码与行号（`/docs/diagnostics`）、日志类别与级别；运行时问题先用 `DreamUI.Stats`、`DreamGUI.Memory`、Profiler 或 Runtime Inspector 定位。
2. **编译/写回问题**：先修第一个错误，再重跑 `check` 与 `layout`；解析失败时旧层级仍在，别把“没变化”误认为“没报错”。
3. **运行时问题**：按上表检查输入、绑定、tween、文本命中与样式来源；打开 Profiler 录一帧，用 Runtime Inspector 追一次点击。
4. **平台与打包问题**：进入[打包、平台与已知限制](platforms.md)，核对允许列表、cook 契约、字体/ICU 与发布闸门。
5. **提交问题**：附上确切的 DUI 码、`.dui` 片段、`layout` 输出（如适用）和复现步骤；使用 AI 代理写出的问题请附上工具与模型。贡献方式见[贡献](../contributing/index.md)，类与函数签名查 [API 参考](../Reference/index.md)。代理接入与自动检查分别见 [DreamMCP、脚本与 VS Code 工作流](../tools/mcp-scripting.md) 和[运行自动化测试与提交前检查](../tools/automation-tests.md)。
