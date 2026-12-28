---
title: "安装插件与配置项目"
description: "本页说明如何把 DreamGUI 1.1.0 装进 UE 5.8 项目：检查要求、克隆并构建、确认安装，以及模块依赖和装完后的第一轮项目配置。"
---

DreamGUI 是 UE 5.8 的项目插件，装法与普通源码插件一样：把仓库放进项目的 `Plugins/`，重新生成工程文件并编译编辑器目标。这一页覆盖安装前后要做的判断和检查；装完之后的设置页见[配置 Project Settings 与默认资源](settings.md)。

<a id="requirements"></a>

## 先看清版本与边界

| 项 | 值 |
| --- | --- |
| 插件版本 | `1.1.0`（描述文件中的 `Version` 为 `110`，`VersionName` 为 `1.1.0`） |
| 引擎 | Unreal Engine `5.8`；源码构建版与 Epic Games Launcher 安装版都可以 |
| 发布与验证目标 | Win64 |
| 插件依赖 | 描述文件启用 `EnhancedInput`、`Niagara`、`SQLiteCore`；`DreamLoc` 以可选依赖声明 |
| 平台声明 | 描述符的 `SupportedTargetPlatforms` 与各模块 `PlatformAllowList` 列出 Win64、Mac、Linux、IOS、Android |
| 许可证 | MIT，fork 自 Lex Liu 的 LGUI / LexUI |

安装前值得知道的几条限制：

- **只需引擎公开头文件。** 插件不引用引擎的私有头文件，因此不需要源码构建的引擎；Launcher 安装版可以直接编译。静态检查 `engine-private-path` 会拦住任何指向 `Runtime/Renderer/Private` 或 `Internal` 路径的 include。
- **随附资产由 5.8 保存。** 即使 `DreamGUIEngineCompat.h` 处理了较旧引擎的 API 差异，插件自带的资产仍要求 5.8 或更新版本，不能在更旧的引擎里打开。
- **描述文件不写 `EngineVersion`。** 版本兼容由 `DreamGUIEngineCompat.h` 处理，因此不能指望描述符替你挡下引擎版本不匹配的问题。
- **Mac、Linux、iOS 从未编译或运行；Android arm64 只在 UE 5.8.4 Development 上做过一台手机与 Quest 3 的冒烟，Shipping 与完整自动化没有验证。** 主机不在任何模块的允许列表内，专用服务器也没有构建过。完整范围见[平台与已知限制](../troubleshooting/platforms.md)。

<a id="bundled-msdfgen"></a>

## 自带的 msdfgen

字形光栅化用 msdfgen 从轮廓生成多通道距离场。上游不提供单文件发行版；Launcher 引擎的 `Engine/Source/ThirdParty/msdfgen/` 只有一个 `msdfgen.tps`。DreamGUI 已在 `ThirdParty/msdfgen-single-file/` 提交生成好的那一对 `msdfgen.h` / `msdfgen.cpp`，所以：

- 普通的 `git clone` 和 GitHub 的 zip 下载都能直接编译，不需要初始化子模块，构建时也不需要 Python；
- 这份拷贝放在 `DreamMsdfgen` 命名空间里，避免与 SlateCore 自带的那份产生符号冲突；
- `ThirdParty/msdfgen` 子模块只供 `Tools/UpdateMsdfgen.ps1` 重新生成单文件对，平时不参与编译；`Tools/UpdateMsdfgen.ps1 -Check` 在两者不一致时返回 1。

如果编译时报 msdfgen 符号缺失，先确认拿到的仓库里确实有 `ThirdParty/msdfgen-single-file/` 这两份文件，而不是一个只含子模块引用的旧拷贝。

<a id="install"></a>

## 把插件装进项目

在 `.uproject` 所在目录执行：

```bash
git clone --branch v1.1.0 https://github.com/TypeDreamMoon/DreamGUI.git Plugins/DreamGUI
```

这条命令检出正式发布标签。要跟进 `main` 开发，去掉 `--branch v1.1.0`。已经装了插件的项目在更新前先保存本地改动，再原地更新；从 1.0.0 升级请照着[升级与迁移](../upgrade/migration.md)做。

装好后重新生成项目文件，并编译编辑器目标。DreamGUI 的源码与资产会随项目一起构建，构建方式与项目里其他源码插件一致。

<a id="no-core-redirects"></a>

### 装完没有 CoreRedirects

DreamGUI 不自带重定向表。用 LGUI、LexUI 或 1.0.0 之前的开发版保存的资产，需要临时把 2.1.0 的 `[CoreRedirects]` 放进项目 `Config/DefaultEngine.ini`，打开并重新保存一遍资产后再删除。步骤见[升级与迁移](../upgrade/migration.md)。

<a id="verify-installation"></a>

## 确认安装成功

启动编辑器后检查三处：

1. **内容浏览器的 Add 菜单**（或在空白处右键）：最上面一组里有 **DreamGUI Widget**；下面的 **DreamGUI** 子菜单分 Basic、Fonts、Graphics、Rich Text 几节。
2. **Project Settings ▸ Plugins**：能看到 **Dream GUI**、**DreamUI** 和 **DreamGUI Editor** 三页；Project Settings 下还有 **Dream Source ▸ UI**。
3. **关卡编辑器的 Tools 菜单**：有 **Open DreamUI Workspace (VSCode)** 与 **Rebuild DUI**。

三处都没有时，按顺序检查：`.uproject` 的 `Plugins` 段里是否启用了 DreamGUI，编辑器目标是否真的编译成功，以及启动日志里插件模块是否加载失败。只编译了游戏目标而没有编译编辑器目标时，编辑器里不会出现这些入口。

<a id="modules"></a>

## 模块组成与加载阶段

描述符共声明 14 个模块：9 个运行时模块、4 个 UncookedOnly 模块和 1 个 Editor 模块。

| 类型 | 模块 | 加载阶段 |
| --- | --- | --- |
| 运行时 | `DreamGUIRenderer`、`DreamGUI`、`DreamGUIInput`、`DreamGUIControls`、`DreamGUIExtensions`、`DreamGUISamples` | `PostConfigInit` |
| 运行时 | `DreamGUIXR`、`DreamTween`、`DreamGUINiagara` | `Default` |
| UncookedOnly | `DreamGUIEditor`、`DreamGUIK2Nodes` | `PreDefault` |
| UncookedOnly | `DreamGUIPsd`、`DreamGUINiagaraEditor` | `Default` |
| Editor | `DreamGUITests` | `PostEngineInit` |

运行时模块按层组织，上层可以引用下层，反过来不行（静态检查 `layering` 会验证头文件引用）：

```text
L4   DreamGUISamples       DreamGUIXR
L3   DreamGUIControls      DreamGUIExtensions
L2   DreamGUIInput
L1   DreamGUI (core)
L0   DreamGUIRenderer      DreamTween

     DreamGUINiagara -> DreamGUI + DreamGUIRenderer
     ------------------------------------------------------------
     UncookedOnly    DreamGUIEditor, DreamGUIK2Nodes, DreamGUIPsd, DreamGUINiagaraEditor
     Editor          DreamGUITests
```

`UncookedOnly` 模块会出现在每个运行未烘焙内容的进程里，包括从编辑器启动的 `-game` 和 Standalone Game。编辑器构建加载它们时会丢弃蓝图保存的字节码并从蓝图重建，控件蓝图类与编译器就在这一步；编辑器之外的这类进程只启动编译器。项目里如果按模块拆分引用 DreamGUI 类型，需要把对应模块加进 `Build.cs`：

| 你在用的东西 | 需要加入的模块 |
| --- | --- |
| 绘制、效果的渲染代理 | `DreamGUIRenderer` |
| 控件、visual、画布、`UDreamUIBPLibrary` | `DreamGUI` |
| 事件系统、射线检测器、导航、视口客户端、`DreamUITextInputRouter` | `DreamGUIInput` |
| `Dream*` 控件与 `UI*` 行为 | `DreamGUIControls` |
| 跟踪指针、腕部面板、XR 表面 | `DreamGUIXR` |
| 补间动画 | `DreamTween` |
| 线、环、特效、渲染目标辅助 | `DreamGUIExtensions` |
| Niagara 粒子视觉元素 | `DreamGUINiagara` |

```cpp
// MyGame.Build.cs
PublicDependencyModuleNames.AddRange(new string[] { "DreamGUI", "DreamGUIInput", "DreamGUIControls" });
```

<a id="plugin-folder"></a>

## 插件里有什么

| 路径 | 内容 |
| --- | --- |
| `Source/` | 上述模块的 C++ 源码 |
| `Content/` | 默认字体与材质、控件预设蓝图、EnhancedInput 资产、样例 `Samples/HelloDreamGUI.dui` |
| `DreamSource/UI/` | 插件自带的 `.dui` 源码与 UI 预设 |
| `DreamSource/Shader/`、`DreamSource/FX/` | 材质与 Niagara 定义的源文件（1.1.0 从旧位置移来，生成的 `.uasset` 路径不变） |
| `Config/` | `Game.ini` 与 `FilterPlugin.ini` |
| `Docs/` | 插件自带的英文/中文手册；本站是它的重写版 |
| `Resources/UMGParity/` | 每个 UMG 类一张成员对照表 |
| `ThirdParty/` | msdfgen 单文件副本 |
| `Tools/` | 测试、基准、字体生成、参考文档等脚本 |

`Config/Game.ini` 把 `/DreamGUI` 加入 `DirectoriesToAlwaysCook`。默认材质、默认字体这些资产挂在原生 CDO 的软路径上，不产生资产依赖；在按显式包列表驱动的 cook 里它们本不会被捎带进包，整个 UI 会画成空白。这个文件必须叫 `Game.ini` 才会并入 Game 分支。`Config/FilterPlugin.ini` 则负责在 BuildPlugin 打包时带上 `Game.ini`、`DreamSource/UI/Presets`、`DreamSource/Shader`、`DreamSource/FX`、文档和 msdfgen 等文件。不要改名或删掉这两个配置。

插件运行时写日志的类别：

| 日志类别 | 使用方 |
| --- | --- |
| `DreamGUI` | 核心以及 Input、Controls、Extensions、Samples 等运行时模块 |
| `LogDreamGUIRenderer` | `DreamGUIRenderer`（位于核心之下，故独立类别） |
| `DreamTween` | `DreamTween` |
| `DreamGUIEditor` | 设计器与资产工具 |
| `DreamGUIK2Nodes` | 蓝图节点 |
| `LogDreamGUIReferenceDocs` | 参考文档生成命令 |

统计组是 `stat DreamGUI` 与 `stat DreamTween`。看日志与排错入口见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)。

<a id="not-umg-not-lexui"></a>

## 它不是 UMG，也不是 LexUI 的直接升级

DreamGUI 与 UMG 的关系是“词汇沿用、结构不同”：控件、面板和属性的名字尽量沿用 UMG 的叫法，但对象模型、布局和绑定是 DreamGUI 自己的一套。

- 控件是挂在树上的 `UObject`（`UDreamWidget`），不是 `SWidget`，也没有对应的 Slate 控件；视觉、布局容器、行为和输入都以组件或子对象的形式挂上去。
- 排版是“盒子优先”：矩形由你给定，文本在框内对齐，可以溢出；`AnchorData` 用锚点和枢轴定位，而不是 UMG 的插槽规则。
- 只有继承自 `UDreamTextUserWidget` 的控件蓝图才能从 `.dui` 构建层级；UMG 的 `UWidgetBlueprint` 不能直接转成 `.dui`。需要把 UMG 放进 DreamGUI 画面时走 `UDreamNativeWidgetHost`，见[在 DreamGUI 中嵌入 UMG](../features/umg-interop.md)。
- 与 UMG 的逐成员差异写在插件的 `Resources/UMGParity/` 下（58 张类表，成员标为 `adopt`、`map` 或 `reject` 并给原因），自动化测试会拿它和 UMG 反射双向核对。

DreamGUI 从 Lex Liu 的 LGUI / LexUI 分叉而来，不是它的直接替代品。分叉基线是上游 `LexUI/5.7` 的 `765efeaf1`（2026-07-13），之后 rebase 到 `97d281376`（2026-07-21），此后的上游修复手工移植。与上游差异最大的两处是布局和设计器：上游的 FlexBox、Grid 布局族在这里被整族删除，只保留 UMG 形状的面板；设计器大部分重写。此外还重建了文本的盒优先控制项（`Margin`、`LineHeightPercentage`、`WrapTextAt`、Best Fit）、三维渲染变换与透视、按本地玩家分开的输入，以及只遍历变化控件、就地打补丁的渲染路径；上游的预制体资产模型与 `Apply` 流程被移除，界面树改为一个类。许可证与致谢见仓库的 `LICENSE` 和 [贡献指南](../contributing/index.md)。

<a id="first-decisions"></a>

## 装完后的第一轮配置

安装只解决“插件能编译、菜单能看到”。让一个界面真正跑起来，还有三件事值得依次决定：

1. **设置页与默认资源。** 默认字体、默认 UI 材质、事件系统 Actor、Tab 导航与输入行为都从[配置 Project Settings 与默认资源](settings.md)里读。新建项目通常保持默认即可；用 EnhancedInput 的项目要改 `EventSystemActorClass`。
2. **源目录。** `.dui` 是源码，不是资产，默认放 `<Project>/DreamSource/UI/`，不能放进 `Content/`。旧项目的 `DUI/` 仍会被读取，两者并存时只读新目录。细节见[管理源目录与旧 DUI 目录](source-directory.md)。
3. **键盘字符输入与输入模式。** 两个可选但建议尽早决定的配置：非美式键盘要接管 `GameViewportClient` 才能打对字；在引擎的 UI-only 输入模式下要让 DreamGUI 收到输入，需要打开 Slate 输入源；DreamGUI 自己的 UI-only 输入模式则需要插件视口客户端或 Slate 输入源。做法和失败面见[配置键盘字符输入与输入模式](keyboard-input.md)。

然后就可以照着[创建第一个文本控件蓝图](first-widget.md)把一份 `.dui` 显示到屏幕上。如果只想先确认 C++ 模块依赖，`Build.cs` 的例子已在上文。

<a id="installation-problems"></a>

## 常见安装问题

| 现象 | 常见原因与处理 |
| --- | --- |
| 编译时报 msdfgen 找不到 | 拿到的仓库缺少 `ThirdParty/msdfgen-single-file/`；确认用的是含该目录的完整克隆或 zip，而不是旧版只带子模块的副本 |
| 编辑器里没有 DreamGUI 菜单 | 项目没启用插件、只构建了游戏目标、或插件模块编译失败；检查 `.uproject` 与编译日志 |
| 打开项目提示资产版本过新 | 用了低于 5.8 的引擎；随附资产由 5.8 保存，必须用 5.8 或更新版本 |
| 打包后界面空白 | cook 走了显式包列表，而 `Config/Game.ini` 的 `DirectoriesToAlwaysCook` 没生效；不要改 `Game.ini` 的名字或内容 |
| 旧项目里类名解析失败或资产丢引用 | 旧类名需要临时重定向并重存，见[升级与迁移](../upgrade/migration.md) |
| 改完设置不生效 | 两个运行时设置页在使用处读取，运行时改动下一帧生效；编辑器设置和 DreamMCP 端点开关需要重启编辑器 |
