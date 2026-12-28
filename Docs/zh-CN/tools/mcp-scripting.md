---
title: "DreamMCP、脚本与 VS Code 工作流"
description: "接入 DreamMCP 端点，使用 C++ 与 Blueprint 入口、命令行 Commandlet、编辑器 Python、VS Code 扩展和 AI 代理资源，把 .dui 的检查、编译、布局与自动化串起来。"
---

DreamGUI 的工程化入口围绕同一个 `.dui` 源文件展开：DreamMCP 端点让外部代理检查、编译、布局和预览界面；Commandlet 让构建脚本在没有编辑器窗口时编译、转换、生成参考文档、烘焙字形包和导入设计稿；Python 与 VS Code 扩展负责批量建资产和日常编辑；AI 代理则使用插件随包的技能、参考文档和符号表。

本页中的 DreamMCP 服务器、DreamGUI Gallery 和 VS Code 扩展是独立项目，下面关于它们的安装与界面说明只按官方文档转述，不代替对这些外部项目的验证。插件这一侧写出的端点、文件与命令都有明确来源。

<a id="the-dreammcp-endpoint"></a>

## DreamMCP 端点

DreamMCP 是 `DreamGUIEditor` 模块里的编辑器服务：它把 `check`、`compile`、`diagnostics`、`lookup`、`layout`、`preview`、`info` 等动作暴露在 `http://127.0.0.1:<port>/dream/gui` 上，由 DreamMCP 服务器包装成代理可调用的 `dream_gui` 工具。端点不添加自己的编译器，每个动作都转发给插件已有的解析器、树构建器、蓝图编译器、诊断信箱、符号导出与设计器实例化方式；它额外提供统一的应答结构，以及写作 `.dui` 时看不到的两样东西：布局后的文字描述和一张图片。

| 项目 | 值 |
| --- | --- |
| 协议 | DreamMCP 协议 `1` |
| 清单 | `<Plugin>/Resources/DreamMCP.json`，包含动作、JSON Schema 参数、路由与宿主 commandlet |
| 参考文档 | `.skill/reference/` 下的 `dui.md`、`example.md`、`presets.md`、`blocks.md`、`screens.md`、`pitfalls.md`、`controls.md`、`diagnostics.md`，随插件打包，由服务器的 `reference` 提供 |
| 路由 | `http://127.0.0.1:<port>/dream/gui`，工具名 `dream_gui` |
| 绑定地址 | 仅 `127.0.0.1`，启动时验证 |

<a id="port-binding-and-auth"></a>

### 端口、绑定与鉴权

- **端口**：默认 `47800`，可用 `-DreamMCPPort=<n>` 覆盖。端口无法绑定时依次尝试后面的端口，最多尝试 16 个；全部失败会在 `LogDreamGUIMCP` 记错误，报 `no port ... could be bound on 127.0.0.1`。同一进程里的其他 Dream 插件共享这个端口，各自在自己的路由下提供端点。
- **令牌**：每个请求都要带 `X-Dream-Token`。令牌优先取环境变量 `DREAM_MCP_TOKEN`，其次 `-DreamMCPToken=<t>`，都没有时随机生成。缺失或错误的令牌返回 `401 bad-token`，提示从 `Saved/DreamMCP/gui.json` 重新读取 token。
- **Origin**：带 `Origin` 头的请求在鉴权**之前**就返回 `403 origin-not-allowed`，即拒绝浏览器发起调用。
- **发现文件**：端点响应一次 hello 后写入 `<Project>/Saved/DreamMCP/gui.json`（自己的 hello 或服务器发来的第一个 hello）；停止时若该文件仍指向本进程则删除。
- **开关**：`-NoDreamMCP` 关闭；在用户的编辑器里还可通过 **Project Settings ▸ Plugins ▸ Dream GUI ▸ Editor ▸ Enable DreamMCP Endpoint** 关闭（默认开启，启动时读取）。
- **产物**：用户在编辑器里编译时，控件蓝图留在内存中供你保存，和保存 `.dui` 一样；宿主里编译则会保存它们。`preview` 的图片写到 `<Project>/Saved/DreamMCP/artifacts/<job>.png`。

<a id="which-process-answers"></a>

### 谁在应答调用

| 进程 | 端点 | `mode` | 绘制 |
| --- | --- | --- | --- |
| 用户的编辑器 | 有，引擎初始化之后 | `editor` | 是 |
| 渲染宿主：带 `-DreamMCPHost -RenderOffscreen` 的编辑器（不带 `-run=`） | 有 | `host` | 是 |
| 无头宿主：`-run=DreamGUIHost -nullrhi -DreamMCPHost`，或其他 Dream 插件的宿主 commandlet | 有 | `host` | 否 |
| 其他 Commandlet（如 `-run=DreamUICompileWidgets`、cook）、自动化运行、游戏 | 无 | — | — |

宿主不是任何人的编辑器：它不写编辑器设置、不自动保存、不渲染实时视口，在没有任务时把帧率限制为 15（`DreamMCP.BusyEndpoints` 为 0，各 Dream 插件端点有任务时计入、结束时计出），接受 `POST /dream/gui/shutdown`，在启动它的进程消失时退出（`-DreamMCPParentPid=<pid>`，无父进程用 `0`）；若在 `-DreamMCPStartupTimeout` 秒内无法开始应答，watchdog 会记错误并以退出码 `3` 退出（默认 600 秒）。在用户的编辑器里 `/shutdown` 会被拒绝（`409 not-a-host`）。`layout` 不读像素，所以无头宿主和渲染宿主布局结果一样；`preview` 需要能绘制的进程。

<a id="seven-actions"></a>

### 七个动作

参数和应答里的路径相对项目根目录（`DreamSource/UI/Menu.dui`），相对源文件夹的路径（`Menu.dui`）也能找到；`help` 与 `reference` 由服务器添加。

| 动作 | 耗时 | 写入 | 参数 | 应答 |
| --- | --- | --- | --- | --- |
| `check` | 是 | 否 | `file`，或 `all: true` | 按编译器的方式解析并构建树，然后丢弃树；报告词法、语法、语义、取值和构建错误（DUI1xxx–5xxx）。只有 `compile` 才看得到的属性、事件、视图模型与表达式绑定错误（DUI6xxx）不在其中。组件尚未编译时的 `DUI5018` 是信息，摘要会指出，`next` 会建议运行 `layout` 或 `compile` |
| `compile` | 是 | 是 | `file`、`force` | 构建 `class` 行命名的控件蓝图，不存在时创建它，先构建文件通过 `use "X.dui" as X` 放置的每个组件。自本进程上次编译以来没变的内容不会重编，除非 `force` |
| `diagnostics` | 否 | 否 | `file` | 引擎从每个文件上次 `check` 或 `compile` 保留的内容，错误在前；不进行编译 |
| `lookup` | 否 | 否 | `name`、`kind`、`limit` | 精确的节点类型、组件、枚举或视图模型类返回条目（属性含类型、默认值与取自 C++ 源码的一行描述，另含事件）；`Type.Property` 可按前缀缩小；否则列出所有包含该文本的名称。`Widget` 列出每个节点接受的项，`slot` 列出 `@slot` 接受的项 |
| `layout` | 是 | 是 | `file`、`width`、`height`、`sizes`、`root`、`depth`、`force` | 像 `compile` 一样编译，在视口尺寸下布局但不绘制，列出每个节点与发现的问题 |
| `preview` | 是 | 是 | `file`、`width`、`height`、`background`、`timeline`、`time`、`frames`、`duration`、`force` | 编译、绘制成 PNG 并测量；需要能绘制的进程 |
| `info` | 否 | 否 | — | 插件版本与提交、引擎版本与类型、操作系统、区域设置、模式、本进程是否绘制、源文件夹 |

<a id="what-layout-returns"></a>

### layout 的结果

界面被放到端点自己的舞台上：一个预览世界、一个视口大小的根、按设计器实例化方式实例化的已编译类，然后反复布局，直到每个字形就位且两次遍历结果一致。用户的关卡不会被触碰。摘要是一句话（文件、视口、节点数、问题数、最严重的问题），随后是逐行文字界面，一个节点一行、子节点缩进：

```text
Laid out DreamSource/UI/Menu.dui at 1920x1080: 7 nodes, 1 problem (1 warning(s), 0 info); the most serious: ...
The screen, one node a line (x, y from the top left of the viewport, in pixels):
Widget Root  x=0 y=0 w=1920 h=1080  [Overlay]
  Widget Card  x=701 y=466 w=519 h=148  [Overlay]
    Image Backdrop  x=701 y=466 w=519 h=148
    Widget Column  x=701 y=466 w=519 h=148  [VerticalBox]
      Text Heading  x=725 y=494 w=471 h=33  text="Hello, DreamGUI" size=28
```

每行依次是节点在文件里写出的类型、id、视口像素矩形（左上角为原点、Y 向下、取整）、文本与字号；文本放不下时标 `CUT` 或 `OVERFLOWS(needs WxH)`；方括号里是 `hidden`、`inactive`、`transparent`、`pressable`、自身布局盒、无盒可放时锚点的固定方式（`centred`、`fills its parent`、`held at the top left` 等）、`partly clipped`、`turned in 3D`、`own canvas X`，以及 `part of its control`（控件为自身构建的内容，如按钮表面）。`depth` 默认 6，列表最多 250 行，应答的 `next` 会说明省略了多少节点以及如何展开；`root` 只列一个节点及其下文。`data.tree` 是同样的树：每个节点有 `type`、`name`、`path`、`rect`、裁剪时的 `visibleRect`、`visible`、`order`、`canvas`、`pressable`、`container`、`placedBy`、`anchors`、`in3d`、`text`、`file`、`line`。在 3D 中旋转、被剪切或位于 `Perspective` 内的节点，以画布相机绘制其轮廓的边界为准；有角落在视点后方时标 `rect approximate` 并给出正面看到的大致轮廓。

`layout` 还会为每个在 3D 中倾斜超过 2 度、每个方向倾斜 24 px 以上的面单独写一行，说明它朝向屏幕中央还是背离中央、哪条边更远；`data.faces` 含全部内容，最多列出 12 个面。`sizes` 可以在最多 5 个视口尺寸下重跑（如 `"1280x720, 2560x1440, 1080x1920"`），其中某个尺寸新出现的问题会报 DUI8006 并指明尺寸。

<a id="layout-rules"></a>

### layout 的布局规则

这些规则从不让编译失败，只会以 `layout` 警告/信息和 `preview` 中的 DUI8007 出现；每条都带节点路径、写出它的行（或生成它的控件）和提示。同一分支中的一个问题只报告一次，不会对其中每个节点重复；多次放置的组件内部问题是一条条目，会说明其他实例；同一位置重复出现的发现写 `(reported N times)`。完整阈值和例子见[诊断](../diagnostics/index.md)。

| 代码 | 严重级别 | 报告条件（摘要） |
| --- | --- | --- |
| `DUI8001` | 警告 | 节点可见部分越过视口边缘 1 px 以上，或完全在视口外；放不下的文本在无裁剪处溢出屏幕 |
| `DUI8002` | 警告 | 文本被其溢出策略截短，或布局超出其盒；消息给出需要的尺寸与拥有的盒 |
| `DUI8003` | 警告（普通带子控件的控件为信息） | 会绘制、容纳子级或可被按下的节点宽或高小于 1 px；可按下控件小于 24 × 24 px |
| `DUI8004` | 警告 | 同一画布的两个可按下控件在屏幕上两个轴都重叠 2 px 以上（一个位于另一个内部除外）；至少 95% 落在面积为其四倍以上的控件上的小控件属于有意分层，不报 |
| `DUI8005` | 信息 | 同级节点的边缘或中心差超过 0.5 且不超过 3 px，或三行/列以上间距近乎均匀；纯视觉小元素不参与比较 |
| `DUI8006` | 警告 | DUI8001–8004、DUI8008 或 DUI8009 在 `sizes` 的其他视口尺寸出现，而不在第一个尺寸 |
| `DUI8007` | 警告 / 信息 | `preview` 中文本颜色与盒内紧邻像素中位数的 WCAG 对比度低于 3:1 为警告，小于 24 px 的文本低于 4.5:1 为信息 |
| `DUI8008` | 警告 | 节点绘制内容超出所在面板或卡片 4 px 以上且超过自身尺寸的 5%（有裁剪框架、`Bleed` 节点、与框架同大的底板等豁免） |
| `DUI8009` | 警告 | 不接收指针的视觉元素绘制在文本之后，覆盖字形 12% 以上（或大部分位于文本行内的小装饰）；文本横跨绘制在其下方且非其底板的形状边缘也会报告 |
| `DUI8010` | 信息 | 面板内容偏居一侧（一侧空白 38% 以上）、中部留有宽空白带，或行列分布稀疏；面板至少 240 × 120 px 且占屏幕 2%–60%；条形栏或侧边栏不检查 |

想让光晕、投影、角标这些装饰合法地越过卡片，给节点写 `@tag Bleed`；`DUI8008` 和 `DUI8009` 会忽略它及其内部的一切，会裁剪的容器（`Clipping = ClipToBounds`）不需要标记。

<a id="what-preview-measures"></a>

### preview 的测量

`preview` 在稳定三帧、没有着色器仍在编译且没有待处理字形之后，把屏幕画到与图片同尺寸的渲染目标（最多等两分钟，超时会说明）。颜色是文件中的颜色：写入 `#1B1E26` 读回仍是 `#1B1E26`。随后把同一帧分别画在黑色和白色之上，计算覆盖（黑/白底每通道相差不超过 8 的像素，或介于该范围与 247 之间的部分透明像素；随背景变化的像素不算）、`coverage`、`meanColor` 与 `meanColorName`、按 Rec. 709 权重对 PNG 编码值计算的 `luminance`、`nearWhite`（每通道 ≥ 240 的覆盖像素）、`nearBlack`（每通道 ≤ 12）、`flat`（亮度和每通道标准差至多 0.012 且至多 16 个覆盖像素在某一通道上偏离平均色 24 以上；带控件和标签的纯色背景不算）。摘要先给最关键的事实：几乎什么也没画（覆盖低于 0.5%）、接近黑（90% 以上）、接近白（30% 以上）、单一纯色，否则给覆盖率、平均色和亮度范围；然后给难读文本数量（DUI8007）、布局问题数量和图片路径。

`background` 是屏幕背后的内容：`#RRGGBB`（默认 `#1C1E26`）或 `checker`。`timeline` 指定文件里的一个时间轴，屏幕稳定后从开头循环播放；`time` 让屏幕先运行这么多秒再截图，并推进时间轴、补间和粒子；`frames`（最多 16）分散在 `duration` 秒内并排写入一张 PNG（最宽 8192 px），`data.animation` 说明帧之间是否不同、差异多大、是否来回跳动。注意 `RenderTranslation` 的 X 是深度、Y 向右、Z 向上：`(0, -400, 0)` 到 `(0, 400, 0)` 是横向滑动，`(-400, 0, 0)` 会拉近并画得更大。让控件离开画布平面的渲染变换会以透视方式投影；图层效果、混合、遮罩、矩形块与文本效果都会绘制；Niagara 粒子会按预览自己的时间推进；关卡的相机里看世界空间面板则不绘制，舞台只把屏幕本身平面地画进图片。

<a id="commandlets-and-scripts"></a>

## 命令行、Commandlet 与脚本

在没有编辑器窗口、没有 Python 的构建或 CI 环境里，使用下面这些 `UnrealEditor-Cmd.exe` 入口。所有失败都会写日志，并以非零退出码结束。

<a id="commandlet-compile-widgets"></a>

### DreamUICompileWidgets

```powershell
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -All [-Path=/Game/UI]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -Manifest=Tools/widgets.json [-Only=WBP_A,WBP_B]
```

- 必须给 `-Manifest=<json>` 或 `-All`，否则打印 “Nothing to compile” 并退出 `1`。
- `-Manifest` 路径相对工程目录解析，文件必须有 `widgets` 数组；每项至少包含非空的 `asset`，可选 `parent`（缺省 `UDreamTextUserWidget`）和 `source`（`.dui` 路径；为空时保留蓝图当前的源文件）。清单会创建缺失的控件蓝图；父类不同时会重设父类，然后逐个编译并保存。
- `-All` 重编译已存在的文本支撑控件蓝图；`-Path` 限定目录；`-Only` 按资产名过滤。
- 每条编译器消息写入日志；只要有一个编译或保存失败，退出码为 `1`。清单格式与创建流程见[第一个文本控件蓝图](../start/first-widget.md)。

<a id="commandlet-convert-blueprints"></a>

### DreamUIConvertBlueprints

```powershell
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Path=/Game/UI [-DryRun] [-AllowLoss]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Assets=/Game/UI/WBP_A,/Game/UI/WBP_B
```

- 必须给 `-Assets=<逗号列表>` 或 `-Path=<目录>`，否则退出 `1`。
- 只处理 DreamGUI 自己的 `UDreamWidgetBlueprint`（在设计器里搭出来的控件蓝图），不处理引擎原生的 UMG `UWidgetBlueprint`。
- `-DryRun` 只预检并打印报告，不改资产；文件表达不了的内容先在报告里列出，正式转换时必须加 `-AllowLoss` 才会继续。
- 转换会保存转换后的控件蓝图和转换前备份 `<AssetName>_PreDui`；只要有蓝图被跳过或失败，退出码为 `1`。转换边界与步骤见[把设计器搭建的控件蓝图转换成 .dui](../authoring/convert-to-dui.md)。

<a id="commandlet-reference-docs"></a>

### DreamGUIReferenceDocs

```powershell
UnrealEditor-Cmd.exe "MyGame.uproject" -run=DreamGUIReferenceDocs [-Out=<dir>] [-culture=en]
```

- 从反射重新生成逐类属性与函数参考；省略 `-Out` 时写到 `<Plugin>/Docs/Reference`，`-culture` 选择生成语言（例如 `en`）。
- 只删除带生成标记的旧 `.md` 文件，不碰手写页；写页或写索引失败返回 `1`，插件未挂载也返回 `1`。
- 站点上的完整类参考见 [API 参考](../Reference/index.md)。

<a id="commandlet-glyph-bake"></a>

### DreamGlyphBake

```powershell
UnrealEditor-Cmd.exe $Project -run=DreamGlyphBake "-culture=ja" -Dui=$Root/DreamSource/UI `
  -Rows=$Root/Build/Labels.tsv -Table=/Game/UI/ST_Menu.ST_Menu -Blueprint=/Game/UI/WBP_Menu.WBP_Menu `
  -Out=$Root/Content/Glyphs/ja.dgp -Limit=256 -Strict -unattended -NullRHI
```

- `-Out=...dgp` 必需；`-Limit=N` 保留 N 个最常用已塑形字段，省略或 `0` 表示全部。输出包旁写 `<out>.dgp.tsv` 报告。
- 字体用 `-Font=/Game/UI/F_Menu.F_Menu` 指定，省略时用项目默认字体；每种语言、每个字体族各跑一次。
- 所有来源开关都可选，但至少要提供一个非空来源；每个开关接受逗号分隔的列表：

  | 来源 | 读取内容 |
  | --- | --- |
  | `-Dui=` | 一个文件或递归目录；样式库和资源库可以没有根，控件类仍需要层级。解析器读取字面属性串，包括列表、映射、组件、样式和资源值；绑定不执行。本地化值应改用已编译资产或已翻译的行 |
  | `-Rows=` | UTF-8 制表符分隔的测量表，针对实际可用内容区域（已去边距）；七列为语言、源 ID、字号、宽度、高度、标志和内容。`*` 表示所有语言；尺寸为 0 表示没有适配限制；标志可用 `plain`、`wrap`、`rich`、`vertical` 及组合；内嵌换行写 `\n`，`#` 开头为注释 |
  | `-Table=` | 一个 String Table 资产；每个键按进程区域设置查成 `FText`，缺译可回退源字符串 |
  | `-Blueprint=` | 控件模板与生成类默认值上的直接 `FText` 字段，加上已保存的 `UDreamText` 视觉对象（含字号、语言、字体样式、富文本数据和注音）；不生成屏幕、不执行图表、不解析父级约束 |

- `-Strict` 下，只要有一行溢出或缺字，就在写完报告后返回 `2`，并**不覆盖已有的包**；输入、栅格化或文件错误返回 `1`。报告会列出每个源的行/列数、测得宽高、溢出情况和缺失码点；它测量布局盒，不含绘制效果。
- 字形包上限 256 MiB，彩色表情符号与依赖字号的微调覆盖范围仍动态生成。加载、预热与打包见[字形包、字体排查与打包](../features/glyph-packs.md)。

<a id="commandlet-psd-import"></a>

### DreamPsdImport

```powershell
UnrealEditor-Cmd.exe <project> -run=DreamPsdImport -Psd=<file> [-Folder=/Game/UI] [-Name=<name>] [-Dui=<file>]
    [-NoBlueprint] [-NoSave] [-DryRun] [-Dump] [-Report=<file>] [-KeepLocal | -TakeDesign]
```

- 至少需要 `-Figma=<file.figma.json>`、`-Psd=<file>` 或 `-WriteSample=<file>`，否则退出 `1`。成功返回 `0`，失败返回 `1`。
- `-DryRun` 在内存中映射并合并，不写任何东西；`-Dump` 打印读取器眼中的文档（每个图层的种类、数据块和蒙版），不导入；`-Report=<file>` 才写报告；`-StyleSheet` 额外生成独立样式表；`-Dui`、`-Name`、`-Folder` 控制输出位置；`-NoBlueprint`、`-NoSave` 控制是否建蓝图、是否保存。
- 冲突策略用 `-KeepLocal` 或 `-TakeDesign` 二选一；Figma 默认保留本地编辑，较旧的 PSD 脚本默认采用设计值。相同路径重跑即重新导入。
- 完整用法、图层映射和限制见[导入 Figma 与 PSD 设计稿](design-import.md)。

<a id="dui-ps1-and-headless-host"></a>

### .skill/dui.ps1 与无头宿主

`.skill/dui.ps1 check <file>` / `check -All` 只检查，不写入；`compile <file>` 编译 `class` 行指定的蓝图（先处理组件）；`layout <file> -Width -Height -Sizes` 给出每个节点的矩形与布局问题。它优先调用正在服务该项目的编辑器；没有时，为这次调用启动一个无头宿主（`DreamGUIHost`）。输出诊断后，最后一行是 `RESULT=OK` 或 `RESULT=FAILED`；退出码 `0` 表示没有错误，`1` 表示有错误，`2` 表示调用被拒或无法执行。适合没有 DreamMCP 服务器的 CI 或代理：

```powershell
pwsh -NoProfile -File Plugins/DreamGUI/.skill/dui.ps1 check -All
pwsh -NoProfile -File Plugins/DreamGUI/.skill/dui.ps1 layout DreamSource/UI/Menu.dui -Sizes "1280x720, 2560x1440"
```

<a id="blueprint-and-c"></a>

## Blueprint 与 C++ 入口

运行时入口集中在 `UDreamUIBPLibrary`（模块 `DreamGUI`、`DreamUIBPLibrary.h`），命名刻意对照 UMG：

| 想做的事 | UMG | DreamGUI |
| --- | --- | --- |
| 实例化一个控件类但先不放到任何地方 | Create Widget 节点 / `CreateWidget` | Create Dream Widget 节点 / `CreateDreamWidgetOfClass` |
| 创建它并放到视口上 | `CreateWidget` + `AddToViewport` | Create Dream Widget + `AddToViewport`，或 `AddWidgetOfClassToViewport` |
| 从视口移除 | `RemoveFromParent` | `RemoveFromViewport` |
| 构造一个裸控件 | `WidgetTree::ConstructWidget<T>()` | `ConstructWidget` |
| 立即布局（本帧就要尺寸） | `ForceLayoutPrepass` | `ForceLayoutPrepass` |
| 标记为下一次布局 | `InvalidateLayoutAndVolatility` | `InvalidateLayout` |
| 放入世界 | `WidgetComponent` | `AttachWidgetToSceneComponent`，或放置 `ADreamWorldWidgetActor` |

值得留意的行为：

- **Create Dream Widget 节点**会为每个 Expose on Spawn 属性（包括 `.dui` 的 `props` 与 `viewmodels`）给出引脚，并提供 Owning Player 引脚；这些值在控件初始化前赋值，所以 Pre Construct、On Initialized 和绑定的首次取值都能看到。它编译为 `BeginDeferredCreateDreamWidget`、各项赋值、`FinishDeferredCreateDreamWidget`；C++ 对应 `BeginCreateDreamWidget` / `FinishCreateDreamWidget`。因此 `CreateDreamWidgetOfClass` 是 BlueprintInternalUseOnly：它不在 Blueprint 菜单中，旧图表仍能编译，但 1.1.0 起**已从 Python 中消失**；编辑器脚本要实例可使用 `add_widget_of_class_to_viewport`，或暴露自己的 C++ 函数。升级说明见[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)。
- 返回引脚跟随类的形状，Blueprint 子类自己的变量与函数无需 Cast 即可访问。
- 屏幕根按需创建：第一次把东西放上视口时，共享的屏幕空间根（`GetOrCreateScreenSpaceUIRoot`）、射线检测器与事件系统会自动创建；`AddWidgetOfClassToScreen` 是带 before-alive 回调与排序顺序的变体；`IsInViewport` 用于查询。
- **停放状态**：由 `ConstructWidget`、`CreateDreamWidgetOfClass` 或 Create Dream Widget 创建的控件在交给 `AddChild` 或放到视口之前存在但不绘制、行为也不运行；UI 管理器仍持有它，避免在你配置它时被回收。`IsWidgetParked` 可查询，`dreamgui.ListPendingWidgets` 列出每个停放控件。
- `AttachWidgetToSceneComponent(Root, Component)` 是 AddToViewport 的世界空间对应物：根必须带 DreamCanvas 且没有父级；附加后获得世界变换，否则返回 false 且不改任何东西。更常见的是放置 `ADreamWorldWidgetActor` 或向自己的 Actor 添加 `UDreamWorldWidgetComponent` 并 `SetWidgetClass`，细节见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。

`.dui` 的节点 id 会成为生成类的成员，而 C++ 基类在编译时无法命名它们，因此按变量名查找；路由名是 `UFUNCTION()`：

```cpp
// MySettingsScreen.h -- Build.cs 里加入 "DreamGUI" 和 "DreamGUIControls"
#pragma once

#include "Core/DreamTextUserWidget.h"
#include "MySettingsScreen.generated.h"

UCLASS(Abstract)
class UMySettingsScreen : public UDreamTextUserWidget
{
    GENERATED_BODY()

protected:
    virtual void NativeOnInitialized() override;

    /** `OnClicked -> HandleApply` in the .dui lands here. */
    UFUNCTION()
    void HandleApply();
};
```

```cpp
// MySettingsScreen.cpp
#include "MySettingsScreen.h"
#include "Core/DreamWidgetTree.h"
#include "Controls/DreamDropdown.h"

void UMySettingsScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    // .dui 声明了节点，编译器把它变成生成类的成员。
    if (UDreamDropdown* Quality = Cast<UDreamDropdown>(GetWidgetTree()->FindWidgetByVariableName(TEXT("Quality"))))
    {
        Quality->SetOptions({ FText::FromString(TEXT("Low")), FText::FromString(TEXT("High")) });
    }
}

void UMySettingsScreen::HandleApply()
{
}
```

显示它则调用 `UDreamUIBPLibrary::AddWidgetOfClassToViewport(this, SettingsClass)`，返回 `UDreamWidget*`，用 `RemoveFromViewport(this, Page)` 移除。动画入口是 `UDreamUserWidget::PlayAnimation`（另有 `PlayAnimationByName`、`PlayAnimationForward`/`Reverse`、`PlayAnimationTimeRange`、`QueuePlayAnimation`，返回 `FDreamUIAnimationHandle`）；输入模式用 `UDreamUIInputModeLibrary` 的 `SetInputModeUIOnly`、`SetInputModeGameAndUI`、`SetInputModeGameOnly`。`DreamGUIK2Nodes` 还提供三个 Blueprint 节点：带 Finished 引脚的 `Play Animation with Finished event` 与 `Play Animation Time Range with Finished event`，以及 `Get Component for DreamGUIComponentReference`。完整签名见 [API 参考](../Reference/index.md)。

<a id="editor-python"></a>

## 编辑器 Python

要批量创建组件或屏幕，不必逐个点 *Set Source File...*。这个按钮做的事情是**设置类默认值的 `SourceFile` 并编译**，Python 也能做到，分四步：

1. 用 `unreal.DreamWidgetBlueprintFactory` 创建 `UDreamWidgetBlueprint`（DreamGUI 自己的编译器才能编译它）；跳过选择器后父类是普通的 `UDreamUserWidget`。
2. 用 `BlueprintEditorLibrary.reparent_blueprint` 把父类改为 `UDreamTextUserWidget`（或自己的派生类）——只有继承自它的类才能指定 `.dui`。
3. 在生成类的默认对象上设置 `SourceFile`；相对路径以源文件夹 `DreamSource/UI/` 为根。
4. `compile_blueprint` 读取文件并构建树，然后保存包。

```python
# make_settings_assets.py -- run inside the editor; see below for how.
import unreal

PACKAGE_PATH = "/Game/UI"
NAME = "WBP_Settings"
SOURCE = "UI/Settings.dui"   # relative to the project's source folder, DreamSource/UI/


def make_widget():
    unreal.AssetRegistryHelpers.get_asset_registry().wait_for_completion()
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

    blueprint = unreal.load_asset(PACKAGE_PATH + "/" + NAME)
    if blueprint is None:
        # DreamGUI 的工厂创建 UDreamWidgetBlueprint；此时父类还是普通 user widget。
        blueprint = asset_tools.create_asset(NAME, PACKAGE_PATH, unreal.DreamWidgetBlueprint,
                                             unreal.DreamWidgetBlueprintFactory())
    if blueprint is None:
        raise RuntimeError("cannot create " + PACKAGE_PATH + "/" + NAME)

    if not hasattr(unreal, "BlueprintEditorLibrary"):
        # Python 只包装已加载的模块；commandlet 里这个模块可能还没加载。
        unreal.load_module("BlueprintEditorLibrary")
    library = unreal.BlueprintEditorLibrary

    defaults = unreal.get_default_object(library.generated_class(blueprint))
    if not isinstance(defaults, unreal.DreamTextUserWidget):
        # 从 UDreamTextUserWidget 派生的类才由文本支撑。
        library.reparent_blueprint(blueprint, unreal.DreamTextUserWidget.static_class())
        defaults = unreal.get_default_object(library.generated_class(blueprint))

    # 这正是设计器 "Set Source File..." 设置的那个类默认值，编译从它读取层级。
    defaults.set_editor_property("SourceFile", unreal.FilePath(file_path=SOURCE))
    if not library.compile_blueprint(blueprint):
        raise RuntimeError(NAME + " did not compile from " + SOURCE + "; see the log")

    if not unreal.EditorLoadingAndSavingUtils.save_packages([blueprint.get_outermost()], False):
        raise RuntimeError("saving " + NAME + " failed")
    unreal.log("made " + blueprint.get_path_name() + " <- " + SOURCE)


make_widget()
```

脚本可安全地重复运行：已有资产会被保留，重新指向源文件并重新编译，从而读到改过的 `.dui`。它只使用核心编辑器向 Python 暴露的内容（资产注册表、AssetTools、`EditorLoadingAndSavingUtils`、`BlueprintEditorLibrary`），不依赖默认关闭的 Editor Scripting Utilities 插件。使用自己的原生基类时，把父类改为 `unreal.load_class(None, "/Script/MyGame.MySettingsScreen")` 并检查其是否为 `UDreamTextUserWidget` 的子类。**顺序很重要**：编译一个屏幕会加载它 `use … as` 的组件，所以先编译组件，再编译使用它们的屏幕。

无头运行：

```powershell
UnrealEditor-Cmd.exe <project>.uproject -EnablePlugins=PythonScriptPlugin -run=pythonscript -script=<path>\make_settings_assets.py -unattended -nullrhi
```

或在编辑器启动时执行：

```powershell
UnrealEditor.exe <project>.uproject -ExecutePythonScript=<path>\make_settings_assets.py
```

只创建蓝图、设置属性、编译并保存的脚本可以在 `-run=pythonscript` 下运行；还会通过 `AssetImportTask` 导入字体或纹理等**文件**的脚本必须在编辑器里运行，因为导入需要 Slate，而该 commandlet 没有。某个类指定源文件后，在编辑器里保存 `.dui` 就会重建该类；**Rebuild DUI** 一次重编译每个以文本为基础的类。

<a id="vscode-symbols-and-diagnostics"></a>

## VS Code 扩展、符号与诊断

<a id="extension-and-install"></a>

### 扩展与安装

DreamGUI Language Support 是 `.dui` 的 VS Code 扩展，项目在独立仓库 `TypeDreamMoon/dreamgui-language-support`，扩展 id 为 `typedreammoon.dreamgui-language-support`。它提供高亮、补全、悬停、导航、重命名、格式化、诊断，以及通往运行中 Unreal 编辑器的桥；它不猜测语言，补全数据来自插件导出的符号，语义判定来自编译器自己的诊断。

- 需要 VS Code 1.147 或更高版本（0.13.0 用 VS Code 自带的 `node:sqlite` 读取编辑器数据；0.12 及更早版本运行在 1.85 上）。
- 在扩展视图搜索 *DreamGUI Language Support*，或运行 `code --install-extension typedreammoon.dreamgui-language-support`；也可以用仓库 GitHub releases 的 `.vsix` 经 *Extensions: Install from VSIX...* 安装。
- 0.9.1 及更早版本的 id 是 `typedreammoon.dreamui-language-support`；VS Code 会把它当成另一个扩展，两者同时启用会让每条诊断和补全重复。安装新版后卸载旧版。
- 扩展覆盖的语法以当前版本为准：高亮包括绑定表达式、成员路径、`<->`、`+=`/`=` 路由、`use`、组件语法、`viewmodels`、`rows` 和 `timeline`；补全按路径用途筛选函数、可写属性或数组来源，并沿对象成员与 viewmodel 列表继续补全；诊断与编译器同码同措辞，链接到[诊断](../diagnostics/index.md)，离线时可用内置代码表解释 `DUInnnn`。快速修复包含声明未知资源 `DUI4007`、创建未知样式 `DUI3004`、为另一文件中的样式或资源补 `use`。
- 语言刻意没有的东西（编译期条件、宏、变量、伪状态、`A | B` 标志枚举、三元表达式、数组字面量等）扩展也不会补全。

<a id="symbols-and-diagnostics-files"></a>

### 符号与诊断写在哪里

插件和扩展读的是同一份清单：

- **`<Project>/Intermediate/DreamSource/ui.db`** 是 SQLite 数据库。`symbols` 表保存标签（包括 `Native.Button` 等注册表标签）、属性（来自写回扫描所用的同一套反射规则）、枚举值、布局容器及属性、事件、属性说明、类默认值，以及可作 `viewmodels` 类型的类与成员。对象段每个成员一行，其余每段一行，所以改一个类只重写一行；`meta` 表保存 `schema`、`producer` 和扩展监视的 `symbols_revision`。
- 符号在两个时刻写出：**编辑器启动时**（类都已存在之后）和按需通过控制台 `DreamUI.ExportSymbols`。只有变化的行会写入，内容相同则不写。只有项目已有源文件夹（`DreamSource/UI/` 或旧 `DUI/`）时数据库才存在；从未用过 `.dui` 的项目不会在启动后突然拥有它。
- **`diagnostics` 表**是诊断信箱：每次编译一个由文本支撑的类，判定整体写入并替换该文件的行；干净编译写空数组，以清除外部编辑器的波浪线。VS Code 的 Problems 面板和 DreamMCP 的 `diagnostics` 动作读同一张表。单文件能自行确定的问题（词法、括号、重复名称等）在输入时检查，其余（未知属性、错误值、缺失绑定函数等语义层）来自编译器；编译器始终是权威。
- **桥接目录 `<Project>/Intermediate/DreamSource/UI/Bridge/`** 用于请求/响应：扩展投递请求，编辑器轮询、处理并写响应。对于更旧插件布局，扩展会回退到 `DUI/.dui-symbols.json`、`DUI/.dui-diagnostics.json` 和 `Saved/DreamGUI/Bridge/`。
- **工作区**：编辑器菜单 *Tools ▸ Open DreamUI Workspace (VSCode)*（工具栏 Dream 下拉里的 *DreamUI Workspace* 是同一个操作）会刷新符号导出、重写项目源文件夹中的 `DreamUI.code-workspace`（含项目源文件夹和每个已启用插件的源文件夹），再用 VS Code 打开；没有源文件夹时它会创建 `DreamSource/UI/`。从工作区打开而不是直接打开文件夹，才能启用跨文件索引与 `use` 解析。
- **反向定位**：设计器工具栏或层级右键的 *Reveal in VS Code* 写入 `Bridge/reveal-to-editor.json`，VS Code 跳到对应节点行；Runtime Inspector 的 **Reveal .dui** 也走桥接。扩展命令 *DreamUI: Reveal in Unreal Designer*（Ctrl+Alt+R）打开设计器并选中节点；*Compile This File*（Ctrl+Alt+B）立即编译并把判定写进 Problems。一个项目同时只应有一个编辑器，两个编辑器会互相抢请求（会被记录但不防御）。
- **扩展命令**：*Reload Symbols*、*New .dui File*、*Migrate DUI/ to DreamSource*、*Clear Bridge Caches*，以及上面两项。**设置** `dreamui.symbolsPath` 默认空；为空时读项目的 `Intermediate/DreamSource/ui.db`，或对旧插件读 `DUI/` 中的 `.dui-symbols.json`。遇到旧 id 的扩展副本时，工作区推荐与编辑器日志都会提示卸载。

<a id="ai-agents"></a>

## 给 AI 代理的资源

`.dui` 不在通用模型的训练数据里。只凭通用知识写它的代理会编造节点类型和属性，即使名字写对，也常常因为看不到布局而把界面排坏。插件为此准备了：

| 资源 | 位置 | 提供什么 |
| --- | --- | --- |
| DreamMCP | `dream_gui` 工具（服务器在独立仓库 `TypeDreamMoon/dream-mcp`） | `check`、`compile`、`diagnostics`、`lookup`、`layout`、`preview`、`info`；在用户编辑器或后台宿主里应答 |
| 技能 | `.skill/dream-gui-create`、`dream-gui-verify`、`dream-gui-diagnose`，由 `.skill/sync-skills.ps1` 发布到 `.claude/skills/` | 固定步骤，每步一条命令：查名称、编写、检查、布局、修复 |
| 参考页 | `.skill/reference/` 下的 `dui.md`、`example.md`、`presets.md`、`blocks.md`、`screens.md`、`pitfalls.md`、`controls.md`、`diagnostics.md` | 每页可独立使用，DreamMCP 的 `reference` 也提供它们 |
| 智能体指南 | 插件根目录的 `AGENTS.md`；`CLAUDE.md` 导入它 | 循环流程和代理容易出错的规则 |
| 符号与命令 | `Intermediate/DreamSource/ui.db`、`.skill/dui.ps1`、`DreamUICompileWidgets` | 名称查询、命令行检查/编译/布局，以及批量创建和保存控件蓝图 |

在游戏项目里使用代理时，在**项目**的说明文件里加一行 `Before writing or fixing any .dui file, read Plugins/DreamGUI/AGENTS.md and follow its Authoring section.`；Claude Code 可在项目 `CLAUDE.md` 中写 `@Plugins/DreamGUI/AGENTS.md`。运行 `pwsh -NoProfile -File Plugins/DreamGUI/.skill/sync-skills.ps1` 发布 skills；更新插件后重跑，`-Check` 检查已发布副本是否过期。

典型循环：

1. 阅读 `reference` 里的语言页。
2. 写之前先用 `lookup` 查每种节点类型和属性：`Text`、`Text.FontSize`、`VerticalBox`、`Widget`（每个节点都接受的参数）、`slot`（`@slot` 接受的参数）。
3. 把文件写进 `<Project>/DreamSource/UI/`，`class` 行指明控件蓝图，例如 `class /Game/UI/WBP_Hello`。
4. 用 `check` 检查；它不写入任何内容，逐条列出错误、行号和代码。
5. 用 `layout` 编译（先编译组件）并读取逐节点矩形与问题，按 DUI8xxx 修到没有发现为止；`sizes` 可同时检查多个视口。
6. 用 `preview` 把屏幕画成 PNG；看不到图的代理读取覆盖率、颜色与难读文本数量。

没有 DreamMCP 时，`.skill/dui.ps1` 从命令行完成 `check`、`compile` 和 `layout`（见上文）。编辑器打开且 *Enable DreamMCP Endpoint* 开启时，端点由编辑器自己提供，代理调用会发往它；一次 `compile` 把蓝图留在内存里等用户保存，每次编译后编辑器还会重写 `ui.db`。代理常犯的错包括：使用其他 UI 系统的名字（DUI3003、DUI4001），按中心绝对定位（换尺寸就 DUI8001/DUI8006），把文本放进由它决定宽度的盒子却没有 `WrapTextAt`（DUI8002），项目有样式表却用 `Style.X =` 而不设 `StyleSource = Inline`，把 `.dui` 放到 `Content/`，以及在设计器里改由 `.dui` 拥有层级的树。技能的详细流程与贡献方式见[贡献](../contributing/index.md)。

<a id="defaults-and-failure-modes"></a>

## 默认值与失败面

| 项目 | 默认 / 规则 |
| --- | --- |
| DreamMCP 端口 | `47800`；绑定失败向后尝试，最多 16 个；只绑 `127.0.0.1` |
| 令牌与来源 | `DREAM_MCP_TOKEN` > `-DreamMCPToken=<t>` > 随机；缺/错 `401`；任何带 `Origin` 的请求 `403` |
| 端点开关 | 用户编辑器默认开启（启动时读取项目设置）；`-NoDreamMCP` 关闭 |
| 宿主超时 | `-DreamMCPStartupTimeout` 默认 600 秒；超时以退出码 3 退出 |
| 宿主空闲 | 没有任务时帧率限制 15；有任务时通过 `DreamMCP.BusyEndpoints` 上报 |
| 宿主关闭 | `POST /dream/gui/shutdown` 或父进程退出；用户编辑器里为 `409 not-a-host` |
| 编译写入 | 用户编辑器把蓝图留在内存中；宿主里保存 |
| `preview` 图片 | `<Project>/Saved/DreamMCP/artifacts/<job>.png` |
| `DreamUICompileWidgets` | 必须 `-Manifest` 或 `-All`，否则退出 `1`；失败退出 `1` |
| `DreamUIConvertBlueprints` | 必须 `-Assets` 或 `-Path`，否则退出 `1`；有跳过/失败退出 `1`；有损需 `-AllowLoss` |
| `DreamGUIReferenceDocs` | 默认写到 `<Plugin>/Docs/Reference`；失败退出 `1` |
| `DreamGlyphBake` | 必须 `-Out`；`-Strict` 遇到溢出或缺字写完报告后退出 `2`，其他错误 `1` |
| `DreamPsdImport` | 必须有输入；成功 `0`，失败 `1` |
| `.skill/dui.ps1` | 成功 `0`，有错误 `1`，被拒或无法执行 `2`；末行 `RESULT=OK` / `RESULT=FAILED` |
| Python commandlet | 需要 `-EnablePlugins=PythonScriptPlugin`；导入文件必须用带 Slate 的编辑器 |
| VS Code 扩展 | 需要 VS Code 1.147+；`Intermediate/DreamSource/ui.db` 是符号与诊断的交换文件 |
| 端点日志 | `LogDreamGUIMCP`；宿主启动超时会记错误 |

诊断码、日志与更多故障排查入口见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)；工具链的脚本与测试见[运行自动化测试与提交前检查](automation-tests.md)和[使用编辑器调试工具](editor-debugging.md)。
