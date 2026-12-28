---
title: "使用编辑器调试工具"
description: "在 Unreal 编辑器里使用 DreamGUI 的 Component Studio、3D Designer、Profiler、Runtime Inspector 与控件设计器诊断入口，并查清各自的打开方式、默认值和限制。"
---

DreamGUI 1.1.0 的编辑器工具回答三个问题：界面**看起来对不对**、**为什么排成这样**、**一帧花了多少**。它们都在 `DreamGUIEditor` 模块中实现，随关卡编辑器的 Window 菜单打开；命令模式（Commandlet）里不会注册，Shipping 构建也不提供。

<a id="where-the-tools-open"></a>

## 打开位置与共同前提

下表把入口、用途和限制放在一起：前两列是工具与打开方式，后两列是用途和启动条件/已知限制。

| 工具 | 打开方式 | 用途 | 启动条件与限制 |
| --- | --- | --- | --- |
| Component Studio | **Window → DreamGUI Component Studio** | 在隔离的世界里并排预览同一组件蓝图或 `.dui` 的两个实例，比较视口、DPI、语言、输入设备、样本数据、状态与动画，并对比截出的 PNG | 仅 Win64 编辑器；只有非 Commandlet 且 Slate 已初始化时注册；读取渲染目标和播放场景需要渲染 RHI |
| 3D Designer | **Window → DreamGUI 3D Designer** | 在关卡里放置、吸附、排列空间交互区，预览区域按钮，并打开背后的控件蓝图 | 仅在关卡编辑器、非 PIE 且选中的 Actor 可编辑、未锁定、关卡未锁时工作；继承组件还需启用 *Editable When Inherited* |
| DreamGUI Profiler | **Window → DreamGUI Profiler** | 录制一个世界若干帧的 UI 时间线、画布、控件、失效、批次、命中、事件与绑定轮询，并导出 JSON | 一次只录一个世界；录制初始关闭，只在请求时开始；Shipping 构建既不录制也不注册控制台命令 |
| Runtime Inspector | Profiler 面板的 **Inspect → Enable Ctrl+Shift+I**，然后在 PIE 视口按 `Ctrl+Shift+I`；或控制台 `DreamGUI.Inspect` | 在实时实例上从指针的上一次命中追到控件、事件阶段、焦点、捕获和源文件 | 热键默认关闭；只在非 Shipping 构建中存在；不发送点击，也不重新做射线检测 |
| 控件设计器 | 打开一个 Dream Widget Blueprint；视口工具栏打开 **Layout Debug** | 查看选中控件的测量、排列、槽位与裁剪诊断；属性改动写回 `.dui` | `.dui` 支撑的类受写回规则限制；布局诊断不是编译错误 |

这些工具都只在编辑器中可用；Commandlet 和打包后的游戏没有它们。平台和构建范围见[打包、平台与已知限制](../troubleshooting/platforms.md)。

<a id="component-studio"></a>

## Component Studio：并排比较同一组件

Component Studio 的每一侧都有自己的预览世界、画布、屏幕实例和渲染目标。它适合在改样式、切语言、换设备或改窗口尺寸之前，先确定组件在两个状态下的外观差异。

<a id="preview-sources"></a>

### 选择预览来源

| 来源 | 行为 |
| --- | --- |
| 控件蓝图选择器 | 加载现有的 DreamGUI 控件蓝图，预览使用设计器的实例化路径，包括隐藏的控件 |
| 带 `class` 行的 **Compile .dui...** | 在内存中运行源码编译器（包括 `use` 依赖）；它可能创建或修改指定的控件蓝图，Studio 不保存这些包。运行前先检查 `class` 行指向的路径 |
| 不带 `class` 行的 **Compile .dui...** | 在 `/Temp` 下创建一个临时蓝图，父类是默认的 Dream 文本控件；先编译它引用的组件。只有样式的库没有可显示的界面 |
| **Reload** | 重新读取并编译所选文件，或重新实例化所选蓝图 |

点击 **Demo** 可以载入插件自带的示例卡片，快速试两列对照。重新编译蓝图时，Studio 会先释放受影响的树，编译后再重新实例化并重建预览。

<a id="what-the-controls-change"></a>

### 每个设置改变什么

- **宽度、高度与 DPI**：控制物理像素和每个画布单位的像素数。1080 × 1920 的目标在 DPI 2.0 下按 540 × 960 布局；面板会把画面缩放到显示区域，但 PNG 保留目标分辨率。宽高接受 64–4096 px，DPI 接受 0.25–4；样式变体名必须短于 `NAME_SIZE`；语言必须是存在的 culture；**Sample** 的覆盖 JSON 必须是对象。任一项不合法时，Studio 写出错误并拒绝打开预览。
- **Language**：接受 `ja`、`fr-CA` 这样的区域设置，决定文本整形、回退和换行。带键文本会查项目为该 culture 及回退编译的本地化资源（包括源哈希）；未匹配的文本保留原字符串，审核中的翻译用文本覆盖。编辑器的 culture 不会被改变。
- **背景与主题**：**Original**、**Dark**、**Light** 选择背景，并在存在时选择同名的 `Theme` 状态；Dark 和 Light 会向使用项目样式表的控件请求对应命名变体。也可以输入另一个样式变体名覆盖它；内联样式保留其创作时的颜色。
- **输入设备**：**Keyboard**、**Gamepad**、**Touch** 把设备报告给该世界的输入用户 0，并在控件声明时选中对应的 `Input` 状态。这些按钮只模拟设备选择，不会向游戏发送真实输入。
- **状态按钮**：来自控件声明的视觉状态组。每点一次都会启动写好的过渡；由绑定驱动的组会随来源变化再次切换。
- **数据情况**：**Authored** 保留初始值；**Sample**、**Empty**、**Loading**、**Error** 会在 `Data` 组中选择同名状态。对每个声明的具体 `UDreamViewModel` 槽，它们还会新建一个标记为设计时的瞬态实例并调用 `SetViewModel`，替换这一侧的预览而不改共享对象。抽象类型和无关 `UObject` 会被跳过。

默认 Sample 值只是起点：文本填示例串，整数填 42，浮点填 0.75；Empty 清空文本、数字和数组；Loading 与 Error 提供对应的状态文本并清空数组。`State`、`Status` 名称跟随所选情况，带有 `Loading`、`Error`、`Empty`、`Ready`、`HasData` 的布尔名称跟随匹配的情况。要填具体值，在样本字段里提交一个扁平 JSON 对象：

```json
{"Player.Name":"Jin","Player.Gold":17,"Player.bIsDead":false,"Text.Title":"Relay station"}
```

每个键要么是“声明的槽 + 蓝图可见可写成员”，要么是 `Text.` 加文本控件的显示名称。支持的成员类型为 text、string、name、boolean、int32、float 和 double；缺字段或值不兼容会报错。Live 绑定在下一次求值时可能把文本覆盖写回，所以想保持稳定应改它来源的字段。

<a id="motion-and-snapshot-compare"></a>

### 动画与截图对比

在任一列选择时间轴后，**Play**、**0.25x**、**Pause** 和 **Step 1/60 s** 共享一个播放速率；每列有自己的经过时间，改配置只会重建那一列。**Rewind** 会重建两列，并在应用所选状态的情况下暂停在时间零点。想检查状态过渡，就暂停、换状态、再单步；想比较动画帧，就在每次运行前倒回并单步同样的帧数。

1. 等材质和字体编译完成。**Capture PNG** 会写出一张带时间戳的图片，截图期间两边的预览都会暂停。
2. **Set baseline** 为当前配置写入或替换 `baseline.png`。
3. **Compare** 写出 `actual.png`，并在存在尺寸匹配的可读基线时写出 `diff.png`。逐个像素比较四个 8 位通道，任一通道差值超过 2 就把该像素标红；结果会报告变化像素数量与最大通道误差，只要有像素变化就算比较失败。
4. **Show files** 打开 `Saved/DreamGUI/ComponentStudio/` 下的配置文件夹。

配置键包含源文件、分辨率、DPI、数据情况、JSON 文本、主题、样式变体、设备、语言、所选状态和时间轴，但**不包含播放时间**；因此同一个基线能暴露时序变化。预览的开关逻辑在无头（Null RHI）会话里也能工作，但读渲染目标与播放世界驱动的影片场景需要渲染 RHI；着色器或字形仍在编译时，取图会被拒绝并提示稍后再试。相关自动化在 **Quick** 和 **Rhi** 预设下以 `DreamGUI.ComponentStudio.` 开头运行；其中 Rhi 测试会把 1560 × 1040 的整页渲染写到 `Saved/DreamGUITests/Captures/ComponentStudio.png`。见[运行自动化测试与提交前检查](automation-tests.md)。

<a id="designer-3d"></a>

## 3D Designer：在关卡中摆放空间交互区

关卡编辑器中的 **Window → DreamGUI 3D Designer** 打开一个 nomad tab。它编辑的是当前关卡里的实例：在非播放模式下选中一个未锁定、带根组件的 Actor，保存关卡才会保留修改。播放前，空间交互组件把区域（zone）存在组件上；一个区域组合一个空间锚点和那里显示的控件。

<a id="place-the-first-button"></a>

### 放置第一个按钮

1. 选中一个网格体 Actor，点击 **+ Interaction** 给它附加带一个区域的空间交互组件；新区域从目标原点开始。网格体遮挡它时，打开 **X-ray**。
2. 在视口点击区域，或从 tab 的组件菜单按 ID 选择。按 **F** 把选中项框入视野；选中轮廓变成金色，中心短线指向正面（局部 −X）的外侧。
3. **Ctrl 单击**可见表面，把区域放到命中点上方 1 cm 处，朝向会对齐命中法线。用 W、E、R 平移、旋转、缩放：局部 Y 是宽度，Z 是高度。Gizmo 改的是锚点，因此移动 Actor 时区域仍会跟着它。
4. 在 Details 中为区域指定唯一的 **Id**、**Label** 和 **Action**。Action 为空时使用 ID；缩放前以厘米设置 **Size**；需要运行时上下文菜单时添加 **Context Actions**。内置按钮不需要控件资产。
5. 打开 **Zone preview** 可以在编辑器里预览所选按钮或指定的 Widget Class（会在编辑器中创建临时宿主）；指针路由、操作与遮挡仍在 Play 中检查。

**+ Zone** 追加按钮，**Duplicate** 复制所选区域并生成新 ID，**Remove** 删除所选数组条目；撤销/重做使用关卡编辑器的事务历史，一次完整的 Gizmo 拖动算一次编辑。

<a id="attachment-and-read-only"></a>

### 附着方式与只读情况

目标按以下顺序确定：组件的 **Target Component**、其附着父级、Actor 根组件，或组件自身；组件的所有区域共享这个目标。需要第二个目标时，使用另一个交互组件。

| 设置或手势 | 结果 |
| --- | --- |
| Ctrl 单击 | 在 Visibility 通道上做复杂碰撞追踪，把正面与命中法线对齐，并更新当前锚点的偏移；点到别的 Actor 不会改父级 |
| Ctrl-Shift 单击 | 在目标静态网格体的 CPU 可读 LOD 0 上选三角形，保存三个局部顶点和重心坐标；不需要碰撞 |
| 组件 | 跟随目标，或指定的插槽/骨骼 |
| 样条线 | 沿目标样条线解析一个距离 |
| 三角形 | 使用相对目标的三个已保存局部位置 |
| 静态网格体或蒙皮三角形 | 跟随指定渲染 LOD、三角形和重心坐标；改拓扑后要重新检查 |

继承自父蓝图且未启用 **Editable When Inherited** 的已放置组件保持只读，应在父蓝图中修改。如果构造脚本创建了组件或给 **Zones** 赋值，也要改脚本，否则编辑会在下次重建时丢失。

<a id="arrange-and-existing-widgets"></a>

### 排列区域和编辑已有的世界控件

展开 **Arrange all zones**，选一种布局并调整参数，**Preview** 会按顺序为整个数组画绿色参考线，并把候选框架适配到斜视图；选中框架为金色。支持 **Grid**、**Mesh Surface**、**Radial**、**Cylinder**、**Sphere**、**Helix** 和 **Spline**。**Clear preview** 清除参考线；**Apply to all** 一次性替换锚点，同时保留区域数据与世界缩放；任一投影失败时，现有锚点保持不变。

要改已有的世界控件，选中它的 Actor，在组件菜单的 DreamGUI 世界控件下选 **Edit component**。普通关卡 Gizmo 控制该组件，Details 中有 Widget Class、Use Design Size、Draw Size、Pivot、Backend 和排序设置；**Open Widget** 在[控件设计器](../authoring/designer.md)中打开指定的控件蓝图。原生类和内置区域按钮没有可打开的蓝图；由 `.dui` 拥有层级的类仍遵守源文件编辑规则。世界空间画布与空间交互的背景见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。

<a id="dreamgui-profiler"></a>

## DreamGUI Profiler：录制帧历史

Profiler 面板与 `DreamGUI.Profile` 控制台命令共用同一个运行时记录器。打开面板只显示仍保留的历史，不会自动开始录制；录制从你按下 **Record** 或运行命令时才启动。

<a id="catch-a-hitch"></a>

### 录制一次卡顿

1. 启动 PIE 并打开要测的界面，在 **Window → DreamGUI Profiler** 的世界选择器里选那个世界。**Automatic** 优先选正在运行的游戏而不是编辑器世界；选 **Editor** 可以检查关卡的编辑器 UI。
2. 把 **Freeze ≥** 设成以毫秒计的帧间隔阈值（60 Hz 的游戏可以试 33.3），设成 **0** 则禁用自动冻结、连续录制。
3. 点击 **Record** 并复现卡顿。触发器在保存第一个满足阈值的帧后暂停；**Pause** 也可以手动暂停。两者只影响记录器，游戏继续运行。
4. 在时间线上拖动或用 **‹**、**›** 比较相邻帧。**Latest** 回到最新保留的样本，**Resume** 继续采集，**Stop** 把记录器从世界分离但保留已录的帧。开始新的录制会替换旧历史，所以请在开始下一次录制前导出。
5. 在 **Views** 选一个画布，在 **Widgets** 按 CPU 时间排序或看热力图，在 **Invalidations** 看被请求的工作，在 **Batches** 看保留绘制列表的变化；**Export → Selected frame** 保存整帧（含被筛选器隐藏的行），**Export → Recorder history** 保存当前仍保留的所有帧。

也可以在拥有该 UI 的世界的控制台里运行下表命令。已经附着到另一个 world 时，新的 `Start` 会被拒绝；切换世界前先停止。

| 命令 | 作用 |
| --- | --- |
| `DreamGUI.Profile Start [frames 1-600] [freeze threshold in ms, zero disables]` | 开始新的帧历史；两个可选参数默认 120 帧和 0（不自动冻结），超过 600 或非法参数会打印用法 |
| `DreamGUI.Profile Freeze 50` | 修改冻结阈值（毫秒）；0 关闭 |
| `DreamGUI.Profile Status` | 打印录制状态、保留帧数和阈值 |
| `DreamGUI.Profile Pause` / `Resume` | 丢弃未完成的样本并保留历史 / 在手动暂停或自动冻结后继续 |
| `DreamGUI.Profile Stop` | 分离记录器但不清空历史 |
| `DreamGUI.Profile Export` | 保存此世界的帧历史并打印输出路径 |

<a id="read-the-timeline-and-measurements"></a>

### 读时间线和测量字段

最新的样本在时间线最右边，每根柱子是一个样本；柱高按可见帧间隔、UI tick 与 16.67 ms 参考值中的最大值缩放。蓝色是管理器的帧间隔（同一提交前有多次管理器更新时取最大），橙色标记满足阈值的间隔，青色是管理器 tick 时间，**Recorder** 是提交后采集并保留该快照的游戏线程时间。悬停柱子可看数值。

| 字段 | 测量内容 |
| --- | --- |
| Delta | 自上一次提交以来传给 DreamGUI 管理器的最大增量（毫秒），受时间膨胀、暂停和引擎增量限制影响；它触发自动冻结 |
| Tick | 管理器更新中游戏线程的耗时，布局和画布时间包含在内 |
| Layout | 布局过程及其回调；过程计数包含回调后所需的额外过程 |
| Canvas | 管理器的根画布更新（包括裁剪）；Views 中的行只计时该画布自身的绘制列表更新 |
| Submit | 画布提交时游戏线程的耗时，包括等待工作线程的时间 |
| Capture | 提交后采集并保留该快照的游戏线程时间（JSON 字段 `captureMs`） |
| Widget CPU | 控件的布局更新、画布裁剪与视觉更新之和；作用域可能嵌套重叠 |
| Vertices and triangles | 保留批次数据中的几何体，包括直接网格分段计数；几何体可能跨帧不变 |

这些世界计时都是 **CPU 观测**：它们不能确定 GPU 开销，也不能解释整个游戏帧为什么慢。录制本身会增加计时、簿记和快照成本，测绝对预算时要另跑一次不录制的会话。如果 Delta 上升而 Tick 和 Submit 仍很小，去 Unreal Insights 看帧的其余部分。

进程上下文（**Process** 行）记录自上次提交（或开始、清除、恢复录制）以来进程范围的 DreamGUI 计数器变化，包含其他世界；`uploadedBytes` 是在游戏线程发送的网格顶点、索引和数据行，数据纹理区域与字节描述实际区域更新，可能与上传计数重叠；矩形实例、硬件矩形与提交的实例描述实例化路径；`process.appGpuMs` 是 RHI 报告的最新整个应用程序 GPU 帧时间，可能滞后于所选帧、覆盖所有渲染，不能单独隔离 DreamGUI，缺失样本或 NullRHI 时为 JSON null；检测到计数器重置时区间不可用，JSON 的 `process.countersReset` 为真且计数器为 null。

<a id="pages-and-heatmap"></a>

### 面板页面、筛选与热力图

| 页面 | 检查内容 |
| --- | --- |
| **Views** | 每个画布一行：渲染模式、CPU 更新时间、控件数、批次数、顶点数；选中可看目标尺寸以及是否请求了目标更新，双击可看其控件 |
| **Widgets** | 开销最高的控件在前；CPU 时间是实测的布局与视觉更新之和，为包含式计时；选中可看可见性、边界、几何、失效原因和关联批次 |
| **Invalidations** | 该样本中被标记为脏的控件；比较 `Measure`、`Arrange`、`Refresh`、`Rebatch` 等原因与计数（计数是通知次数，多次通知可能只导致一次更新） |
| **Batches** | 原始绘制列表顺序与结构标记；选中可看材质、纹理、字体图集、混合、遮罩和控件链接 |
| **Hits** | 输入路由前被接受的 UI 射线交点、距离与世界空间位置；可能没有对应的已捕获控件行 |
| **Events** | 按分发顺序排列的最终目标、处理程序、焦点与捕获变化；可按用户和指针搜索（如 `U0 P0`） |
| **Bindings** | 属性轮询循环访问的控件；选中可看 getter、目标位置和轮询原因 |

搜索不区分大小写，匹配控件路径、原因、画布路径、渲染目标以及材质/纹理名称；**All canvases** 解除画布筛选。**热力图**一次显示一个画布，可用 CPU、Dirty、Verts 为控件着色；颜色按所显示画布在该指标上的峰值从蓝到红缩放。它使用裁剪到画布内的轴对齐控件边界，可能包含隐藏控件，不测量像素级重叠绘制；较热的矩形重叠时以较热者为准。**Overlap** 与 **Hits** 则对 64 × 36 的网格采样（Overlap 统计包含每个单元格中心的可见控件边界数量，Hits 对包含该中心的控件累加命中次数），小控件可能落在采样中心之间，悬停可看计数，单击可检查覆盖该单元格的控件。

**Batches** 的每一行来自画布提交后的当前绘制列表，含该画布内的绘制索引、网格几何、关联控件与绑定键；子画布、后处理和分组标记等结构性条目也在其中，行数可能与渲染器的绘制计数不同。相邻条目不能合并的常见原因有材质或混合变化、不兼容的纹理或字体图集绑定、冲突的遮罩槽、顶点限制、矩形实例化或动画组、3D 顺序屏障以及背景重叠；未使用的遮罩或纹理槽与已填充的槽仍保持兼容。批处理器可以向后搜索并把后续元素追加到较早的批次；结果条目会报告可见的差异，无法解释的边界标为未确定。

**与上一项比较**会把条目与该画布上的原始前驱比较（即使已筛选或排序），报告可观察到的差异（如纹理变化、冲突的遮罩槽）；批处理器可能在列表中向后搜索，相邻键一致时确切原因仍可能标为未确定。导出会写成 `Saved/DreamGUI/Profiler/` 下的 UTF-8 JSON：包含 `schemaVersion` 和按时间顺序排列的 `frames`，每帧含 `events`、`canvases`、`widgets`、`batches`、`hits` 与 `truncated`；帧内索引从 0 开始，缺失链接为 −1。对象路径和显示名称可能包含项目信息，分享前先检查。

<a id="profiler-limits-and-c"></a>

### 限制与 C++ 读取

记录器一次只采集一个世界、初始为禁用状态。Shipping 构建不录制帧，也不注册控制台命令；已录快照中的名称和值在 PIE 结束后仍可检查，但控件树消失后实时控件引用可能失效。记录器最多保留所请求的 1–600 帧、合计 131,072 条控件/画布/批次/命中/事件行，或 48 MiB 的快照负载，先到者为准，并优先淘汰最旧的帧；`storageBytes` 计入该帧及其分配的字符串与数组（含未使用容量），不包括临时捕获数据、共享指针簿记、编辑器视图和调用方持有的已淘汰帧。每帧最多包含 8,192 个控件、512 个画布、4,096 个绘制条目、16,384 个批次到控件的链接、512 次命中和 1,024 个事件步骤；路径限制 384 个字符单元，显示名称 128 个，长值保留末尾，超限值或不完整数据会标 **TRUNCATED**。如果单帧本身超出字节预算，记录器保留其时序和进程数据并省略明细行。

在 C++ 里包含 `Core/DreamUIProfiler.h`（模块 `DreamGUI`），所有调用都在游戏线程上。`FDreamUIProfiler::Start(World, 120, 33.3)` 会替换之前的会话；如果其他工具可能先启动录制，保留其 `GetSessionId()`，停止自己拥有的捕获前检查该 ID。管理器 tick 并提交画布后：

```cpp
const auto& History = FDreamUIProfiler::GetHistory();
if (!History.IsEmpty())
{
    const TSharedPtr<const FDreamUIProfileFrame> Latest = History.Last();
    FString SavedPath;
    FDreamUIProfiler::ExportFrameJson(*Latest, SavedPath);
}
```

按需调用这份示例，每次运行会写一个文件；复制帧指针可在淘汰后仍保留该帧。没有另一次管理器 tick 时重复提交不会产生额外帧，一次提交前的多次更新计入同一次 CPU 测量；即使提交前紧接着一次更短的更新，较长的更新仍可能触发冻结。Shipping 构建不能启动捕获。面板相关自动化包括：需要渲染 RHI 的 `DreamGUI.Profiler.Panel.RenderOffscreen`，无像素检查的 `DreamGUI.Profiler.Panel.ScrubFilterInspectAndPaint`，以及重启会话测试 `DreamGUI.Profiler.Panel.RejectsReplacedRecording`。

<a id="runtime-inspector"></a>

## Runtime Inspector：从命中追到控件

Runtime Inspector（菜单里的 **DreamUI Inspector** 窗口）在实时控件实例上工作，不依赖录制。它读取指针上一次处理的命中，显示控件路径、尺寸和最近的用户控件类，并把点击追到最终目标、处理程序和源文件行。

<a id="enable-and-pick"></a>

### 启用与选取

在 Profiler 面板打开 **Inspect → Enable Ctrl+Shift+I**，把焦点放进 PIE 视口，指向控件后按 `Ctrl+Shift+I`；也可以在同一菜单的 **Pointer ID** 字段指定被追踪的指针。完成后选 **Disable Ctrl+Shift+I**。这个快捷键设置作用于当前进程中的所有 PIE 窗口。PIE 或 Development 游戏的控制台也可以用 `DreamGUI.Inspect.Hotkey 1` 启用，按快捷键时跟随与 Slate 用户关联的本地玩家、默认用其鼠标；启用后屏幕会显示 5 秒提示，包含控件路径、尺寸和最近的用户控件类；`DreamGUI.Inspect.Hotkey 0` 关闭。它默认关闭。

要在拥有 UI 的世界指定玩家或指针，使用控制台 `DreamGUI.Inspect <UserIndex> <PointerID>`（两个参数默认均为 0），例如 `DreamGUI.Inspect 2 1023`；`DreamGUI.Inspect.Pointer 1023` 只改快捷键使用的指针，恢复 `0` 表示用鼠标选取。要使用分配给自己的射线指针 ID；抬起的手指或已失效的射线没有实时命中。

选取器读取该指针上一次命中，包括覆盖在已启用父控件之上的禁用控件。它不会发送点击、创建指针或在猜想的屏幕位置重跑射线检测；游戏暂停时上一次命中可能比可见光标更早，未命中的射线会清除命中记录。检查器独立于录制工作；Shipping 构建省略命令、快捷键和 JSON 写出器，导出捕获的调用返回 false。

<a id="event-stages-and-source"></a>

### 事件阶段与源定位

在 Profiler 中开始录制、点击一次并暂停后，在 **Events** 里按分发顺序读各行：可按 `U2 P1023` 搜索一条射线，或按 `U0 P0` 搜索第一个鼠标；清掉画布筛选可包含未命中、已分离的目标和世界 Actor。手柄操作显示为 `Action.<row name>` 和指针 `-1`，目标是获胜作用域的控件（全局绑定时为空），处理程序是回调接收者；按键条目只记录按下或抬起，不存储物理按键名、输入字符或操作显示文本。

| 阶段 | 含义 |
| --- | --- |
| 已禁用 | 顶层控件与允许接收该事件的目标不同 |
| 命中或未命中 | 指针管线确定了目标或空白区域；`Press`、`Hold`、`Release`、`Hover` 描述触发方式；缓存结果可能在没有新射线相交时产生命中 |
| 路由 | 实际分派路径上的控件或 Actor；只有分派到达父项时父项才出现 |
| 处理程序 | 调用了某个行为、Actor 或组件，并允许继续传播 |
| 已消耗 | 处理程序返回 false，阻止向父项传播；同一对象上的其他处理程序仍可运行；弹出窗口拦截显示为单独的 Popup 事件 |
| 焦点 | 玩家选中的控件变化；焦点丢失/获得的行在回调运行之前记录分配 |
| 捕获 | 按下目标被获取、释放或取消，描述 DreamGUI 的按下所有权 |

一次选取会在被选取的世界打开 **DreamUI Inspector**，并在层级与细节中选中该控件；控件仍注册时，也可以在 Profiler 面板的 **Widgets**、**Invalidations**、**Bindings**、**Hits** 或 **Events** 上双击已链接的控件。仅凭保留的录制无法重新打开已销毁的实例。源栏先用该实例的所属树，因此命名插槽可以显示来自另一个蓝图的子项；对文本编写的控件，它会解析当前文件并按区分大小写查找控件 ID。**Reveal .dui** 通过编辑器桥接把行列发给 DreamGUI VS Code 扩展，需在扩展运行并打开项目工作区时接收；ID 不存在时它标出文件并指向开头。**Open Blueprint** 在 Unreal 中打开资产；没有所属蓝图的原生控件显示类路径，烘焙构建没有创作文件路径。扩展与桥接的说明见 [DreamMCP、脚本与 VS Code 工作流](mcp-scripting.md)。

<a id="invalidation-and-binding-work"></a>

### 交互引起的失效与绑定轮询

- **Invalidations**：通知发出时，最内层观察到的 setter 会在 `dirtySources` 中给出。这些作用域覆盖常见的大小、锚点、变换、可见性和不透明度 setter 以及轮询的属性写入；位于作用域之外的通知仍会有原因和计数。同一个 setter 可以使多个后代变脏。
- **Bindings**：比较目标控件上的 `pollCount`、`pollMs` 和 `pollSources`。计数统计属性轮询循环的尝试次数，包括因依赖不完整而跳过的尝试；耗时包含 getter/setter 中的同步工作；来源标识 getter、目标与选择轮询的原因。字段通知与一次性求值不计入，每个控件每类最多保留 8 个不同来源。更深入的审计用 `DreamUI.Binding.Dump`。
- **Batches**：选中绘制项后，**Batch search** 报告工作线程创建该批次时捕获的最终决策（如重叠的不兼容项、3D 屏障、搜索耗尽）；保留的绘制项可能携带更早帧的决策，`searchStop` 为空表示不可用。**Split vs previous** 单独比较最终的相邻绑定键。字体批次显示 `fontAsset`、累计 `fieldHits`/`fieldMisses`/`bakedGlyphs` 以及当前 `pendingGlyphs`；多个绘制项和世界可能共享同一字体资产，求和会重复计算。

保留录制中的 **Hits** 只显示路由前的各个 UI 射线交点。**Events** 包含同一指针管线的导航和手势的第一个指针 ID，但不捕获按键值、字符、文本字段内容、绑定值或剪贴板数据；每样本最多 1,024 行事件，`TRUNCATED` 也覆盖这一上限。JSON 的 `frames[].events` 每行包含 `userIndex`、`pointerId`、`stage`、`event`、`target`、`handler`、`raycaster`、`widgetIndex`、`canvasIndex`，缺失索引为 −1。对象名、显示路径和资产路径可能带项目信息，共享导出前请先检查。

<a id="debugging-in-the-designer"></a>

## 设计器里的调试入口

打开 Dream Widget Blueprint 即进入 **DreamUI Designer**。它不是独立调试器，但下面的入口很适合先定位布局和写回问题：

- 视口工具栏的 **Layout Debug** 打开后，显示选中控件的测量、排列、槽位与裁剪诊断；同一工具栏还有尺寸规则（Custom / Fill Screen / Desired）、缩放、标尺、吸附参考线、安全区、Respect Locks、Designer Chrome、Preview DPI、Preview Language 与 Screen Space / Canvas Eye。
- **DreamUI Source** 下拉管理 `.dui` 来源：Create Source File...（仅没有源文件时）、Set Source File...、Open in Default Editor、Show in Explorer、Reveal in VS Code。外部保存 `.dui` 后，已加载的类会在短暂收集变化后自动重编译；单次超过 8 个文件的变化、或想批量重建时，使用工具栏或 Tools 菜单的 **Rebuild DUI**（`DreamUI.RebuildAll`；先询问再重编译项目中所有文本蓝图）。
- 工具栏与 Tools 菜单的 **Open DreamUI Workspace (VSCode)**（`DreamUI.OpenWorkspace`）会刷新符号导出、重写源文件夹中的 `DreamUI.code-workspace` 并用 VS Code 打开；它们不是控制台命令，名字也不能直接输进控制台。
- 设计器写回失败会给出 DUI7xxx：文件在编辑底下被改动是 DUI7002，值无法写成字面量是 DUI7003，由 `if` 决定的可见性、循环模板或无人写过的行等无行可写的情况是 DUI7004。编译失败时上一棵树保留，不会清空。

`.dui` 支撑的类以文件为层级的唯一真相，设计器的值/结构编辑会写回文本；不支撑的类没有这些限制。设计器的手势和组件行为由 Automation 的 **Designer** 预设覆盖，但官方文档明确说它是“被测试验证、不是被眼睛验证”的，边缘处仍可能有粗糙的地方。写回规则见[设计器与文本双向编辑](../authoring/designer.md)。

<a id="measurement-commands-and-verification"></a>

## 测量命令与校验开关

| 命令或变量 | 作用 |
| --- | --- |
| `DreamUI.Capture [Directory]` | 把当前世界的 UI 写成 PNG：视口一张，每个渲染到渲染目标的根画布各一张。不给目录时写到 `Saved/DreamUI/Captures` 下新建的带时间戳目录。每次调用都要把图从 GPU 读回，会等渲染线程做完手上的活，不是每帧该做的事；`-nullrhi` 下没有可读内容，会写日志并返回 false |
| `DreamUI.Stats` | 打印**自上一次 `DreamUI.Stats` 以来**各阶段每帧毫秒数与运行次数，然后重新计数；阶段有 `ManagerTick`、`CanvasUpdate`、`Batching`、`DrawCallSubmit`、`RenderRecord`，后面跟批次数、顶点数、上传字节、`DrawCallRebuilds`、`InPlaceRefreshes` 等计数器 |
| `stat DreamGUI` | 插件的 stat 组：画布合批、绘制调用更新、几何体更新、顶点变换、布局、属性绑定轮询、根画布更新计时，以及动画播放器计数 |
| `DreamGUI.Memory` / `DreamGUI.Memory Json` / `DreamGUI.Memory File=<path>` | 每个字体的字形图集（切片数、GPU/CPU 字节、格子、字形、字体文件字节）、精灵图集页、每个有 UI 管理器的世界里画布网格的分段与绘制参数行；`Json` 改打印 JSON，`File=` 把 JSON 写到相对 `Saved` 的路径 |
| `UDreamUICaptureLibrary` | `CaptureAll`（同命令）、`SaveViewportToPng`（场景加屏幕面板，游戏里视口直接画进窗口、没有帧间纹理，因此返回 false 并提示用引擎截图请求）、`SaveCanvasToPng`、`SaveRenderTargetToPng`（保留 alpha）、`GetCaptureDirectory` |
| `r.DreamUI.VerifyPartialPrepare 1` | 每次增量准备都与全量准备对比，差异是一个点名画布的 ensure；默认关闭，开着有代价 |
| `r.DreamUI.VerifyKeptPointers 1` | 每帧保留的对象（控件画布、画布渲染层、管理器画布、动画属性绑定对象）在使用时再查一遍，不一致时 ensure；默认关闭 |
| `DreamGUI.Text.VerifyIncremental 1` | 每次基于保留状态的增量布局都从头再布一次并比较，第一处差异写日志并采用新的结果；默认关闭 |
| `dreamgui.ListPendingWidgets` | 列出已用 `ConstructWidget` 创建但尚未被加进任何地方（停放状态）的控件及等待时长 |
| `DreamGUI.Diag.FindTreeBridges` | 列出当前世界关卡持有的对象（Actor、组件或子对象）指向某棵 DreamGUI 控件树的引用及所属树 |
| `DreamGUI.Text.ShapeCacheFlush` | 清空文字整形缓存，保留计数器 |
| `DreamUI.Binding.Dump` | 列出每个带属性绑定的活 user widget：多少绑定在订阅、多少每帧读、多少常量、多少旧格式，以及每个每帧读的绑定因哪个成员留在轮询上 |
| `DreamUI.Binding.ForcePoll 1` | 之后初始化的 widget，所有按依赖订阅的绑定改回每帧读；值不更新时用它区分“没人宣布变化”和“它从没变”，默认 0 |
| `DreamUI.ExportSymbols` | 重写 `Intermediate/DreamSource/ui.db` 中的符号，供 VS Code 扩展读取 |
| `dreamgui.LayoutTrace 1` / `dreamgui.ScrollBoxTrace 1` / `dreamgui.DumpMaterialDraws 1` | 分别把每次面板排列与提交的矩形、滚动框拖动增量与物理 tick、屏幕空间材质绘制尝试所走分支写进日志 |

`DreamUI.OpenWorkspace` 和 `DreamUI.RebuildAll` 不是控制台命令，而是工具栏与 Tools 菜单上的命令 id；它们各有 tools 变体（`DreamUI.OpenWorkspaceTools`、`DreamUI.RebuildAllTools`）。在 Unreal Insights 中，每个阶段也是以 `DreamUI_` 开头的具名作用域（`DreamUI_LayoutPass`、`DreamUI_UpdateRootCanvases`、`DreamUI_TextLayout`、`DreamUI_RecordScreenSpace`、`DreamUI_WorldSpaceRaycast` 等），细粒度的逐画布/逐控件作用域在单独的 `DreamUIDetail` 通道上，默认关闭，需要时用 `-trace=default,DreamUIDetail` 或 `Trace.Enable DreamUIDetail`。测试宿主在 `Config/DefaultEngine.ini` 的 `[ConsoleVariables]` 里打开两个校验开关，所以整套测试都在它们下面跑；基准测试会在测量会话里关闭它们。

<a id="recording-off-screen"></a>

### 离屏录制

不打开窗口对屏幕截图和录像时，配合 `-RenderOffScreen` 与引擎的影片捕获使用。有两个陷阱：

- **同时传入 `-ForceRes` 和分辨率**（`-ResX=1920 -ResY=1080 -ForceRes`）。否则窗口会采用桌面缩放，视口比要求的小（在缩放桌面上可能是 888 × 500），而为这个更小视口布局的 UI 会被绘制成设计尺寸的两倍大。
- **一次只录一个**。捕获写入同一个共享输出文件夹，同时进行两个录制会互相覆盖帧；等第一个结束，或在第二个开始前把第一个的文件移走。

<a id="switches-for-a-b-runs"></a>

### 适合做 A/B 的开关

这些变量为测量而存在：先测 A，切换，再测 B。默认值就是出厂行为；下表列常用项，完整列表可在源码的 ConsoleVariables 定义处查到。

| 变量 | 默认 | 含义 |
| --- | --- | --- |
| `r.DreamUI.RenderLayers` | 1 | 渲染变换一直在变的控件成为渲染层，画布在 GPU 上移动其下几何体 |
| `r.DreamUI.RenderLayerPromoteFrames` / `DemoteFrames` / `MaxPerCanvas` | 2 / 60 / 8192 | `RenderLayer=Auto` 的控件连续多少帧变化后升级、静止多少帧后降回、每个画布最多建多少层 |
| `r.DreamUI.ParallelLayerRowsMin` / `ParallelVertexRefreshMinCanvases` / `ParallelLayerPlacementMinCanvases` / `ParallelRaycastMinCanvases` / `ParallelRaycastMinVisuals` | 2048 / 32 / 32 / 32 / 2048 | 多线程写渲染层表行、刷新顶点、放置渲染层、并行射线检测的阈值 |
| `r.DreamUI.QuietRenderLayers` / `RefreshMovesInPlace` / `DeferTransformNotifications` | 1 / 1 / 1 | 移动的渲染层下无人需要时不通历；只移动的控件保留绘制调用、只刷新顶点与包围盒；移动在管理器下次 flush 时统一宣布 |
| `r.DreamUI.AsyncVertexTransformMinVertices` / `EditorWorldTickIntervalDuringPlay` | 256 / 0.5 | 至少这么多顶点的几何体在 worker 上变换；播放会话中编辑关卡 UI 的更新间隔（秒） |
| `DreamUI.Animation.Ticker` / `DirectEvaluation` / `LitePlayer` / `ReusePlayers` / `MaxSparePlayers` | 1 / 1 / 1 / 1 / 2 | 动画播放器由 DreamGUI 的 ticker 驱动、直接从通道求值、在边界间自行计时、复用已播完的播放器、每个动画组件保留的空闲播放器 |
| `DreamTween.MaxStepSeconds` | 0 | 一帧最多推进 tween 多少步，0 关闭；避免加载卡顿后入场动画直接跳到结尾 |
| `DreamGUI.Text.SmallTextCoverage` / `SmallTextMaxPixelSize` / `SmallTextOnMove` | -1 / 0 / 0 | 小字是否用 hinted coverage 字形（-1 跟随项目设置）、覆盖项目的小字像素上限、小字移出像素网格时重绘/保留/先画距离场的策略 |
| `DreamGUI.Text.IncrementalLayout` / `IncrementalParse` / `IncrementalMeasure` / `InPlaceDisplayList` | 1 / 1 / 1 / 1 | 文本框和连续变化的长文本只重排编辑附近；增量布局、局部重读、局部整形/测量、原地改写显示列表 |
| `DreamGUI.Text.ShapeCache` / `ShapeCacheKB` | 1 / 4096 | 复用整形过的词；整形缓存预算约 15000 个词，改变会清空缓存 |
| `DreamGUI.Scroll.SnapToDevicePixels` | 0 | 2D 画布滚动视图按整设备像素移动内容，保住小字的像素 |

日志类别、诊断码与常见故障的排查路径在[诊断、日志与排错入口](../troubleshooting/diagnostics.md)；更完整的属性、类与函数签名见[API 参考](../Reference/index.md)。

<a id="known-limits"></a>

## 已知限制

- 这些工具只在 Win64 编辑器中提供；Commandlet 不注册，Shipping 构建省略 Profiler 录制、Runtime Inspector 的命令与快捷键。
- Component Studio 取图依赖渲染 RHI；着色器或字形仍在编译时拒绝快照。Profiler 记录的是 CPU 世界计时，不能单独确定 GPU 成本；一次一个世界，单帧和整个历史都有上限。Runtime Inspector 只读上一次命中，不重做射线检测。
- 设计器“被测试验证，不是被眼睛验证”：自动化覆盖了主要手势，没有人逐个走遍所有角落；遇到粗糙处请报告。
- 编辑器工具的入口和选项以源码注册与官方工具文档为准。
