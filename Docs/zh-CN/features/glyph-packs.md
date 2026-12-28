---
title: "字形包、字体排查与打包"
description: "把字体和字形正确带进打包游戏：默认字体与自带字体、彩色 emoji 回退、ICU 数据，以及用 DreamGlyphBake 生产、用 UDreamGlyphLibrary 安装和预热 .dgp 字形包。"
---

文本的排版、字体类型与富文本语义在[文本排版、字体与富文本](text.md)；这一页只做“把文字带进打包游戏”的操作：插件已经自带哪些字体、项目字体怎样嵌入或随包发布、ICU 要怎么选、字形包怎样生成和加载，以及装完后看哪些数字确认成功。

<a id="font-delivery"></a>

## 默认字体与项目字体

默认字体是 `/DreamGUI/DefaultFont_DistanceField`：Roboto 的常规、粗体、斜体、粗斜体四个真实字面，后接负责中文、日文、韩文的 DroidSansFallback，全部为 outline multi-channel 距离场。它的五个字面都以 Engine Font 方式引用，烘焙时由 `BeginCacheForCookedPlatformData` 把字面字节复制进资产；插件 `Config/Game.ini` 又把 `/DreamGUI` 加进 `DirectoriesToAlwaysCook`，所以即使是用 `-map=`、分块或显式包清单烘焙，默认字体和默认材质也会被带上，不需要项目手动暂存。代价是默认字体的回退字体大约增加 3.9 MB 的包体。

项目自己的字体是 `UDreamUIFontData_DistanceField` 或 `UDreamUIFontData_FreeTypeRender` 资产。按字体文件的交付方式分三种：

| 方式 | 设置 | 打包行为 |
| --- | --- | --- |
| 嵌入资产（默认） | `FontType=CustomFontFile`，`bUseExternalFileOrEmbedInToUAsset=false` | 编辑器把文件字节读入资产；烘焙时如果原字体文件仍在，会重新读取并采用较新的字节。找不到文件且资产里也没有字节时，日志报 Error 并说明该字体会以无字体数据烘焙、不绘制文字 |
| 引擎 Font Face | `FontType=EngineFont`，并设置 `EngineFont` | 最稳。把字体作为 Font Face 导入，指定给它；烘焙时复制该字面的字节，和默认字体走同一条路 |
| 外部文件 | `bUseExternalFileOrEmbedInToUAsset=true` | 游戏运行时读文件，资产不存字节。文件必须随包暂存，且字体资产里的路径要相对项目目录（`bUseRelativeFilePath=true`，默认就是 true）；绝对路径在打包游戏里不可用 |

用外部文件时，把文件放进 `Content/Fonts`，在项目 `Config/DefaultGame.ini` 的打包段加入：

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsUFS=(Path="Fonts")
```

自己的字体只覆盖拉丁字符时，中文、日文、韩文会按缺字处理。把带这些字形的字体加进该字体的 `Fallbacks`，并给条目填写 `Cultures`（例如 `zh-Hans`、`ja`）、`Ranges` 和 `Scale`；回退条目的匹配规则见[文本排版、字体与富文本](text.md)。默认字体本身已经内置 CJK 回退，不需要再把 DroidSansFallback 手动挂上去。`bCultureFont` 是旧做法，默认关闭，只对使用 Inline 加载策略的 Engine Font 字面有效，新资产应优先用 `Fallbacks`。

<a id="color-emoji"></a>

## 彩色 emoji 字体

默认字体**故意不含**彩色 emoji 字面：引擎自带的 `NotoColorEmoji.ttf` 位于编辑器专用的 Slate 字体目录，打包游戏拿不到；把它嵌进插件默认字体会让每个项目多出约 7.8 MB。没有彩色字面时，emoji 先查文本的 `EmojiData`（每个 emoji 一张图），否则用单色字面或显示缺字框。

要显示彩色 emoji，自备字体文件并创建为 `DreamUI FontData DistanceField` 资产，再把它作为回退加到文本所用字体的 `Fallbacks`。只把 emoji 需要的码点填进回退条目的 `Ranges`，避免它的数字、空格和符号抢走正文的字形：

| 范围 | 覆盖内容 |
| --- | --- |
| `0x23`、`0x2A`、`0x30`–`0x39` | 键帽基础字符 `#`、`*` 和数字，用于 `1` + U+FE0F + U+20E3 这类序列 |
| `0xA9`、`0xAE` | `©` 和 `®` |
| `0x203C`–`0x3299` | 符号、箭头、装饰符号、带圈表意文字中的 emoji |
| `0x1F000`–`0x1FAFF` | emoji 区块，包括旗帜 |

`Cultures` 留空，`Scale` 保持 `1`。范围按字簇第一个码点匹配，后面的连接符、变体选择符、肤色修饰和标签不需要单独列。文本所用字体必须能承载颜色：`OutlineMultiChannel` 距离场或位图字体；单通道距离场的图集是 R8，会直接退回 `EmojiData` 或单色字面。`bPreferColorEmoji` 默认开启；如果文本使用不经过 `MF_DreamUI_Shade` 的自定义材质，彩色字形不会被正确排布，应按[文本排版、字体与富文本](text.md)切回内置着色或经过该函数。选择字体时核对许可证：Noto Color Emoji 是 OFL（随包附许可证），Twemoji 图形是 CC-BY，Segoe UI Emoji 不得再分发。

**内存成本：** Noto Color Emoji 的字体字节约占 7.8 MB；彩色字形本身放在正文所用字体的图集里，每个 emoji、每个尺寸分桶各占一格，而一个 2048×2048 BGRA 图集切片在 GPU 上占 16 MiB，字体还会在 CPU 保留一份，每个字体最多 `MaxFontAtlasSlices=8` 个切片。

<a id="icu-data"></a>

## 选择 ICU 数据

ICU 数据决定断行、分词和文化回退名。它由打包预设控制，不由字体决定：*Project Settings ▸ Packaging ▸ Internationalization Support* 对应 `InternationalizationPreset`，默认是 `English`；`BuildCookRun` 的 `-I18NPreset=` 可覆盖它。

| 游戏文本 | 需要的预设 |
| --- | --- |
| 中文、日文、韩文 | `EFIGSCJK` |
| 泰语、老挝语、高棉语、缅甸语 | `All` |
| 以上都没有 | 可保持 `English` |

在 `English` 下，游戏无法把文化切到中文或日文；断行只带最基本的字符、单词和行规则，CJK 会在任意两个汉字之间断，没有短语词典，`PhraseWrap=CJKDictionary` 会悄悄退回逐字断行；泰、老、高棉、缅甸语只能在空格处断。编辑器总是加载全部 ICU 数据，因此“编辑器里排得好，包里却断得不一样”通常就是预设不对。

中文文化还涉及书写系统回退：打包后的 ICU 没有 likely subtags 时，`zh-CN` 只能退回 `zh-CN, zh`；DreamGUI 会为 `zh-CN`、`zh-SG`、`zh` 补 `Hans`，为 `zh-TW`、`zh-HK`、`zh-MO` 补 `Hant`，使 `zh-Hans` / `zh-Hant` 的回退条目在包里也能匹配。其他语言按语言和地区匹配，各预设都带这些数据。`Language`、`<lang=xx>` 与断行规则的关系见[文本排版、字体与富文本](text.md)。

<a id="dreamglyphbake"></a>

## 生产字形包：DreamGlyphBake

字形包是某个**语言**在某个 **MTSDF 字族**（包括该字体的回退字面和真实样式字面）上的常用字形预烘焙。适合大量静态标签、多语言页面和较冷的首屏：先把常用字形做进 `.dgp`，加载时安装，避免首次出现时同时生成大量距离场。玩家名、聊天、后续翻译和任何预热时不知道的文本仍然动态生成，所以字体文件和回退仍必须随包发布。

在打包前的构建步骤里，对每种游戏语言和每个用到的 MTSDF 字族各运行一次。以下 PowerShell 示例假定 `$Editor`、`$Project`、`$Root` 分别是命令行编辑器、`.uproject` 和项目目录：

```powershell
foreach ($Language in 'en', 'ja', 'zh-Hans') {
    & $Editor $Project -run=DreamGlyphBake "-culture=$Language" -unattended -NullRHI `
        "-Dui=$Root/DreamSource/UI" "-Rows=$Root/Build/Labels.tsv" `
        "-Table=/Game/UI/ST_Menu.ST_Menu" "-Blueprint=/Game/UI/WBP_Menu.WBP_Menu" `
        "-Out=$Root/Content/Glyphs/$Language.dgp" -Limit=256 -Strict
    if ($LASTEXITCODE -ne 0) { throw "Text checks failed for $Language" }
}
```

`-Font=/Game/UI/F_Menu.F_Menu` 指定字体资产；省略时使用项目的默认字体。`-Out` 必需且必须以 `.dgp` 结尾；`-Limit=N` 保留出现次数最多的 N 个已整形字段，`0` 或省略表示全收。`-culture` 指定本次运行的语言，生产与加载时必须用同一个语言名。

| 源参数 | 读取内容 |
| --- | --- |
| `-Dui=` | 一个 `.dui` 文件或递归搜索的目录。样式库、资源库可省略根节点；带根节点的控件类仍需要完整层级。解析字面属性、组件、样式和资源中的字符串；绑定不执行；本地化值应使用已编译资产或行数据 |
| `-Rows=` | UTF-8 制表符分隔的测量语料，用于检查适配；列见下文 |
| `-Table=` | String Table 资产。每个键按当前进程区域性查找本地化 `FText`，缺失翻译可回退源字符串 |
| `-Blueprint=` | 控件模板和类默认值上的直接 `FText`、已保存的 `UDreamText` 视觉对象（字号、语言、字体样式、富文本、注音）及其在该字族中的设置；不生成画面、不执行蓝图、不解析父级约束 |

四个源参数都可以写逗号分隔的列表，但至少提供一个非空源。`-Dui` 会故意读入一些非展示字符串；如果某个源在排名中会重复出现，先去掉重复项，否则会影响 `-Limit` 的“最常用”排序。

`-Rows` 的七列是 `language`、`source id`、`size`、`width`、`height`、`flags`、`content`：

```text
#culture	id	size	width	height	flags	text
en	Menu.Start	24	144	44	plain	Start
ja	Menu.Start	24	144	44	plain	はじめる
zh-Hans	Intro	28	180	110	vertical+wrap	风吹过夏天
*	Shop	22	240	64	rich+wrap	<b>24</b> / 100
```

宽度或高度为 `0` 表示该方向不限制适配；`flags` 可用 `plain`、`wrap`、`rich`、`vertical` 及其组合，例如 `rich+wrap`；字符串中的换行写成 `\n`；`#` 开头是注释；表中必须使用真正的制表符。

每次成功完成烘焙都会写出 `<Out>.dgp.tsv`；即使 `-Strict` 命中问题，也会先写报告。先看语言列，再看每个源的 `lines`、测得宽高、`overflow` 和不同的缺字码点；报告测量的是布局盒，不含绘制效果。`-Strict` 在任何行溢出或缺字时写完报告后返回 `2`，**且不覆盖已有 `.dgp`**；输入、栅格化或文件错误返回 `1`；成功返回 `0`。CI 中应把任何非零返回都当作失败。

包体上限为 256 MiB，单个字形位图边长不超过 2048。彩色 emoji 和依赖字号的 hinted coverage 不会进包，仍按需动态生成。分发前检查字体许可证。

<a id="install-and-warm"></a>

## 安装、预热与加载顺序

先在打包配置里把字形包目录作为 UFS 暂存。在项目 `Config/DefaultGame.ini` 的现有打包段加入：

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsUFS=(Path="Glyphs")
```

`LoadGlyphPack` 读取的路径必须相对于 `Content/`，因此上例的包放到 `Content/Glyphs/ja.dgp`，加载时传 `Glyphs/ja.dgp`。C++ 包含 `Core/Text/DreamGlyphPack.h`，在游戏线程上调用：

```cpp
int32 Inserted = 0;
const bool bLoaded = UDreamGlyphLibrary::LoadGlyphPack(
    Font, TEXT("Glyphs/ja.dgp"), TEXT("ja"), Inserted);

const int32 Misses = UDreamGlyphLibrary::WarmText(
    Font, PlayerTitle, TEXT("ja"), 32.f, /*bRichText=*/false);
```

先切换到目标语言再安装；`Language` 传空时使用当前语言。安装器会先校验格式、校验和、语言、栅格设置和所用字面的字节，再往图集里插入；已有或仍在生成中的字段保留自己的格子。若插入耗尽图集空间，先前插入的格子仍可使用，函数返回 `false`；`Inserted` 是实际插入数量。安装是同步的，并且一次读完整个包，因此应放在加载画面，不要放在打开菜单的那一帧。

`WarmText(Font, Text, Language, FontSize=24, bRichText=false)` 把字符串交给常规整形与项目的工作线程预算，返回本次查询中未命中字段的数量。返回时未命中项可能仍在排队；可见文本仍靠首帧预览显示，不要在显示标签的帧上等工作线程。`WarmText` 不代替字体文件，只预热已知字符串。

<a id="verify-and-troubleshoot"></a>

## 验证与排查

<a id="verify-numbers"></a>

### 看数字，而不是靠肉眼

打开页面前后各运行一次 `DreamGUI.Memory Json`，比较同一个字体在本次交互中的差值：

| 字段 | 含义 |
| --- | --- |
| `fieldHits` | 生命周期内由缓存服务的字段查找（含预览） |
| `fieldMisses` | 未缓存的请求 |
| `bakedGlyphs` | 成功导入的烘焙字形数 |
| `pendingGlyphs` | 当前仍在线程上的字形作业（含彩色与覆盖） |
| `fieldGlyphs` | 当前驻留的距离场字形数 |

同时检查图集的 CPU 与 GPU 字节数是否在设备预算内。`DreamGUI.Memory` 还报告精灵图集、画布网格和画布占用的内存；`DreamGUI.Memory File=<path>` 把同样的 JSON 写到 `Saved/` 下的相对路径。

自动化验证可跑 `DreamGUI.Text.GlyphPack`、`DreamGUI.Text.Production`、`DreamGUI.Text.FirstFrame` 这几组文本测试，以及输入/富文本的 `DreamGUI.TextInput`、`DreamGUI.RichText`。发布前还要在目标包里有 ICU 和字体文件的前提下比较“冷打开”和“预热打开”：首帧是否已有字形、随后是否原地精修、预热是否减少首帧开销。打包文本冒烟测试会在打包 Development 与未烘焙内容之间逐字段比较小字、混排、文化回退、彩色 emoji、两端对齐和日文段落，见[平台与已知限制](../troubleshooting/platforms.md)。

<a id="failures"></a>

### 常见故障

- **日志出现 `has no glyph for U+XXXX`，界面出现方框或空白**：该字体及其所有回退都没有这个字形，每个字体只警告一次。为文本指定覆盖它的字体，或在字体资产上加一个带 `Cultures` / `Ranges` 的回退条目；默认字体已包含 DroidSansFallback，自备拉丁字体最容易出现该问题。警告提到的 `/DreamGUI/DefaultFont_DistanceField_CJK` 是插件自带的 CJK 回退资产，可直接用作回退源。
- **`LoadGlyphPack` 返回 `false`**：先看 `Inserted`。路径不是相对 `Content/`、文件超过 256 MiB、包语言与当前语言不符、格式版本不是 `0x44475001`、校验和不对、栅格设置或字面字节与目标字体不匹配，都会在插入前被拒绝；图集空间不足时则是部分插入后失败。检查 `.dgp.tsv` 是否真的是为这个字体、这个语言生成的。
- **包用了但字形仍缺**：`-Limit` 截掉了低频字段，或者包只包含 `-Dui` 字面量而没有 `-Rows` / `-Blueprint` 中的动态内容；未进包的文本仍需要字体文件并按需生成。
- **中文/日文断行和编辑器不一样，或文化切不到 CJK**：ICU 预设仍是 `English`；按上文改为 `EFIGSCJK`。有泰、老、高棉、缅甸文本则用 `All`。
- **彩色 emoji 仍是黑白**：主字体不是 `OutlineMultiChannel` 距离场/位图，或用了不走 `MF_DreamUI_Shade` 的自定义材质；另外确认回退范围只包含 emoji、字体格式是 CBDT/CBLC、sbix、COLRv0 而不是 COLRv1/SVG。默认字体本身不带彩色 emoji 字面。
- **栅格字体字号异常**：`FreeTypeRender` / `Bitmap` 按 200 的字号上限排版；需要更大字号时改用距离场字体。

<a id="version-limits"></a>

### 版本与平台边界

字形包格式版本是 `0x44475001`，加载器只接受这一格式；跨不兼容的格式版本需要重新烘焙。包体上限 256 MiB、单边 2048、默认图集 8 个 2048×2048 BGRA 切片，是 1.1.0 的编译期/运行期限制。字形包只接受 `UDreamUIFontData_DistanceField`，不支持位图字体作为烘焙目标。

1.1.0 的文字相关库只在 Win64 上使用和验证；Android 手机与 Quest 3 有 Development 构建上的冒烟记录，Mac、Linux、iOS 的字体库没有编译或运行过。不同平台、不同图形后端上的冷字形耗时和图集内存需要用[平台与已知限制](../troubleshooting/platforms.md)里的验证范围重新确认。诊断码和日志入口见[诊断与日志](../troubleshooting/diagnostics.md)。
