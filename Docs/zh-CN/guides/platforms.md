---
title: 平台与状态
description: DreamGUI 1.1.0 的目标平台为 Unreal Engine 5.8 上的 Win64。请查看发布检查、早期的 Android 与 Quest 测试、引擎兼容性以及已知缺口。
---

[DreamGUI 1.1.0](../changelog/1.1.0.md) 的发布目标是 **Unreal Engine 5.8 上的 Win64**。本表包含早期构建的检查结果。Android 真机与 Quest 3 的结果描述的是在这些设备上测试过的特定 Development 构建。

| | 编译过 | 运行过 |
| --- | --- | --- |
| **Win64** | 编辑器、Development 游戏和 Shipping 游戏 | 编辑器自动化测试以及[打包的 Development 文本冒烟测试](#the-release-gate) |
| Mac、Linux | 从未 | 从未——这里没有对应的机器或工具链 |
| Android arm64 | UE 5.8.4 Development 游戏，ETC2 真机包和 ASTC Quest 包 | 演示在一台真机上运行过。[Quest 3 冒烟测试](#quest-3) 测试了 OpenXR 输入。Shipping 版本和完整自动化测试套件在两者上仍未验证。 |
| iOS | 从未 | 从未 |
| 主机 | 否 | 不在任何模块的 `PlatformAllowList` 中 |
| 专用服务器 | 从未——没有构建过服务器目标 | 否 |

<a id="engine-versions"></a>

## 引擎版本

**5.8** 是唯一用于运行时测试的引擎版本。早期的编译结果仅适用于当时测试的修订版本。

| 引擎 | 已编译 | 已运行 |
| --- | --- | --- |
| **5.8** | 编辑器、Development 游戏和 Shipping 游戏 | 编辑器自动化测试以及打包的 Development 文本比对 |
| 5.7 | 仅源码审查 | 从未 |
| 5.6 | 早期在 Win64 上的编辑器与 Development 游戏构建 | 从未 |
| 5.5 | 早期在 Win64 上的编辑器与 Development 游戏构建 | 从未 |
| 5.4 及更早版本 | 否 | 否——在 Sequencer 中绑定控件建立在 5.5 新增的自定义绑定之上 |

在 5.5 到 5.7 上，从“编译通过”到“正常工作”之间还隔着两件事：

- **内容是由 5.8 保存的。** 默认字体、材质、Niagara 系统以及插件 `Content` 下的蓝图都是旧版引擎拒绝加载的包，因此插件在这些引擎上启动时没有它们。它们必须在支持的最旧引擎中重新制作——材质和系统要基于其 `DreamSource/Shader` 和 `DreamSource/FX` 源重新制作——而这尚未完成。
- **什么都没有运行过。** 自动化测试套件需要这些内容，因此它在那些引擎上也没有运行过。

代码是为最新引擎编写的；当旧版引擎对某个 API 的写法不同或根本没有该 API 时，差异在 `Source/DreamGUIRenderer/Public/DreamGUIEngineCompat.h` 中统一处理一次，每个条件编译保护都会指明引入较新形式的引擎。在旧版引擎上，除写法之外的差异如下：

| 此前版本 | 不同之处 |
| --- | --- |
| 5.8 | Content Browser 的 Add 菜单把 DreamGUI 资产归入子菜单，而不是分区。本地化文本不携带译者注释。HDR 目标的纸白由 `r.HDR.UI.Luminance` 决定。手柄型号取自正在轮询的设备，而不是设备注册表。渐变编辑器没有 alpha 行 |
| 5.7 | 一帧的渲染命令逐条入队，而不是记录下来一起发送。UI 管理器从世界的清理流程中得知其世界已结束播放。光线追踪渲染目标表面只为单个参考视图收集 |
| 5.6 | `.dui` 声明的变量保存在控件蓝图自身，并由插件的编译器转换为属性：5.5 的蓝图没有生成变量列表 |

<a id="the-release-gate"></a>

## 发布闸门

在为版本打标签之前，请在 Win64 上运行这两项检查。

1. **BuildPlugin** 为编辑器以及 Development 和 Shipping 游戏配置编译插件。
2. **测试宿主的打包文本冒烟测试**使用已烹饪的内容运行 Development 游戏。它将渲染图像和文本诊断结果与在未烹饪内容上运行同一界面的结果进行比对。参见[测试流程](../tools/tests.md#the-packaged-text-smoke-test-and-the-release-gate)和[字体与打包](fonts-and-packaging.md#5-checking-a-package)。

成功的 Shipping 构建可验证编译。打包的运行时比对使用 Development 配置。Android 与 Quest 冒烟测试与这些检查分开进行。

<a id="what-the-listed-platforms-mean"></a>

## 列出的平台意味着什么

每个模块的 `PlatformAllowList` 和描述符的 `SupportedTargetPlatforms` 列出了代码所面向的五个平台——Win64、Mac、Linux、IOS、Android——并且有一个测试让两者保持一致；`DreamGUIEditor` 和 `DreamGUIK2Nodes` 只列出 Win64、Mac 和 Linux。它们说明的是构建工具会*尝试*编译什么、烹饪器会烹饪什么。实际检查过的构建和运行见上表。

<a id="quest-3"></a>

## Quest 3

2026-12-24，[测试面板](xr-panels.md#launch-the-development-test-panel) 的 Development 构建在独立 Quest 3（Android API 34，arm64）上运行。UE 5.8.4 报告启用了 Meta Mobile OpenXR、Vulkan ES 3.1 和 Mobile Multi-View。在最初记录的 95 秒内，场景记录了 15 次左控制器、12 次右控制器和 9 次头部凝视点击。这些是已分发的点击事件。头部凝视使用头显的前向方向。手指接触、触觉反馈、独立合成器层、PC Link 以及每眼视觉质量仍需设备特定检查。

冷启动**并不干净**。运行时在第 1 帧从 `xrWaitFrame` 返回了错误，随后在视图和手部查询中出现无效时间，并在第 5 帧前出现调用顺序错误。立体渲染和头部跟踪恢复了。在随后直到该次捕获结束的 42 个报告窗口中，共报告了 6012 帧。**窗口平均值**的中位数为 13.89 ms，最慢窗口平均为 16.32 ms。两个启动窗口（每帧 1085.06 和 5811.29 ms）不计入这一稳态数值。这些应用区间包含合成器节拍和所有其他工作。数据无法确定仅 UI 的 GPU 开销或单帧百分位数。

<a id="mobile"></a>

## 移动端

真机冒烟测试并不等于完整的移动端覆盖：

- 触摸已端到端接通（`BindTouch` → 独立输入模块）；
- 虚拟键盘已实现（`FPlatformApplicationMisc::RequiresVirtualKeyboard` → `ShowVirtualKeyboard`）；
- 渲染器中唯一一处实际生效的平台分支会为 Android GLES 翻转剔除设置。

GLES 上*不*提供 MSAA，渲染器会回退而不是假装支持——见 *Project Settings ▸ Plugins ▸ DreamUI* 中的 `AntiAliasingMethod`。

<a id="pipeline-compiles"></a>

### 管线编译

一条尚未被任何人编译过的图形管线，会由第一次用它绘制的帧来编译。在桌面 GPU 上这只有几毫秒；而手机的 Vulkan 驱动编译一条可能要花上几秒，并且引擎只有在编译于绘制时的管线积累到填满其缓存的一个块（`r.Vulkan.ChunkedPSOCache.MaxSingleCachePSOCount`）时才把它们写入磁盘，因此同一帧可能在每次启动时都卡顿。

DreamGUI 将自己的管线交给引擎的 PSO 预缓存。第一次绘制到某个给定格式与采样数的目标时，它会收集其着色器能用来绘制到该目标的全部管线——批次、合成器、后处理、背景效果、背景模糊、像素排序和图层样式，各自绘制到目标本身，并以单采样绘制到它们所用的工作纹理，以及输出为 HDR 时的 HDR 编码——然后一次性请求它们全部；预缓存的工作线程会在帧继续推进的同时编译它们。它在首次绘制时而不是在启动时做这件事，因为只有那时目标才是已知的：在没有移动 HDR 的手机上，那就是后备缓冲区的格式、多采样，而启动时没有任何东西能说明这一点。

引擎只通过已注册的收集器来预缓存全局着色器的管线，而在 Android 或 iOS 上从不会调用它们（`BaseEngine.ini` 中的 `GlobalShaderMode=0`），因此 DreamGUI 在所有平台上都自行请求。

| 设置 | |
| --- | --- |
| `dreamgui.PSOPrecache` | `1`（默认）开启；`0` 关闭，每条管线由第一次用它绘制的帧编译；`2` 开启，并记录它为其预缓存的每个目标 |
| `r.PSOPrecaching` | 引擎的开关；当它为 `0` 时不会预缓存任何内容，在不预缓存 PSO 的 RHI 上也是如此 |

每次请求都会在 `LogDreamGUIRenderer` 下记录一行：`Precaching 169 DreamGUI graphics pipelines (4 first) for a target of PF_R8G8B8A8, 4 sample(s), gathered in 25.52 ms.`

它没有覆盖的内容：

- 画布绘制时所用材质的管线——它们属于材质，而不是 DreamGUI；
- 第一次绘制到某个目标的那一帧本身就需要的管线：它在那一帧才被请求，来不及完成。在安装后的首次启动中，这在手机上可能长达数秒；随游戏一起打包的管线缓存（引擎的 `PipelineFileCache`）才是覆盖它的手段。

在一个演示项目中、于发布门禁之外，在一台 Android 手机（Vulkan，4 采样）上测得：热启动打开每个界面时，帧内都没有任何管线编译，而首次启动曾花费 3.2 s。

<a id="dedicated-server"></a>

## 专用服务器

此项目中没有服务器目标，因此服务器配置从未编译过。已完成的是可以通过阅读来检查的部分：

- `#if !UE_SERVER` 块是配平的；
- 真正会破坏服务器构建的问题——**没有任何在服务器守卫之外被引用的成员或函数是在守卫之内声明的**。`UDreamUMGWidget` 是唯一带有 `UE_SERVER` 块的类，而它们接触的每个字段（`SlateWindow`、 `SlateWidget`、`WidgetRenderer`）都是无条件声明的；
- `WITH_FREETYPE=0` / `WITH_HARFBUZZ=0` 也以同样方式处理：文本路径暴露的每个函数都是无条件*定义*的，只有函数体被守卫，因此链接时不会出现未定义的内容。

在运行时，专用服务器什么都不绘制，UI 管理器不会在其世界中启动（`UDreamUIManagerWorldSubsystem::ShouldRunForNetMode`），包括 play-in-editor 服务器：不绘制画布，也不创建渲染器或绘制行。六个交互子系统本就拒绝在服务器进程中存在（`ShouldCreateSubsystem` → `!IsRunningDedicatedServer()`）；在 play-in-editor 服务器的世界中，它们找不到管理器，于是自动让位。

<a id="test-coverage"></a>

## 测试覆盖

自动化测试套件是插件的一部分——上游没有。用 `Automation RunTests DreamGUI` 运行它，或通过预设使用 `Tools/Tests/Invoke-DreamGUITests.ps1`，后者会说明运行了多少个测试；预设见[测试](../tools/tests.md)。打包后的游戏由测试宿主的打包文本冒烟测试检查，发布闸门会运行它。

<a id="known-gaps"></a>

## 已知缺口

- `LineHeightPercentage` 和 `WrapTextAt` 只能通过真实的字体资产触达，因此测试未覆盖它们。
- 一个为换行文本提供宽度的面板——一个沿自身轴向测量的水平框——得到的回答是段落的单行宽度；当文本排布得比这更窄时才会换行。（提供了宽度时，如垂直框提供自身宽度，换行文本会以该宽度下的高度作答。）
- 还有一个内容资产的名字中带有 `Lex`（`Content/Blueprints/LexEventSystemActor_EnhancedInput`）。重命名 `.uasset` 文件不会重命名其中的对象，因此只有编辑器侧的重命名能改变它；代码指向的是磁盘上实际存在的内容。
- 编辑器方面的工作由测试验证，而非肉眼检查。设计器中可能存在粗糙之处。

报告：https://github.com/TypeDreamMoon/DreamGUI/issues
