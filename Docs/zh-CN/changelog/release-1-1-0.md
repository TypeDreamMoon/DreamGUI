---
title: "查阅 v1.1.0 相对 1.0.0 的变化"
description: "按类别梳理 DreamGUI 1.1.0 相对 1.0.0 的新增能力、行为变更、升级影响、修复与验证范围，并指向对应的功能、迁移和参考页面。"
---

DreamGUI **1.1.0 于 2026 年 12 月 27 日发布，面向 Unreal Engine 5.8**，插件描述符里的整数版本从 100 升到 110。1.0.0 是首个公开版本，2.0.0 与 2.1.0 是它之前的开发版。这一页按“新版能做什么、哪里变了、升级要检查什么”组织 1.1.0 相对 1.0.0 的变化；逐条历史与修复记录以[更新日志](index.md)为准，升级操作步骤见[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)。

<a id="release-overview"></a>

## 发行概览

1.1.0 的重点有四块：

- **创作与工具**：视觉状态、Component Studio、`viewmodels` 与 FieldNotify 订阅、设计导入、Profiler 与 Runtime Inspector、DreamMCP 的布局与预览。
- **空间与 XR**：空间交互区与 3D Designer、七种空间布局与标注求解器、Smart World 与面板调度、屏幕空间标记、XR 面板/指针/表面。
- **动效、文字与渲染**：Motion 的弹簧与共享元素、按语言字形包、立即出墨、矩形实例化、27 种混合、遮罩、图层样式、背景效果、HDR 等。
- **升级影响**：源目录改为 `DreamSource/UI/`、`Create Dream Widget` 取代旧节点、FieldNotify 绑定改为订阅、属性补间默认替换、文本默认不接收指针、菜单外点穿透。

<a id="authoring-and-components"></a>

## 编写界面与组件

- **视觉状态**：同一个控件可以组合焦点、装备、品质等相互独立的状态组；状态组可绑定到视图模型，可以中断正在进行的过渡，在设计器里预览结果后写回 `.dui`。数据模型、过渡默认值（0.2 秒、`OutCubic`）与运行时入口见[动画：Tween、Timeline、Motion、视觉状态](../features/animation.md)。
- **Component Studio**：并排运行同一组件的两个实例，为每一侧设置视口尺寸、DPI、语言、输入设备、样本数据与视觉状态，步进动画，并把截图与基线对比。入口和限制见[使用编辑器调试工具](../tools/editor-debugging.md)。
- **视图模型与 FieldNotify**：`viewmodels` 块正式进入语言；完全由 FieldNotify 变量驱动的绑定会订阅读取的字段，包括 C++ 用户控件上的成员。列表条目变化时可以只更新自己那一行，复用的行把事件发给它当前显示的条目。写法见[事件路由、绑定与 ViewModel](../authoring/bindings.md)。
- **语言与样式**：`@tag` 按标签查找控件；`@slot Size` 同时设置期望尺寸的上下限；结构体值用命名字段；样式从左到右叠加；事件路由在 `->` 之外支持 `+=`（多播）与 `=`（单播）。详见[用 .dui 文本编写界面](../authoring/dui.md)与[控件样式与样式表](../authoring/styles.md)。
- **Create Dream Widget**：新节点暴露创建时可设置的属性，包含 `.dui` 的 `props`；把控件添加到视口或玩家屏幕后，可以从控件引脚直接调用部件函数，编译器检查部件仍然存在。取代 `Create Dream Widget Of Class` 的细节见[安装插件与配置项目](../start/install.md)与[升级章节](../upgrade/migration.md)。
- **设计导入**：导入本地 Figma 导出与分层 PSD/PSB，生成可编辑的控件源文件、纹理与蓝图；可以提取可复用的 Figma 样式、映射受支持的图层效果，并在重导入前预览会冲突的本地修改。见[导入 Figma 与 PSD 设计稿](../tools/design-import.md)。
- **起步内容**：四套可切换的 UI 预设、用于平面与倾斜布局的组合模块、完整的起步界面进入插件包，源目录迁移后插件包仍带四套预设库。

<a id="spatial-and-xr"></a>

## 空间 UI 与 XR

- **交互区与 3D Designer**：交互区域可以放在 Actor、插槽、骨骼和网格表面上；3D Designer 在关卡里移动、吸附和预览它们。用法见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。
- **布局与标注**：七种空间布局，加上一个让标签互相避让、分组并在共享画布上画引导线的标注求解器；同一个地点还支持刚性网格拾取、朝向相机的锚点、批量尺寸辅助线与错时展开的环形菜单。`ProjectWorldToAnchoredPosition` 把世界点转换为画布位置。
- **屏幕空间标记**：`UDreamScreenWidgetComponent` 与 `ADreamScreenWidgetActor` 把世界标记投影到所属玩家的屏幕上，分屏时各用各的视口与相机；托管标记按玩家共享投影并支持池化、预算、优先级与聚类。
- **Smart World 与调度**：Smart World 在可交互控件、合批几何与硬件实例之间切换，同时保留标记 ID；WorldLOD 为整个面板按距离、视角和交互状态选择完整、精简或休眠，另有标签聚类与共享世界空间射线索引。
- **XR**：面板可挂到手腕或悬浮/软跟随；表面支持平面、圆柱、静态网格与带平面回退的立体层；控制器 Aim、指尖接触与头部注视接入输入，每只眼睛使用自己的深度与视口。见[XR 面板、指针与交互](../spatial/xr.md)。

<a id="motion-text-input"></a>

## Motion、文字与输入

- **Motion**：可在运行中改变目标的弹簧、按条目标识跟踪的布局过渡、错时入场与投影后的共享元素；可以对偏移、旋转或整套姿态做补间，而不改动控件布局。见[动画：Tween、Timeline、Motion、视觉状态](../features/animation.md)。
- **字形包与排版**：按语言烘焙并加载 `.dgp` 字形包、预热已知字符串、测量一屏文本边界；缺字形警告会给出码点与字体；支持直排竖栏、ruby、实时内联控件与显式字符揭示。见[文本排版、字体与富文本](../features/text.md)与[字形包、字体排查与打包](../features/glyph-packs.md)。
- **输入与控件事件**：可展开区域与环形菜单接受自定义字体；控件在蓝图事件之外暴露原生 C++ 事件；`GetOnInputActivateEvent()` 报告编辑开始与结束，`UUIButton::GetClickEventData()` 给出触发点击的指针；拖动视觉与 tooltip 可以在创建时得到操作对象或来源。
- **导航细节**：动作栏按钮会执行它所显示的动作；`TapNavigation` 可以只调度一步，重复可以跟随游戏时间；把指示器时长设为 0 会让焦点立即跳转；`bIgnoreMouseUntilItMoves` 防止停在原地的鼠标在界面打开时抢走悬停。相关默认值与入口见[输入、焦点导航、拖放与弹层](../features/input.md)。

<a id="rendering-and-effects"></a>

## 渲染与效果

- **批处理与屏幕创建**：矩形实例化会合批兼容的连续绘制，包括相邻的世界空间画布；共享 GPU 时钟驱动旋转、缩放、颜色与脉冲，命中测试跟随姿态。大画布用保守边界收窄射线查询。`OpenScreenBudgeted` 把屏幕加载与建树分到多帧并支持交接前取消；支持的 RHI 上，DreamGUI 按目标格式与采样数把图形管线提交给引擎的 PSO 缓存。
- **HDR 与抗锯齿**：HDR 输出在 PQ 或 scRGB 编码前按纸白在线性光里合成 UI；边缘抗锯齿在屏幕与渲染目标上平滑网格轮廓，包括旋转过的图像，项目与单个 visual 都可以覆盖。
- **遮罩与混合**：裁切遮罩接受形状、纹理与程序图案，可反转、反向播放、动画化子树揭示，或把控件裁到下方兄弟的轮廓；27 种混合模式可选；`UDreamLayerGroup` 用一个不透明度、遮罩与混合模式合成子树，retainer box 的保留纹理也可以参与混合。
- **背景与图层样式**：调整层、贴图驱动的模糊、玻璃与风格化效果；矩形按并集、差集或交集平滑合并，结果轮廓可用于玻璃，也可以按名字动画化风格化参数。图层样式覆盖阴影、发光、描边与叠加，并新增 pointer light、card tilt 与 holographic foil。
- **网格、粒子与渐变**：网格修改器支持十五种扭曲样式、弹簧驱动变形与路径文字，并把字符变换、网格变形与后续效果分成阶段；Niagara 视觉在 DreamGUI 画布上绘制受支持的 CPU 粒子发射器；矩形体与边框支持多停靠点渐变，文本与矩形还支持 `reflected-gradient(…)`。

这些能力的默认值、限制和支持范围见[渲染、混合、遮罩、渐变与效果](../features/rendering.md)与[API 参考](../Reference/index.md)。

<a id="designer-diagnostics-tools"></a>

## 设计器、诊断与工具

- **设计器**：在视口里旋转控件，编辑渐变、遮罩、玻璃、阴影与灯光；通过 provider 或 `DreamGUI_Handle` 元数据注册自定义属性手柄；脚本可以读取和设置设计画布的尺寸。吸管采样颜色，项目调色板与可复用预设可保存；Layer Style 对话框预览修改，支持复制、粘贴，并把一组效果设置写回 `.dui`。
- **组件与详情面板**：**Add Component** 按选中控件的能力过滤组件，控件不能用的组件在选择器里看不到，粘贴和拖放也会被拒绝；Details 面板把图层控件分组，按元数据摆放属性，并在悬停时预览混合模式再提交。
- **Profiler 与 Runtime Inspector**：Profiler 记录一个世界的帧历史、绑定成本、脏属性与批次决策，可在慢帧冻结并导出 JSON；Runtime Inspector 从一次命中追到控件、事件、焦点、捕获与源文件。
- **DreamMCP 与诊断**：DreamMCP 可以检查、编译、布局并预览 `.dui`；`DUI8001`–`DUI8010` 覆盖摆放与可读性，包括跨形状边界和倾斜面板上的标签。`DreamUICompileWidgets` 用于构建清单，`.skill/dui.ps1` 检查单个或一组文件，随插件附带编写助手；`Tools/Get-DreamGUIEnvironment.ps1` 收集问题报告所需的版本与环境信息。
- **平台说明**：文档补充了 Win64 与 Android arm64 的历史记录；兼容头隔离旧引擎分支的差异，随附资产用 UE 5.8 保存。诊断码与日志见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)；工具入口见[使用编辑器调试工具](../tools/editor-debugging.md)与[DreamMCP、脚本与 VS Code 工作流](../tools/mcp-scripting.md)。

<a id="behavior-changes-and-upgrade-impact"></a>

## 行为变更与升级影响

<a id="source-directory-and-artifacts"></a>

### 源目录、符号与生成物

- 默认源目录改为 `DreamSource/UI/`。只有 `DUI/` 的项目仍可使用；两者同时存在时读 `DreamSource/UI/`。Shader 与 Niagara 定义移到 `DreamSource/Shader/` 与 `DreamSource/FX/`，生成的资产路径不变。细节见[管理源目录与旧 DUI 目录](../start/source-directory.md)。
- 源文件没有变化时，`.dui` 支撑的控件蓝图可以加载已保存的层级；编辑器符号与诊断移入 `Intermediate/DreamSource/ui.db`，桥接目录移到 `Intermediate/DreamSource/UI/Bridge/`，旧的 `DUI/.dui-symbols.json`、`DUI/.dui-diagnostics.json` 与 `Saved/DreamGUI/Bridge/` 不再写入或读取。

<a id="bindings-controls-input"></a>

### 绑定、控件与玩家输入

- 重编译后，完全由 FieldNotify 变量驱动的绑定改为订阅变化；C++ setter 必须广播（`DREAM_VM_SET` / `BroadcastFieldValueChanged`）。用 `DreamUI.Binding.Dump` 查看每个绑定如何驱动，用 `DreamUI.Binding.ForcePoll 1` 恢复轮询做对照。
- **Create Dream Widget** 取代蓝图菜单里的 **Create Dream Widget Of Class**；已有图仍可编译，Python 脚本把 `create_dream_widget_of_class` 换成 `add_widget_of_class_to_viewport` 一类调用或自行从 C++ 暴露。调色板分类名改读 `DreamUIPaletteCategory`，注册键不变；**Add Component** 拒绝控件不能使用的组件，项目规则用 `FDreamUIComponentSupport` 注册。
- 多选列表、平铺与树：普通点击单行、Ctrl/Cmd 切换、Shift 连选；手指拖动默认滚动列表（`FingerDrag = PickUpRow` 才拖行）。菜单与下拉外点会穿透到下方控件，`bMenusConsumeOutsideClick` 可重新吞掉；从世界面板打开的弹出层留在面板上。
- 每个本地玩家的屏幕使用其在分屏视口中的部分；新建文本默认不作为指针目标（`bRaycastTarget = true` 才接收）；方向键步进聚焦的旋转框；富文本链接参与键盘与手柄导航；动作触发器的动作绑定立即生效；触摸滑块轨道要拖动一段才改值；禁用控件上的按压会到达父级；触摸跳过 tooltip，鼠标悬停可显示禁用控件的 tooltip；环形菜单的扇区模板现在会在扇区内容上居中。

<a id="tween-gradients-and-text"></a>

### Tween、渐变与文字

- 属性补间默认替换同一属性上更早的补间；需要共存时调用 `SetReplacesEarlierTweens(false)`，`UDreamTweenerSequence` 保留自己的时序；card tilt 与作者设置的变换组合；`.dui` timeline 可以给 `RenderOpacity` 打关键帧。
- 矩形渐变色标改用 `BodyGradient` / `BorderGradient`，旧的两色 setter 标为弃用但仍工作；径向渐变的椭圆随 `Angle` 旋转；渐变检查器同时显示类型、色标与预设。
- `.dui` 绑定现在可以比较与拼接字符串。文字首绘见下一节的 Immediate Glyph Preview。

<a id="performance-and-editor-workflow"></a>

### 性能与编辑器工作流

- 大屏在注册、选择、布局请求与待处理启动上使用索引；已加载的设置资产会复用；编辑器的命中索引读取单个 visual 槽位并保持命中顺序。
- 虚拟列表在可见窗口不动时保留有效绑定；固定尺寸复用视图大幅跳转时跳过从未可见的中间项（`DreamGUI.Scroll.SkipUnseenLines 0` 保留逐行回调，循环视图仍逐行访问）。数字变化可以复用单行布局与光标位置，但整形器仍处理整串；advance、offset、字体覆盖或图集状态变化会触发重新布局。
- 矩形色调更新与形状更新分离；同一世界内的形状记录共享上传，未裁剪的画布共享空纹理，稳定的世界根移动时保留绘制调用。Android 有独立的 `AndroidAsyncGlyphSyncBudgetPerFrame` 控制完整轮廓场同步预算（默认 0）。
- Content Browser 的 Add 菜单顶层出现 DreamGUI Widget；设计器按用途给 palette 分组、布局设置排在外观设置前、Tab 切换手柄集；`DUI4005` 给出正确的对齐名。小控件可以把根尺寸用作设计画布；自动编译错误在 Compiler Results 面板打开；选择可以穿过未激活的全屏效果；对采样隔离组的后处理覆盖与绕过 `MF_DreamUI_Shade` 的材质覆盖会给出警告。

<a id="fixed-and-packaging"></a>

## 修复与打包

**文字、渲染与打包**：可见文本第一遍立即出墨（`Immediate Glyph Preview` 默认开），后台再精修同一图集格；`AsyncGlyphSyncBudgetMs` 限制突发新字形时的同步轮廓工作。阴影位于整段文字下方；字体诊断报告可能造成字形接缝的重叠轮廓。请求的渲染目标从最后一个图元消失后会清除，手动目标保留上一张图像直到再次请求；Component Studio 能在同一个编辑器帧里重绘连续状态变化与手动步进。打包后的游戏经 GC 保留默认精灵资产，缺少图集页或材质回退时可以恢复；插件包在源目录迁移后仍带四套 UI 预设库；Profiler 的头文件依赖补齐，游戏目标不再受 include 顺序影响。

**生命周期、输入与布局**：屏幕标记在绑定运行前把兼容的目标交给视图模型；分屏控件与弹窗正确解析所属玩家。改变尺寸的控件保留尺寸；滚动框在布局或视口变化后重算范围，并按交叉轴测量换行子项；可展开区域报告动画中的高度。`NativeOnDisable` 关闭 tick 会移除待处理访问；改父级会释放按住的按压；销毁期间移到活父级的控件可以在那里注册并工作。编辑菜单响应指针输入；按钮显示焦点框；在 drop target 上滚动不再丢下行；重新打开正在淡出的菜单会干净地重播出现动画。抽象控件类创建失败并给出诊断；在专用服务器世界注册 UI 只警告一次。

**设计器、编译器与工具**：Slate 节流时设计器拖动和 3D 变换 Gizmo 仍响应；撤销恢复几何，Zoom to Fit 框选，palette 拖放落在指针下。控件蓝图在缩略图中显示界面；剪贴板命令作用于设计器选择；Details 显示已写的事件与缺失属性；已保存的线框缩略图仍要等下次修改并保存才更新。`.dui` 绑定可以比较和拼接字符串；库错误指出被导入的文件；无根库通过校验；缺少组件包不再留下占位；写回尊重单行块；构建器错误不再多发一条 `DUI6002`；源码修改后预览刷新；`DUI8005` 识别由形状拼成的小图标；`CornerRadius` 的顺序与文档一致。测试运行与 commandlet 保留编辑器的实时诊断；删除或改名源文件会清掉过时条目；生成的工作区推荐当前扩展；编辑器即使 CIM 不可用也能被测试工具检测到。

<a id="test-counts-and-benchmarks"></a>

## 测试数量与性能数据

1.1.0 的 `Tools/Tests/presets.json` 把 `Quick` 的最低测试数量设为 **2986**、`All` 设为 **3303**；低于下限时运行器无法判定结果。测试入口与 12 个 preset 见[运行自动化测试与提交前检查](../tools/automation-tests.md)。

发行说明引用 Gallery 基准测试比较了 1.1.0 开发期间的两个快照（Windows、UE 5.8.4 Development、D3D12、1920 × 1080、Core Ultra 7 270K Plus 与 RTX 4070 Ti SUPER，六轮配对测试的中位数）：

| 场景 | 较早快照 | 较新快照 | 用时减少 |
| --- | ---: | ---: | ---: |
| 创建 10,000 个按钮的控件树 | 487.630 ms | 210.341 ms | 56.9% |
| 首次通过验证的绘制提交（含创建） | 580.952 ms | 281.144 ms | 51.6% |
| 每帧更新 1,000 个五位数标签的 P50 帧时间 | 11.207 ms | 8.759 ms | 21.8% |
| 十万条数据复用 32 行并重新绑定 | 2.107 ms | 1.540 ms | 26.9% |

这些数字来自发行说明对 Gallery 基准的引用，不是本页重新测量的结果；同一次基准也记录了万按钮静置测试 P99 帧时间从 2.397 ms 升至 2.529 ms，说明并非每个指标都变好。另一项原生列表测试中，跳到索引 15,017 时行赋值次数从 15,012 次降到 12 次。

<a id="validation-scope"></a>

## 验证范围

1.1.0 的发布与验证目标是 **UE 5.8 上的 Win64**；随附资产用 UE 5.8 保存，旧引擎版本的编译记录不能证明这些资产能在其中加载。Win64 编译 Editor、Development 与 Shipping，并用打包的 Development 文本冒烟对比未烘焙内容的同一构建；Mac、Linux、iOS 从未编译或运行；Android arm64 与 Quest 3 只做过 Development 冒烟（Shipping 与完整自动化未验证）；主机不在任何模块的允许列表；专用服务器从未构建 UI 管理器。平台口径见[打包、平台与已知限制](../troubleshooting/platforms.md)。

相关页面：[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)、[卸载、清理与残留](../upgrade/uninstall.md)、[更新日志](index.md)、[API 参考](../Reference/index.md)、[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)、[XR 面板、指针与交互](../spatial/xr.md)。
