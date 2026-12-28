---
title: "打包、平台与已知限制"
description: "了解 DreamGUI 1.1.0 的 Win64 与 Unreal Engine 5.8 发布目标、各平台的验证边界、SupportedTargetPlatforms 与 PlatformAllowList、cook 和字体/ICU/emoji 打包契约，以及官方列出的已知缺口。"
---

DreamGUI 1.1.0 的发布目标是 **Unreal Engine 5.8 上的 Win64**。Android 手机与 Quest 3 的记录来自早期构建的 Development 冒烟测试；Mac、Linux、iOS、主机和专用服务器没有可对照的构建结果。本页把验证范围、平台允许列表、打包契约、字体/ICU/emoji 打包和已知缺口放在一起；诊断与类参考分别在[诊断](../diagnostics/index.md)和 [API 参考](../Reference/index.md)。

<a id="release-target-and-validation"></a>

## 发布目标与验证范围

| | 编译过 | 运行过 |
| --- | --- | --- |
| **Win64** | 编辑器、Development 和 Shipping 游戏目标 | 编辑器自动化测试和[打包后的 Development 文字冒烟测试](../tools/automation-tests.md) |
| **Mac、Linux** | 从未 | 从未——没有对应的机器或工具链 |
| **Android arm64** | UE 5.8.4 Development 游戏；ETC2 真机包和 ASTC Quest 包 | 演示在一台真机上运行过；[Quest 3 冒烟测试](#mobile-and-quest-history)测试了 OpenXR 输入。Shipping 与完整自动化套件在两者上仍未验证 |
| **iOS** | 从未 | 从未 |
| **主机** | 否 | 不在任何模块的 `PlatformAllowList` 中 |
| **专用服务器** | 从未——没有构建过服务器目标 | 否 |

<a id="the-release-gate"></a>

### 发布闸门

给版本打标签之前，在 Win64 上完成两项检查：

1. **BuildPlugin** 为编辑器以及 Development 和 Shipping 两种游戏配置编译插件。
2. **测试宿主的打包文本冒烟测试**运行带烘焙内容的 Development 游戏，把同一界面在打包后与未烘焙状态下的渲染结果和文字诊断逐字段对比。

Shipping 构建成功只表示编译通过；打包后的运行结果对比使用 Development 配置。Android 和 Quest 的冒烟测试另行进行，不在这个发布闸门里。测试宿主的搭建与冒烟流程见[运行自动化测试与提交前检查](../tools/automation-tests.md)。

<a id="engine-versions"></a>

### 引擎版本

目前只在 **5.8** 上做过运行时测试；更早版本的编译记录只适用于当时测试过的代码。

| 引擎 | 已编译 | 已运行 |
| --- | --- | --- |
| **5.8** | 编辑器、Development 和 Shipping 游戏目标 | 编辑器自动化测试和打包后的 Development 文字对比 |
| 5.7 | 仅审阅过源码 | 未运行 |
| 5.6 | 早期在 Win64 上编译过编辑器和 Development 游戏目标 | 未运行 |
| 5.5 | 早期在 Win64 上编译过编辑器和 Development 游戏目标 | 未运行 |
| 5.4 及更早版本 | 否 | 否——在 Sequencer 中绑定控件建立在 5.5 新增的自定义绑定之上 |

在 5.5–5.7 上，从“编译通过”到“正常工作”之间还隔着两件事：

- **内容是由 5.8 保存的**。默认字体、材质、Niagara 系统以及插件 `Content` 下的蓝图都是旧版引擎拒绝加载的包，所以插件在这些引擎上启动时没有它们。它们要在支持的最旧引擎中重新制作——材质和系统要基于 `DreamSource/Shader` 与 `DreamSource/FX` 源重新制作——这还没有完成。
- **什么都没有运行过**。自动化测试套件需要这些内容，所以它在那些引擎上也没有跑过。

代码是为最新引擎写的；旧版引擎的 API 写法不同或根本没有该 API 时，差异在 `Source/DreamGUIRenderer/Public/DreamGUIEngineCompat.h` 里统一处理一次，每个条件编译保护都指明引入较新形式的引擎。已知的可见差异包括：5.8 的 Content Browser Add 菜单把 DreamGUI 资产归入子菜单而不是分区、本地化文本不携带译者注释、HDR 目标的纸白由 `r.HDR.UI.Luminance` 决定、手柄型号取自正在轮询的设备、渐变编辑器没有 alpha 行；5.7 的一帧渲染命令逐条入队、UI 管理器从世界清理流程得知结束播放、光线追踪渲染目标表面只为单个参考视图收集；5.6 的 `.dui` 声明变量保存在控件蓝图自身并由插件编译器转成属性；5.5 的蓝图没有生成变量列表。安装与引擎兼容的前提见[安装插件与配置项目](../start/install.md)。

<a id="platform-allow-lists"></a>

## 平台允许列表与它的含义

描述符的 `SupportedTargetPlatforms` 和各模块的 `PlatformAllowList` 点名了代码所面向的五个平台——Win64、Mac、Linux、IOS、Android：

- 9 个运行时模块（`DreamGUIRenderer`、`DreamGUI`、`DreamGUIInput`、`DreamGUIControls`、`DreamGUIExtensions`、`DreamGUISamples`、`DreamGUIXR`、`DreamTween`、`DreamGUINiagara`）允许这五个平台；
- `DreamGUIEditor`、`DreamGUIK2Nodes`、`DreamGUIPsd`、`DreamGUINiagaraEditor` 只列出 Win64、Mac、Linux；
- `DreamGUITests` 是 Editor 类型，未声明 `PlatformAllowList`；
- 主机不在任何模块的允许列表中。

有一个测试让描述符与各模块的平台清单保持同步。这些清单说明的是**构建工具会尝试编译什么、烹饪器会烹饪什么**，不等于验证过：真正检查过的构建和运行以上表为准。主机的构建虽然会被一些工具链视作可尝试，但 DreamGUI 从未面向它构建或运行过。

<a id="packaging-contract"></a>

## 打包契约

<a id="always-cook-dreamgui"></a>

### 始终 cook `/DreamGUI`

插件的 `Config/Game.ini` 在 `[/Script/UnrealEd.ProjectPackagingSettings]` 下写着：

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysCook=(Path="/DreamGUI")
```

原生 CDO 上的软路径不会产生 cook 依赖；如果项目使用显式的包列表（`-map=`、块）来 cook，默认字体、材质等 `/DreamGUI` 下的资产会被漏掉，结果整套 UI 绘制为空。把 `/DreamGUI` 放进 `DirectoriesToAlwaysCook` 后，显式包列表的 cook 也会带上它。文件名必须是 `Game.ini` 才能进入 Game 配置分支——插件配置里其他名字（如 `DefaultGame.ini`）不会被这样叠加。

<a id="filterplugin-and-release-contents"></a>

### FilterPlugin.ini 与发行包内容

BuildPlugin 默认只收集 `/Source`、`/Content`、`/Resources`、`/Shaders` 与 `/Binaries/ThirdParty`；插件用 `Config/FilterPlugin.ini` 把其余需要随插件发行的内容加进去：`/Config/Game.ini`、`README.md` / `README.zh-CN.md`、`/Images/...`、`/CHANGELOG.md`、`/Docs/...`、`/.skill/...`、`/DreamSource/UI/...`、`/DreamSource/Shader/...`、`/DreamSource/FX/...`、`/ThirdParty/msdfgen-single-file/...` 和 `/LICENSE`。1.1.0 把 `Shader` 与 `Niagara` 定义移到 `DreamSource/Shader/` 和 `DreamSource/FX/` 后，生成的资产路径不变；插件发行包在源目录迁移后仍包含四套 UI 预设库。

<a id="runtime-in-the-package"></a>

### 打包后的运行时

- **屏幕 UI 的根**在第一次把控件放上视口时按需创建；世界空间 UI 不依赖它。
- **专用服务器**不创建 UI 管理器，也不创建任何渲染器、绘制行或绘制数据；这一点在[专用服务器](#dedicated-server)展开。
- **UI 不复制**：每个客户端构建自己的界面；只在本地玩家所在的地方创建控件。PIE 的 Play As Client 中 `UEDPIE_0` 是专用服务器。
- **默认资源的 cook**：默认字体、默认材质等由 `/DreamGUI` 的始终 cook 保证；测试宿主还会检查打包与未烘焙两种运行下的文本一致性。

<a id="fonts-icu-and-emoji"></a>

## 字体、ICU 与 emoji 的打包

<a id="default-font-and-language-fallbacks"></a>

### 默认字体与语言回退

`/DreamGUI/DefaultFont_DistanceField` 是四个真实字面的 Roboto（常规、粗体、斜体、粗斜体），后面跟着 DroidSansFallback 负责中文、日文和韩文；每个字面都在轮廓多通道场（`SdfSource = OutlineMultiChannel`）上，并指定一个引擎字体字面（`FontType = EngineFont`）。

- 烹饪时 `BeginCacheForCookedPlatformData` 把每个字面的字节复制进资产；编辑器之外只读这些字节，不需要额外暂存。
- `/DreamGUI` 总会被 cook（见上节），因此即使使用显式包列表也会带上默认字体与材质。
- DroidSansFallback 会给包增加约 **3.9 MB**。
- 字符在字体及其所有回退里都缺失时，每个字体只记录一次警告并给出码点（如 `has no glyph for U+4E2D`），然后画成方框或空白。自备字体如果没有中文、日文或韩文的回退，每段这样的文本都会触发一次警告。

字体的 `Fallbacks` 条目可以带 `Cultures`（如 `zh-Hans`、`ja`），让该语言的文本（由文本的 `Language` 或富文本的 `<lang=xx>` 指定）先尝试对应字面；条目带 `bPreferOverPrimary` 时还会先于字体自身的字面。优先使用这些按语言区分的回退，而不是 `bCultureFont` 与 `CultureFontMap`：后者会在游戏文化变化时替换字体自身的字面，但只对采用 Inline 加载策略的引擎字体字面有效；已烹饪的 Lazy Load / Stream 字面没有可替换的字面数据，字体会记录警告并保留烹饪时所用的字面。文本的排版与回退细节见[文本排版、字体与富文本](../features/text.md)。

<a id="color-emoji"></a>

### 彩色 emoji

默认字体**有意不包含**彩色 emoji 字面。引擎的 `NotoColorEmoji.ttf` 位于 `Engine/Content/Editor/Slate/Fonts` 下，打包游戏拿不到这份编辑器内容；把它嵌入插件字体则会让每个使用 DreamGUI 的项目增加 7.8 MB。没有彩色字面时，emoji 会在文本有对应 `EmojiData`（每个 emoji 一张图像）时用该图像绘制，否则从拥有该码位的单色字面绘制，再否则画成缺字方框。

DreamGUI 支持从 CBDT/CBLC 和 sbix 位图描边（Noto Color Emoji 属于这一类）以及 COLRv0 图层绘制彩色；只有 COLRv1 或 SVG 数据的字形会被视为缺失，WOFF2 字体无法加载（引擎的 FreeType 没有 Brotli）。许可证各不相同：Noto Color Emoji 是 OFL（随游戏附带其许可证）、Twemoji 的图形是 CC-BY、Segoe UI Emoji 不得再分发。

要把一个彩色字体接入，先把它复制到项目中并创建一个距离场字体资产（内容浏览器中的 *DreamUI FontData DistanceField*），再把它加入文本字体的 `Fallbacks`。其自身的设置几乎无关紧要：回退字体的字形画到文本所用字体的图集里，彩色字形按自身像素大小绘制，而不是作为场。回退范围只覆盖 emoji，避免数字、空格和符号顶替文本字体自己的字符：

| 范围 | 内容 |
| --- | --- |
| `0x23`、`0x2A`、`0x30`–`0x39` | 键帽基础字符（`#`、`*`、数字），用于 `1` U+FE0F U+20E3 之类的序列 |
| `0xA9`、`0xAE` | © 和 ® |
| `0x203C`–`0x3299` | 符号、箭头、装饰符号和带圈表意文字中的 emoji |
| `0x1F000`–`0x1FAFF` | emoji 区块，包括旗帜 |

范围按字簇的第一个码位匹配；其后的连接符、变体选择符、肤色和标签不需要单独的范围。将 `Cultures` 留空，`Scale` 设为 1。

**文本字体必须能承载颜色**：必须是轮廓多通道场（`SdfSource = OutlineMultiChannel`，默认）或位图字体。单通道场把图集保持为 R8，只保留一个通道，完全不会绘制彩色字形，emoji 会退回 `EmojiData` 或单色字面。需要 emoji 呈现的字簇（默认呈现为 emoji 的象形图、后跟 U+FE0F 的字符、旗帜、键帽、肤色、ZWJ 序列）先尝试彩色字面（`bPreferColorEmoji` 默认开启）；其他文本呈现先尝试单色字面，所以这些范围中的数字和符号只要文本字体自己有，就仍来自文本字体。针对确切序列的 `EmojiData` 条目仍优先于彩色字面。

**自己提供的材质**：彩色字形与小字覆盖率字形、渐变绘制一样由 DreamGUI 自己的着色函数（`MF_DreamUI_Shade`）解码；材质带 `DreamUI_ShadeMarker` 参数时会通过它着色（DreamGUI 自己的材质就带）。材质不带该参数的文本会把 emoji 当字体没有彩色字面那样排布，而不是把彩色位图当作距离场绘制；它也不会获得覆盖率字形，并通过顶点颜色绘制渐变。

代价：Noto Color Emoji 字节约占 7.8 MB 内存，由字体资产持有；彩色字形本身在文本字体的图集中，每个 emoji 和字号分桶各占一个。一个图集切片默认是 2048 × 2048 BGRA：GPU 上 16 MiB，CPU 上的字体副本再占同样多；每个字体最多 `MaxFontAtlasSlices`（8）个切片。`DreamGUI.Memory` 会打印每个字体图集包含什么，`DreamGUI.Memory Json` 以 JSON 打印同样内容。

<a id="three-ways-to-make-a-font-asset"></a>

### 字体资产的三种创建方式

1. **自定义字体文件，嵌入**（`FontType = CustomFontFile`，`bUseExternalFileOrEmbedInToUAsset` 关闭，默认）：编辑器读取文件并把字节保存进资产；烹饪时如果文件还在会再次读取，因此文件更改前保存的资产不会打包过期字节；找不到可嵌入内容的烹饪会报错，而不是产出静默没有字面的字体。
2. **引擎字体字面**（`FontType = EngineFont`）：把字体文件作为 Font Face 导入并在 `EngineFont` 中指定；烹饪时像默认字体一样复制字节。三种方式中最稳健。
3. **外部文件**（`bUseExternalFileOrEmbedInToUAsset` 开启）：游戏在运行时读取该文件，所以必须把它暂存——例如 `Content/Fonts` 中的文件，在 `Config/DefaultGame.ini` 的 `[/Script/UnrealEd.ProjectPackagingSettings]` 下加 `+DirectoriesToAlwaysStageAsUFS=(Path="Fonts")`——并且 `FontFilePath` 必须相对于项目目录（`bUseRelativeFilePath`）；绝对路径在打包游戏中永远无法工作。

字形包（`DreamGlyphBake` 生成的 `.dgp`）是另一种打包预烘焙字形的方式，安装与预热见[字形包、字体排查与打包](../features/glyph-packs.md)。

<a id="cooked-libraries-and-icu-presets"></a>

### 打包后的库与 ICU 预设

打包游戏链接的库与编辑器相同：**FreeType 2.14.1**（引擎的 Win64 Release 库），支持 PNG 位图（CBDT、sbix）和 COLRv0 图层，没有 Brotli，WOFF2 无法加载，SVG 字形被跳过，只有 COLRv1 的字形算缺字；**HarfBuzz 2.4.0** 在除专用服务器外的所有目标上做字形整形；**ICU 64** 负责断行、断词和文化回退；`Emoji_Presentation` 与 `Extended_Pictographic` 编译在库里，所以 emoji 检测在任何预设下都可用，较新的 emoji 来自插件自己的表。这些库只链接过 Win64 版本；其他平台的构建从未链接过它们。Win64 上打包后的行为由打包文本冒烟测试检查。

游戏带多少 ICU 数据由 **Project Settings ▸ Packaging ▸ Internationalization Support**（`InternationalizationPreset`）决定，默认是 **English**；`-I18NPreset=` 可在 `BuildCookRun` 上覆盖。**编辑器始终带全部数据**，所以文本可能在编辑器里一种排法、在包里另一种。

- 任何含**中文、日文或韩文**的游戏都要用 **`EFIGSCJK`** 打包；含**泰文、老挝文、高棉文或缅甸文**的用 **`All`**。
- 在 `English` 预设下，游戏无法把文化切换到中文或日文；断行失去词典，CJK 文本在任意两个字符之间断开，没有短语词典（`PhraseWrap` 退回逐字断行），也没有日文和中文的断行裁剪规则；泰文、老挝文、高棉文和缅甸文只在空格处断行。
- **中文按书写系统回退**：引擎通过 ICU 的 likely subtags 判断文化使用的书写系统，而 English 与 EFIGSCJK 的数据都不带它；打包游戏里 `zh-CN` 原本只退回到 `zh-CN, zh`。DreamGUI 给中文名补回书写系统——给 `zh-CN`、`zh-SG`、`zh` 补 `Hans`，给 `zh-TW`、`zh-HK`、`zh-MO` 补 `Hant`——所以针对 `zh-Hans` 与 `zh-Hant` 的回退条目在包里和编辑器里一样能匹配上；其他语言按语言和地区匹配，这是每个预设都有的。
- 断行跟随**游戏当前文化**（`FInternationalization` 的当前文化）创建词/行迭代器，文化改变时重建，而不是跟随操作系统的语言。

<a id="cold-text-on-android"></a>

### Android 上的冷文本

默认情况下，Android 和 Meta Quest 把完整轮廓场发送给工作线程。`UDreamText` 首次使用时会先在最终图集单元中画一个临时场，因此新打开的标签已经带有字母；高质量像素稍后原地替换它。第一遍绘制和可见的彩色 emoji 仍会消耗游戏线程时间；如果冷页面包含许多不同字符，请在目标设备上测量。默认配置（项目 Engine 配置）：

```ini
[/Script/DreamGUI.DreamUISettings]
bAsyncGlyphRasterization=True
bImmediateGlyphPreview=True
AndroidAsyncGlyphSyncBudgetPerFrame=0
```

把 `bImmediateGlyphPreview=False` 改回成本更低的延迟首次绘制。桌面端的同步数量 `AsyncGlyphSyncBudgetPerFrame` 默认是 24。更多字形行为见[文本排版、字体与富文本](../features/text.md)。

<a id="checking-a-package"></a>

### 检查一个包

- 在打包后的 Development 游戏控制台运行 `DreamGUI.Memory`，看字体、精灵图集和画布占用；`DreamGUI.Memory File=<path>` 写成 JSON（相对路径落在 `Saved/` 下）；`DreamGUI.Memory Json` 直接打印 JSON。
- 运行测试宿主的打包文本冒烟测试，逐字段比对打包与未烘焙两种运行；发布闸门在打标签前执行它。细节见[自动化测试与提交前检查](../tools/automation-tests.md)。
- 确认 ICU 预设、emoji 回退字体及其许可证、外部字体的 UFS 暂存和 `Config/Game.ini` 的 `/DreamGUI` 条目都在构建里。

<a id="mobile-and-quest-history"></a>

## 移动端与 Quest 的历史冒烟

这些结果只适用于当时在设备上测试过的 **Development** 构建；Shipping 版本和完整自动化套件在 Android 与 Quest 上都没有验证。1.1.0 的发布目标是 Win64。XR 模块本身的使用方法见[XR 面板、指针与交互](../spatial/xr.md)。

<a id="quest-3-record"></a>

### Quest 3 的记录

2026-12-24，测试面板的 Development 构建在一台独立的 Quest 3（Android API 34，arm64）上运行。UE 5.8.4 报告启用了 Meta Mobile OpenXR、Vulkan ES 3.1 和 Mobile Multi-View。在最初记录的 95 秒内，场景记录了 15 次左控制器点击、12 次右控制器点击和 9 次头部凝视点击；这些是已分发的点击事件，头部凝视使用头显的前向方向。手指接触、触觉反馈、独立合成器层、PC Link 以及每眼视觉质量仍需要设备特定检查。

冷启动**并不干净**：运行时在第 1 帧从 `xrWaitFrame` 返回错误，随后在视图与手部查询中出现无效时间，并在第 5 帧前出现调用顺序错误；立体渲染和头部跟踪随后恢复。在之后直到捕获结束的 42 个报告窗口中，共报告了 6012 帧；窗口平均值的中位数为 13.89 ms，最慢窗口平均为 16.32 ms。两个启动窗口（每帧 1085.06 ms 和 5811.29 ms）不计入稳态数值；这些应用区间包含合成器节拍和所有其他工作，无法据此确定仅 UI 的 GPU 开销或单帧百分位数。

<a id="mobile-support-surface"></a>

### 移动端的已知支持面

- 触摸已端到端接通（`BindTouch` → 独立输入模块）。
- 虚拟键盘已实现（`FPlatformApplicationMisc::RequiresVirtualKeyboard` → `ShowVirtualKeyboard`）。
- 渲染器中唯一一处实际生效的平台分支会为 Android GLES 翻转剔除设置。
- GLES 上不提供 MSAA，渲染器会回退而不是假装支持；见 *Project Settings ▸ Plugins ▸ DreamUI* 的 `AntiAliasingMethod`。

<a id="pipeline-compiles-and-pso-precache"></a>

### 管线编译与 PSO 预缓存

一条尚未被任何人编译过的图形管线，会由第一次使用它的绘制帧来编译。在桌面 GPU 上这只是几毫秒；在手机 Vulkan 驱动上可能花几秒，而且引擎只有在绘制时编译的管线填满其缓存块（`r.Vulkan.ChunkedPSOCache.MaxSingleCachePSOCount`）时才写入磁盘，因此同一帧可能在每次启动时都卡顿。

DreamGUI 把自己的管线交给引擎的 PSO 预缓存。第一次绘制到某个格式与采样数的目标时，它收集着色器可以用来绘制到该目标的全部管线——批次、合成器、后处理、背景效果、背景模糊、像素排序和图层样式各自绘制到目标本身，以及以单采样绘制到工作纹理，和输出为 HDR 时的 HDR 编码——然后一次性请求；预缓存工作线程在帧继续推进时编译它们。它在首次绘制时而不是启动时做这件事，因为只有那时目标才是已知的：没有移动 HDR 的手机上，那就是后备缓冲区的格式与多采样，启动时没有东西能说明这一点。引擎只通过已注册的收集器预缓存全局着色器的管线，而且在 Android 或 iOS 上从不调用它们（`BaseEngine.ini` 的 `GlobalShaderMode=0`），因此 DreamGUI 在所有平台上都自行请求。

| 设置 | 作用 |
| --- | --- |
| `dreamgui.PSOPrecache` | `1`（默认）开启；`0` 关闭，每条管线由第一次使用它的绘制帧编译；`2` 开启并记录为每个目标预缓存的管线 |
| `r.PSOPrecaching` | 引擎开关；为 `0` 时不预缓存任何内容，不支持 PSO 预缓存的 RHI 上同样如此 |

每次请求会在 `LogDreamGUIRenderer` 下写一行，例如 `Precaching 169 DreamGUI graphics pipelines (4 first) for a target of PF_R8G8B8A8, 4 sample(s), gathered in 25.52 ms.`。它没有覆盖：画布绘制所用材质的管线（属于材质，不属于 DreamGUI）；以及第一次绘制到某个目标的那一帧本身就需要的管线（那一帧才请求，来不及完成，手机首次启动可能因此卡数秒，要靠随游戏打包的引擎管线缓存 `PipelineFileCache`）。在一个演示项目中、发布闸门之外，于 Android 手机（Vulkan，4 采样）上测得：热启动打开每个界面时帧内没有任何管线编译，而首次启动曾花费 3.2 秒。渲染器整体见[渲染、混合、遮罩、渐变与效果](../features/rendering.md)。

<a id="dedicated-server"></a>

## 专用服务器

仓库里没有服务器目标，服务器配置从未编译过。已经做过的是可以靠阅读检查的部分：`#if !UE_SERVER` 块是配平的；真正会破坏服务器构建的问题——在服务器守卫之外引用的成员或函数却在守卫之内声明——不存在；`UDreamUMGWidget` 是唯一带 `UE_SERVER` 块的类，它接触的字段（`SlateWindow`、`SlateWidget`、`WidgetRenderer`）都无条件声明；`WITH_FREETYPE=0` / `WITH_HARFBUZZ=0` 下文本路径暴露的函数都无条件定义，只有函数体被守卫，链接时不会出现未定义符号。

运行时，专用服务器什么都不绘制：UI 管理器不会在其世界中启动（`UDreamUIManagerWorldSubsystem::ShouldRunForNetMode`），包括 PIE 服务器；不绘制画布，也不创建渲染器或绘制行。六个交互子系统本就拒绝在服务器进程中存在（`ShouldCreateSubsystem` → `!IsRunningDedicatedServer()`）；在 PIE 服务器世界里它们找不到管理器，会自动让位。在专用服务器世界里注册的控件会记录一条警告，每个世界只记一次，点名第一个控件；这是警告不是错误，控件在那里无害但无用。本应有管理器却没有的世界（客户端、单机、编辑器世界）仍会触发 ensure。创建 UI 的位置与 PIE 联机模式见[多人游戏与本地 UI](../features/multiplayer.md)。

<a id="known-gaps"></a>

## 已知缺口

- **行高与换行字体测试**：`LineHeightPercentage` 和 `WrapTextAt` 只能通过真实字体资产触达，因此测试未覆盖它们。
- **面板测量**：为换行文本提供宽度的面板——沿自身轴测量的水平框——得到的是段落的单行宽度；文本排得比这更窄时才换行。提供了宽度时（如垂直框提供自身宽度），换行文本会按该宽度下的高度作答。水平布局中的换行文本应显式设 `WrapTextAt`，并自己检查高度。
- **带 `Lex` 名的内容资产**：`Content/Blueprints/LexEventSystemActor_EnhancedInput` 的名字里仍带 `Lex`。重命名 `.uasset` 文件不会重命名其中的对象，只有编辑器侧的重命名能改变它；代码指向的是磁盘上实际存在的内容。
- **编辑器靠测试验证**：编辑器方面的工作由自动化测试验证，而不是逐处肉眼检查；设计器等工具可能存在粗糙之处，遇到问题请报告。
- **平台验证范围**：Mac、Linux、iOS 从未编译或运行；主机不在任何允许列表；专用服务器未构建；Android 与 Quest 只有 Development 冒烟，没有完整自动化或 Shipping 验证。
- **旧引擎内容**：随附内容由 5.8 保存，5.5–5.7 不能直接加载；尚未在支持的最旧引擎中重制材质、Niagara 系统等。

<a id="package-checklist"></a>

## 打包检查清单

1. **发布前**：在 Win64 上运行 BuildPlugin（Editor、Development、Shipping）与测试宿主的打包 Development 文字冒烟测试；两者都是发布闸门。命令与步骤见[运行自动化测试与提交前检查](../tools/automation-tests.md)。
2. **cook**：确认插件带入的 `Config/Game.ini` 生效（`/DreamGUI` 在 `DirectoriesToAlwaysCook`）；显式包列表的 cook 要验证默认字体与材质确实进包。
3. **语言**：按 `InternationalizationPreset` 或 `-I18NPreset=` 选 `EFIGSCJK`/`All`；带 emoji 回退的字体要确认文本字体是彩色可承载类型，并随包附带字体许可证；外部字体文件用 UFS 暂存并以相对路径配置。
4. **运行**：在打包后的 Development 游戏里运行 `DreamGUI.Memory`、`DreamGUI.Memory Json` 看字体图集与画布占用；结合打包文本冒烟的 `TextSmoke.json` 对比未烘焙运行。
5. **排查**：文本、字形与渲染问题先用[诊断、日志与排错入口](diagnostics.md)与[诊断](../diagnostics/index.md)；类与属性签名查 [API 参考](../Reference/index.md)；版本变化见[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)。
