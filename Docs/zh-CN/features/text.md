---
title: "文本排版、字体与富文本"
description: "DreamGUI 的文本系统参考：盒模型与溢出策略、换行和 Best Fit、富文本标签与过滤、字体资产类型，以及回退、彩色 emoji、ICU 断行和 1.1.0 的命中变化。"
---

`UDreamText` 是文本视觉，`.dui` 里的 `Text` 节点和控件库的 `UDreamRichTextBlock` 都建立在它之上。它与 UMG 的 `TextBlock` 最大的不同是**盒模型优先**：矩形是先写出来的，文字再按对齐方式排进盒子；放不下时由溢出策略决定怎么处理，而不是让盒子跟着文字长大。字体、字形包和打包流程见[字形包、字体排查与打包](glyph-packs.md)。

<a id="box-model"></a>

## 盒模型：先有矩形，再排文本

文本的矩形、锚点和枢轴由控件树决定；文本只在矩形减去 `Margin` 后的内容盒里对齐和换行。文本属性既可以写在 `.dui` 的 `Text` 节点上，也可以在细节面板中编辑；`UDreamRichTextBlock` 走同一套盒模型和字体能力。

<a id="defaults"></a>

### 关键默认值

| 属性 | 默认 | 说明 |
| --- | --- | --- |
| `FontSize` | `16` | 编辑器 Clamp 为 `2..500`；栅格字体仍受字号上限 200 约束 |
| `HAlign` / `VAlign` | `Center` / `Middle` | 水平取 `Left`、`Center`、`Right`、`Justify`；垂直取 `Top`、`Middle`、`Bottom` |
| `OverflowType` | `VerticalOverflow` | 见下表 |
| `Margin` | `0` | `FMargin`，在矩形内四边留白 |
| `LineHeightPercentage` | `1.0` | 只缩放行间距，不缩放字形 |
| `WrapTextAt` | `0.0` | 小于等于 0 时使用内容盒宽度 |
| `bAutoWrapText` | `false` | 让非 `VerticalOverflow` 策略也换行 |
| `bBestFit` | `false` | 缩小字号以放进内容盒 |
| `BestFitMinSize` | `8.0` | 最小可缩到的字号，ClampMin 为 `1.0` |
| `MinDesiredWidth` | `0.0` | 向按内容定尺寸的父级报告的最小宽度 |
| `bRaycastTarget` | `false` | 1.1.0 起文本默认不接收指针命中 |
| `bUseKerning` / `bLigatures` | `true` / `true` | 字距调整与标准/上下文连字 |
| `FontSpace` | `(0, 0)` | X 为字距加量，Y 为在行高比例之上叠加的固定行距 |
| `TabSize` | `8.0` | 以当前字号的空格宽度计的制表位；`0` 让 Tab 不占位 |
| `bUnderline` / `bStrikethrough` | `false` / `false` | 整段下划线/删除线；富文本的 `<u>`、`<s>` 叠加在它们之上 |

<a id="overflow"></a>

### 溢出策略

| `OverflowType` | 放不下时的行为 |
| --- | --- |
| `HorizontalOverflow` | 字符在水平方向跑出矩形，不自动换行（除非 `bAutoWrapText=true`） |
| `VerticalOverflow` | 自动换行，纵向溢出矩形（默认） |
| `Truncate` | 去掉右边放不下的字符，必要时在底部截断 |
| `Ellipsis` | 用 `...` 替换放不下的部分 |
| `MiddleEllipsis` | 每行放不下时把中间换成 `...`，保留开头和结尾；换行时改为最后一行的末尾省略。逐硬换行判断，测量仍以盒子为准 |

`bAutoWrapText=true` 后：`Ellipsis` 变成多行段落并只省略最后一条可见行，`Truncate` 变成在盒子底部截断的段落；`VerticalOverflow` 本来就换行，因此不受影响。

<a id="layout-controls"></a>

### 间距、换行与对齐

- **`Margin`**：文本的换行宽度、对齐基准和溢出测试都针对矩形**减去**边距后的内容盒，而不只是把结果整体挪一下；它也会计入首选尺寸，按内容定尺寸的父级会为它留空间。
- **`LineHeightPercentage`**：`1.0` 是字体自身的行高，只改行与行的距离，字形大小不变。`FontSpace.Y` 在其上再加一段固定距离：一个随字体缩放，一个不随。
- **`WrapTextAt`**：换行宽度改为这个值，盒子仍负责对齐，所以可以排出一窄列文字并让整列在控件上居中。它不截断文本，`Truncate` / `Ellipsis` 仍按盒子测量。值小于等于 0 时回到内容盒。
- **`bBestFit`**：不断缩小字号直到文本放进内容盒。`FontSize` 变成文本允许达到的上限，`BestFitMinSize` 是最小可缩到的值；再小仍放不下就允许溢出。`GetRenderedFontSize()` 返回布局实际选中的字号。
- **`MinDesiredWidth`**：只是给按内容定尺寸的父级一个宽度下限，防止倒计时数字或尚未到达的名称把整行压塌；它不裁剪也不拉伸字形。

另外，`TextTransform` 只改绘制时的大小写（`None`、`ToLower`、`ToUpper`），源字符串不变；`FlowDirection` 默认 `Auto`，交给双向算法；`TextJustify` 决定 `Justify` 多出的空间放在词间还是字间，`LastLineAlign` 决定段落最后一行的对齐。`bLigatures` 在 `FontSpace.X` 非零或存在逐字符动画时会自动关闭连字，因为一个连字会把多个字符画成一个字形。

```dui
Widget Panel {
    Text Body {
        AnchorData.SizeDelta = (360, 120)
        Text = "The box is authored: the text is aligned in it, and what does not fit is handled by OverflowType."
        FontSize = 16
        OverflowType = Ellipsis
        bAutoWrapText = true
        Margin = (12, 8, 12, 8)
        LineHeightPercentage = 1.2
    }

    Text Price {
        AnchorData.SizeDelta = (120, 40)
        Text = "1,234,567"
        FontSize = 32
        bBestFit = true
        BestFitMinSize = 12
    }
}
```

**测量陷阱：**在水平盒里，沿自身轴测量时父级不会给文本一个可用宽度，换行文本会先按单行宽度回报，排窄之后才换行，导致高度和溢出与设计不符。水平布局中的换行文本应显式设置 `WrapTextAt`，让它按该宽度换行和测量；布局细节见[布局容器、锚点与枢轴](../authoring/layout.md)。

<a id="rich-text"></a>

## 富文本与标签过滤

`bRichText` 默认为 `false`；打开后标签才被解析。`RichTextTagFilterFlags` 默认是 `0xffffffff`，即所有标签类都启用。过滤位包括 `Bold`、`Italic`、`Underline`、`Strikethrough`、`Size`、`Color`、`Superscript`、`Subscript`、`CustomTag`、`Image`、`Hyperlink`、`Language`、`Gradient`。**被过滤掉的标签不会报错，而是按普通文字显示**：例如关闭 `Language` 时 `<lang=ja>` 会原样画出来。

| 标签 | 示例与作用 |
| --- | --- |
| `<b>`、`<i>`、`<u>`、`<s>` | 粗体、斜体、下划线、删除线 |
| `<size=...>` | 绝对字号如 `<size=40>`，或相对字号如 `<size=+18>`、`<size=-18>` |
| `<color=...>` | 颜色名、短/长十六进制（可带 alpha）、`rgb(...)` / `rgba(...)` |
| `<sup>`、`<sub>` | 上标、下标 |
| `<img=...>` | 内联图片，例如 `<img=smile,24/>`、`<img=smile,24,baseline/>`；尺寸和对齐词可省 |
| `<a=Id>` | 可点击链接；文本被点击命中后广播 `OnHyperlinkClicked`，参数是 `Id` |
| `<lang=ja>` | 让内部文本按该语言选择回退字体和 HarfBuzz 字形 |
| `<gradient=Name>` | 用自定义样式条目、项目渐变预设或去掉空格的 CSS 渐变绘制一段文字 |
| 任意自定义标签 | 如 `<City>東京</City>`；用于自定义样式、注音或字符显现 |

字面的 `<` 在该模式下写成 `&lt;`，实体只在富文本解析中生效，普通文本不会反转义。自定义标签样式来自 `RichTextCustomStyleData`（`UDreamUIRichTextCustomStyleData`），内联图片来自 `RichTextImageData`（`UDreamUIRichTextImageData_BaseObject`）。`UDreamRichTextBlock` 是控件库里的对应控件，外观与行为入口见[DreamUI 控件库](../authoring/controls.md)。

链接和自定义标签区域要接收指针命中，文本本身必须有 `bRaycastTarget=true`；1.1.0 新建文本默认不命中，详见下一节。`<gradient>` 的颜色与 `RichTextTagFilterFlags` 的 `Gradient` 位同时受控，别只检查样式表。

<a id="font-types"></a>

## 字体类型与默认字体

字体是资产，不是直接引用一个 `UFont`。继承链是：

```text
UDreamUIFontData_BaseObject           抽象基类，定义字形、整形、行高和回退接口
└─ UDreamUIFontData_FreeTypeRender     抽象，FreeType 读字体文件
   ├─ UDreamUIFontData_DistanceField   距离场字体，默认类型
   └─ UDreamUIFontData_Bitmap          位图字体，源码注明已不再维护
```

| 类型 | 特点与限制 |
| --- | --- |
| `UDreamUIFontData_DistanceField` | 默认字体类型。`SdfSource` 默认 `OutlineMultiChannel`（MTSDF，多通道 BGRA 图集），字形可缩放，支持描边、发光、下衬等内置效果；`GetFontSizeLimit()` 无上限 |
| `UDreamUIFontData_Bitmap` | 从字体文件生成位图字体；栅格字号上限 200，字号过大就会生成非常大的贴图；源码注释说明新功能不再为它实现，新项目应使用距离场字体 |
| `UDreamUIFontData_FreeTypeRender` | 抽象基类，负责 FreeType 加载、HarfBuzz 整形和动态字体缓存；`FontType` 默认 `CustomFontFile`，外部文件开关 `bUseExternalFileOrEmbedInToUAsset` 默认 `false` |

`UDreamGUISettings::DefaultFont` 默认指向 `/DreamGUI/DefaultFont_DistanceField`。它是 Roboto 的常规、粗体、斜体、粗斜体四个真实字面，后面挂 DroidSansFallback 负责中文、日文和韩文；全部走 outline multi-channel 距离场。默认字体本身不带彩色 emoji 字面，原因与补法见[字形包、字体排查与打包](glyph-packs.md)。

文本的 `TextStyle`（描边、下衬/投影、发光、歌词式填充）由内置着色器绘制，要求文本使用 `OutlineMultiChannel` 距离场字体且项目开着 *Use Built-in UI Shader*（`bUseBuiltInUIShader` 默认 `true`）；改用不经过 `MF_DreamUI_Shade` 的自定义材质后，这些效果和彩色 emoji 都不会生效。字体的真实粗体、斜体和粗斜体字面由字体的 `BoldFont`、`ItalicFont`、`BoldItalicFont` 引用，没有时才合成。栅格字体（`Bitmap` 和 `FreeTypeRender` 基类）在排版时按 `GetFontSizeLimit()` 的 200 封顶；距离场字体不受这个限制。

<a id="fallback-emoji-language"></a>

## 回退、彩色 emoji、语言与 ICU

<a id="fallbacks"></a>

### 回退列表

字体的 `Fallbacks` 是 `FDreamUIFontFallback` 数组，每项有 `Font`、`Ranges`（码点区间）、`Cultures`（适用语言，如 `zh-Hans`、`ja`）、`Scale` 和 `bPreferOverPrimary`。一个字形按主字面、匹配语言/区间的回退、其余回退的顺序选择；`bPreferOverPrimary` 允许某个回退先于主字面。旧的 `FallbackFontArray` 在资产加载时自动转成使用默认设置的 `Fallbacks`。旧的 `bCultureFont` 默认 `false`，只对使用 Inline 加载策略的 Engine Font 字面有效，打包后 Lazy Load / Stream 字面无法切换并会告警；新资产应直接用 `Fallbacks.Cultures`。

主字面和所有回退都没有的字符，DreamGUI 会针对该字体**只警告一次**并给出码点（例如 `has no glyph for U+4E2D`），文本在该位置显示方框或空白。自己提供的拉丁字体没有中文、日文或韩文回退，是最常见的触发原因；默认字体已经带有 `DroidSansFallback`。缺字的排查与补法见[字形包、字体排查与打包](glyph-packs.md)。

<a id="language-and-icu"></a>

### 语言、断行与短语换行

`Language` 默认空字符串，表示游戏当前语言。它是文本书写语言：影响回退字面的语言匹配和 HarfBuzz 的 `locl` 字形选择；富文本的 `<lang=xx>` 会覆盖它。**断行始终跟随游戏当前文化，不跟随 `Language`**。

`PhraseWrap` 默认 `Off`，此时 CJK 文本按字形规则逐字断行。设为 `CJKDictionary` 后，换行会用 ICU 的 CJK 词典把词语保持在一起（类似 CSS 的 `word-break: auto-phrase`）。它只在 `VerticalOverflow` 下有意义，并要求打包的 ICU 数据包含 CJK 词典；没有词典时会悄悄退回逐字断行。`PhraseWrap` 需要的是项目里实际随包发布的 ICU 数据，编辑器总是拥有全部数据，因此编辑器里断行正确不代表打包后正确；ICU 预设与打包见[字形包、字体排查与打包](glyph-packs.md)。

<a id="color-emoji"></a>

### 彩色 emoji

`bPreferColorEmoji` 默认 `true`。对于要求 emoji 呈现的字符簇（默认就是 emoji 的象形字、带 U+FE0F 的字符、旗帜、键帽、肤色、ZWJ 序列），DreamGUI 先尝试彩色字面；普通文本呈现则先尝试单色字面。彩色字形支持 CBDT/CBLC、sbix 位图描边和 COLRv0 图层；只有 COLRv1 或 SVG 数据的字形算缺字，WOFF2 字体完全不能加载。`EmojiData` 中针对精确序列的条目仍优先于彩色字面。

承载彩色字形的主字体必须是 `OutlineMultiChannel` 距离场（或位图字体）；单通道距离场的图集是 R8，不保留颜色，emoji 会退回 `EmojiData` 或单色字面。彩色字形、覆盖字形和渐变绘制都依赖 DreamGUI 自己的着色：材质带 `MF_DreamUI_Shade` 的 `DreamUI_ShadeMarker` 参数时才会经过它，并得到彩色字形与覆盖字形。默认字体故意不带彩色 emoji，因此要显示彩色 emoji 需自己添加回退字体；制作和打包步骤见[字形包、字体排查与打包](glyph-packs.md)。

<a id="raycast-target"></a>

## 1.1.0 的命中变化：文本不再默认接收指针

1.1.0 构造 `UDreamText` 时把 `bRaycastTarget` 设为 `false`：文本默认是标签，让指针命中穿过它，与 UMG 的 `TextBlock` 行为一致。升级后的旧资产若在 `TextNotRaycastTargetByDefault` 之前保存，会在反序列化时恢复为 `true`；但 `.dui` 每次重新编译都会重建文本，新生成的文本用 `false`。

因此要让整段文本或其链接接收点击，必须在 `.dui` 上显式写：

```dui
Text Link {
    Text = "<a=Details>Open details</a>"
    bRichText = true
    bRaycastTarget = true
}
```

通用的 `UDreamVisual` 的 `bRaycastTarget` 默认仍是 `true`，这次变化只针对 `UDreamText`。如果文本被一个按钮或带点击行为的父控件包着，而只有父控件需要命中，保持 `false` 即可。

<a id="small-text-and-raster"></a>

## 小字号、栅格预算与性能开关

小于约 20 设备像素的文本可以从带 hinting 的覆盖字形绘制，而不是直接采样距离场：

- `UDreamGUISettings::bSmallTextCoverage` 默认开启，`SmallTextMaxPixelSize` 默认 `20`；字体自己的 `SmallTextCoverage` 可设为 `Inherit`、开或关，`SmallTextMaxPixelSize` 大于 0 时覆盖项目值。文本可用 `SmallTextRaster=Off` 强制所有字号都留在距离场。
- 效果（描边、发光、下衬）由距离场绘制，字面可由覆盖字形绘制；`SmallTextEffectFace` 默认 `Auto`，设为 `Field` 则这类文本整体留在距离场。只有 `OutlineMultiChannel` 距离场且开启覆盖的字体才支持覆盖字形。
- 世界空间画布、使用不经过 `MF_DreamUI_Shade` 的自定义材质、材质为覆盖字形不支持的变换或剪切、以及渲染层仍在移动的文本，会在这些情况下使用距离场。`MaxCoverageCells` 默认 `4`，覆盖字形超过配额时会在帧边界回收并重绘；`SmallTextRepaintBudgetPerFrame` 默认 `512`。

| 项目设置 | 默认 | 作用 |
| --- | --- | --- |
| `bAsyncGlyphRasterization` | `true` | 完整距离场在预算用完后交给工作线程 |
| `bImmediateGlyphPreview` | `true` | 冷字形的最终图集单元先画快速单通道预览，工作线程原地替换像素，首帧即有字形 |
| `AsyncGlyphSyncBudgetPerFrame` | `24` | 桌面每帧在游戏线程同步生成的完整距离场数量上限 |
| `AsyncGlyphSyncBudgetMs` | `2.0` | 同一预算的时间上限，`0` 只按数量限制 |
| `AndroidAsyncGlyphSyncBudgetPerFrame` | `0` | Android 与 Quest 的同步预算，默认全部交给线程 |
| `CoverageGlyphSyncBudgetPerFrame` | `48` | 覆盖字形单独的每帧同步预算 |
| `MaxFontAtlasSlices` | `8` | 每个字体最多 8 个图集切片；用尽后整张缓存刷新，刷新当帧会重新排版使用该字体的文本 |

`DreamGUI.Text.SmallTextCoverage` 默认 `-1`（跟随项目设置），`0` 强制所有字体关闭，`1` 打开项目允许的字体；`DreamGUI.Text.SmallTextMaxPixelSize` 默认 `0`，大于 0 时覆盖所有没有自己上限的字体。`DreamGUI.Text.SmallTextOnMove` 默认 `0`，控制小字移动出像素网格时何时回到距离场。增量排版开关 `DreamGUI.Text.IncrementalLayout`、`IncrementalParse`、`IncrementalMeasure`、`InPlaceDisplayList` 默认均为 `1`；`DreamGUI.Text.VerifyIncremental` 默认 `0`，只在非 Shipping 构建可用。`DreamGUI.Memory` / `DreamGUI.Memory Json` 会报告每个字体的图集切片、GPU/CPU 字节和各类字形计数。

<a id="troubleshooting"></a>

## 文本排查清单

- **文字被截断或溢出与预期不符**：先看 `OverflowType`、`bAutoWrapText`、`WrapTextAt` 和 `Margin`；水平布局里没有显式 `WrapTextAt` 的换行文本会先按单行宽度测量。`bBestFit` 在低于 `BestFitMinSize` 后允许继续溢出，不会无限缩小。
- **`bRaycastTarget` 设为 `false` 后按钮文字的点击区消失**：把点击行为放在父控件上，或给真正要接收指针的文本恢复 `true`。
- **中文、日文显示成方框**：主字体和回退都没有该字形；检查 `Fallbacks` 和 `Language`，并查看每条字体只打一次的那条缺字警告。
- **emoji 只有黑白或没有颜色**：确认字体处于 `OutlineMultiChannel` 距离场、材质经过 `MF_DreamUI_Shade`，且回退字体是 CBDT/CBLC、sbix 或 COLRv0；COLRv1/SVG 和 WOFF2 不支持。
- **小字边缘发虚或发粗**：检查 `bSmallTextCoverage`、字体的覆盖设置、`SmallTextEffectFace` 和是否有自定义材质/世界空间画布使它留在距离场；用 `DreamGUI.Memory` 看覆盖字形是否在反复刷新。
- **打包后断行变了**：ICU 打包预设不一致。CJK 需要 `EFIGSCJK`，泰/老/高棉/缅甸需要 `All`；见[字形包、字体排查与打包](glyph-packs.md)。

编译诊断码、日志和运行时查看入口见[诊断与日志](../troubleshooting/diagnostics.md)；类属性和可编辑项的完整清单可查[参考](../Reference/index.md)。
