---
title: "卸载、清理与残留"
description: "官方没有 DreamGUI 插件的卸载章节；本页先说明这一点，再区分官方写明的落盘事实与按位置推断的清理动作，列出插件目录、Build.cs、四个项目设置文件、中间产物、Saved 目录、源文件、内容资产、本机偏好与旧 DUI 生成物的清单。"
---

**官方文档里没有 DreamGUI 插件的卸载或清理章节。** 仓库的安装、项目布局、升级与迁移文档只说明插件装在哪、设置写到哪、生成物放在哪；通行的检索（`uninstall`、卸载、删除插件等）只命中 VS Code 扩展旧版副本的卸载提示，没有插件自身的移除步骤、支持的命令或售后清单。因此这一页不是官方卸载流程，而是把官方已经写明的落盘位置整理成清单，再据此给出清理建议。每一项都注明依据属于“官方说明”还是“按位置推断”。

<a id="official-stance"></a>

## 官方写明了什么、没写什么

官方资料能确认的事实：

- 插件通过把仓库克隆到项目的 `Plugins/` 目录安装，随项目一起启用；项目设置分别写入 `Config/DefaultDreamGUI.ini`、`Config/DefaultEngine.ini` 和 `Config/DefaultEditor.ini`，源目录设置写入 `Config/DefaultDreamSource.ini`。
- 编辑器在 `Intermediate/DreamSource/` 下生成符号数据库与桥接目录，该目录自行重建、不纳入版本控制；旧版的 `DUI/.dui-symbols.json`、`DUI/.dui-diagnostics.json` 与 `Saved/DreamGUI/Bridge/` 被它取代。
- `.dui` 是项目或插件的源码，不是资产；控件蓝图与导入生成的项目资产放在 `Content/` 下。
- 编辑器工具、测试、性能记录和截图会写到各自的 `Saved/` 子目录；DreamMCP 端点会在 `Saved/DreamMCP/` 下保存发现信息与中间文件。
- VS Code 扩展是独立安装的扩展（`typedreammoon.dreamgui-language-support`），不属于插件目录。

官方没有写：如何停用或移除插件、是否支持从引擎级安装中移除、删除后项目会怎样、哪些目录可以安全删除、哪些配置需要手工恢复、是否存在官方清理命令。本页的“删除”动作都属于推断；拿不准的项目建议保留或先在副本上试。

<a id="before-cleanup"></a>

## 清理前

下面的顺序是按依赖关系给出的建议，不是官方步骤；每一步是否执行由项目自己决定。

1. **先关编辑器。** 插件会写符号、诊断、桥接文件和日志；编辑器打开时删目录可能留下被重新写回的文件。
2. **把工作放进版本控制。** 在分支上操作，或先提交。尚未提交的改动可以用 `git stash push -u` 暂存，但 stash 只是暂存，不是备份；清理会删除未跟踪的 `.dui`、源配置和生成的 json，不要把唯一的回退手段放在 stash 里。
3. **决定保留什么。** 想以后重新装回插件，就保留 `DreamSource/`、`.dui` 源文件和 `Content/` 里由 DreamGUI 生成的资产；只打算彻底移除时再删。项目设置值、中间产物和缓存都可以在重装后重新生成或重设。
4. **先处理 C++ 引用。** 项目代码和 `Build.cs` 还引用 DreamGUI 模块时，移除插件会让编辑器目标和游戏目标编译失败；先移除依赖并重新生成，再删插件目录，顺序更清楚。
5. **不要整文件删除项目配置。** `DefaultEngine.ini`、`DefaultEditor.ini`、`DefaultGame.ini` 里还有别的插件和项目的设置；只移除 DreamGUI 的节或键，改前先看上下文。

<a id="plugin-directory-and-build"></a>

## 插件目录与项目构建引用

| 项目 | 位置 | 依据 | 性质 |
| --- | --- | --- | --- |
| 插件本体 | 项目下的 `Plugins/DreamGUI/`（安装文档的克隆位置） | 官方安装说明 | 删除插件目录即移除插件本体：推断。装在引擎目录或别处的副本，官方没有说明 |
| 项目显式启用项 | `.uproject` 的 `Plugins` 列表里若有 DreamGUI 条目 | 无官方说明；按 UE 常规推断 | 检查并移除：推断。插件在项目 `Plugins/` 下通常无需显式条目 |
| 模块依赖 | `Source/*.Build.cs` 中的 `DreamGUI`、`DreamGUIRenderer`、`DreamGUIInput`、`DreamGUIControls`、`DreamGUIExtensions`、`DreamGUIXR`、`DreamTween`、`DreamGUINiagara`、`DreamGUISamples`，以及只用编辑器的 `DreamGUIEditor`、`DreamGUIK2Nodes`、`DreamGUIPsd`、`DreamGUINiagaraEditor`；测试模块为 `DreamGUITests` | 官方模块表与项目布局文档 | 移除依赖与相关 `#include`：推断；编译失败时会指出剩余引用 |
| 项目 C++ 与蓝图引用 | 使用 `UDream*`、`ADream*`、`F*Dream*` 类型或 DreamGUI 蓝图的代码与资产 | 无官方卸载说明 | 必须一并移除或替换：推断 |

<a id="project-config"></a>

## 项目配置

四个设置文件与设置类的对应关系由官方文档和 `UCLASS` 的 `config` 声明确定；移除这些节是推断动作。`DefaultEngine.ini` 还可能因为接入能力而带有其他 DreamGUI 键。

| 文件与节 | 内容 | 官方依据 |
| --- | --- | --- |
| `Config/DefaultDreamGUI.ini` 的 `[/Script/DreamGUI.DreamGUISettings]` | **Project Settings ▸ Plugins ▸ Dream GUI**：默认材质、默认字体、事件系统 Actor、创建预算、输入、导航、Tab 与焦点、菜单外点等 | 安装文档说明写入该文件；`UDreamGUISettings` 的 `config = DreamGUI` |
| `Config/DefaultEngine.ini` 的 `[/Script/DreamGUI.DreamUISettings]` | **Project Settings ▸ Plugins ▸ DreamUI**：渲染、文本、字形图集、小字覆盖率等 | 安装文档；`UDreamUISettings` 是 `config=Engine` |
| `Config/DefaultEditor.ini` 的 `[/Script/DreamGUI.DreamUIEditorSettings]` | **Project Settings ▸ Plugins ▸ DreamGUI Editor**：编辑器的辅助框、布局调试等 | 安装文档说明写入 `DefaultEditor.ini`；`UDreamUIEditorSettings` 是 `config=Editor` |
| `Config/DefaultDreamSource.ini` 的 `[/Script/DreamGUI.DreamUISourceSettings]` | **Project Settings ▸ Dream Source ▸ UI** 的 `SourceDirectory`，例如 `SourceDirectory=(Path="DreamSource/UI")` | 项目布局文档 |
| `Config/DefaultEngine.ini` 的 `[/Script/Engine.Engine]` 下 `GameViewportClientClassName=/Script/DreamGUIInput.DreamGameViewportClient` | 接入键盘字符输入的方案之一 | 键盘输入接入说明；若用了自定义派生类或自有视口客户端则可能不是这个值 |
| `Config/DefaultEngine.ini` 的 `[CoreRedirects]` 段 | 迁移旧资产时从 2.1.0 临时借来的 763 条重定向；正常情况下应当已经删除 | 升级与迁移文档明确要求用完移除 |
| `Config/DefaultEngine.ini` 的 `[DreamGUI.XRSmoke]` 下 `Enabled=True` | 为 Development 包打开 XR 冒烟场景 | XR 测试面板说明；建议只在测试配置中保留 |
| `Config/DefaultGame.ini` 的 `[/Script/UnrealEd.ProjectPackagingSettings]` 下 `+DirectoriesToAlwaysStageAsUFS=` | 如果按字体打包指南把外部字体目录加入 UFS 暂存 | 字体与打包说明；属于项目打包配置，不是插件自动写入 |

清理时只删 DreamGUI 的节或键；像 `GameViewportClientClassName`、`+DirectoriesToAlwaysStageAsUFS` 这类键可能也服务于项目自己的类或字体，要按值确认。项目里如果遗留着 `[CoreRedirects]`，即使不卸载插件也应该删掉。

<a id="intermediate-and-legacy"></a>

## 中间产物、旧生成物与工作区文件

| 路径 | 内容 | 依据与性质 |
| --- | --- | --- |
| `Intermediate/DreamSource/ui.db` | 给非 Unreal 编辑器使用的 SQLite：`symbols` 表与 `diagnostics` 表，VS Code 扩展从中取补全和问题 | 官方项目布局说明；整个 `Intermediate/DreamSource/` 自行重建、不入版本控制。删除是推断，且安全 |
| `Intermediate/DreamSource/UI/Bridge/` | VS Code 扩展与运行中编辑器的投递目录 | 同上 |
| `DUI/.dui-symbols.json`、`DUI/.dui-diagnostics.json` | 早期版本的符号与诊断文件 | 官方说明其被 `ui.db` 取代；**Migrate 会自动删除两个 json**，手工清理时也可以删 |
| `Saved/DreamGUI/Bridge/` | 早期版本的桥接目录 | 官方说明不再写入或读取，可清理；旧扩展代码仍可能查找它 |
| `DreamSource/UI/DreamUI.code-workspace`（或配置源目录下的同名文件） | 由 *Tools ▸ Open DreamUI Workspace (VSCode)* 生成的项目工作区 | 官方说明生成位置；它位于项目源目录而不是插件目录，删除是推断；会推荐 VS Code 扩展 |
| `DUI/` 目录 | 旧的项目源目录；只有它时仍会被读取 | 官方说明弃用；是否删除取决于你是否还需要其中的 `.dui`，清理与卸载属于推断 |

<a id="saved-outputs"></a>

## `Saved/` 下的记录、缓存与测试输出

插件和编辑器工具会写这些子目录。官方只说明它们的用途；是否随卸载删除没有规定。`Saved/DreamGUI` 并不是任意路径都能清理：能确认的子目录是 Profiler、ComponentStudio 与旧 Bridge，其他内容先辨认再删。

| 路径 | 来源 | 官方依据 |
| --- | --- | --- |
| `Saved/DreamGUI/Profiler/` | Profiler 录制与导出 | Profiler 文档 |
| `Saved/DreamGUI/ComponentStudio/` | Component Studio 的截图、基线与对比图 | Component Studio 文档 |
| `Saved/DreamGUI/Bridge/` | 旧版桥接目录 | 项目布局文档（旧生成物） |
| `Saved/DreamUI/Captures/` | `DreamUI.Capture` 的 PNG，默认输出目录 | 调试文档 |
| `Saved/DreamMCP/gui.json` | DreamMCP 端点的发现信息与 token；停止时会尝试删除，若仍指向本进程则保留 | DreamMCP 文档 |
| `Saved/DreamMCP/artifacts/` | DreamMCP 的中间文件 | DreamMCP 文档 |
| `Saved/DreamGUITestReports/<timestamp>-<Preset>/` | 自动化测试报告 | 测试文档 |
| `Saved/DreamGUITests/Captures/` | 自动化测试与工具生成的截图（例如 Component Studio 的对比图） | 测试与工具文档 |
| `Saved/DreamGUITests/Perf/Benchmark.json` | `Perf` 预设的渲染基准结果 | 基准测试文档 |
| `Saved/DreamGUIBench/` | 基准测试每个会话的样本、日志、trace 与自动化索引 | 基准测试文档 |

删除这些目录不会影响项目源文件和内容资产；它们都可以重新生成。要注意 `Saved/` 里同时有编辑器与其他插件的缓存，按子目录处理比清空整个 `Saved/` 稳妥。

<a id="source-and-content"></a>

## 项目源文件与内容资产

**源文件**（`.dui`、Shader 与 FX 的源定义）是文本，属于项目源码，不随插件目录删除：

- `DreamSource/UI/` 下的 `.dui`，以及设计导入生成的同目录文件（例如 `WBP_Board.dui` 与记录合并信息的 `WBP_Board.dui.psdimport.json`）；
- `DreamSource/Shader/` 与 `DreamSource/FX/` 下的定义；
- 旧 `DUI/` 目录（如果还没迁移）；
- 源目录里的 `DreamUI.code-workspace`。

保留它们没有坏处；重装插件后可以继续编译。删除后，对应控件蓝图失去文本来源，导入时生成的合并信息也会丢失。插件的 `DreamSource/` 在 `Plugins/DreamGUI/` 内，随插件目录一起移除。

**内容资产**在 `Content/` 下，官方没有给出随插件卸载的清理规则：

- 由 `.dui` 编译或创建的控件蓝图（项目布局示例是 `Content/UI/WBP_*.uasset`）；
- 设计导入生成的资产，默认示例输出 `/Game/UI/WBP_Board`、`/Game/UI/Board/` 下的纹理，以及可选的 `/Game/UI/SS_*` 样式表；
- 其他以 DreamGUI 控件类为父类的控件蓝图、样式表、导入纹理和材质实例。

这些是项目内容，不是插件的缓存。移除插件后再打开它们，引用 DreamGUI 类型或父类的部分会无法解析；要么在插件仍启用时把需要的资源导出或迁移，要么接受它们随插件一起移除。是否删除、何时删除属于项目决定；官方没有提供自动迁移或清理工具。只删除 `.uasset` 而保留 `.dui` 的话，文本源仍在，以后可以在新项目或重装后重新生成蓝图。

<a id="machine-preferences-and-external"></a>

## 本机偏好与外部工具

| 项目 | 位置 | 官方依据与清理性质 |
| --- | --- | --- |
| 迁移通知的隐藏偏好 | 编辑器按项目保存的用户配置（`GEditorPerProjectIni`）中的 `[DreamSource]` 节，键为 `bHideUIMigrationNotice=True` | 源码的迁移通知逻辑；不在插件目录或 `Config/Default*.ini` 内，卸载后仍可能残留。删除是推断 |
| VS Code 扩展 | 单独安装的 `typedreammoon.dreamgui-language-support`（旧 id 为 `typedreammoon.dreamui-language-support`，0.9.1 及更早） | 官方扩展文档；移除插件不会卸载它。要移除扩展用 VS Code 的扩展管理或 `code --uninstall-extension`：推断 |
| 版本控制的 stash | 版本控制中的暂存改动 | 与插件落盘物无关；清理前确认需要保留的 `.dui` 与配置改动不在 stash 之外还有副本 |

VS Code 扩展本身不依赖插件目录里的文件也能安装，但它需要 `Intermediate/DreamSource/ui.db` 和桥接目录来提供补全、诊断与编辑器联动；卸载插件后，扩展仍能打开文件，只是这些数据不再更新。`DreamUI.code-workspace` 会推荐该扩展，可以在卸载时一并删除。

<a id="disable-instead-of-remove"></a>

## 只停用、不删除

如果只是想暂时不用 DreamGUI，可以在编辑器的插件管理里禁用插件并重启；此时项目里的 `.dui` 与由它生成的蓝图会因为找不到 DreamGUI 类型而无法正常编译或加载，设置页与编辑器工具消失，文件和配置都还在。这个做法同样是推断，不是官方列出的支持流程；重新启用时注意 1.1.0 的行为变化，见[升级旧版本与旧资产、源目录迁移](migration.md)。

<a id="after-cleanup"></a>

## 清理后的检查

1. 重新生成项目文件并构建编辑器目标与游戏目标；如果 `Build.cs`、`#include` 或蓝图父类还引用 DreamGUI，构建会在这里失败。
2. 打开项目，确认 Output Log 不再出现 DreamGUI 的日志类别与迁移提示；插件设置页、`DreamUI` 模块和编辑器工具不再出现。
3. 确认 `Config/Default*.ini` 中已没有 DreamGUI 的节（或按需要保留项目自定义值），`[CoreRedirects]` 段和临时的 `XRSmoke` 配置已处理。
4. 若保留了 `.dui` 或资产，确认它们被放在版本控制或备份里；只删除插件和生成物时，内容资产不会被自动清理。
5. 想重新安装时，把插件放回 `Plugins/`、重新生成工程并构建，`DreamSource/` 与 `.dui` 仍在的话可以直接恢复文本编译；设置值和重定向不会再自动回来。

本页的清理项都不是官方卸载步骤：官方只说明了安装方式与各文件的落盘位置。升级和维护步骤见[升级旧版本与旧资产、源目录迁移](migration.md)，设置文件含义见[配置 Project Settings 与默认资源](../start/settings.md)，源目录与生成物见[管理源目录与旧 DUI 目录](../start/source-directory.md)。
