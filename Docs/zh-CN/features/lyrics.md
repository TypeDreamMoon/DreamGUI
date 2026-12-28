---
title: "歌词"
description: "用 UDreamLyricsView 把 LRC 或 TTML 做成逐词点亮、弹簧驱动的歌词视图：组件挂在哪里、怎样由音频时钟驱动、解析库与数据结构、分档参数默认值，以及 1.1.0 的边界。"
---

`UDreamLyricsView` 是 `DreamGUIExtensions` 里的行为组件。插件称它是 Apple Music 式歌词视图：每行歌词是一个 `UDreamText`，当前行停在视图的固定高度上，其余行由弹簧带着上下滑动；正在唱的词通过文本的填充通道逐个点亮，离当前行越远的行越柔、越淡。

把组件加在“歌词框”那个控件上：控件的宽度收拢歌词行的宽度，高度是可见区域。歌词行、译文行都由组件自己创建和销毁，不需要预先在层级里摆文本。

它本身不是视觉，也没有 `.dui` 视觉标签。在蓝图里添加这个组件，或在 C++ 里调用 `AddComponent<UDreamLyricsView>()`。

<a id="look-and-draw"></a>

## 外观与绘制

- **一行一个文本控件**：每行歌词生成一个 `UDreamText` 子控件，横向拉伸到歌词框宽度减去两侧 `HorizontalPadding`，纵向高度取该行文本的首选高度；有译文且 `bShowTranslation` 打开时，译文另起一个文本控件，排在该行下方。
- **当前行固定**：当前行的顶部放在 `ActiveLineAnchor`（视图高度的比例）处，其它行按行高与 `LineSpacing` 排在它上下。当前行切换时，所有行重新计算目标位置。
- **弹簧运动**：位置和缩放各用一套 `FDreamSpringParams`（`Mass`、`Stiffness`、`Damping`）。弹簧在飞行中改目标会保留速度，所以切换当前行时，歌词行是接着原来的速度滑过去，而不是从静止重新起步。弹簧的推进与静止判定见[动画：Tween、Timeline、Motion、视觉状态](animation.md)。
- **填充点亮**：被唱到的词用 `UDreamText` 的填充通道（`SetFillProgress`、`SetFillSegments`、`ClearFillSegments`）区别点亮部分和未点亮部分。这一效果属于 `TextStyle`（`FDreamTextStyle`）的内置着色器绘制，需要距离场字体并开启 *Use Built-in UI Shader*；换成不经过内置着色器的自定义材质后，填充和发光都不会出现，细节见[文本排版、字体与富文本](text.md)。
- **远近层次**：非当前行缩到 `InactiveScale`；当前行不透明，已唱过的行用 `SungAlpha`，未唱的行用 `InactiveAlpha`；离当前行每远一行，`TextStyle.FaceSoftness` 增加 `BlurPerLine` em，最多加到 `BlurMaxLines` 行。
- **第二声部（对唱）**：`bSecondary` 的行右对齐，行控件枢轴改到右侧；和声行（`bBackground`）按 `BackgroundLineScale` 缩小。

<a id="entry-points"></a>

## 入口

<a id="view-members"></a>

### 视图上的成员

| 成员 | 作用 |
| --- | --- |
| `SetLyrics(const FDreamLyrics&)` | 换歌词。只保存数据并把行、当前行重置，行控件要到下一次 `Tick` 才重建。 |
| `LoadLRC(const FString&)` / `LoadTTML(const FString&)` | 解析并换歌词的便捷入口，返回是否解析成功。失败时保留旧歌词；`LoadTTML` 会把解析器的错误以 Warning 写进 `DreamGUI` 日志类别，`LoadLRC` 不提供错误文本。 |
| `RebuildLines()` | 立刻按当前 `Lyrics` 销毁并重建行控件。`SetLyrics` 之后由 `Tick` 自动调用，也可以手动调用。 |
| `SetTime(float)` / `GetTime()` | 音频时钟驱动入口。时间为秒，负值按 0 处理；播放位置由它和自走模式共同决定。 |
| `Seek(float)` | 设置时间并让下一帧直接吸附布局与透明度，不做滑动动画；适合拖动进度条、点歌词跳转。 |
| `Play()` / `Pause()` / `bPlaying` / `PlaybackRate` | 自走模式。`bPlaying` 默认 `false`，也就是默认由外部时钟驱动；`Play()` 只把 `bPlaying` 置为 `true`，之后每帧按 `DeltaTime * PlaybackRate` 前进。 |
| `OnActiveLineChanged` | 当前行变化时广播的委托（`FDreamLyricsLineChangedEvent`），参数是新的行号；往回跳到第一行之前时会得到 `INDEX_NONE`，即 `-1`。 |
| `GetActiveLineIndex()` / `GetLineCount()` / `GetLineText(int32)` | 查询当前行、行数，以及某行对应的 `UDreamText*`；行号无效时 `GetLineText` 返回 `nullptr`。 |

`Seek`、`SetTime` 只管时间；要改歌词文本、字体、字号或译文开关，请重新调用 `SetLyrics` / `RebuildLines`（见下文限制）。

<a id="parsing-library"></a>

### 解析库与数据结构

解析函数在 `UDreamLyricsLibrary`（`UBlueprintFunctionLibrary`）上，不在视图上；视图的两个 `Load*` 只是“解析 + `SetLyrics`”。

| 函数 | 说明 |
| --- | --- |
| `ParseLRC(Text, OutLyrics)` | 解析 LRC / 增强 LRC，至少得到一行时返回 `true`；没有错误输出参数。 |
| `ParseTTML(Xml, OutLyrics, OutError)` | 解析 Apple Music / AMLL 风格的 TTML；失败时把原因写进 `OutError` 并返回 `false`。 |
| `ParseTime(Text, OutSeconds)` | C++ 辅助函数，不是蓝图节点。接受 `hh:mm:ss.mmm`、`mm:ss.mmm`、`ss.mmm`、`123ms`、`1.5s` 等写法。 |

解析结果是下面三个结构体，可以在 C++ 或蓝图里直接读写，再交给 `SetLyrics`：

| 类型 | 字段 | 说明 |
| --- | --- | --- |
| `FDreamLyrics` | `Lines` | 全部行；`FindLineAtTime(Time)` 返回最后一个已开始的行，没有则 `INDEX_NONE`（它不跳过和声行）。 |
| `FDreamLyricLine` | `Words`、`StartTime`、`EndTime`、`Translation`、`Roman`、`bSecondary`、`bBackground` | `GetText()` 把词的文本依次拼起来；`Duration()` 是起止时间差。`Translation` / `Roman` 是译文与注音；`bSecondary` 是第二声部；`bBackground` 是和声行。 |
| `FDreamLyricWord` | `Text`、`StartTime`、`EndTime` | 一个词或音节；`Duration()` 是起止时间差。 |

<a id="input-formats"></a>

## 两种输入格式

<a id="lrc"></a>

### LRC 与增强 LRC

- 一行以 `[mm:ss.xx]` 开头，后面是正文；同一段正文前可以写多个时间标签，例如 `[00:12.00][00:40.00]chorus`，解析成两行。
- 其它方括号标签（`[ar:...]`、`[ti:...]` 等）当作元数据跳过；没有任何有效时间标签的文本行直接忽略。
- 增强 LRC 在正文里用 `<mm:ss.xx>` 标词起点，例如 `[00:14.20]<00:14.20>Hel<00:14.60>lo`；没有词内时间标签的歌词行整体算一个词，时间覆盖整行。
- 行结束时间取下一行的开始时间，最后一行是开始时间加 5 秒；词没有结束时间时取下一个词的开始时间，最后一个词取行结束时间。
- LRC 不携带译文、注音、第二声部和声信息，对应字段保持为空或 `false`。

```text
[00:12.00]Hello
[00:14.20]<00:14.20>Hel<00:14.60>lo
```

<a id="ttml"></a>

### TTML

- 输入必须是包含 `<body>` 的 TTML；没有 `<body>` 时 `OutError` 为 `no <body>`。注释、处理指令、声明或标签未闭合等 XML 错误也会经 `OutError` 返回。
- `<p begin end>` 是行，`<span begin end>` 是词。一个 `<p>` 里找不到带时间的词时，它的文本整体变成一个覆盖该行起止时间的词。
- 主声部由 `<head>` 里第一个 `<agent>` 的 `xml:id` 决定；`<p>` 的 `ttm:agent` 与它不同时，该行 `bSecondary=true`。
- 和声用 `<span ttm:role="x-bg">`。它不会混进当前行，而是在父行之后生成一条独立的 `bBackground=true` 行，时间按自己的 `begin` / `end` 读，缺省时沿用父行起止或首末词的时间。
- `ttm:role="x-translation"` 的 span 写入 `Translation`，`ttm:role="x-roman"` 写入 `Roman`；两者都不作为歌词词参与点亮。
- 词缺 `begin` / `end` 时用行的起止时间兜底；解析结束后按 `StartTime` 稳定排序；至少得到一行返回 `true`。
- 元素嵌套上限是 256 层；更深的结构解析失败并给出错误，不会耗尽调用栈。

```xml
<p begin="00:00:12.000" end="00:00:16.000">
  <span begin="00:00:12.000" end="00:00:12.500">Hel</span>
  <span begin="00:00:12.500" end="00:00:13.000">lo</span>
  <span ttm:role="x-translation">你好</span>
</p>
```

<a id="timing-and-fill"></a>

## 时间、当前行与填充

<a id="active-line"></a>

### 当前行与布局

- 当前行是**最后一个已经开始（`StartTime <= CurrentTime`）的非和声行**；第一行开始之前是 `INDEX_NONE`。和声行永远不会成为当前行，但仍参与排版、错开和填充。
- 行高由文本的首选高度决定，有译文时再加上译文的首选高度；相邻两行之间隔 `LineSpacing`。所有行的位置都相对当前行计算，让当前行顶部正好落在 `ActiveLineAnchor` 处。
- 当前行切换后的目标：当前行缩放为 1，其它行缩放到 `InactiveScale`；位置目标改变的行按与当前行的距离延迟启动，延迟为 `StaggerSeconds * min(距离, StaggerMaxLines)`。
- 透明度按 `AlphaSmoothing` 平滑：正常帧的插值系数约为 `DeltaTime / AlphaSmoothing * 3`（钳到 0..1）；当前行的目标为 1，已唱过的行为 `SungAlpha`，未唱的行为 `InactiveAlpha`。
- 柔化程度按与当前行的距离分档，每档改变时把 `TextStyle.FaceSoftness` 重设为 `原值 + BlurPerLine * min(距离, BlurMaxLines)`，并同时写给译文文本。

<a id="fill"></a>

### 逐词填充与重音

- 一行处于自己的时间窗 `[StartTime, EndTime)` 且带词时，每个词得到一段填充区间：按“字符下标”定位到词的起止码位（代理对算一个字符），词内进度是 `(CurrentTime - 词开始) / 词时长`，钳到 0..1；进度为 0 或 1 的词也会保留在区间里。
- 行不在时间窗内时，整行用 `SetFillProgress`：时间还没到行结束得 0，唱到或超过行结束得 1；之前用过的分段会先清掉。
- 有时长的词（`Duration >= EmphasisMinDuration`，默认 1 秒）在唱到一半时获得额外辉光：`GlowBoost = EmphasisGlowBoost * sin(进度 * π)`，进度在 0 和 1 时回到 0、在 0.5 时最大。`GlowBoost` 会按比例加到 `TextStyle.GlowWidth` 上（1 表示宽度翻倍），默认 `EmphasisGlowBoost = 3`，因此峰值处辉光宽度约为原来的 4 倍。
- 组件默认给 `TextStyle` 设置一层很淡的常驻辉光：`GlowColor = (255, 255, 255, 110)`、`GlowWidth = 0.05`、`GlowPower = 2.0`；未点亮的填充部分由 `FillDimAlpha = 0.35`、`FillFadeWidth = 0.25` 控制。这些都可以在组件的 `TextStyle` 里改。

<a id="idle-settle"></a>

### 暂停后的收敛

自走或外部时钟停下、布局也已吸附后，每帧不再变化：距离最后一帧超过 `AlphaSmoothing * 4 + 0.25` 秒（默认 1.25 秒）后，组件跳过整段更新，只保留 Tick 空转。调用 `SetTime`、`Seek`、`Play` 或重建行会重新唤醒它；暂停时拖动时间轴因此仍会立即生效。

<a id="parameters"></a>

## 分档参数

以下为 1.1.0 头文件默认值；带范围的是编辑器 Clamp。

| 组 | 属性 | 默认 | 作用 |
| --- | --- | --- | --- |
| 内容 | `Lyrics` | 空 | 当前歌词数据，通常由 `LoadLRC` / `LoadTTML` / `SetLyrics` 写入。 |
| 内容 | `Font` | 空 | 歌词字体；为空时沿用文本的默认字体（项目设置里的默认字体）。 |
| 内容 | `FontSize` | `36` | 主歌词字号，最小 1；和声、译文在此基础上再乘缩放。 |
| 内容 | `BackgroundLineScale` | `0.7` | 和声行字号相对 `FontSize` 的比例（0.1–1）。 |
| 内容 | `TextColor` | 白色 | 行文本颜色。 |
| 内容 | `TextStyle` | 见上文 | 填充、描边、下衬、发光等样式；组件构造时写入歌词用的填充与常驻辉光默认值。 |
| 内容 | `EmphasisGlowBoost` | `3` | 长词重音时额外加到发光宽度上的比例，最小 0。 |
| 内容 | `EmphasisMinDuration` | `1` 秒 | 词时长达到它才会得到重音辉光，最小 0。 |
| 内容 | `bShowTranslation` | `true` | 是否给带译文的行创建译文文本控件。 |
| 内容 | `TranslationScale` | `0.6` | 译文字号相对 `FontSize` 的比例（0.1–1）。 |
| 布局 | `ActiveLineAnchor` | `0.25` | 当前行顶部在视图高度中的位置，从顶部往下算（0–1）。 |
| 布局 | `LineSpacing` | `24` | 相邻两行之间的间距，最小 0。 |
| 布局 | `HorizontalPadding` | `16` | 行文本左右各留出的边距，最小 0；行宽为视图宽度减两倍该值。 |
| 运动 | `PositionSpring` | `(1, 120, 18)` | 行位置弹簧的 `Mass / Stiffness / Damping`。 |
| 运动 | `ScaleSpring` | `(1, 150, 20)` | 行缩放弹簧的 `Mass / Stiffness / Damping`。 |
| 运动 | `StaggerSeconds` | `0.04` | 离当前行每多一行的启动延迟，最小 0。 |
| 运动 | `StaggerMaxLines` | `8` | 延迟累加到多少行后不再增加，最小 0。 |
| 运动 | `InactiveScale` | `0.92` | 非当前行的缩放（0.1–1）。 |
| 运动 | `InactiveAlpha` | `0.55` | 未唱到的非当前行透明度（0–1）。 |
| 运动 | `SungAlpha` | `0.35` | 已唱过的非当前行透明度（0–1）。 |
| 运动 | `BlurPerLine` | `0.04` em | 每远一行增加的 `FaceSoftness`，最小 0；0 关闭柔化。 |
| 运动 | `BlurMaxLines` | `4` | 柔化累加的最大行数，最小 0。 |
| 运动 | `AlphaSmoothing` | `0.25` 秒 | 透明度大约收敛到这个时间，最小 0.01 秒。 |
| 播放 | `bPlaying` | `false` | 是否自走；默认关闭，由 `SetTime` 驱动。 |
| 播放 | `PlaybackRate` | `1` | 自走时的播放倍率，最小 0。 |

<a id="setup"></a>

## 接入步骤

1. 在建好的控件蓝图里选一个控件当歌词框；给它一个明确的宽高，宽度决定歌词行的换行宽度，高度决定可见范围。在蓝图里添加组件 `UDreamLyricsView`，或在 C++ 里 `AddComponent<UDreamLyricsView>()`。
2. 按需设置字体、字号、`TextStyle`、当前行锚点和运动参数；用 `LoadLRC` / `LoadTTML` 载入歌词文本（文本来自你的资源或网络，组件只接收字符串），也可以先 `UDreamLyricsLibrary::Parse*` 再改词时间后 `SetLyrics`。
3. 保持 `bPlaying = false`，在音频时钟每帧更新时调用 `SetTime(当前播放秒数)`；不要既 `Play()` 又每帧 `SetTime`，那样两者会叠加。
4. 预览或没有音频系统时调用 `Play()`，用 `PlaybackRate` 调整速度、`Pause()` 暂停；点歌词跳转用 `Seek(秒)`，不要用 `SetTime` 期待它跳过动画。
5. 需要跟随当前行做外部效果时绑定 `OnActiveLineChanged`（事件绑定的写法见[事件路由、绑定与 ViewModel](../authoring/bindings.md)）；需要单独修改某行文本或样式时用 `GetLineText(行号)` 取到 `UDreamText*`。

```cpp
// 给歌词框控件加组件（蓝图里用 Add Component 也可以）
UDreamLyricsView* View = Frame->AddComponent<UDreamLyricsView>();
View->LoadLRC(LrcText);          // 或 View->LoadTTML(TtmlXml);

// 音频时钟每帧更新；默认 bPlaying=false，不需要调用 Play
View->SetTime(AudioSeconds);
```

<a id="limits"></a>

## 限制与排错

- **解析失败保留旧歌词**：`LoadLRC` 失败没有错误文本可读；`LoadTTML` 会在 `DreamGUI` 日志类别打印 Warning，内容来自 `OutError`（例如 `no <body>` 或 XML 读取器的错误）。两者的解析结果都要求至少一行；TTML 嵌套超过 256 层会失败。
- **注音不显示**：`FDreamLyricLine::Roman` 会被 TTML 解析出来，但视图只给 `Translation` 建译文文本控件，不显示 `Roman`；`bShowTranslation` 关闭或有译文为空时，译文控件根本不会创建。
- **运行期改外观属性要重建**：在编辑器里改组件属性会标脏并在下一次 Tick 重建；在运行时直接改 `Font`、`FontSize`、`BackgroundLineScale`、`TextColor`、`bShowTranslation` 不会自动重建，改完要调一次 `RebuildLines()`。`SetTime` / `Seek` 只改时间。
- **填充与发光依赖内置文本着色器**：需要距离场字体和有效的 `TextStyle` 内置绘制；换成自定义材质后歌词仍会按时间切行、移动，但不会有逐词点亮和重音辉光。另见[文本排版、字体与富文本](text.md)。
- **中日韩断行**：行文本固定用 `CJKDictionary` 短语换行并允许纵向溢出；打包时 ICU 需带 CJK 词典，否则会静默退回逐字换行，结果可能不是你想要的分词断行。
- **没有虚拟化**：每一行（以及每一条译文）都是一个独立的 `UDreamText` 子控件，重排和填充每帧遍历所有行。歌词行数很多时控件数与绘制调用随之增加，不要每帧重建。
- **手动子控件的边界**：组件只销毁和重建自己创建的行控件；不要依赖往同一个歌词框里塞自己的行来排版，组件的行高、间距和当前行定位只计算它自己的行。
- **`OnActiveLineChanged` 只在变化时广播**：`SetLyrics` 重置当前行不会主动广播；歌词为空或第一行未开始时索引为 `INDEX_NONE`，使用前先判断；`GetLineText` 对无效行号返回空，也要先检查。
- **模块来源**：这份组件与解析库的版权头是 `2026-Present TypeDreamMoon`，是插件里少数不来自上游 LexUI 的模块，并非上游旧控件的移植；以本页和 [API 参考](../Reference/index.md) 为准。
