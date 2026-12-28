---
title: "管理源目录与旧 DUI 目录"
description: "本页说明如何确定项目与插件的 .dui 源目录、解析三种路径写法、处理旧 DUI/ 目录与迁移通知，以及编辑器生成的符号与诊断文件。"
---

`.dui` 是源码，不是资产。它放在项目或插件的 `DreamSource/UI/` 里，通过源目录设置被找到；早期版本使用的 `DUI/` 目录仍然会被读取，但已经弃用。这一页讲源目录怎么定、相对路径怎么解析、旧目录怎么迁移，以及编辑器在旁边生成了哪些文件。设置页的整体布局见[配置 Project Settings 与默认资源](settings.md)。

<a id="source-directory-rules"></a>

## 源目录规则

DreamGUI 的源根有两个来源：

| 来源 | 位置 | 是否可配置 |
| --- | --- | --- |
| 项目源根 | `<Project>/<SourceDirectory>`，默认 `<Project>/DreamSource/UI/` | 是，Project Settings ▸ Dream Source ▸ UI |
| 插件源根 | `<Plugin>/DreamSource/UI/` | 否，固定 |

`DreamSource/` 是每个 Dream 插件集中存放文本源码的目录，内部按用途分文件夹：`DreamSource/UI/`、`DreamSource/Shader/`、`DreamSource/FX/` 等。1.1.0 把 Shader 与 Niagara 定义移到了 `DreamSource/Shader/` 和 `DreamSource/FX/`，生成的资产路径没有变。

**不要把 `.dui` 放进 `Content/`。** 它是源码不是资产：放在 `Content/` 下会被 cook 遍历，内容浏览器里会显示一个打不开的文件，蓝图资产的层级来源也不会因此正确。

<a id="project-source-directory-setting"></a>

### 项目源目录的设置

在 **Project Settings ▸ Dream Source ▸ UI** 的 **Source Directory** 里填写相对于项目目录的路径。默认 `DreamSource/UI`，保存在 `Config/DefaultDreamSource.ini`：

```ini
[/Script/DreamGUI.DreamUISourceSettings]
SourceDirectory=(Path="DreamSource/UI")
```

- 路径相对于项目目录；VS Code 扩展读取的也是这个文件。
- 空值或绝对路径会被当作默认值 `DreamSource/UI`：绝对路径无法随项目搬到另一台机器，而 VS Code 扩展也读同一个 ini，只认相对路径。
- 插件的源根不可配置；插件自己的 `.dui` 永远从 `<Plugin>/DreamSource/UI/` 找（找不到时才回退旧的 `<Plugin>/DUI/`）。

改设置时的顺序很重要：先把现有 `.dui` 放进新目录，再改设置。如果新目录还不存在而旧的 `DUI/` 存在，解析会继续用 `DUI/`（见下一节），容易让人误以为设置没生效。

<a id="resolution-and-legacy"></a>

## 解析顺序与旧 DUI/

每次解析项目源根时，实际读取的目录按下面的顺序决定：

| 配置的 `DreamSource/UI` | 旧 `DUI/` | 实际读取 | 提示 |
| --- | --- | --- | --- |
| 存在 | 不存在 | `DreamSource/UI/` | 无 |
| 存在 | 存在 | `DreamSource/UI/` | `DUI/` 被忽略：把其中仍保存的内容合并过来再删除 |
| 不存在 | 存在 | `DUI/` | `DUI/` 已弃用：迁移到 `DreamSource/UI/` |
| 不存在 | 不存在 | 无 | 无；编辑器新建时使用 `DreamSource/UI/` |

细节与例外：

- **旧目录仍会被读取，且没有终止日期。** 只有 `DUI/` 的项目可以继续工作；编辑器每个会话会提示一次：Output Log 里写一条警告，并弹出带 **Migrate**、**Don't show again**、**Later** 三个按钮的通知（见下一节）。
- **两个目录同时存在时只读新目录。** 旧目录中的文件不会被看到，除非把文件按相同的相对路径合并进新目录再删掉旧目录。此时同样每个会话警告一次并弹出通知，但按钮只有 **Don't show again** 与 **Later**（没有可迁移的目标，**Migrate** 只在只有旧目录时出现）。
- **旧插件目录只记日志。** `<Plugin>/DUI/` 若仍是插件的源目录，不会弹通知，只在 Output Log 里警告一次，提示迁移到 `<Plugin>/DreamSource/UI/`。
- **把设置手工写回 `DUI` 不算旧目录。** 如果 `SourceDirectory` 被有意设成 `DUI`，配置目录和旧目录指向同一路径，不会触发“旧目录被忽略”的判断；这相当于你明确要求使用它。
- 警告按“源根”每会话记一次，不会每帧刷屏。旧、新目录存在同名文件时只解析到新目录里的那一份，旧的那份不参与。

<a id="migration-notification"></a>

### 迁移通知

只有项目里存在旧 `DUI/` 且使用它时，编辑器会弹出通知，三个按钮：

- **Migrate**：把 `DUI/` 移到配置的目录。目标目录已经存在时**拒绝**，因为那样会覆盖或混淆两边的内容；先手动合并或删除目标目录。
- **Don't show again**：在这台机器上不再显示这个通知；Output Log 里的警告仍然保留。
- **Later**：暂时关闭通知，下次会话再提示。

VS Code 扩展也提供对应命令 **DreamUI: Migrate DUI/ to DreamSource**，效果与编辑器里的迁移相同。插件目录下的旧 `DUI/` 只写日志，不提供通知。

两个目录并存时也会弹出通知，但没有 **Migrate** 按钮（提示把旧目录的内容合并后删除，按钮只有 **Don't show again** 与 **Later**）。

<a id="manual-migration"></a>

### 手工迁移步骤

1. 关闭编辑器（避免文件正在被监听或编译时移动）。
2. 把 `DUI/` 下的所有文件**保持相对路径不变**地移动到 `DreamSource/UI/`。例如 `DUI/Panels/Settings.dui` 移到 `DreamSource/UI/Panels/Settings.dui`。
3. 如果两个目录都存在，先把旧目录里新目录没有的文件合并过去，再删除旧 `DUI/`。
4. 在编辑器里检查旧目录的弃用/忽略警告是否消失，打开几个以文本为层级的蓝图重新编译确认层级正常。

移动不会改变任何文件内容或资产引用：蓝图 `SourceFile` 与 `use` 中存的是相对源根的路径，解析到新目录后结果相同。

<a id="legacy-generated-files"></a>

### 迁移后要删的旧生成物

- `DUI/.dui-symbols.json` 与 `DUI/.dui-diagnostics.json`：旧版的符号与诊断文件。Migrate 会删除它们；手工迁移时可以一起删。现在这些数据写入 `Intermediate/DreamSource/ui.db`。
- `Saved/DreamGUI/Bridge/`：旧版编辑器与 VS Code 扩展的桥接目录。1.1.0 不再读取或写入它，扩展也改用新位置；留着无害，但可以清理。

<a id="path-resolution"></a>

## 路径怎么写、怎么解析

蓝图类默认值里的 `SourceFile` 与 `.dui` 里的 `use` 都接受同一套路径写法：

| 写法 | 含义 |
| --- | --- |
| `Panels/Settings.dui` | 裸相对路径：先搜项目源根，再按插件管理器顺序搜每个已启用插件的源根，取**第一个存在该文件**的根 |
| `Plugin.MyPlugin:Panels/Settings.dui` | 该插件的源根（`<Plugin>/DreamSource/UI/`，回退旧目录） |
| `D:/Work/Proj/DreamSource/UI/Panels/Settings.dui` | 绝对路径，按原样使用 |

规则与边界：

- **裸相对路径是“哪个根有就是哪个”，因此在两个根里存在同一相对路径时会有歧义。** 需要明确指向插件文件时用 `Plugin.名字:` 形式。文件选择器或 `use` 想要可预测的结果时，优先用限定写法。
- **找不到时返回项目候选路径。** 解析器不会返回空字符串，而是给出项目的候选文件位置，方便后续诊断打印路径；报错里会同时给出作者写的路径、解析后的绝对路径和搜索过的源根。
- **`Plugin.X:` 找不到已启用插件时**，解析结果无法给出真实路径，诊断消息会点名那个插件；先确认插件已启用并且有源目录。
- **文件选择器保存的是可移植路径。** `Set Source File...` 与 `use` 选文件时，项目源根下的文件存成相对路径，插件源根下的存成 `Plugin.X:…`；落在所有源根之外的文件保持绝对路径（拒绝会让文件选择器悄悄丢掉你的选择），但这样的路径只在当前机器有效。
- **源码路径与资产路径无关。** `.dui` 的来源由 `SourceFile` 决定；文件里的 `class` 行只做类路径校验与本地化命名空间，它和蓝图包路径不一致时编译只给出 DUI6003 警告，不改变层级来自哪个文件。详见[创建第一个文本控件蓝图](first-widget.md)。

示例：

```dui
use "Settings/SettingsLibrary.dui"
use "Plugin.MyPlugin:Panels/Row.dui" as Row
use /Game/UI/WBP_Slider as Slider
```

第一行是裸相对路径；第二行明确取插件 `MyPlugin` 的文件；第三行是资产类（不是 `.dui`），走 `use ... as` 的资产形式，不经过源根。前两行的源根解析顺序都是“先项目、后插件”。

<a id="generated-files"></a>

## 编辑器写出的生成文件

除了 `.dui` 源文件，编辑器还会生成下面这些文件；它们都不需要纳入版本控制：

| 文件 | 说明 |
| --- | --- |
| `Intermediate/DreamSource/ui.db` | SQLite 数据库：`symbols` 表存编译器认识的标签、属性、枚举、事件与视图模型；`diagnostics` 表存本次会话编译的每个 `.dui` 及其问题。VS Code 扩展与 DreamMCP 的 `diagnostics` 都读它。仅在项目有源码文件夹时写 |
| `Intermediate/DreamSource/UI/Bridge/` | VS Code 扩展与运行中的编辑器投递消息的目录 |
| `<source folder>/DreamUI.code-workspace` | 由 Tools ▸ Open DreamUI Workspace (VSCode) 按当前源根重写并打开的工作区文件 |

`Intermediate/DreamSource/` 下的内容会自动重建，不进版本控制。它取代了早期版本的 `DUI/.dui-symbols.json`、`DUI/.dui-diagnostics.json` 和 `Saved/DreamGUI/Bridge/`；Migrate 会删除前两个 json，除此之外插件不再读写它们。`ui.db` 里的 `diagnostics` 每次编译后按事务重写，干净编译会写空数组以清掉外部编辑器的报错标记。

一个用了 DreamGUI 的项目大致是这样：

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

<a id="changes-in-1-1-0"></a>

## 1.1.0 的源目录变化

- 默认项目源目录从 `DUI/` 改为 `DreamSource/UI/`。只有 `DUI/` 的项目仍可继续使用；两者同时存在时只读 `DreamSource/UI/`。
- Shader 与 Niagara 定义移到 `DreamSource/Shader/` 与 `DreamSource/FX/`，生成资产的路径不变。
- 编辑器符号与诊断数据移入 `Intermediate/DreamSource/ui.db`，桥接目录移入 `Intermediate/DreamSource/UI/Bridge/`。
- 1.1.0 起，以文本为层级的蓝图在源文件未变化时可以直接加载已保存的层级；完整升级步骤（含 1.0.0 资产、属性补间与输入行为变化）见[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)，版本差异摘要见[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)。

<a id="source-directory-problems"></a>

## 常见问题

| 现象 | 原因与处理 |
| --- | --- |
| 编译报 DUI6001，提示文件打不开 | 消息里给出作者写法、解析后的路径和搜索过的源根。检查 `SourceFile` 写法、文件是否真的在某个源根下，以及 `Plugin.X:` 对应的插件是否启用 |
| 改了文件但编译器没看到，或提示文件里有旧内容 | `DreamSource/UI/` 和 `DUI/` 同时存在时只读前者；把仍要用的文件合并到新目录，删除旧目录 |
| 迁移按钮被拒绝 | 目标目录已存在；先手动合并两边的同名文件并处理冲突，再迁移或直接删旧目录 |
| 改了 `SourceDirectory` 但读的还是 `DUI/` | 新目录还不存在，而旧 `DUI/` 存在。先创建目录并移入文件，再改设置 |
| 换一台机器后蓝图找不到源文件 | `SourceFile` 存的是绝对路径（文件在源根之外时才会这样）；把文件移进源根并用 `Set Source File...` 重选，或改成 `Plugin.X:` |
| 两个插件有同名相对路径，解析到了错误文件 | 裸相对路径按根顺序取第一个存在的文件；改用 `Plugin.X:` 限定 |
| VS Code 补全或诊断不更新 | 确认项目有源目录并且 `Intermediate/DreamSource/ui.db` 存在；检查是否仍残留旧的 `DUI/.dui-symbols.json` / `.dui-diagnostics.json` |
| `.dui` 被放进了 `Content/` | 移回 `DreamSource/UI/`（或插件源根）；`.dui` 是源码，不应作为资产被 cook |
