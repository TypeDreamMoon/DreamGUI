---
title: "导入 Figma 与 PSD 设计稿"
description: "把本地 Figma 选区导出或分层 PSD/PSB 导入为 .dui、纹理与控件蓝图，了解支持的图层映射、样式表、三向重导入合并、命令行入口与限制。"
---

DreamGUI 1.1.0 可以从本地 Figma 选区导出或分层 PSD/PSB 生成可编辑的 DreamGUI 控件：一个 `.dui`、它使用的纹理和一个 Source File 指向该 `.dui` 的控件蓝图。导入器在编辑器模块 `DreamGUIPsd` 里，直接读取设计文档，不依赖第三方库，也不需要当时制作文件的软件。

它**不**连接 Figma 云端 API，不做实时同步或双向编辑。Figma 侧必须用插件提供的选择导出插件在本地导出；`.fig` 文件和 Figma REST 响应也要先经这一步变成选区格式。

<a id="two-entry-points-and-a-sample"></a>

## 两条入口与离线示例

- **内容浏览器**：右键单击一个文件夹，选择 **DreamGUI → Import Figma or PSD as DreamUI Widget…**，再选择一个或多个文件。通知会概述导入了什么、跳过了什么，完整报告在输出日志里。
- **内容浏览器的 Import（或把文件拖进浏览器）**：默认沿用引擎行为，把 `.psd` 导成平面纹理。打开 **Project Settings ▸ Plugins ▸ DreamGUI Layered Document Import** 里的 *Handle Content Browser Import* 后，它才改为导入成 DreamUI 控件。
- **Commandlet**：脚本和 CI 使用 `DreamPsdImport`，详见下文。

想先看效果，可以导入插件自带的离线示例 `Plugins/DreamGUI/Tools/Figma/Board.figma.json`。默认设置下它会写出 `/Game/UI/WBP_Board`、纹理 `/Game/UI/Board`，以及 `DreamSource/UI/UI/` 下的 `WBP_Board.dui` 与 `WBP_Board.dui.psdimport.json`（路径映射与 `-Folder=/Game/UI` 一致）。示例包含一个 420 × 240 的画板：点击白色小开关会变蓝，点击下方蓝色矩形会显示第二个屏幕，点那个屏幕底部附近的按钮可返回。生成的 `Screens` 与 `Variant_…` 状态组名称可以直接传给 `SetVisualState`。打开蓝图、编译并像普通文本控件一样使用即可。

<a id="local-figma-export"></a>

## 本地 Figma 导出

<a id="prepare-the-export-plugin"></a>

### 准备导出插件

1. 在 Figma 桌面应用中按 Figma 的插件指南创建一个带 UI 的本地开发插件，保留 Figma 分配的 ID 在清单里。
2. 从 `Tools/Figma/manifest.json` 复制其余字段，把 `Tools/Figma/` 中的 `code.js`、`ui.html` 和清单放在同一个文件夹。模板有意省略了账号相关的发布 ID，其余文件按原样即可运行。
3. 在 Figma 中选中一个画框、组件集或多个目标画框，从开发插件菜单运行 **DreamGUI Selection Export**，选择 **Save .figma.json**。插件只读取当前选区、嵌入 PNG 数据，且不允许任何网络域。导出的 JSON 含可见文本、隐藏图层、名称和像素；把它当作设计源保存。

导出格式是 `DreamGUI.Figma/1`。导入器只接受这种选区格式：二进制 `.fig` 或 Figma REST 响应需要先经选择导出。多次导出之间保持图层/组件名称和目标文件夹稳定；互不相关的设计放在不同文件夹。首个选中的画框定义根尺寸，其他屏幕填满同一视口，每个画框使用相同的参考尺寸。

<a id="figma-limits"></a>

### 限制与导出规模

一次导出最多 128 MiB、插件中 10,000 个展开节点、每组 1–128 个变体或屏幕、96 层嵌套源。嵌入 PNG 每条轴最多 8192 像素，总计 64 百万像素；缺失、损坏或尺寸过大的 PNG 会在导入器写入任何资产之前停止映射。

<a id="what-the-design-becomes"></a>

### 设计特性怎样映射

| 设计特性 | 生成的源 | 限制 |
| --- | --- | --- |
| 水平或垂直自动布局 | 框、内边距、间距、填充和对齐槽位，弹性间隔器 | 换行和负间距是近似处理；网格使用导出的位置；绝对定位的子项保留在框外 |
| 自由放置 | 逐轴锚点，用于最小值、最大值、居中、拉伸和缩放 | 坐标从自上而下转换为 DreamGUI 的 Y 轴向上空间 |
| 组件与实例 | 具有稳定实例域 ID 的可编辑子树 | 实例在本地展开；编辑主组件要在下次导出时才生效 |
| 组件集 | 每个组件集一个状态组，每个状态一个可见子项 | 当前实例保留覆盖；其他变体使用主组件内容；展开的变体内嵌套实例保持当前外观 |
| 点击导航与 Change to | 透明原生按钮，把点击路由到目标状态 | 选择所有目标后只采用第一个受支持的点击操作；外部或缺失的目标会被报告；其他触发器需手写 |
| 变量与样式 | 解析后的颜色、不透明度、间距、字符串和字号资源，命名排版样式 | 值是导出时模式的快照；改模式后要重新导出 |
| 文本 | 可编辑文本、字号、对齐、字距、行高、装饰与绘制 | 混合样式片段取第一个文本段；字体度量可能不同 |
| 填充与效果 | 矩形块、圆角、实线描边、渐变停靠点、内阴影和投影 | 渐变位置和阴影扩散为近似处理；复杂叶子图稿、矢量和图像填充使用 PNG；复杂容器保留子项和首个绘制 |

字体通过 **Project Settings ▸ Plugins ▸ DreamGUI Layered Document Import ▸ Font Map** 映射。查找时先试 `Family-Style`，再试 `Family`；没有条目时使用 **Default Font**（为空则用 DreamGUI 默认字体），并在报告里列出每个未映射的字体。文字由 DreamGUI 文字引擎按像素位置重绘，因此字体替换或行高度量不同时可能偏一两个像素，导入后要检查文字。见[文本排版、字体与富文本](../features/text.md)。

<a id="psd-and-psb"></a>

## PSD 与 PSB

使用同一个文件夹命令或 `DreamPsdImport`。导入结果是画布大小、居中的 `Widget` 根节点；图层按文档中的叠放顺序成为子节点（最下面的在前，即 `.dui` 绘制子节点的顺序），每个控件放在它覆盖的像素上并锚定到父节点左上角。

| 图层 | 变成 |
| --- | --- |
| 像素图层、智能对象 | `Image`，画图层像素的贴图，裁掉透明边 |
| 组 | 撑满父节点的 `Widget`；混合模式不是穿透或有不透明度时挂 `+ DreamLayerGroup`（隔离，不透明度给 `GroupOpacity`，混合模式给 `GroupBlendMode`） |
| 画板 | 画板大小的 `Widget`，内容裁到画板里 |
| 文字 | `Text`：内容、第一个样式段的字体（经字体映射）、字号、颜色、字距、行距、下划线、删除线、仿粗体/仿斜体、首段对齐；段落文字保留文本框，点文字放在它画出的像素上 |
| 实时矩形、圆角矩形、圆 | `RectBlock`：形状框、圆角、填充做 body、描边做边框（居中或外侧描边时框相应放大） |
| 非圆的实时椭圆 | 带椭圆裁剪遮罩的 `RectBlock` |
| 其他形状 | 画其渲染像素的 `Image`；文档没保存像素时用路径填充 |
| 纯色、渐变填充 | 铺满画布的 `RectBlock`；渐变画进 body 贴图 |
| 图案填充 | 平铺图案的 `Image` |

每个图层还会转换属性：不透明度变为 `RenderOpacity`（组为 `GroupOpacity`）；填充不透明度进入本体 alpha（图片 tint、文字颜色、RectBlock 的 body 与边框）；混合模式映射全部 27 种（线性减淡即 `Additive`）；剪贴映射 `bClipToBelow`；隐藏映射 `Visibility = Hidden`（关闭 *Import Hidden Layers* 则不导入隐藏图层）；像素蒙版成为读单通道蒙版贴图的裁剪遮罩（羽化与浓度烘进贴图，蒙版外为黑时用 `ClippingMargin` 把裁剪收窄到蒙版矩形）；矢量蒙版在是实时矩形、圆角矩形或椭圆时直接用裁剪形状，否则把路径填进蒙版贴图；组的蒙版对穿透组是容器裁剪遮罩，对隔离组是 `GroupMask`。打开 *Bake Layer Masks* 会把像素图层的蒙版乘进它的贴图，贴图更少但之后无法再改。

<a id="naming-conventions"></a>

### 命名约定

导入器读取图层名里的下列词（关闭 *Naming Conventions* 就按原名读）：

| 名字里写 | 作用 |
| --- | --- |
| `!skip` | 不导入该图层；写在组上则跳过整组 |
| `@Button`、`@Toggle`、`@Slider` | 给生成的控件加对应行为（`+ UIButton`、`+ UIToggle`、`+ UISlider`） |
| `#9(l,t,r,b)` | 像素图层按九宫格绘制，边距以像素计；`#9(n)` 四边相同，`#9(h,v)` 分别给水平与垂直 |

这些词会从生成的控件 id 中移除：`Play @Button #9(8,8,8,8)` 生成控件 `Play_psd12`。行为组件的细节见[控件库](../authoring/controls.md)。

<a id="editable-and-unimported-effects"></a>

### 可编辑效果与不导入的范围

对受支持的效果，导入器会构建图层样式：投影和内阴影、外发光与内发光、光泽、颜色与渐变叠加、纯色与渐变描边、无纹理的斜面。使用自定义混合、等高线或全局光照时请检查预览。

以下效果会从文档读出并列入报告，但不会生成 DreamGUI 功能：

- **基于图案的效果和带纹理的斜面**：报告会列出每个受影响图层上跳过的效果。
- **调整图层**：色阶、曲线、色相/饱和度、亮度/对比度、色彩平衡、黑白、照片滤镜、通道混合器、渐变映射、曝光度、自然饱和度、反相、色调分离、阈值；不生成节点。
- **文字变形**：变形的文字导成其像素的图片。

<a id="psd-limits"></a>

### PSD 的限制

- **颜色**：RGB 和灰度原样导入；索引色经颜色表；CMYK 与 Lab 按公式转成 sRGB，不读颜色配置文件，颜色接近但不完全一致；要准确就事先在制作软件里转成 RGB。16 位和 32 位文档降为 8 位（32 位是线性的，会编码成 sRGB）。
- **渲染目标上的正常混合**：屏幕空间按编码值混合正常图层，与文档自带合成图一致；画进渲染目标时在线性空间混合，半透明图层会略有不同。
- **文字样式段**：有多个样式段的文字整体采用第一段样式。
- **形状**：只有未变换的矩形、圆角矩形和椭圆是实时形状块；旋转或斜切的形状、直线、自定义形状、组合路径按像素绘制。
- **旧文档**：没有图层 id 时节点按图层位置命名，增删图层后再导入可能对错节点。

<a id="stylesheets-and-settings"></a>

## 样式表与导入设置

<a id="export-a-style-sheet"></a>

### 导出可复用的控件样式表

在内容浏览器文件夹上选择 **Import Figma Widget and Style Sheet…**，或在命令行加 `-StyleSheet`。它保留相同的控件与内联样式，并在蓝图旁额外创建一个名为 `SS_<Name>` 的独立 `UDreamUIStyleSheet`；预览会在输出日志中列出变体名。使用画板夹具并指定 `-Folder=/Game/UI` 时，结果是 `/Game/UI/SS_Board`。

| 样式表 | 来源 | 画板名称示例 |
| --- | --- | --- |
| `ButtonVariants` | 每个组件或实例面以及每个原型点击目标在可用时提供其纯色正常颜色、高度、统一圆角半径和完整四边内边距；集名称作为变体前缀 | `Mode_State_Off`、`Mode_State_On`、`Continue`、`Back` |
| `RichTextVariants` | 纯色文本绘制和字号；名称来自排版样式、字号变量或文本图层 | `Heading` |
| `BorderVariants` | 纯色变量或命名纯色绘制提供背景颜色 | `Ink` |

缺失字段会继承样式族默认值（含悬停和禁用颜色）；组件变体是单独命名的面，名称不代表交互状态；共享同一名称的不同值会带数字后缀。渐变、阴影和布局留在控件上。样式表不会修改项目设置。要在不切换项目样式表的情况下复用，可读取 `Sheet->ButtonStyle(TEXT("Continue"))` 并用 `StyleSource = Inline` 把解析后的样式应用到按钮；如果项目已经使用该表，控件可选 `StyleVariant = "Continue"`。已经存在的包或配置为项目默认值的路径总会被跳过（带 `-TakeDesign` 也一样）；要比较新修订版可在另一个文件夹运行可选导入。仅重新导入蓝图不会改动独立样式表。样式表的组织见[控件样式与样式表](../authoring/styles.md)。

<a id="import-settings"></a>

### 导入设置

**Project Settings ▸ Plugins ▸ DreamGUI Layered Document Import**（`UDreamPsdImportSettings`，存在 `DefaultEditor.ini`）：

| 设置 | 默认 | 含义 |
| --- | --- | --- |
| Font Map | 空 | PostScript 字体名或字族到 DreamGUI 字体资产的映射 |
| Default Font | DreamGUI 默认 | 未映射字体使用的字体 |
| Rasterize Text | 关 | 把所有文字图层导成其像素的图片 |
| Import Hidden Layers | 开 | 隐藏图层导入为隐藏；关闭则不导入 |
| Trim Transparent Pixels | 开 | 贴图裁掉透明边 |
| Naming Conventions | 开 | 读取 `!skip`、`@Button`、`@Toggle`、`@Slider`、`#9(...)` |
| Bake Layer Masks | 关 | 把像素图层蒙版乘进贴图 |
| Mask Feather Scale | 1 | 蒙版模糊 sigma = 羽化 × 此值 |
| Max Gradient Texture Size | 512 | 渐变贴图的最长边 |
| Handle Content Browser Import | 关 | 内容浏览器的 Import 把 `.psd` 导成 DreamUI 控件 |
| Blueprint Prefix | `WBP_` | 蓝图名 = 前缀 + 文档名 |

<a id="reimport-and-three-way-merge"></a>

## 重新导入与三向合并

重新导入不会写新的 `.dui`，而是在上次写入的文件上做合并，尽量保留你的改动。先保存编辑，把蓝图、纹理、源文件与清单一起保留；右键单击蓝图选 **Reimport Figma or PSD**。预览会比较**之前的设计、当前源文件和传入的设计**，输出日志列出所有变化与冲突；取消则资产和源文件都不变。

- **保留本地修改（KeepLocal，命令行 `-KeepLocal`）**：保留本地编辑；没有本地改动的属性仍采用设计变化；已移除的值和带本地编辑的节点受保护；本地删除的生成节点保持缺失。Figma 导入默认采用这一策略。
- **采用设计（TakeDesign，命令行 `-TakeDesign`）**：对生成属性采用设计值并恢复生成节点。较旧的 PSD 脚本默认采用设计值。两种选择都会保护绑定，并保留生成声明之外由作者写的代码行。
- 每个导入的 id 上保留 `_psd<number>` 后缀（Figma 节点也一样），这样图层改名后仍能识别。生成的资源、样式或状态组会在两个导入标记之间作为一个整体合并；图层样式也作为一个值。把附加逻辑放在这些标记之外。
- 生成源里的结构变化要自己检查，例如节点被重新指定类型或状态目标被删除；合并基于文本，无法为缺失目标推断替代项。
- 纹理从源文件重新生成。未使用的纹理仍留在磁盘上，报告会列出它们供你检查。
- 普通导入会在编译之前写入源文件和纹理，因此即使合并成功也要检查编译器错误；先用 `-DryRun` 预览更稳妥。

对于采用设计值的 PSD 重导入，还有几条具体规则：图层被删除时它的节点也删除，你嵌在该节点里的内容先移到父节点并列出；图层改名后节点用 `(was: OldId)` 改名，图表引用、绑定和动画轨道会跟着走；图层移动或换顺序时节点跟着移动，新图层节点插到文档中的位置；你添加的节点位置不变。生成节点上由导入器写的行（位置、不透明度、可见性、剪贴、混合模式、裁剪遮罩、笔刷、RectBlock 的 body/边框/圆角、文字属性、图层组属性）改写成新值或删除，其余每一行都是你的；你改成绑定（`<-`）的行会保留并列出；你删掉的生成节点会回来并列出，想彻底不导入就在图层名里写 `!skip`；根节点位置只在第一次导入时写；上次生成这次不用的贴图会列出并留给你删。PSD 重导入使用设计器写回同一个文本补丁器，所以文件保留其格式、注释和你添加的一切。

<a id="dreampsdimport-commandlet"></a>

## 命令行：DreamPsdImport

```powershell
UnrealEditor-Cmd.exe <project> -run=DreamPsdImport -Psd=<file> [-Folder=/Game/UI] [-Name=<name>] [-Dui=<file>]
    [-NoBlueprint] [-NoSave] [-DryRun] [-Dump] [-Report=<file>] [-KeepLocal | -TakeDesign]
```

至少提供 `-Figma=<file.figma.json>`、`-Psd=<file>` 或 `-WriteSample=<file>` 之一，否则退出 `1`；成功返回 `0`，失败返回 `1`。Figma 用 `-Figma=` 指定 `.figma.json`，PSD/PSB 用 `-Psd=`。其他选项：

| 选项 | 作用 |
| --- | --- |
| `-Folder=<dir>`、`-Name=<name>`、`-Dui=<file>` | 控制蓝图/纹理的输出目录、资产名与生成 `.dui` 的目标路径 |
| `-DryRun` | 在内存中映射并合并，只报告会写什么，不写任何东西 |
| `-Dump` | 打印读取器眼中的文档（每个图层、种类、数据块和蒙版），不导入 |
| `-Report=<file>` | 写出报告；不会自动写 |
| `-KeepLocal` / `-TakeDesign` | 选择冲突策略；二者选一 |
| `-StyleSheet` | 额外生成独立 `SS_<Name>` 样式表 |
| `-NoBlueprint`、`-NoSave` | 控制是否创建蓝图、是否保存 |
| `-WriteSample=<file>` | 写出一份覆盖导入器各项功能的小示例文档 |

Figma 预览示例（路径用绝对路径，PowerShell 中把编辑器与项目路径分别放在 `$EditorCmd`、`$Project`）：

```powershell
$ErrorActionPreference = 'Stop'
$Source = (Resolve-Path -LiteralPath 'Plugins/DreamGUI/Tools/Figma/Board.figma.json').Path
$Report = Join-Path $PWD 'Board-preview.txt'
& $EditorCmd $Project -run=DreamPsdImport "-Figma=$Source" -Folder=/Game/UI -DryRun -KeepLocal "-Report=$Report" -unattended -nullrhi
if ($LASTEXITCODE -ne 0) { throw "Design preview failed ($LASTEXITCODE)" }
```

`-DryRun` 只在内存里映射与合并；报告包含建议的源文件路径。去掉 `-DryRun` 才创建纹理、写文件并编译蓝图。用相同路径重跑同一命令即重新导入。`-WriteSample=<file>` 会写一份小文档，包含整体淡出的组、带描边的圆角面板、文字、剪贴、九宫格 `@Button`、带蒙版的图片、滤色混合的光晕、调整图层和投影，可用来试各条映射。导出器自身可用 `node Tools/Figma/test.cjs` 检查；编辑器自动化筛选器 `DreamGUI.Psd` 覆盖两种文档格式，包括读取嵌入图像、构建示例树和合并新修订，见[运行自动化测试与提交前检查](automation-tests.md)。

<a id="limits-and-recommendations"></a>

## 限制与建议

- **Figma**：只接受本地选择导出的 `DreamGUI.Figma/1`，不支持直接调用云端 API、实时同步或双向编辑；一次导入的规模上限见上文。自动布局的换行、负间距、网格位置和复杂效果都是近似。
- **PSD/PSB**：颜色转换不读配置文件、正常混合在渲染目标中为线性空间、多段文字取首段、复杂形状按像素绘制、旧文档无图层 id 时依赖位置。图案效果、纹理斜面和调整图层不导入。
- **字体与排版**：未映射字体回退到默认字体并列入报告；字体替换或行高度量差异可能导致一两个像素偏移；文字效果与自动布局是近似，导入后要在编译器和实际画面里检查。
- **出错时**：导入失败先看输出日志和报告；编译问题按 DUI 码查[诊断](../diagnostics/index.md)。`-DryRun` 是便宜的第一步，写完文件后的编译错误需要另查，因为写文件发生在编译之前。
