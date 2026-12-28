---
title: "运行自动化测试与提交前检查"
description: "运行 DreamGUI 的自动化测试套件：Quick 与 All 等 12 个预设、Quick 2986 / All 3303 的最低测试数、退出码、报告、预检与静态检查、打包文本冒烟，以及 Tools/Bench 基准测试。"
---

`DreamGUITests` 模块在编辑器中运行，测试名称形如 `DreamGUI.Button.ATapOnTheButtonClicksItOnce`，补间测试使用 `DreamTween.*` 前缀。1.1.0 的 `Tools/Tests/presets.json` 把 `Quick` 的最少测试数设为 **2986**、把 `All` 设为 **3303**；实际运行的测试数少于下限时运行器无法判定结果，报告会列出真实数量。

发布前的完整检查比测试套件更宽：Win64 上要跑 BuildPlugin 与打包后的 Development 文字冒烟测试；Android 和 Quest 的冒烟测试另行记录。平台范围见[打包、平台与已知限制](../troubleshooting/platforms.md)。

<a id="quickest-run"></a>

## 最快跑法

在编辑器的控制台里：

```text
Automation RunTests DreamGUI
```

或无头运行：

```powershell
UnrealEditor-Cmd.exe <project>.uproject -ExecCmds="Automation RunTests DreamGUI" -unattended -nopause -NullRHI -TestExit="Automation Test Queue Empty"
```

`RunTests` 按 `+` 拆分过滤器并对各项取 OR：`StartsWith:X` 匹配以 `X.` 开头的名称，`^X$` 精确匹配，`Group:X` 展开一个 ini 组，其余内容是不区分大小写的子串。过滤器不能包含逗号、分号或引号——`-ExecCmds` 按逗号拆分，Automation 命令按分号拆分。

`-nullrhi` 下引擎会自行丢弃所有标记为 `NonNullRHI` 的测试（读取像素的那些），这些测试需要 `-RenderOffScreen` 提供一个没有窗口的真实 RHI。没有活动作用域的导航测试夹具必须显式选择所需输入模式并在之后恢复；宿主可以合法地设置 `InputModeWithoutScope=Game`，在该模式下内置方向键和翻页键不会操作未限定作用域的 HUD，菜单集成测试应创建真实作用域，而不是修改宿主回退设置。

<a id="the-runner"></a>

## 运行器：Invoke-DreamGUITests.ps1

日常使用 `Tools/Tests/Invoke-DreamGUITests.ps1`。它负责预检、静态检查、构建、模块清单、运行与判定，并报告实际运行了多少个测试。依赖：

- PowerShell 7.2 或更高版本（`pwsh`）；
- `PATH` 上有 Python 3.8 或更高版本（命令名 `python`）；
- git；
- 一个 Unreal 编辑器与项目（默认使用测试宿主，见下文）。

```powershell
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1                        # Quick：构建后跑无头套件
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Preset Rhi -NoBuild
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Filter "StartsWith:DreamGUI.Button" -Repeat 5
pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Project <path>\MyGame.uproject -Engine <engine root>
```

它依次做六件事：

<a id="pre-flight"></a>

### 预检

引擎和项目存在；报告目录不在 C 盘（`-AllowSystemDrive` 或环境变量 `DREAMGUI_ALLOW_DRIVE_C=1` 可放行）；Python 有响应；没有命令行里带该 `.uproject` 的编辑器进程。开着的编辑器会占住构建要替换的 DLL（LNK1104）并与运行共享 `Saved`，所以默认拒绝运行并退出 `2`，除非加 `-AllowEditorOpen`。`-SkipIfEditorOpen` 在检测到编辑器已打开时直接退出 `0`。

用哪个项目：`-Project`，否则 `DREAMGUI_TEST_PROJECT`，否则在测试宿主存在时用测试宿主。被测试的插件是该项目的 `Plugins/DreamGUI`，它不必是运行器所在的检出；运行器横幅会打印其路径、分支和提交。引擎：`-Engine`，否则 `DREAMGUI_ENGINE`。

<a id="static-checks-stage"></a>

### 静态检查

运行 `python Tools/Tests/static_checks.py`，规则见下文。`-SkipStaticChecks` 跳过。

<a id="build-stage"></a>

### 构建

构建整个编辑器目标，带 `-NoEngineChanges`：任何会重新编译或重写引擎中内容的构建都会在第一个动作前被拒绝。**绝不要用 `-Module=`**：受限构建不会重写插件的模块清单，而清单缺少某个模块会导致插件整体加载失败。`-NoBuild` 跳过这一步。

<a id="manifest-stage"></a>

### 模块清单

插件的 `Binaries\Win64\UnrealEditor.modules` 必须携带引擎的 BuildId，并列出 `DreamGUI.uplugin` 构建进编辑器的每一个模块，每个模块都有一个非空 DLL。即使传 `-NoBuild` 也会检查该清单。

<a id="run-stage"></a>

### 运行

`UnrealEditor-Cmd.exe` 带 `Automation RunTests <filter>` 和预设参数运行；超过预设的超时时间（`-TimeoutMinutes` 可覆盖）后，编辑器连同它启动的一切会被终止。`-Repeat N` 在一次构建后运行 N 次，每次都在全新的编辑器中运行。`-Filter` 下的测试数下限默认为 1。

<a id="digest-stage"></a>

### 判定

`digest.py` 根据引擎的 JSON 报告和日志判定。最终退出码取各次运行的最大 `Code`（0 绿、1 红、其余为未判定），`-Repeat` 汇总取最差一次。脚本自身的 trap 与预检失败以 `2` 退出。

<a id="presets-and-floors"></a>

## 预设与下限

预设定义在 `presets.json` 中；运行器拥有该列表，不依赖引擎的 ini 组。1.1.0 共 12 个：

| 预设 | 运行内容 | 编辑器参数 |
| --- | --- | --- |
| `Quick` | 除 `DreamGUI.Pie.*` 与 `DreamGUI.Lifecycle.Smoke.*` 外，所有 `DreamGUI.*` 和 `DreamTween.*` 测试；默认预设，下限 **2986**，超时 20 分钟 | `-nullrhi` |
| `Interaction` | 声明在 `Private/Interaction` 和 `Private/Driver/Tests` 下的测试 | `-nullrhi` |
| `Designer` | `DreamGUI.Designer.*` 和 `DreamGUI.SpatialDesigner.*` | `-nullrhi` |
| `Spatial` | 锚点、标注、交互、布局与 3D Designer 面板回读 | `-RenderOffScreen` |
| `Profiler` | 运行时录制、会话变更、导出与编辑器面板回读 | `-RenderOffScreen` |
| `Rhi` | 所有标记为 `NonNullRHI` 的测试，PIE 层的与基准测试除外 | `-RenderOffScreen` |
| `Validate` | 与 Rhi 相同，在 RHI 验证层下 | `-RenderOffScreen -rhivalidation` |
| `Pie` | `DreamGUI.Pie.*`（其 `NonNullRHI` 测试在 `PieRhi` 中运行） | `-nullrhi` |
| `PieRhi` | `DreamGUI.Pie.*` 的 `NonNullRHI` 测试，在真实 RHI 上 | `-RenderOffScreen` |
| `Exit` | `DreamGUI.Lifecycle.Smoke.*`，随后编辑器自行退出，之后搜索其日志 | `-nullrhi` |
| `Perf` | 基准测试 `DreamGUI.Performance.*`，独占一个编辑器 | `-RenderOffScreen` |
| `All` | 全部内容，在一个使用真实 RHI 的编辑器里；下限 **3303** | `-RenderOffScreen -dpcvars` |

`All` 会关闭 GPU Scene 的预留缓冲（`-dpcvars`），因为该套件创建了太多世界：每个测试世界的场景预留 8 GiB GPU 地址空间，被销毁的世界会一直保留其场景直到下一次垃圾回收（编辑器中大约间隔一分钟），而在每秒二十个世界的速度下，进程会在几秒内耗尽地址空间，之后 D3D12 会移除设备。无头运行时同样的世界在 GPU 上不消耗资源。

脚本内置帮助文本只列了 9 个预设（漏 `Exit`、`PieRhi`、`Perf`）；以 `presets.json` 与实际运行的列表为准。每个预设都有一个**下限**：必须实际运行的最少测试数量，少于该数量即为基础设施失败（退出码 `2`）。它阻止加载了却没有测试模块的插件以“0 个测试、0 个失败”通过；下限只会上升，报告会列出真实运行数。

<a id="exit-codes-and-reports"></a>

## 退出码与报告

| 码 | 含义 |
| --- | --- |
| `0` | 绿色：运行的每个测试都通过，已知问题除外 |
| `1` | 红色：至少有一个非已知问题的测试失败 |
| `2` | 未判定：静态检查、构建、清单、崩溃、ensure、超时、缺失报告、测试数少于下限、声明应运行却未运行的测试，或编辑器以非零退出码退出 |

**带有 ensure 的运行不是绿色**，即使每个测试都通过：ensure 是测试没有断言的 bug。`known-issues.json` 列出当前故意为红色的测试（带原因、决定和日期）；被列出的失败不计入，但崩溃、ensure 或超时仍然计入。被列出的测试通过时摘要会说明，应该把该条目移除，让下一次回归重新变红。

报告位于 `<project>\Saved\DreamGUITestReports\<timestamp>-<Preset>\`（`-ReportDir` 可移动根目录）。优先读 `summary.md`：判定结果、计数、每个失败及其首个错误、已知问题、ensure、崩溃、缓慢和不稳定的测试。旁边是供脚本使用的 `digest.json`、引擎自身的 `index.json` / `index.html`、编辑器日志 `run.log`，以及每个先前步骤的输出。报告根目录保留 `latest.txt` 与 `history.csv`——每次运行每个测试一行；在干净工作区运行中，同一提交、同一预设下既通过又失败的测试会被列为 **flaky**。

像素测试用于比对的图片写到 `<project>\Saved\DreamGUITests\Captures\<name>.png`；不匹配时旁边的 `<name>.diff.png` 用洋红色标出不同像素。golden 图位于 `Source/DreamGUITests/Resources/Golden/`。还没有 golden 的图片会带警告通过：查看它，确认正确后再复制到那里。渲染器有意变更时，在编辑器命令行加 `-DreamGUIWriteGoldens` 会把每张图片覆盖到其 golden。`Perf` 预设写出 `Saved/DreamGUITests/Perf/Benchmark.json` 和一份 CPU trace，`perf_report.py show / compare / insights` 读取它们；没有任何东西会因为时间而失败，一个数字只有与同一台机器上的另一次运行放在一起才有意义。

<a id="static-check-rules"></a>

## 静态检查

```powershell
python Tools/Tests/static_checks.py
python Tools/Tests/static_checks.py --list-rules
```

这是构建之前的便宜检查：UHT 与 MSVC 形状的规则拦截会让构建停下的问题，测试规则让套件守住自己的约定。运行结束会打印 `N error(s), M warning(s), K allowed`。

| 规则 | 级别 | 为什么 |
| --- | --- | --- |
| `reflected-name` | error | UHT 拒绝同名的第二个反射类型或委托 |
| `shadowed-property` | error | UHT 拒绝遮住祖先 `UPROPERTY` 的 `UPROPERTY` |
| `category-required` | error | BuildPlugin 把插件当引擎插件编译，那里 UHT 拒绝没有 `Category` 的公开属性或 Blueprint 可调用函数 |
| `redeclared-function` | error | UHT 拒绝 `override` 上的 `UFUNCTION()`，以及和祖先 UFUNCTION 同名的 UPROPERTY |
| `ufunction-param` | error | UHT 拒绝和类的 UPROPERTY 同名的 UFUNCTION 参数 |
| `param-hides-member` | error | C4458 在这个构建里是错误 |
| `test-unreadable` | error | 运行器读不懂的测试没法被选中、计数或预期 |
| `test-class-unique` | error | 同一个类的两个测试声明会定义两次 `RunTest` |
| `test-path-unique` | error | 框架按全名记测试，第二个会丢失 |
| `test-path-format` | error | 预设、过滤器和覆盖矩阵都读这个名字：`DreamGUI.<Area>.<Sentence>` |
| `test-flags` | error | 没有 `EditorContext` 的测试在编辑器里永远不跑 |
| `test-tags` | error | 框架按给出的全名归档标签，打错字会静默归到一个不存在的测试下 |
| `hand-fed-hit` | error | 直接把命中结果喂给事件系统的测试测的是没人能产生的指针——应去驱动指针 |
| `pixels-need-rhi` | error | `-nullrhi` 下什么都不画；没有 `NonNullRHI` 的像素测试会在那里失败，或者更糟地通过 |
| `rig-needs-bindtest` | error | 没绑定的驱动装置不向测试报告任何东西；步骤失败也不会让测试失败 |
| `plan-label` | error | 计划标签不属于代码、测试名或注释 |
| `eol` | warn | 混合换行符让文件之后的每个 diff 都很吵 |
| `layering` | error | 包含了上层的下层模块没法和它拆开 |
| `layering-stale` | error | 待拆的边的清单只减不增，已经不存在的边要从清单上拿掉 |
| `engine-private-path` | error | 引擎 `Private`/`Internal` 头文件会无预警地变化；插件只通过公开头文件读引擎 |
| `preset-names` | error | 屏幕通过指定另一个预设改变外观，因此 `DreamSource/UI/Presets/` 中每个预设都要声明 `Default.dui` 所声明的资源和样式 |

应当保留的发现可以就地放行（写在那一行或上一行），或写进 `static-checks-allow.json`（路径 glob、可选正则、理由）：

```cpp
HitContainer.HitResult.Widget = Target;   // static-checks: allow(hand-fed-hit) 这个测试针对事件系统处理给定命中
```

**分层规则**让运行时文件守住模块分层：最底下是 `DreamGUIRenderer` 和 `DreamTween`，然后是核心 `DreamGUI`、输入 `DreamGUIInput`，并列的 `DreamGUIControls` 与 `DreamGUIExtensions`，最上面是 `DreamGUISamples`；`module-owners.csv` 说明每个文件属于哪个模块，一个文件只能包含自己模块和更低层的头文件，不能包含更高层或同层兄弟的（`layering`）；仍这样做的包含列在 `layering-allow.json` 里，这张清单只会变短。

**覆盖矩阵**：`Tools/Tests/COVERAGE.md` 是一张“控件 × 输入方式 × 配置”的表，每一格要么被一个驱动测试覆盖，要么声明不适用并给出理由，要么是个洞。测试用标签认领格子（`[Pointer]`、`[Touch]`、`[Nav]`、`[Text]` × `[Animated]`、`[Disabled]`、`[Scaled]`、`[World]`）；`coverage_matrix.py` 画出表，`--fail-on-holes` 让它成为一道闸。日常还有 `Tools/Tests/Invoke-DreamGUINightly.ps1`（把宿主的插件工作树移到一个提交，跑一组预设，写摘要并与上次对比）以及可选的 pre-push 钩子 `Install-DreamGUIHooks.ps1`（推送前跑 `Quick`）。

<a id="the-test-host"></a>

## 测试宿主

`Tools/TestHost/` 是一个最小的 Unreal 项目，只为构建 DreamGUI 和跑套件而存在，与你真正工作的项目分开：

- **你的编辑器可以开着**：宿主的 `Plugins/DreamGUI` 是 DreamGUI 仓库的一个独立 **git worktree**，有自己的 `Binaries/` 和 `Intermediate/`，构建和运行它不会碰你编辑器加载的东西。
- **别的会话改不到它**：它测试工作树检出的已提交内容，不是你工作副本里未提交的状态。
- **“项目能构建”不等于“插件能构建”**：宿主只启用 DreamGUI 和 Enhanced Input，没有自己的代码（除了下面的冒烟探针），能暴露插件忘了声明的依赖；它使用 `UDreamGameViewportClient`，和 README 对游戏的要求一样。

```powershell
pwsh -NoProfile -File Tools\TestHost\New-DreamGUITestHost.ps1 -WhatIf   # 看看它要做什么
pwsh -NoProfile -File Tools\TestHost\New-DreamGUITestHost.ps1 -Root <host dir> -RepoPath <DreamGUI checkout> -Branch <branch>
```

脚本随时可以重跑：缺的模板文件补上，一样的不动，不一样的列出来并保留（`-Force` 才替换，每个旧文件留一份 `.bak`）；已有的 worktree 从不删除、重置或切换。`-Root` 默认不接受 C 盘，除非 `-AllowSystemDrive`。之后运行器在宿主的 `.uproject` 存在时会自动用它。

宿主每次运行都会加载**旧资产夹具**：插件在 1.0.0 保存的控件蓝图和一个关卡（之后的版本都要能继续加载的基线），以及保存时它们的快照。`DreamGUI.Compatibility` 测试拿它们和快照对比，没有重定向就移动或改名了的类、改动中丢了的属性都会在这里现形。第一套夹具保存于 2026-09-28、早于任何类在模块之间移动，靠插件的 CoreRedirects 才能加载；1.0.0 起不再携带重定向，所以它被一套 1.0.0 保存的夹具替换。夹具是输入、永远不是输出——写夹具的命令拒绝覆盖已存在的夹具。

<a id="packaged-text-smoke-and-release-gate"></a>

## 打包文本冒烟与发布闸门

套件的其余部分都在编辑器里、未烹饪的内容上运行；这一个是**打包的游戏**。一屏文本用例覆盖烹饪与打包预设才暴露的问题：从烹饪后的字节读取字体、按文化的回退、彩色 emoji、coverage 字形绘制的小字、两端对齐的段落、日文换行和安全区。探针逐字段记录，再和同一份构建在未烹饪内容上的运行对比。

| 部件 | 位置 |
| --- | --- |
| 屏幕 | `Tools/TestHost/Template/DreamSource/UI/TextSmoke.dui`，拷到宿主的 `DreamSource/UI/` |
| 资产 | `/Game/DreamGUISmoke`，由 `Tools/TestHost/make_text_smoke_assets.py` 生成 |
| 探针 | 宿主游戏模块里的 `DreamGUIPackagedSmoke.cpp`，用 `-DreamGUITextSmoke=<dir>` 打开，Shipping 也可用 |
| 对比 | `Tools/Tests/compare_text_smoke.py`，两次运行一致时退出码 `0` |

探针等玩家就位，把 `WBP_TextSmoke` 放上视口，等每个字形落地、小字稳定，然后写出 `TextSmoke.json`（每段文本的显示列表、字体回答、回退条目、ICU 回退、安全区、帧时间、`DreamGUI.Memory Json` 内存报告）和视口截图 `TextSmoke.png`，再让游戏退出。

完整流程包括：构建编辑器目标、生成资产、构建游戏目标的 Development 与 Shipping、未烹饪的参考运行、带 `-I18NPreset=EFIGSCJK` 的烹饪打包、打包后的运行和对比。它要构建两个目标并烹饪，在作者的机器上大约需要一小时；官方建议把它写成脚本放到后台跑，完整命令在 `Tools/TestHost/README.md`。发布前先在 Win64 上跑 **BuildPlugin**（编译编辑器、Development 游戏和 Shipping 游戏目标），再跑**打包后的 Development 文字冒烟测试**；Android 手机和 Quest 3 的独立记录另算。字体与打包的背景见[打包、平台与已知限制](../troubleshooting/platforms.md)和[字形包、字体排查与打包](../features/glyph-packs.md)。

<a id="benchmarks"></a>

## 基准测试

`Tools/Bench` 收录了 DreamGUI 性能工作所依据的两个场景，各代表一类 UI 的最坏情况，可在编辑器的 PIE 中运行，也可在编辑器二进制的 `-game` 进程中运行：

| 模式 | 场景 | 开销所在 |
| --- | --- | --- |
| `screen` | 一个屏幕空间画布上的 5000 个按钮，点击 Play 后全部同时转动，一轮接一轮 | 游戏线程：动画播放器、渲染层、画布更新 |
| `world` | 一个关卡中的 2688 个世界空间按钮面板，每个都是独立 Actor 和画布，各自播放动画 | 两个线程：游戏线程上逐面板的处理，渲染线程上每面板一次绘制 |

**这些场景不在插件仓库里**：它们属于使用 DreamGUI 的项目的内容，运行前要复制到测试宿主的 `Content`。屏幕墙是一个控件蓝图（根节点含这些按钮，并带 `Button_On_Clicked` 事件，或带 `CallAnimation` 函数的行），由 `-ScreenWidget` 指定；世界墙是一个由 `DreamWorldWidgetActor` 组成的关卡，由 `-Map` 指定。默认值就是开发项目里用过的名字。

<a id="generated-world-workloads"></a>

### 生成的世界负载

在构建好的宿主中，从插件根目录运行；这一对测试不需要基准地图或额外资产：

```powershell
pwsh -NoProfile -File Tools/Bench/bench_world_xr.ps1 -Project '<host>/DreamGUITestHost.uproject' -Engine '<UE_5.8>' -Panels '100,500,1000,3000' -Samples 30 -Warmup 5
```

每种规模运行一个无头会话，在 LOD 关闭和开启的情况下测量静态内容、动画内容、移动中的面板和视野外的面板；第二个测试在空间索引禁用和启用时比较两条射线，包括所有根节点都在移动的情况。射线测试只比较命中结果，不含姿态写入和物理。两者都是 NullRHI 下的**游戏线程 CPU 测量**，无法确定 GPU 时间、显示延迟或头显帧率。每个会话会把新的样本、日志和自动化索引写到 `Saved/DreamGUIBench` 下该次运行中；看 `summary.md` 拿中位数和 P95。测试缺失、出现 ensure、数据过期或统计数据不匹配都会使会话无效；测量时关闭调试绘制，避免同时进行其他构建。

<a id="session-options-and-report-scripts"></a>

### 会话参数与读取脚本

```powershell
$env:DREAMGUI_TEST_PROJECT = '<host>\DreamGUITestHost.uproject'
$env:DREAMGUI_ENGINE = '<engine root>'

pwsh -File Tools/Bench/bench_launch.ps1 -Mode world -Tag w1 -Csv 1          # PIE，动画窗口的 CSV profile
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Tag s1 -Game -Csv 1   # -game：帧里没有编辑器 UI
pwsh -File Tools/Bench/bench_series.ps1 -Runs world:warm,world:w1,world:w2,screen:s1,screen:s2 -Report r1
```

所有输出进入 `<host>/Saved/DreamGUIBench`：复制的日志、trace（`-Trace 1`）与采样（`-Sample 1`）。`bench_launch.ps1` 是一次会话：启动编辑器并由 `bench_run.py` 驱动，先测空闲窗口再测动画窗口，打印 `[DreamPerf]` 行（帧数、平均值、中位数、P95、最大值）。它只停止自己启动的进程，同一项目的编辑器正在运行时拒绝启动；会话期间会关闭测试宿主的两个校验开关（`r.DreamUI.VerifyPartialPrepare`、`r.DreamUI.VerifyKeptPointers`），它们的开销正是这些快捷方式省下来的。

| 参数 | 作用 |
| --- | --- |
| `-Mode` / `-Tag` | `screen` 或 `world`；本次运行的名字，trace、采样和复制的日志都以此命名 |
| `-Game` | 在编辑器二进制上使用 `-game` 进程而不是 PIE |
| `-Map`、`-ScreenWidget` | 关卡；屏幕墙的控件类 |
| `-Csv 1`、`-Trace 1`、`-TraceChannels` | 一个 CSV profile、一个 Insights trace、额外的 trace 通道（如 `DreamUIDetail`） |
| `-StatsCmds` / `-AbCmds` / `-SetupCmds` | 动画窗口开始与结束时运行的命令（以 `;` 分隔，如 `DreamUI.Stats`）；一次 A/B 对比中在 A 面测完后执行的命令；整个会话两面相同的命令（如 `r.DreamUI.RenderLayers 0`） |
| `-Warmup`、`-Window`、`-Rounds` | 预热秒数、测量窗口秒数、轮数 |
| `-Sample 1`、`-SamplePhase` | 用 `StackSampler.cs` 在 `window`、`all`、`edges` 或 `ends` 阶段对游戏线程采样 |
| `-Cursor` | 指针停留位置：`away`（左上角，没有射线射入墙内）、`center` 或 `keep` |

| 脚本 | 作用 |
| --- | --- |
| `bench_series.ps1` | 多次会话，把每次会话 CSV 的中位数汇总到一份报告；`warm` 开头的标签被排除 |
| `csv_summary.py` | 一份 CSV profile 各列的中位数、平均值与 P95（`--columns=`、`--dir=`） |
| `csv_spikes.py` | 有多少帧超过各预算，以及超过 `--over=` 的帧及相邻帧 |
| `insights_top.py` | 一份 trace 在某个区间（`--region DreamPerf_Anim_A`）内最重的计时器，按帧统计 |
| `frame_breakdown.py` | 一份 trace 中最慢的帧，逐帧拆解尖峰由什么构成 |
| `run_sampler.ps1`、`StackSampler.cs`、`cmp_samples.py` | 对运行进程某线程的采样分析器，以及两份报告的比较 |

<a id="small-text-under-motion"></a>

### 运动中的小字示例

小字（20 个设备像素及以下）从覆盖字形绘制，文字移出设备像素网格时必须重画。它的开销可以在一次会话里做 A/B：A 面开覆盖，B 面关（`DreamGUI.Text.SmallTextCoverage 0`）：

```powershell
# 跑两次：构建后的第一次启动会在后台编译着色器，应丢弃
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Game -Csv 1 -Trace 0 -Tag covwarm -StatsCmds 'DreamUI.Stats' -AbCmds 'DreamGUI.Text.SmallTextCoverage 0'
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Game -Csv 1 -Trace 0 -Tag cov1 -StatsCmds 'DreamUI.Stats' -AbCmds 'DreamGUI.Text.SmallTextCoverage 0'
# 两面都关闭渲染层
pwsh -File Tools/Bench/bench_launch.ps1 -Mode screen -Game -Csv 1 -Trace 0 -Tag cov2 -StatsCmds 'DreamUI.Stats' -AbCmds 'DreamGUI.Text.SmallTextCoverage 0' -SetupCmds 'r.DreamUI.RenderLayers 0'
```

屏幕墙的标签就是按钮自己的 16 px 文字，所以处处都是小字，且 5000 个按钮在同一帧开始转动。对照 `[DreamPerf] screen anim A` 与 `anim B`（CSV 只覆盖 A 面），并从每面开始和结束时的 `DreamUI.Stats` 读计数器。下列情况说明有问题：各轮第一帧（每个按钮开始转动时）的最差帧比 B 面高 5 ms 或更多；滚动期间每帧的 `TextMoveRepaints` 接近正在移动的文字数量（每次移动都重绘）；当动画文字成为渲染层后，每帧的 `SmallTextPlacements` 接近动画文字的数量；稳定轮次中 `CoverageFlushes` 不为 0。覆盖从不在世界空间中运行，因此世界墙的两面对照不应有差异。

同一个问题的编辑器内固定场景版本是 `Perf` 预设的渲染基准：标签每帧滑动 0.37 像素、按整像素滚动、对缩放做补间、旋转（渲染层开与关）、缩放并脉动颜色，每种运动都在覆盖开与关下计时，结果在 `Saved/DreamGUITests/Perf/Benchmark.json`。

<a id="reading-the-numbers"></a>

### 读取数字的规则

- **丢弃构建后的第一次启动**：着色器在后台编译，那一跑更慢。`bench_series.ps1` 会运行 `warm` 开头的标签并把它们排除在报告外。
- **在同一次运行里比较**：不同日期、或机器上其他东西（另一个程序、第二台显示器、窗口被遮挡）变化前后的数字不可比；60 FPS 的帧率上限会掩盖差异，直到掩盖不住。判断改动用同一会话里的 A/B（`-AbCmds`），或看函数在采样 profile 中的占比。
- **PIE 要为编辑器付出代价**：PIE 的游戏线程大约一半是编辑器自己的 UI；`-Game` 排除它，打包构建再排除其余。
- **trace 本身要花帧时间**：在作者的机器上每个计时作用域约 0.3 µs；测量会话用 `-Trace 0` 运行，拆解另开一次带 trace 的会话。DreamGUI 的逐画布、逐控件和逐玩家作用域在单独的 `DreamUIDetail` 通道上，除非在 `-TraceChannels` 中指定，否则关闭。

打包构建也能测世界墙（它会自行播放）：用 `RunUAT.bat BuildCookRun` 烹饪并打包世界墙关卡，以 `-csvCaptureFrames=1800 -ExitAfterCsvProfiling` 运行打包后的游戏（捕获结束时退出），再用 `csv_summary.py` 读取新的 CSV。注意：向构建加 `-DisableAdaptiveUnity`（宿主的插件是刚同步过来的 git worktree，自适应 unity 会把每个文件当正在编辑，几百个文件逐个编译可能耗时一小时以上）；世界墙关卡没有 PlayerStart，默认视角从背后看向面板，最初几帧还在加载（不影响中位数，会影响平均值）；屏幕墙需要编辑器 Python 把控件放上屏幕，打包构建没有 Python，所以改用 `-Game` 测它。完整命令在 `Tools/Bench/README.md`。

<a id="minimum-before-commit"></a>

## 提交前的最小检查

1. 改了 `.dui`：先跑 `pwsh -NoProfile -File Plugins/DreamGUI/.skill/dui.ps1 check -All`（或通过 DreamMCP 的 `check`），编译后用 `layout` 检查多个视口；这些工具的用法见 [DreamMCP、脚本与 VS Code 工作流](mcp-scripting.md)。
2. 改了代码或测试：跑 `python Tools/Tests/static_checks.py` 与 `pwsh -NoProfile -File Tools\Tests\Invoke-DreamGUITests.ps1 -Preset Quick`；失败先看 `summary.md` 和 DUI 诊断（[诊断、日志与排错入口](../troubleshooting/diagnostics.md)、[诊断码](../diagnostics/index.md)）。
3. 改动了 Web/桌面布局或打包相关路径：至少跑 `Spatial`、`Profiler`、`Rhi` 等相关预设；发布前按[打包、平台与已知限制](../troubleshooting/platforms.md)里的闸门在 Win64 上跑 BuildPlugin 与打包文本冒烟。
4. 贡献流程与约定见[贡献](../contributing/index.md)；版本差异见[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)。
