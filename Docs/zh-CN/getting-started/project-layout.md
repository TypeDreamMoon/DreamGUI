---
title: 项目里的布局
description: 运行时模块的分层与各自装什么、C++ 要在 Build.cs 里加哪个模块、.dui 文件放在哪里、插件目录里每个文件夹是什么，以及日志类别。
---

<a id="module-layers"></a>

## 模块分层

DreamGUI 1.1.0 有九个运行时模块。六个在 `PostConfigInit` 加载，三个在 `Default` 加载。完整加载顺序参见[安装](installation.md)。`Tools/Tests/static_checks.py` 中的 `layering` 规则检查带编号的 DreamGUI 模块之间的 include。每个模块都可以包含自己的头文件以及更低层的头文件。DreamTween 是独立的，Niagara 集成使用 core 和 renderer。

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

| 模块 | 层 | 装什么 |
| --- | --- | --- |
| `DreamGUIRenderer` | L0，核心之下 | 绘制 DreamUI 的 view extension 和绘制渲染目标画布的 render command、它们的着色器、顶点与索引格式、画布用来回答材质参数的材质代理、后处理代理以及各效果共用的屏幕读写、`DreamUI.Stats` 背后的阶段计时。它对控件一无所知：它要的东西由核心注册给它 |
| `DreamGUI` | L1，核心 | 控件、visual、画布合批、布局、文本与 `.dui`、动画、事件契约、为渲染器保存画布分段的 render root，以及 PNG 截图 |
| `DreamGUIInput` | L2，核心之上 | 输入系统：事件系统及其预设 Actor、射线检测器与输入模块、动作路由、导航、拖放、提示框与模态、控件库所基于的 selectable 基类，以及游戏视口客户端 |
| `DreamGUIControls` | L3，输入之上 | 控件库：`Dream*` 控件（按钮、开关、滑条、列表、对话框、标签页……）、构成它们的 `UI*` 行为、动作栏、样式表，以及与 UMG 的互操作 |
| `DreamGUIExtensions` | L3，输入之上 | 2D 线、多边形和环，静态网格 visual，retainer box 与渲染目标辅助，歌词，具体的网格修改器，以及背景模糊、像素化和像素排序效果 |
| `DreamGUIXR` | L4，位于扩展之上 | 跟踪指针、手腕面板和浮动面板、渲染目标表面以及立体层。在 Default 阶段加载，并使用 UE 跟踪接口。 |
| `DreamGUISamples` | L4，控件之上 | 展示场景和控件画廊 |
| `DreamTween` | L0，独立 | 补间动画；加载阶段是 `Default` |
| `DreamGUINiagara` | 位于 core 和 renderer 之上 | 粒子视觉效果、网格生成和 Niagara 触发器 |
| `DreamGUIPsd` | 仅限未烘焙 | PSD 和 PSB 的读取、写入以及图层映射 |
| `DreamGUINiagaraEditor` | 仅限未烘焙 | Niagara 材质转换和细节自定义 |
| `DreamGUIEditor`、`DreamGUIK2Nodes` | 只在未烹饪环境 | 设计器和资产工具；蓝图节点。凡是运行未烹饪内容的进程都会加载它们，从编辑器启动的游戏（`-game`、Standalone Game）也算 —— 编辑器构建加载时会丢掉蓝图保存的字节码、从蓝图重建，而控件蓝图类和它的编译器就在这里。编辑器之外只启动编译器 |
| `DreamGUITests` | 编辑器 | 自动化测试套件 |

<a id="which-module-your-c-adds"></a>

### C++ 要加哪个模块

用到哪个拆出去的模块里的类型，就把那个模块加进你的 `Build.cs`。大致的对应是：

| 你在用 | 模块 |
| --- | --- |
| 绘制、效果的渲染代理 | `DreamGUIRenderer` |
| 控件、visual、画布、`UDreamUIBPLibrary` | `DreamGUI` |
| 事件系统、射线检测器、导航、视口客户端、`DreamUITextInputRouter` | `DreamGUIInput` |
| `Dream*` 控件和 `UI*` 行为 | `DreamGUIControls` |
| 追踪指针、手腕面板和 XR 表面 | `DreamGUIXR` |
| Niagara 粒子视觉效果 | `DreamGUINiagara` |
| 独立的补间动画 | `DreamTween` |
| 线、环、效果、渲染目标辅助 | `DreamGUIExtensions` |

```cpp
// MyGame.Build.cs
PublicDependencyModuleNames.AddRange(new string[] { "DreamGUI", "DreamGUIInput", "DreamGUIControls" });
```

以 1.0.0 保存的资产保留其类名。在打开以旧名称保存的资产之前，请按照[迁移](../guides/migration.md)应用临时重定向并重新保存它们。

<a id="where-dui-files-live"></a>

## .dui 文件放在哪

放在源码文件夹下：项目自己的（默认是 `<Project>/DreamSource/UI/`），或者某个已启用插件的（`<Plugin>/DreamSource/UI/`）。**不放在 `Content/` 下** —— `.dui` 是源码，不是资产：放在 `Content/` 下时，烹饪器会去遍历它，内容浏览器里会显示一个打不开的文件，而一个发布控件类的插件得把源码放进它的烹饪内容里才能被找到。

`DreamSource/` 是每个 Dream 插件存放其文本源码的地方，每种语言一个文件夹（`DreamSource/UI/`、`DreamSource/FX/`、`DreamSource/Shader/`……），这样它们可以集中管理，而不必作为项目根目录下的一个个独立文件夹。

<a id="choosing-the-projects-folder"></a>

### 选择项目的文件夹

*Project Settings ▸ Dream Source ▸ UI ▸ Source Directory* 设置项目的文件夹，相对于项目目录。它保存在 `Config/DefaultDreamSource.ini` 中，VS Code 扩展也会读取它：

```ini
[/Script/DreamGUI.DreamUISourceSettings]
SourceDirectory=(Path="DreamSource/UI")
```

绝对路径或空值会被视为默认值。插件的文件夹不可配置：它始终是 `<Plugin>/DreamSource/UI/`。

<a id="the-old-dui-folder"></a>

### 旧的 DUI/ 文件夹

在此布局之前，源码放在 `<Project>/DUI/` 和 `<Plugin>/DUI/` 中。这些文件夹已弃用但仍会被读取，且没有终止日期：

| `DreamSource/UI/` | `DUI/` | 读取的内容 | 提示你的内容 |
| --- | --- | --- | --- |
| 存在 | — | `DreamSource/UI/` | 无 |
| 存在 | 存在 | `DreamSource/UI/` | `DUI/` 被忽略：把它仍然保存的内容合并过来，然后删除它 |
| — | 存在 | `DUI/` | `DUI/` 已弃用：把它移到 `DreamSource/UI/` |
| — | — | 暂无 | 无；编辑器创建的文件夹（新建文件、*Open DreamUI Workspace*）是 `DreamSource/UI/` |

该提示每个会话会在 Output Log 中输出一次。在编辑器中它还会显示为一个带三个按钮的通知：**Migrate** 把 `DUI/` 移到配置的文件夹（若该文件夹已存在则拒绝），**Don't show again** 在此机器上停止该通知（日志行仍保留），以及 **Later**。仍位于 `<Plugin>/DUI/` 的插件只会记录日志。移动文件夹不会改变任何文件或资产：路径是相对于该文件夹存储的（见下文），因此从新文件夹解析结果相同。

指向另一个文件的路径 —— 蓝图的 Source File，或者 `use` 后面那个 —— 有三种写法：

| 写法 | 含义 |
| --- | --- |
| `Panels/Settings.dui` | 相对某个源码文件夹：先找项目的，再依次找每个插件的，取第一个包含该文件的 |
| `Plugin.MyPlugin:Panels/Settings.dui` | 那个插件的源码文件夹 |
| `D:/Work/Proj/DreamSource/UI/Panels/Settings.dui` | 绝对路径，按原样使用 |

裸的相对路径意思是"哪个根有它就是哪个"，方便，但两个根里有同一个相对路径时就有歧义 —— 这正是插件限定写法存在的原因。在设计器里选文件时，选到的绝对路径会被转回可移植的写法：项目根下的存成相对路径，插件根下的存成 `Plugin.X:…`，都不在的才原样存成绝对路径（拒收会让选择框悄悄丢掉你的选择）。

```dui
use "Settings/SettingsLibrary.dui"
use "Plugin.MyPlugin:Panels/Row.dui" as Row
use /Game/UI/WBP_Slider as Slider

VerticalBox Root {
    Spacing = 12
    Row Audio { Label = "Audio" }
    Slider Volume
}
```

<a id="what-the-editor-writes"></a>

## 编辑器写入的内容

| 文件 | 说明 |
| --- | --- |
| `Intermediate/DreamSource/ui.db` | 供非 Unreal 编辑器使用的 SQLite 数据库：`symbols` 表（编译器知道的每个标签、属性、枚举、事件和视图模型 —— 在启动时和 `DreamUI.ExportSymbols` 时重写，只写有变化的行）以及 `diagnostics` 表（本次会话编译的每个 `.dui` 及其问题）。VS Code 扩展从中获取补全和报告。仅在项目有源码文件夹时写入。 |
| `Intermediate/DreamSource/UI/Bridge/` | VS Code 扩展与运行中的编辑器通信所经由的投递文件夹（参见 [VS Code extension](../tools/vscode.md)）。 |
| `<source folder>/DreamUI.code-workspace` | 由 *Tools ▸ Open DreamUI Workspace (VSCode)* 根据当前源码文件夹重写并打开。 |

`Intermediate/DreamSource/` 下的所有内容都会自行重建，并且不纳入版本控制。它取代了早期版本的 `DUI/.dui-symbols.json`、`DUI/.dui-diagnostics.json` 和 `Saved/DreamGUI/Bridge/`；Migrate 会删除这两个 json 文件，除此之外它们不再被本插件写入或读取。

一个用了 DreamGUI 的项目大概是这样：

```text
MyProject/
  Config/
    DefaultDreamGUI.ini
    DefaultDreamSource.ini
    DefaultEngine.ini
  Content/
    UI/
      WBP_HelloDreamGUI.uasset
  DreamSource/
    UI/
      HelloDreamGUI.dui
      DreamUI.code-workspace
  Intermediate/
    DreamSource/
      ui.db
  Plugins/
    DreamGUI/
```

项目的 `Config/DefaultDreamGUI.ini` 存的是 *Project Settings ▸ Plugins ▸ Dream GUI* 的值（见[安装](installation.md)）。

<a id="what-is-in-the-plugin-folder"></a>

## 插件目录里有什么

```text
DreamGUI/
  Config/
    Game.ini
    FilterPlugin.ini
  Content/
  DreamSource/
    Shader/
    FX/
    UI/
  Docs/
  Images/
  Resources/
  Shaders/
  Source/
  ThirdParty/
  Tools/
  DreamGUI.uplugin
  CHANGELOG.md
  LICENSE
  README.md
  README.zh-CN.md
```

<a id="config"></a>

### Config

从 1.0.0 起插件不再带 CoreRedirects，按旧名字保存的资产怎么重存一次，见[升级](../guides/upgrading.md#from-21-to-100)。

- **`Game.ini`** —— 把 `/DreamGUI` 加进 `DirectoriesToAlwaysCook`。插件自己伸手去拿的资产（默认材质、字体、精灵预设……）是赋给原生 CDO 的软指针，不产生资产依赖；没有这一行，按显式包列表烹饪时它们一个也不会进包，整个 UI 画成空白。文件必须叫 `Game.ini` 才会被并入 Game 分支。
- **`FilterPlugin.ini`** —— BuildPlugin 默认只打包 `/Source`、`/Content`、`/Resources`、`/Shaders` 和 `/Binaries/ThirdParty`；这里列出其余必须随插件走的文件：上面的 `Game.ini`、`DreamSource/UI/Presets` 下的 UI 预设、`DreamSource/Shader` 和 `DreamSource/FX` 中的定义、README、CHANGELOG、`Docs/` 下的文档和参考，以及 msdfgen 的源码与许可证。

<a id="content"></a>

### Content

默认字体（`DefaultFont_DistanceField` 及其 `_Bold`、`_Italic`、`_BoldItalic` 和 `_CJK` 四个字面，还有 `DefaultFont_Bitmap`）、`Materials/` 下的材质与材质函数、精灵与纹理预设、`Blueprints/` 下的事件系统 Actor、 `Controls/` 下的控件蓝图（`BP_Button`、`BP_Toggle`、`BP_Dropdown`……）、`EnhancedInput/` 下的输入动作和映射上下文（`IA_*`、`IMC_DreamUIInputContext`），以及 `Samples/HelloDreamGUI.dui`。

<a id="dreamsourceshader"></a>

### DreamSource/Shader

`Content/Materials` 的源码（`.dsm` / `.dsf`）。`.uasset` 是构建产物，和源码一起提交，所以 **DreamGUI 不依赖 DreamShader**：没装 DreamShader 时，那些材质就是普通的 `UMaterial` 和 `UMaterialFunction`。只有想从文本重建它们时才需要 DreamShader。

现有材质仍可记录位于 `DShader/` 下的源码路径。移动后如需导航源码，请使用一个可[解析已移动的插件源码](https://github.com/TypeDreamMoon/DreamShader/pull/114)的 DreamShader 构建。要检查安装情况，请在重建任何资产之前打开 `DreamUI_HoloFoil` 和 `MF_DreamUI_Shade` 的源码。两者都应在 `DreamSource/Shader/` 下打开，且不存在旧文件夹。先重建可能会替换原始路径标记，并掩盖迁移问题。

<a id="dreamsourcefx"></a>

### DreamSource/FX

DreamFX 在此读取已打包的 Niagara 定义。例如，打开随附的 `NS_DreamUI_FlyTo` 系统的源码应跳转到 `DreamSource/FX/Niagara/NS_DreamUI_FlyTo.dfs`。

<a id="docs"></a>

### Docs

从[手册](../README.md)开始。[语言参考](../language/index.md)、[迁移指南](../guides/migration.md)、[字体打包指南](../guides/fonts-and-packaging.md)和[发行说明](../changelog/1.1.0.md)位于各自的专题目录中。中文手册在 `zh-CN/` 下镜像这些路径。[类参考](../Reference/index.md) 来自反射。用编辑器 commandlet 重新生成其英文源。

```powershell
UnrealEditor-Cmd.exe "MyGame.uproject" -run=DreamGUIReferenceDocs -culture=en
```

<a id="resources"></a>

### Resources

插件图标、编辑器图标，以及 `UMGParity/`：每个 UMG 类一张表（共 58 张），每个成员都标注为：在此处名称和含义相同、在此处以其他名称或位于其他类型上，或是被有意省略并说明原因。自动化测试套件将这些表与 UMG 自身的反射进行双向核对。参见[它与 UMG 有何不同](about.md) 和 [UMG 对等](../controls/umg-parity.md)。

<a id="shaders-source-thirdparty"></a>

### Shaders、Source、ThirdParty

`Shaders/Private` 存放渲染器的 `.usf` / `.ush`；`Source/` 存放上述十个模块；`ThirdParty/` 存放 msdfgen 子模块和提交的单文件副本（参见 [安装](installation.md)）。

<a id="tools"></a>

### Tools

| 文件夹 | 说明 |
| --- | --- |
| `Tools/Tests` | 测试运行器 `Invoke-DreamGUITests.ps1`、其预设、静态检查、结果摘要（参见 [测试](../tools/tests.md)） |
| `Tools/TestHost` | 一个仅用于构建插件并运行其测试的最小宿主项目，以及打包文本冒烟测试 |
| `Tools/Bench` | 性能工作所依据的两个基准：一屏 5000 个按钮和一个关卡中 2688 个世界空间面板（参见 [基准测试](../tools/bench.md)） |
| `Tools/Fonts` | `make_default_fonts.py`，用于构建默认字体 |
| `Tools/TextParity` | DreamGUI、Slate 和 Chrome 在同一文本语料上的对比 |
| `Tools/ModuleSplit` | 将运行时模块从核心中拆分出来的脚本 |
| `Tools/UpdateMsdfgen.ps1` | 从子模块重新生成单文件 msdfgen 副本 |
| `Tools/Get-DreamGUIEnvironment.ps1` | 打印缺陷报告所需的插件、引擎和系统信息，而无需启动引擎 |

<a id="log-categories"></a>

## 日志类别

| 类别 | 使用方 |
| --- | --- |
| `DreamGUI` | 核心及其之上的运行时模块（Input、Controls、Extensions、Samples）；编辑器的一部分也使用它 |
| `LogDreamGUIRenderer` | `DreamGUIRenderer`。它位于核心之下，无法使用核心的类别，因此拥有自己的类别 |
| `DreamTween` | `DreamTween` |
| `DreamGUIEditor` | 设计器和资产工具 |
| `DreamGUIK2Nodes` | 蓝图节点 |
| `LogDreamGUIReferenceDocs` | 打印参考的 commandlet |

统计组是 `stat DreamGUI`（声明在渲染器中，因此渲染器及其之上的每个模块都计入同一组）和 `stat DreamTween`。
