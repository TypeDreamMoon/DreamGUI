---
title: 导入 Figma 选区与 Photoshop 图层
description: 在本地导出选区，预览三方合并，并将结果编译为可编辑的 DreamGUI 控件。
---

<a id="try-the-offline-sample"></a>

## 试用离线示例

在内容浏览器中右键单击 **文件夹**，然后选择 **DreamGUI → Import Figma or PSD as DreamUI Widget…**。选择 `Plugins/DreamGUI/Tools/Figma/Board.figma.json`。查看预览并确认。在 `/Game/UI` 中，使用默认设置时，输出为 `WBP_Board`，其纹理位于 `/Game/UI/Board`，而 `DreamSource/UI/UI` 中并排放置两个文件：

- `WBP_Board.dui` 包含类、类型化资源、文本样式、状态组和控件树。
- `WBP_Board.dui.psdimport.json` 记录源路径和生成值，供下次合并使用。两种格式都使用此后缀。

打开该蓝图，编译并像任何[文本编写的控件](../language/overview.md)一样显示它。示例包含一个 420 × 240 的画板。点击白色小开关使其变蓝，点击下方蓝色矩形以显示第二个屏幕，然后点击该屏幕底部附近的按钮返回。检查生成的 `Screens` 和 `Variant_…` 组，以获取要传递给 `SetVisualState` 的确切名称。样式位于源中，其他节点可按名称使用。默认导入会将样式保留在源中。

<a id="export-a-design"></a>

## 导出设计

1. 在 Figma 桌面应用中，按照 [Figma 的新插件指南](https://developers.figma.com/docs/plugins/plugin-quickstart-guide/) 创建一个带 UI 的 Figma Design 本地开发插件。将 [Figma 分配的 ID](https://developers.figma.com/docs/plugins/manifest/) 保留在该文件夹的清单中。从 `Tools/Figma/manifest.json` 复制其他字段，并将 `code.js` 和 `ui.html` 与清单放在一起。这些文件按原样即可运行。仓库模板有意省略了特定于账户的发布 ID。
2. 选择一个画框、组件集或多个目标画框。从开发插件菜单中运行 **DreamGUI Selection Export**，然后选择 **Save .figma.json**。该插件使用当前选区，嵌入 PNG 数据，且不允许任何网络域。该 JSON 包含可见文本、隐藏图层、名称和像素。请将其视为设计源。
3. 从内容浏览器文件夹导入该 JSON。仅接受 `DreamGUI.Figma/1` 选区格式。二进制 `.fig` 或 Figma REST 响应需要先进行选区导出。在多次导出之间请保持名称和目标文件夹稳定。互不相关的设计请使用不同文件夹。

首个选中的画框定义根尺寸。其他屏幕填充同一视口。每个画框使用相同的参考尺寸。对于字体，请设置 **Project Settings → Plugins → DreamGUI Layered Document Import → Font Map**。查找时先尝试 `Family-Style`，再尝试 `Family`；未映射的字形使用默认值，并会出现在报告中。

| 设计特性 | 生成的源 | 限制 |
| --- | --- | --- |
| 水平或垂直自动布局 | 框、内边距、间距、填充和对齐槽位，弹性间隔器 | 换行和负间距为近似处理。网格使用导出的位置。绝对定位的子项保留在框外。 |
| 自由放置 | 用于最小值、最大值、居中、拉伸和缩放的逐轴锚点 | 坐标会从自上而下转换为 DreamGUI 的 Y 轴向上空间。 |
| 组件与实例 | 具有稳定实例作用域 ID 的可编辑子树 | 实例在本地展开。编辑主组件会在下次导出时生效。 |
| 组件集 | 每个组件集一个状态组，每个状态一个可见子项 | 当前实例保留其覆盖项。其他变体使用其主组件内容。展开变体内的嵌套实例保持其当前外观。 |
| 点击导航和 Change to | 透明原生按钮将点击路由到目标状态 | 选择所有目标。第一个受支持的点击操作生效。外部或缺失的目标会被报告。其他触发器需要手动编写。 |
| 变量与样式 | 已解析的颜色、不透明度、间距、字符串和字号资源，命名排版样式 | 值为导出时模式的快照。更改模式后请重新导出。 |
| 文本 | 可编辑文本、大小、对齐、字距、行高、装饰和绘制 | 混合样式片段使用第一个文本段。字体度量可能不同。 |
| 填充与效果 | 矩形块、圆角、实线描边、渐变停止点、内阴影和投影 | 渐变位置和阴影扩展为近似处理。复杂叶子图稿、矢量和图像填充使用 PNG。复杂容器保留子项和首个绘制。 |

一次导出限制为 128 MiB、插件中 10,000 个展开节点、每组 128 个变体或屏幕，以及 96 个嵌套源层级。嵌入的 PNG 每条轴限制为 8192 像素，总计 64 百万像素。缺失、损坏或尺寸过大的 PNG 会在导入器写入资产之前停止映射。

<a id="export-a-reusable-control-style-sheet"></a>

## 导出可复用的控件样式表

在内容浏览器文件夹上选择 **Import Figma Widget and Style Sheet…**，或在下面的 Figma 命令中添加 `-StyleSheet`。这会保留相同的控件和内联样式，并在蓝图旁创建一个名为 `SS_<Name>` 的独立 `UDreamUIStyleSheet`。预览会在输出日志中列出变体名称。使用画板夹具和 `-Folder=/Game/UI` 时，结果为 `/Game/UI/SS_Board`。

| 样式表 | 来源 | 画板名称 |
| --- | --- | --- |
| `ButtonVariants` | 每个组件或实例面以及每个原型点击目标在可用时提供其纯色正常颜色、高度、统一圆角半径和完整的四边内边距。集名称作为其变体的前缀。 | `Mode_State_Off`, `Mode_State_On`, `Continue`, `Back` |
| `RichTextVariants` | 纯色文本绘制和字号。名称来自排版样式、字号变量或文本图层。 | `Heading` |
| `BorderVariants` | 纯色变量或命名纯色绘制提供背景颜色。 | `Ink` |

缺失字段会继承样式族默认值，包括悬停和禁用颜色。组件变体是单独命名的面。其名称不表示交互状态。共享同一名称的不同值会获得数字后缀。渐变、阴影和布局保留在控件中。样式表不会更改项目设置。要在不切换项目样式表的情况下复用样式，可读取例如 `Sheet->ButtonStyle(TEXT("Continue"))`，并使用 `StyleSource = Inline` 将解析后的样式应用于按钮。如果项目已使用该样式表，控件可以选择 `StyleVariant = "Continue"`。参见 [控件样式继承](../controls/styles.md)。

已存在的包或配置为项目默认值的路径始终会被跳过，包括使用 `-TakeDesign` 时。要导出新修订版本以进行比较，请在其他文件夹中运行可选导入。仅重新导入蓝图不会改动独立样式表。

<a id="reimport-and-resolve-conflicts"></a>

## 重新导入并解决冲突

请先保存你的编辑。将蓝图、纹理、源文件和清单放在一起。右键单击蓝图并选择 **重新导入 Figma 或 PSD**。预览会比较之前的设计、当前源文件和传入的设计。输出日志包含所有报告的变化和冲突。**取消**会保持资产和源文件不变。

- **是**保留本地编辑。未改动属性的变化仍来自设计。已移除的值和带有本地编辑的节点受到保护。本地删除的生成节点保持缺失状态。
- **否**对生成的属性采用设计值并恢复生成节点。两种选择都会保护绑定，并保留生成声明之外由作者创建的代码行。
- 在每个导入的 ID 上保留 `_psd<number>` 后缀，包括 Figma 节点。它可在重命名后标识图层。生成的资源、样式或状态组会在其两个导入标记之间作为一个整体合并。图层样式也是一个值。请将附加逻辑放在这些标记之外。

请检查生成源文件中的结构变更，例如重新指定类型或删除的状态目标。合并是基于文本的，无法为缺失的目标推断替代项。纹理会从源文件重新生成。未使用的纹理仍保留在磁盘上。报告会列出它们以供检查。普通导入会在编译之前写入源文件和纹理，因此即使合并成功，也要检查编译器错误。

<a id="psd-and-psb"></a>

## PSD 和 PSB

使用相同的文件夹命令。像素图层会变为图像，受支持时文本保持可编辑，简单形状会变为矩形块。图层名称中的 `!skip`、`@Button`、`@Toggle`、`@Slider` 和 `#9(left,top,right,bottom)` 控制映射。普通的 Content Browser **导入**命令仍会将 PSD 作为平面纹理导入，除非在导入设置中启用。

[图层样式](../concepts/layer-styles.md)支持投影和内阴影、发光、光泽、颜色和渐变叠加、纯色和渐变描边，以及无纹理的斜面。填充不透明度与投射阴影的轮廓分开。报告会识别待处理的图案效果、纹理斜面、不支持的渐变、调整和文本变形。

<a id="command-line"></a>

## 命令行

源文件和报告的路径请使用绝对路径。在 PowerShell 中，将编辑器可执行文件和项目路径放在 `$EditorCmd` 和 `$Project` 中，然后从游戏项目根目录运行：

```powershell
$ErrorActionPreference = 'Stop'
$Source = (Resolve-Path -LiteralPath 'Plugins/DreamGUI/Tools/Figma/Board.figma.json').Path
$Report = Join-Path $PWD 'Board-preview.txt'
& $EditorCmd $Project -run=DreamPsdImport "-Figma=$Source" -Folder=/Game/UI -DryRun -KeepLocal "-Report=$Report" -unattended -nullrhi
$code = $LASTEXITCODE
if ($code -ne 0) { throw "Design preview failed ($code)" }
```

`-DryRun` 在内存中映射并合并。只有明确请求时才会写入报告。报告包含建议的源文件。移除 `-DryRun` 可创建纹理、写入文件并编译蓝图。对 PSD 或 PSB 使用 `-Psd=<path>`。选择一种策略：`-KeepLocal` 或 `-TakeDesign`。默认情况下，Figma 保留本地编辑，而较旧的 PSD 脚本采用设计值。使用相同路径重新运行该命令会执行重新导入。

在插件根目录运行 `node Tools/Figma/test.cjs` 以执行导出器测试样例检查。编辑器自动化筛选器 `DreamGUI.Psd` 涵盖两种文档格式，包括读取嵌入图像、构建示例树和合并新修订。
