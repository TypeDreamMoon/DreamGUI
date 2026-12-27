---
title: 发布多语言文本
description: 收集静态标签，预烘焙常用距离场，测试翻译后的文本框，并制作竖排栏、注音、内联控件和显式字符显现。
---

标签会在默认的[字体设置](fonts-and-packaging.md#cold-text-on-android)下立即绘制。请先采用这一行为。如果大型页面一次引入许多新字形，请在烘焙前预烘焙常用字形，并在加载画面期间安装它们。请将字体文件及其后备字体保留在构建中。玩家名称、聊天、后续翻译以及任何其他未缓存的文本仍然需要它们。

<a id="collect-and-measure"></a>

## 收集与测量

在烘焙之前的构建步骤中，针对每种游戏语言和每个 MTSDF 字体族运行一次 `DreamGlyphBake`。请使用绝对文件路径和已保存 Unreal 资产的对象路径。此 PowerShell 示例假定 `$Editor`、`$Project` 和 `$Root` 分别指定命令行编辑器、项目文件和项目目录。

```powershell
foreach ($Language in 'en', 'ja', 'zh-Hans') {
    & $Editor $Project -run=DreamGlyphBake "-culture=$Language" -unattended -NullRHI `
        "-Dui=$Root/DreamSource/UI" "-Rows=$Root/Build/Labels.tsv" `
        "-Table=/Game/UI/ST_Menu.ST_Menu" "-Blueprint=/Game/UI/WBP_Menu.WBP_Menu" `
        "-Out=$Root/Content/Glyphs/$Language.dgp" -Limit=256 -Strict
    if ($LASTEXITCODE -ne 0) { throw "Text checks failed for $Language" }
}
```

所有源开关单独来看都是可选的。至少提供一个非空源。每个开关都接受以逗号分隔的列表。使用 `-Font=/Game/UI/F_Menu.F_Menu` 为不同字体分别运行作业。省略它时使用项目的默认字体。

| 源 | Commandlet 读取的内容 |
| --- | --- |
| `-Dui=` | 一个文件或一个递归搜索的目录。样式库和资源库可以省略根。控件类仍然需要其层级结构。解析器读取字面属性字符串，包括列表和映射值、组件、样式及资源值。这有意包含了一些非显示字符串。绑定不会执行。对本地化值，请使用已编译资产或已翻译的行。 |
| `-Table=` | 一个 String Table 资产。每个键都会按进程区域性查找为本地化的 `FText`。收集前加载游戏的本地化资源。缺失的翻译可以回退到源字符串。 |
| `-Blueprint=` | 控件模板和生成的类默认值上的直接 `FText` 字段，再加上已保存的 `UDreamText` 视觉对象，包括其在所选字体族中的大小、语言、字体样式、富文本数据和注音。它不会生成屏幕、执行图表或解析父级约束。 |
| `-Rows=` | 针对实际可用内容区域（已去除边距）的 UTF-8 制表符分隔测量值。使用这些测量值进行适配检查。 |

七列分别为语言、源 ID、字号、宽度、高度、标志和内容。请使用引擎解析出的确切语言，或使用 `*` 表示所有语言。尺寸为零表示没有适配限制。使用 `plain`、`wrap`、`rich`、`vertical` 或诸如 `rich+wrap` 的组合。内嵌换行符写作 `\n`。注释以 `#` 开头。示例中包含真正的制表符。

```text
#culture	id	size	width	height	flags	text
en	Menu.Start	24	144	44	plain	Start
ja	Menu.Start	24	144	44	plain	はじめる
zh-Hans	Intro	28	180	110	vertical+wrap	风吹过夏天
*	Shop	22	240	64	rich+wrap	<b>24</b> / 100
```

首先检查 `<output>.dgp.tsv` 的语言列。报告会为每个源给出行数或列数、测得的宽度和高度、溢出情况以及不同的缺失码点。它测量布局框，不包括绘制效果。字形索引为零时，会针对其输入元素进行报告。对于多码点簇，还要检查原始序列。当任一行溢出或缺少字形时，`-Strict` 会在写入报告后返回 2。现有包保持不变。任何非零结果都应停止构建。输入、栅格化和文件错误返回 1。

`-Limit=N` 保留 N 个最常用的已塑形字段。为零或省略时包含全部。该过程会统计所提供源中的出现次数，因此在排名很重要时，避免重复提供同一源。完整字符串会保留上下文形式、连字以及特定文化的回退选择。包中包含每个所包含字面和字形的原始四通道像素及度量信息。其大小限制为 256 MiB。彩色表情符号和依赖大小的微调覆盖范围仍保持动态生成。分发包之前请检查字体许可证。

<a id="install-warm-and-inspect"></a>

## 安装、预热与检查

将包目录作为 UFS 暂存。在项目的 `Config/DefaultGame.ini` 中，将此条目添加到现有的打包配置节。

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsUFS=(Path="Glyphs")
```

在游戏线程上调用蓝图函数 **Load Glyph Pack** 和 **Warm Text**。C++ 包含 `Core/Text/DreamGlyphPack.h`。传入标签所使用的同一个距离场字体资产。

```cpp
int32 Inserted = 0;
const bool bLoaded = UDreamGlyphLibrary::LoadGlyphPack(
    Font, TEXT("Glyphs/ja.dgp"), TEXT("ja"), Inserted);
const int32 Misses = UDreamGlyphLibrary::WarmText(Font, PlayerTitle, TEXT("ja"), 32.f);
```

空语言使用当前语言。在安装其包之前切换区域性。加载器会在插入前检查格式、校验和、语言、栅格设置以及所用字面的字节。现有和待处理字段保留其单元格。如果插入耗尽图集空间，较早的插入仍可使用，并且函数返回 false。`Inserted` 给出实际计数。安装是同步的，并会读取整个包。请避免在打开菜单的那一帧执行安装。常规图集预算和刷新策略仍然适用。之后被逐出的字段可以正常重新生成。

`WarmText` 通过常规塑形和项目的工作线程预算提交字符串。返回时，未命中项可能仍处于待处理状态。可见文本保留其首帧预览。切勿在显示标签的那一帧等待工作线程。

在打开页面前后运行 `DreamGUI.Memory Json`。每种字体都会报告生命周期内由缓存服务的字段查找（`fieldHits`，包括预览）、未缓存请求（`fieldMisses`）、成功导入的单元格（`bakedGlyphs`）以及当前工作线程作业（`pendingGlyphs`，包括颜色和覆盖范围）。`fieldGlyphs` 统计驻留字段。比较同一交互过程中的计数器差值，并对照设备预算检查图集的 CPU 和 GPU 字节数。

<a id="author-labels"></a>

## 制作标签

- **注音。** 启用富文本，并为标签设置 `<City>東京</City>`。将 `RubyReadings` 映射条目 `City` 设置为 `とうきょう`，或使用 `SetRubyReadings`。纯文本注音使用相同字体和标签语言，字号为 45%，并缩小以适应跨度。它位于水平文本上方，并位于栏的右侧。非空映射每行预留 0.65 em。跨行的跨度会在第一段上方显示其注音。使用简短且不重叠的标签。注音字形不会增加正文的字符事件或光标停靠点。
- **竖排栏。** 使用 `SetVerticalText(true)` 设置 `VerticalText`。栏沿可用高度向下排列，并向左侧换行。拉丁字符也保持直立。此显示模式使用水平字体形式。垂直 OpenType 替代形式、垂直下划线和删除线、垂直可编辑字段以及旋转的拉丁文本段均不在其范围内。栏和注释在发生更改时会执行完整布局。普通水平标签仍保留增量路径。
- **内联控件。** 在富文本图像数据中，将 `Action` 条目的 `WidgetClass` 设置为 Dream 按钮或自定义 Dream 用户控件。为 `WidgetSize` 指定所需的宽高比。使用 `<img=Action,30/>` 分配一个高 30 单位的槽位。子控件通过常规层级处理输入和焦点。重排时，相同的槽位、类和名称会保留该实例。移除槽位会销毁子控件。避免递归控件类。没有控件类的条目仍使用精灵帧。
- **显式显示。** 使用 `A<Word>BC</Word>D`，并在附加标签首次绘制前对其调用 `SetCharacterReveal("Word", 0, 4)`。将第二个参数从 0 推进到 2，使 B 和 C 淡入并升起，同时 A 和 D 保持可见。`None` 作用于整个标签。名称会选择第一个匹配的标记。不会自动启动时钟。`OnCharacterShownBP` 和原生的 `OnCharacterShown` 按视觉顺序报告每个新完成显示的元素，并附带其从 0 开始的可见索引和布局源偏移。向后定位是静默的，重放会再次触发事件。空白、内联子项和 ruby 读音独立于该显示效果。这是一种视觉效果。如果隐藏的链接必须不可访问，请单独禁用交互。`ClearCharacterReveal` 和替换文本会恢复标准渲染。

<a id="input-and-release-checks"></a>

## 输入与发布检查

保持可编辑字段水平。`UUITextInput` 会注册 Slate 输入法上下文，并将插入符边界投影到桌面像素。带标记的组合文本有自己独立的下划线和撤销步骤。在需要虚拟键盘的平台上，在字段上选择焦点触发方式和关闭策略。手柄上配置的接受键会提交编辑。用于开始编辑的按键的重复输入会被忽略。仅靠控制器无法提供桌面字符输入键盘。

运行 `DreamGUI.Text.GlyphPack`、`DreamGUI.Text.Production` 和 `DreamGUI.Text.FirstFrame`。还要针对组合输入、Tab、方向键、禁用的控件和缩放后的命中目标测试 `DreamGUI.TextInput` 和 `DreamGUI.RichText`。设备检查仍然很重要。在缩放后的显示环境中，组合输入一个 CJK 与拉丁字符混合的字符串，移动并取消一个候选，再提交并撤销一次。在手柄上进入并退出一次编辑，重排后导航到内联控件并确认一次。验证目标包包含 [ICU 数据和字体文件](fonts-and-packaging.md)，并在实际目标上比较冷打开和预热打开。
