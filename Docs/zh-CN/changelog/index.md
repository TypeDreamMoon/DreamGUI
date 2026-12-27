---
title: 更新日志
description: DreamGUI 1.1.0 的新功能、性能工作、行为变更和修复，其后是更早的版本以及最初的开发构建。
---

[1.1.0 发布说明](1.1.0.md) · [从 1.0.0 升级](../guides/upgrading.md) · [迁移旧资源](../guides/migration.md)

DreamGUI 1.0.0 是首个公开版本。更早的 2.0.0 和 2.1.0 开发构建早于它。本次发布中插件描述符中的整数版本号从 100 变为 110。

<a id="unreleased"></a>

## 未发布

自 1.1.0 以来没有记录任何变更。

<a id="110"></a>

## 1.1.0

2026 年 12 月 27 日发布，适用于 Unreal Engine 5.8。[开发日志](https://github.com/TypeDreamMoon/DreamGUI/blob/696d8de685d35fe5afd204e361bcea7af3fddcee/CHANGELOG.md#unreleased) 保留了最初的工程笔记和 issue 链接。

<a id="new"></a>

### 新增

<a id="building-screens-and-components"></a>

#### 构建界面与组件

- [视觉状态](../language/visual-states.md) 让控件可以组合相互独立的组，例如焦点、装备和画质。将一个组绑定到视图模型，中断过渡，并在写回 `.dui` 之前在 Designer 中预览结果。
- [Component Studio](../tools/component-studio.md) 并排运行同一组件的两个实例。为每个实例指定视口、语言、输入设备和示例数据，单步推进动画，并将捕获结果与基线进行对比。
- 在 `viewmodels` 块中声明[视图模型](../language/viewmodels.md)。FieldNotify 绑定会订阅它们所读取的字段，包括 C++ 用户控件上的成员。发生变更的列表项可以更新自己所在的行，而复用的行会将事件路由到其当前项。
- 使用 `@tag` 查找控件，使用 `@slot Size` 设置两个期望尺寸限制，并使用命名字段表示结构体值。[样式](../language/styles-and-resources.md) 从左到右组合。事件路由除了 `->` 之外，还接受用于多播委托的 `+=` 和用于单播委托的 `=`。
- **Create Dream Widget** 公开生成属性，包括 `.dui` 属性。将控件添加到视口或玩家的屏幕，然后直接从控件引脚调用部件的函数。编译时会检查该部件是否仍然存在。
- [导入 Figma 选区以及分层 PSD 或 PSB 文件](../tools/design-import.md) 为可编辑的控件源、纹理和蓝图。提取可复用的 Figma 样式，映射受支持的图层效果，并预览在重新导入时会产生冲突的本地编辑。
- 可以从四种可互换的[预设](../language/presets.md)、用于平面和倾斜布局的[构建模块](../language/building-blocks.md)或完整的[入门界面](../language/starter-screens.md)开始。[故障排查指南](../guides/pitfalls.md) 将常见症状与修复方法关联起来。

<a id="spatial-ui-and-xr"></a>

#### 空间 UI 与 XR

- 在 Actor、插槽、骨骼和网格表面上放置[交互区域](../guides/spatial-interaction.md)。使用 [3D Designer](../tools/spatial-designer.md) 在关卡中移动、吸附和预览它们。七种布局和一个标注求解器可在对象周围放置标签。
- [对象检查](../concepts/world-space.md)支持刚性网格拾取、面向摄像机的锚点、批量尺寸参考线和错开的环形菜单。`ProjectWorldToAnchoredPosition` 将世界坐标点转换为画布位置。
- `UDreamScreenWidgetComponent` 和 `ADreamScreenWidgetActor` 将一个[世界标记](../concepts/screen-space-markers.md)投影到其所属玩家的屏幕上，包括分屏视图。
- [智能世界](../guides/smart-world.md)可在交互式控件、批量几何体和硬件实例之间切换时保持标记的身份不变。[面板调度](../guides/world-performance.md)新增基于距离的细节、池化、标签聚类和共享世界射线索引。
- 将[XR 面板](../guides/xr-panels.md)附加到手腕上，或让它们悬浮。可使用平面、圆柱体、静态网格体，或带平面回退的立体层。[瞄准、指尖和注视输入](../guides/xr-input.md)通过本地玩家进行路由。每只眼睛使用自己的深度和视图矩形。

<a id="motion-typography-and-input"></a>

#### 动效、排版与输入

- [动效](../concepts/motion.md)新增可重定向的弹簧、以项为键的布局过渡、交错入场和投影共享元素。可在保留控件布局的同时，对偏移、旋转或完整姿态进行补间。
- 按语言烘焙并加载[字形包](../guides/text-production.md)，预热已知字符串并测量文本边界。缺字警告会指出码点和字体。文本支持竖排直列、注音、实时内联控件和显式字符显现。
- 可展开区域和环形菜单接受自定义字体。控件在蓝图事件之外还公开原生 C++ 事件。
- `GetOnInputActivateEvent()` 报告编辑何时开始或结束。`UUIButton::GetClickEventData()` 在点击期间公开触发它的指针。拖拽视觉和工具提示可以在创建时接收它们的操作或来源。
- 操作栏按钮调用所显示的操作。`TapNavigation` 安排单步，重复可跟随游戏时间，把指示器时长设为零会立即跳转焦点。`bIgnoreMouseUntilItMoves` 防止静止的鼠标在打开时夺取悬停。

<a id="rendering-and-effects"></a>

#### 渲染与特效

- [矩形实例化](../concepts/rendering.md) 批处理兼容的连续片段，包括相邻的世界画布。共享的 GPU 时钟可以驱动旋转、缩放、颜色和脉冲，而命中测试跟随该姿态。大型画布用保守边界收窄射线查询。
- `OpenScreenBudgeted` 跨帧加载并构建界面，并支持在移交之前取消。在受支持的 RHI 上，DreamGUI 针对每种目标格式和采样数把其图形管线提交到引擎的 PSO 缓存。
- HDR 输出在 PQ 或 scRGB 编码之前以纸白水平在线性光中合成 UI。边缘抗锯齿可平滑屏幕和渲染目标上的网格轮廓，包括旋转后的图像。项目和各视觉对象可以覆盖此设置。
- [裁剪蒙版](../concepts/clip-masks.md) 接受形状、纹理和程序化图案。可以反转蒙版、反向其进程、为[子树显现](../concepts/mask-transitions.md) 制作动画，或将控件裁剪到其下方的同级控件。
- 可在 27 种[混合模式](../concepts/blend-modes-and-groups.md) 中选择。使用 `UDreamLayerGroup` 以单一不透明度、蒙版和混合模式合成子树，或混合 retainer box 的保留纹理。
- 应用[调整图层、映射驱动的模糊、玻璃和风格化效果](../concepts/backdrop-effects.md)。通过并集、相减或相交平滑地合并矩形，将得到的轮廓用于玻璃，并按名称对各个风格化参数制作动画。
- 使用[图层样式](../concepts/layer-styles.md) 实现阴影、发光、描边和叠加。添加指针光照、卡片倾斜和全息箔。光照设置共享一套通用 API，并且可以在不移除其设置的情况下关闭效果。
- [网格修改器](../concepts/warp-and-text-on-path.md) 支持十五种扭曲样式、弹簧驱动的变形和路径文字。修改器阶段将字符更改、网格变形和后续效果分开。
- [Niagara 视觉效果](../concepts/niagara.md) 可在 DreamGUI 画布上绘制受支持的 CPU 粒子发射器。直接网格可以使用单独的绘制调用绘制多个分段，并使用画布着色、裁剪和混合状态。
- 矩形主体和边框支持[多色标渐变](../concepts/gradients.md)。文本和矩形还接受`reflected-gradient(…)`，它会围绕中心线镜像渐变。

<a id="designer-and-diagnostics"></a>

#### 设计器与诊断

- 在视口中旋转控件，并编辑渐变、蒙版、玻璃、阴影和光照。通过提供器或`DreamGUI_Handle`元数据添加自定义[属性手柄](../guides/property-meta.md)。脚本可以读取和设置设计画布大小。
- 使用吸管对渲染出的颜色进行取样，保留项目调色板并保存可复用的预设。图层样式对话框可预览编辑，并支持复制、粘贴以及将效果设置列表写回`.dui`。
- **Add Component** 会根据所选控件的能力筛选组件。细节面板将图层控件分组，使用元数据来放置属性，并在悬停时预览混合模式，然后再确认选择。
- [Profiler](../tools/profiler.md) 记录世界的帧历史、绑定开销、脏属性和批处理决策。可在慢帧上冻结并导出 JSON。[Runtime Inspector](../tools/runtime-inspector.md) 将命中、捕获、焦点和事件处理追溯回控件及其来源。
- [DreamMCP](../tools/dreammcp.md) 检查、编译、布局并预览 `.dui` 屏幕。诊断 `DUI8001`–`DUI8010` 涵盖放置与可读性，包括跨形状边界的标签以及倾斜面板。[速查表](../cheatsheet.md) 与机器可读诊断共用编译器的代码列表。
- 使用 `DreamUICompileWidgets` 生成构建清单，使用 `.skill/dui.ps1` 执行单项检查，并使用随附的[编写指南](../tools/ai-agents.md) 获得编辑器辅助。`Tools/Get-DreamGUIEnvironment.ps1` 收集版本和环境详细信息，用于错误报告。
- [平台说明](../guides/platforms.md) 涵盖 Win64 和 Android arm64，包括较早的手机和 Quest 3 运行情况。兼容性头文件隔离了较旧引擎分支的差异。随附资产以 UE 5.8 保存。

<a id="changed"></a>

### 变更

<a id="source-files-bindings-and-upgrades"></a>

#### 源文件、绑定和升级

- 默认的[源目录](../getting-started/project-layout.md)是`DreamSource/UI/`。只有`DUI/`的项目仍可使用它。如果两者都存在，DreamGUI 读取`DreamSource/UI/`。着色器和 Niagara 定义移至`DreamSource/Shader/`和`DreamSource/FX/`。生成的资产路径保持不变。
- 当源未更改时，`.dui` 蓝图可以加载其保存的层级。[编辑器符号和诊断](../tools/vscode.md)现在位于`Intermediate/DreamSource/ui.db`。桥接器使用`Intermediate/DreamSource/UI/Bridge/`。
- 重新编译后，完全基于 FieldNotify 的绑定在收到通知时更新。C++ 设置器必须广播更改。使用`DreamUI.Binding.Dump`检查绑定，或使用`DreamUI.Binding.ForcePoll 1`比较轮询。
- **Create Dream Widget** 在蓝图菜单中取代 **Create Dream Widget Of Class**。现有图表仍可编译。Python 脚本应替换对`create_dream_widget_of_class`的调用。
- 属性补间会替换同一属性上先前的补间。当它们必须共存时，调用`SetReplacesEarlierTweens(false)`。序列保留各自的时序。卡片倾斜会与已设置的变换合成，且`.dui`时间线可以为`RenderOpacity`设置关键帧。
- 使用`BodyGradient`和`BorderGradient`编辑矩形色标。旧版双色设置器已弃用。径向椭圆遵循其角度，渐变检查器会在色标和预设旁显示类型。

<a id="controls-and-player-input"></a>

#### 控件与玩家输入

- 多选列表、图块和树中，普通单击选择一行，Ctrl 或 Cmd 切换选中状态，Shift 选择范围。默认情况下手指拖动用于滚动。选择 `FingerDrag = PickUpRow` 则可改为拖动项目。
- 在菜单或下拉框外按下会将其关闭，并把这次按下传递给下方的目标。启用 `bMenusConsumeOutsideClick` 可将其消耗。从世界面板打开的弹出内容会留在该面板上。
- 每个本地玩家的屏幕使用其在拆分视口中的对应部分。新建的文本默认会透传指针命中。对于自行处理按下的 `.dui` 标签，请设置 `bRaycastTarget = true`。
- 方向键可按步长调整获得焦点的数值调节框。富文本链接可参与键盘和手柄导航。实时动作触发器会立即重新绑定。在布局前发出的焦点请求可在下一帧完成。
- 触摸滑块轨道会等待拖动距离后再改变其值。鼠标悬停可显示已禁用控件的工具提示，触摸会跳过工具提示，而对已禁用子项的按下可传递给其父项。
- 自定义环形菜单的楔形项现在会将其模板内容居中到对应扇片上。请检查此前将内容放在整环方形区域内的模板。

<a id="performance-and-editor-workflow"></a>

#### 性能与编辑器工作流

- 大型界面会为注册、选择、布局请求和待处理的启动建立索引。已加载的设置资源会被复用。构建编辑器命中索引时会读取各个视觉槽位，同时保留命中顺序。
- 虚拟列表在可见窗口保持不变时保留有效的绑定。在固定尺寸的循环利用视图中长距离跳转会跳过未看到的中间项。使用 `DreamGUI.Scroll.SkipUnseenLines 0` 可保留逐行回调。循环视图仍会访问每一行。
- (../concepts/text.md#incremental-layout) 可以复用单行的布局与插入符位置。整形器仍会处理整个字符串。字宽、偏移、字体覆盖范围或图集状态的变化会触发重新布局。
- 矩形着色更新与形状更新相互独立。形状记录在一个世界内共享上传，未裁剪的画布共享一张空纹理，稳定的世界根在移动时仍可保留绘制调用。
- Android 为完整轮廓字段设有单独的 `AndroidAsyncGlyphSyncBudgetPerFrame`。默认值为零时会把该工作交给字体工作线程，而可见文本仍可立即获得墨迹。
- 内容浏览器在其 Add 菜单靠前的位置提供 DreamGUI Widget。设计器按用途对选项板分组，将布局设置放在外观之前，并用 Tab 切换控制柄集合。`DUI4005` 会为文本和槽位建议正确的对齐名称。
- 小型组件可以使用其根尺寸作为设计画布。自动编译错误会在设计器的 Compiler Results 面板中打开。选择可以穿透处于非活动状态的全屏效果。
- 警告会标记采样隔离组的后处理效果，以及绕过 `MF_DreamUI_Shade` 的材质覆盖，这些情况可能丢失 DreamGUI 的遮罩、裁剪和淡化。

<a id="fixed"></a>

### 修复

<a id="text-rendering-and-packaging"></a>

#### 文本、渲染与打包

- 可见文本会立即绘制其第一遍，包括已由测量排队的字形。后台工作会细化相同的图集单元。`Immediate Glyph Preview` 默认为开启。`AsyncGlyphSyncBudgetMs` 限制新字形突发期间的同步轮廓工作。
- 阴影位于整段文本的下方。字体诊断会报告可能造成字形接缝的重叠轮廓。
- 被请求的渲染目标在其最后一个图元消失后清除。手动目标会保留其之前的图像，直到被请求。Component Studio 可以在一个编辑器帧内重绘连续的状态变化和手动步骤。
- 在 DX12 上，FSR Slate 重绘会遵循显式的 UI 捕获设置。渐变绘制在渲染图录制期间保留绘制纹理，并获取替换项。调整窗口大小时，绘制保持在当前目标内。
- 需要场景颜色的层即使在降低的 UI 缩放下也会使用合适的目标。修复涵盖半透明 Multiply、叠加 Substrate 材质、平铺纹理行、偏离中心的变换裁剪以及纹理遮罩下的后处理。
- 打包后的游戏在垃圾回收期间保留默认精灵资源，并恢复缺失的图集页或回退材质。在源目录移动后，插件包包含全部四个 UI 预设库。Profiler 头文件包含其弱指针和计时器依赖，因此游戏目标可以独立于包含顺序进行编译。
- Niagara 精灵帧混合和效果示例布局已修正。UI 粒子激活时不再在世界中闪烁。指针光源也会在 Designer 预览中显示。

<a id="lifecycle-input-and-layout"></a>

#### 生命周期、输入与布局

- 屏幕标记在绑定运行之前向视图模型提供兼容的目标。分屏控件和弹窗能正确解析所属玩家，包括没有游戏视口的测试。
- 调整尺寸后的控件会保持其尺寸。滚动框在布局或视口变化后会重新计算范围，并沿交叉轴测量换行的子项。可展开区域会报告其动画高度。按键测试会显式选择菜单输入。
- 从 `NativeOnDisable` 禁用 tick 会移除待处理的访问。重新设置父级会释放仍被按住的按压。在销毁期间移到存活父级的控件可以在那里注册并正常工作。
- 编辑菜单响应指针输入，按钮上会出现焦点环，在放置目标上滚动不再丢下一行。重新打开正在淡出的菜单会干净地重新开始其出现。
- 抽象控件类创建失败并给出诊断。在专用服务器世界中注册 UI 只发出一条警告。
- [回调与生命周期修复](https://github.com/TypeDreamMoon/DreamGUI/pull/16) 保护列表刷新、标签页、对话框、焦点、拖动状态、动画归属、绑定、编辑器撤销和分屏渲染。组件绑定只跟踪它们引用的控件。

<a id="designer-compiler-and-tooling"></a>

#### 设计器、编译器与工具

- 设计器拖动和 3D 变换控制柄在 Slate 节流期间仍能响应。撤销会恢复几何体，Zoom to Fit 会把选定内容框入视野，面板拖放会落在指针下方。
- 控件蓝图在缩略图中显示其 UI。剪贴板命令作用于设计器的选择。细节面板公开已编写的事件和之前缺失的属性，包括高级行。序列播放器的细节面板可以安全打开。
- `.dui` 绑定可以比较和拼接字符串。库错误会指出导入的文件，无根库能通过验证，缺失的组件包不会留下占位符。回写会遵循单行块，构建器错误也不再产生多余的 `DUI6002`。
- 编辑源后预览会刷新。起始屏幕卡片朝向内侧，`DUI8005` 能识别由形状拼成的小图标，文档遵循 `CornerRadius` 的右下、右上、左上、左下顺序。
- 测试运行和 commandlet 会保留编辑器实时诊断信息。删除或重命名源会清除过时条目。生成的工作区会推荐当前扩展。测试工具即使在 CIM 不可用时也能检测到已打开的编辑器。

<a id="100"></a>

## 1.0.0

包含 2.1.0 开发版的全部内容，外加 `.dui` 语言长成了能用来写界面的样子：只用 `.dui` 写的组件、`use … as`、`if`、`for`、`rows`、更短的布局写法；覆盖这一切的参考；以及最早两个展示界面发现的问题的修复。2.1.0 上的项目打开后不需要任何改动（见[升级](../guides/upgrading.md)里的“从 2.1 到 1.0.0”），只有仍靠重定向才能加载的资产例外：插件不再带任何重定向。

<a id="removed"></a>

### 移除

- **CoreRedirects。** `Config/DefaultDreamGUI.ini` 和它的 763 条重定向——来自 LGUI 和 LexUI 的、来自 prefab 词汇的、来自控件和事件改名的、来自模块拆分的——都没了，引擎不再对挂载这个插件的项目应用其中任何一条。插件自己的资产和测试夹具都写着现在的类型名。按旧名字保存的资产，要把 2.1.0 的那一段借进项目的 `Config/DefaultEngine.ini`，重存一次（见[升级](../guides/upgrading.md#from-21-to-100)）。守着这个重定向文件的四个 `DreamGUI.Packaging` 测试随它一起去掉了，`DreamGUI.Packaging.ThePluginShipsNoCoreRedirects` 则保证 `[CoreRedirects]` 段不会悄悄回来。
- **模块拆分之前保存的旧资产夹具。** 它们只靠重定向才能加载；测试宿主的 `DreamGUIFixtures` 现在由 1.0.0 保存，是之后的版本都要能继续加载的基线。
- **`Tools/ModuleSplit/generate_split_redirects.py`**，它负责把一次拆分的重定向追加进那个文件。现在它叫 `moved_types.py`：列出一次拆分挪走的类型，加 `--redirects` 时打印一段给项目自己的配置用的重定向，不往插件的配置里写任何东西。`retarget_script_paths.py` 从它拿类型名。

<a id="new-1"></a>

### 新增

- **`rows`：`.dui` 中的一张实例表。** `rows Row : ListRow (Label, Description) { "City Ruins", "…" … }` 只写一次类型、样式和属性名，然后每个实例一行——同一个组件出现 N 次、只差几个值，设置页或菜单项列表就是这样构成的。表被读成它的每一行所代表的普通未命名子节点，所以下游什么都没变。每一行按它的第一个值命名（`Page_0__Row_City_Ruins`），因此插入行或调整行的顺序不会动到其他行的 id 和本地化键。一行可以以一个块结尾，写这一行在列之外还需要的东西。设计器会把一列的值写回它的单元格，而一行写不出来的东西会被拒绝并说明原因（[DUI7004](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui7xxx#dui7004)）。新增诊断码 [DUI2020](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui2xxx#dui2020) MalformedRows 和 [DUI3023](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui3xxx#dui3023) DuplicateRowKey（警告）。见 [`rows`](../language/rows.md)。
- **在 `.dui` 里用短名字引用组件。** `@Row Row1 { }` 是一个节点，它的类型由某个 `resources` 块里的 `Asset` 条目 `Row` 指定——本文件的，或者 `use` 带进来的——这样一族组件只在给它们定样式的库里命名一次，每个界面写 `@Row`，而不必每一行都写资产路径。条目缺失、不是 `Asset`、或者指向的不是用户控件，都会如实报出。
- **`use … as` 在 `.dui` 里。** `use "Components/Row.dui" as Row` 指名一个组件文件编译成的类——它的 `class` 行写的那个，或者把它当 Source File 的那个蓝图——`use /Game/UI/WBP_Row as Row` 则指名一个没有 `.dui` 的类；之后 `Row Row1 { }` 就是一个实例。对库写 `use "Lib.dui" as nier`，会把它的样式、资源和组件名放到 `nier.` 下面（`: nier.Label`、`@nier.Ink`、`nier.Row`），这样两个库可以并排使用；库里的 `use … as` 行会随库一起带过来。`@Row` 照样可用。见 [`use`](../language/use.md)。
- **只用 `.dui` 写的组件。** 一个文件声明它的类向宿主提供什么：`props { Text Label }` （蓝图变量，可带默认值，宿主可以设置它，也可以绑定它——`Label <- GetName()`——尽管它们没有 setter；C++ 父类上的同名属性会被直接使用）、`events { Picked(Number Index) }`（事件分发器，用 `OnClick -> emit Picked(Index)` 引发，宿主像路由任何事件一样路由它），以及带布局和样式、可以标为 `default` 的 slot——嵌套进来的内容会进入它，取代对 `GetDefaultSlotName` 的重写。宿主在实例里用 `slot Detail { … }` 填充一个命名 slot。见[组件](../language/components.md)。
- **`.dui` 里更短的布局写法。** 布局容器是一种节点类型（`VerticalBox Column { Spacing = 29 }`），没人引用的节点不需要 id（`HorizontalBox { … }`），slot 行可以归进 `@slot { … }`，`@fill` / `@fill 2` 代表最常写的那两种，样式可以携带 `+ Component` 块和 slot 行，于是一类列只需要一个名字。
- **`if` 和 `for` 在 `.dui` 里。** `if Cond { } else if … { } else { }` 每次只显示一个分支的控件（每个控件都绑定一个代表它所在分支的 `Shown`；隐藏的分支保留自己的状态），`Shown <- Expr` 是每个控件都有的、用是或否表示的可见性（`UDreamWidget::Shown`），`for Item in Items { … }` 在任何面板里为每一项复制一份模板，而 `each` 继续负责填充虚拟化的列表视图。见[控制流](../language/control-flow.md)。
- **语言参考。** `Docs/DuiLanguage.md`——在本站就是 [`.dui` 一节](../language/overview.md)—— 描述了 `.dui` 的全部内容：文件结构、类型、值、样式、`use`、组件、绑定、控制语句、时间轴，并附有每一个诊断码的表（[诊断码](../diagnostics/index.md)）。编辑器的符号导出（`DUI/.dui-symbols.json`）列出关键字、容器类型及其属性，供编辑器做补全。
- **设计器能写回新语法。** 一次编辑会落到持有那个值的行上，不管节点的类型是怎么写的；有 `@slot { … }` 块时写进块里；没有 id 的节点按为它生成的 id 定位。在设计器里新建的节点，用文件为它的类起的别名来写，或者写成它的容器类型；拖进组件命名 slot 的内容，写进那个 slot 的填充里。没有哪一行写着的东西，会说明而不是硬写：由 `if` 决定的可见性、承接不了这次改动的简写是 [DUI7004](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui7xxx#dui7004)，来自样式组件的值是 [DUI7005](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui7xxx#dui7005)。见[写回](../language/write-back.md)。
- **渲染变换补间。** `UDreamWidget::RenderTranslationTo`、`RenderOffsetTo`（在画布平面上，保留深度）、 `RenderScaleTo` 和 `RenderAngleTo` 移动、缩放、旋转的是画出来的东西，从不动布局：它们是给由面板摆放的控件用的补间，这类控件的锚定位置和尺寸会在面板下一次排布时被写回。
- **控件可以拒绝焦点环。** `UUISelectable::bUseFocusRing`（默认开启；运行时用 `SetUseFocusRing`）为那些自身外观已经能标示焦点的控件关掉项目的焦点环。焦点移到这样的控件上时，焦点环会被收起，而不是留在焦点离开的那个控件上；一个界面上所有控件都拒绝它时，焦点环根本不会被创建。`NavigationSelectionClass` 没有设置时，现在表示处处都没有焦点环，并且不会在每次焦点变化时报一条警告。
- **限制一帧推进补间的幅度。** `DreamTween.MaxStepSeconds`（控制台变量；0 即关闭，也是默认值）：比它更长的一帧——界面在加载资产、新文字的第一次绘制——只把世界驱动的补间推进这个上限，于是在这种卡顿之前刚开始的入场动画会从停下的地方接着播，而不是直接跳到结尾。手动推进从不受限制。

<a id="fixed-1"></a>

### 修复

- **焦点环贴合它所标示的控件。** 插件的焦点环把边框画在一个子节点上，这个子节点以固定的 100x100 制作在焦点环根节点的中心，所以无论是整行宽的列表行还是一个小图标，边框都是 100x100，只有看不见的根节点跟随了控件的尺寸。没有自己的 Blueprint 处理函数的焦点环类，现在会把每个覆盖其根节点的子节点（中心锚定、不小于根节点）改为随根节点拉伸，保留制作时的边距；更小的或者锚在角上的子节点保持自己的尺寸。
- **刚出现的焦点环不再停在透明状态。** 移动焦点环会杀掉它正在运行的补间，其中包括刚刚显示的焦点环的淡入，于是四分之一秒内的第二次按键——或者同一次焦点先以选中、再以导航进入的形式到达——会让焦点环停在淡入已经到达的透明度上。现在移动会先把淡入完成。
- **代码移动焦点后会离开原来的控件。** `SetFocus` 会随焦点一起移动导航光标，但被离开的控件直到下一次导航步进才听到“退出”，于是它在拿到焦点的控件旁边继续把自己画成 Focused——对 `GetCurrentSelectionState` 也回答 Focused——无论是界面打开子列表或对话框，还是它被隐藏再显示。现在一次取消选中就结束导航对它的持有。
- **在经由材质绘制的图片之后，内置着色器画的东西重新由内置着色器绘制。** 在屏幕画布或渲染目标画布上，经由材质的绘制绑定了材质的管线，却让这一遍的内置管线缓存仍然以为内置管线还绑定着，于是接下来的文字或块用材质的着色器去画：材质绘制的图片之后的文字变成空白或方块，RHI 还会因为给一个没有绑定的顶点着色器设置参数而触发 ensure。世界空间画布本来就会重新设置内置管线，现在屏幕画布也会。
- **画布参数里只用到渲染器标志的笔刷材质，会被告知渲染器。** 画布只向材质询问它的贴图参数，所以 `DreamUI_IsRenderByDreamUIRenderer` 这个标量参数从来不算数：一个按它做预乘的程序化材质被原样绘制、标志停在默认值，于是又被 DreamGUI 的渲染器预乘了第二次。
- **交给图片的材质实例会显示它的拥有者在它上面设置的参数。** 画布通过自己的一个代理来绘制材质，这个代理缓存了材质的 uniform 表达式，而且只在 DreamGUI 自己的参数变化时才重建缓存：在首次绘制之后对实例调用 `SetScalarParameterValue`，结果永远到不了屏幕上，于是动画材质一动不动。现在只要实例自己的渲染代理重建过，这个代理就在收集绘制时重建自己的缓存。

<a id="210-development-build"></a>

## 2.1.0（开发版）

2.0 之后的五轮工程：把一帧的开销压到能承载成千上万个动画控件，审查了每一个控件和编辑器路径，把文字与 Chrome 和 Slate 对照测量、在有差异的地方重写，渐变文字，键盘和手柄导航，以及发布所需要的一切。`DreamGUI.uplugin` 的版本号是 3。2.1 保存的资产无法在 2.0 中打开。

<a id="new-2"></a>

### 新增

- **渐变文字。** 文字的字面、描边和覆盖在字面上的叠加层，都可以各自用渐变来绘制：线性、径向、锥形、菱形或四角渐变，最多 16 个色标，填充、重复或反射，在 sRGB、线性光或 Oklab 中混合，按整个文本块、内容框、每一行、每一个字形或每一段富文本来度量。渐变按 CSS 的写法书写（`linear-gradient(180deg, #FFF3B0, #E8B64A 55%, #9C6A12)`）——在细节面板里、在 `.dui` 里，或者作为一段富文本（`<gradient=Name>...</gradient>`，名字可以是自定义样式、项目预设或 CSS 本身）。预设是 `UDreamGradientAsset` 资产，或者项目设置里的 CSS 字符串（`GradientPresets`）；使用同一个渐变的文字在 GPU 上共享它的那一行。绘制的相位、角度、中心和缩放可以做动画，而不需要重新排版或重新绘制文字——可以在 Sequencer 里打关键帧（`FacePaintPhase`、`OutlinePaintPhase`、`OverlayPaintPhase`、`PaintAngleOffset`），也可以用 `UDreamTextPaintLibrary` 做补间（`PaintPhaseTo`、`PaintAngleTo`、`PlayShimmer`）。不通过 `MF_DreamUI_Shade` 着色的材质改为按顶点色绘制。
- **编辑器里的渐变。** 渐变属性显示一条可以拖动色标的渐变条、一个带复制和粘贴的 CSS 框，以及一个预设菜单：列出项目的预设和渐变资产，并能把当前渐变保存为其中任一种。渐变资产有缩略图和 *Copy as CSS*。文字的绘制字段在细节面板里归为一个 Paint 组。
- **Tab 导航。** 在没有按住 Ctrl、Alt 或 Cmd 时，Tab 和 Shift+Tab 按层级顺序移动焦点，兄弟节点按新的 `TabIndex` 排序；`bIsTabStop` 和 `TabNavigation`（Continue、Cycle、Contained、Once、None）决定遍历的方式；列表、平铺视图和树是一个停靠点，从它们选中的那一行进入；滚出视野的停靠点会被滚动到视野内。模态框、带遮罩的对话框和会循环的弹出层把 Tab 留在自己内部，其他玩家的弹出层永远不是停靠点。Tab 会提交文本框的编辑并继续前进，通过 Tab 到达文本框则开始编辑；下拉框在 Tab 时提交高亮的那一行，菜单则关闭它的整条链。当玩家拥有 DreamGUI 的焦点或 Tab 停靠点时，Slate 自己从裸游戏视口出发的导航——Tab、方向键——永远不会把焦点移进 UMG。`TabOrder = LegacyGeometric` 在这个版本里保留 2.0 的几何顺序。
- **手柄与输入模式。** 导航作用域说明它的界面接收菜单输入还是游戏输入（`InputMode`：All、Menu、Game；Game 会为那个玩家关闭内置的导航、确认和返回）。按键和手柄作用于焦点：Enter、空格和手柄的确认键按下的是有焦点的控件，从不是悬停的控件，没有焦点时什么也不按。焦点外观只在焦点是由按键或手柄移动时才显示，就像 CSS 的 `:focus-visible`（`bFocusVisibleOnlyFromKeys`）；在 DreamGUI 的纯 UI 输入模式下，使用手柄时光标会隐藏（`bHideCursorOnGamepad`）。确认、返回、方向、翻页、首尾和切换标签页的按键都是项目设置（`ConfirmKeys`、`BackKeys`、`DirectionKeys`、`PageKeys`、`ExtentKeys`、`PreviousTabKeys`、`NextTabKeys`），设置变化时会重新读取；平台的确认和返回按钮在运行时读取（`bUsePlatformAcceptBack`）；扳机键翻页，肩键切换当前标签视图的标签页，并在操作栏里显示提示。分屏：作用域、动作触发器和操作栏属于它们所在控件的拥有者玩家，除非另外指定了索引。
- **文字**，与 Chrome 和 Slate 对照测量并向它们看齐：字素簇和双向文本层级，带连字和 CSS 行框；按 Unicode 范围、文化和呈现方式选择的回退字体，带真正的粗体和斜体字体；彩色 emoji（CBDT/CBLC、sbix、COLRv0），它们的阴影、描边和长阴影副本是剪影；两端对齐、制表位和中间省略；长文本只在编辑触及的地方重新排版；按游戏的文化断行；富文本的 `<lang=xx>` 标签；富文本里的图片有尺寸和对齐。
- **小字号文字**——不超过 `SmallTextMaxPixelSize`，默认 20 px——用对齐到设备像素网格的、经过 hinting 的覆盖率字形绘制，和 Slate 一样清晰。带描边、发光或衬底的文字，字面这样绘制，效果从距离场绘制（`SmallTextEffectFace`）；渲染层里的文字在该层静止 3 帧之后也这样绘制。只要还有文字在用某个字体的覆盖率字形，这个字体就保留它们在图集里的格子；超过 `MaxCoverageCells` 的两倍后，新的字形要排队，期间从距离场绘制，每个字体只报一条警告。
- **默认字体**改为 Slate 的：Roboto，带真正的常规、粗体、斜体和粗斜体字体，CJK 用 DroidSansFallback，使用描边（多通道）距离场。
- **面板**追上 UMG：滚动框的填充 slot 和首尾内边距、换行框的填充、缩放框的模式和指定缩放、网格的跨行跨列、拖动开关、边框的着色。
- **弹出层**：每个玩家一个弹出层，取代了点击拦截器，把焦点还给打开弹出层的那一方，Back 只关闭最上面的一个。弹出层会说明 Tab 在它里面做什么（`TabBehavior`：Cycle，下拉列表和菜单则是 CloseAndContinue）。在打开的弹出层上显示的模态框会关闭它，并接住第一次点击和第一次 Back；在一个画在打开的弹出层前面的层上按下，会关闭弹出层并且仍然传到那个层，Back 也先交给那个层。被自己的“打开时获取焦点”关掉的弹出层最终保持关闭，抬起的面板菜单保留它的 slot 的内边距、微调和尺寸上下限。
- **`DreamGUI.Memory`**，一个控制台命令：每个字体的字形图集（切片、GPU 字节数和 CPU 副本、格子、字形、字体数据字节数）、精灵图集页，以及每个世界的画布网格段和绘制行；`DreamGUI.Memory Json` 以 JSON 输出，`File=<path>` 写入文件。
- **按需检查**：`r.DreamUI.VerifyKeptPointers` 重新查找 DreamGUI 在帧与帧之间保存的每一个对象——控件的画布、画布的渲染层、 UI 管理器的画布、动画属性所属的对象——并指出两者不一致的地方，就像 `r.DreamUI.VerifyPartialPrepare` 对画布的 prepare 做的那样。
- **用来测量的开关。** `DreamGUI.Text.SmallTextCoverage` 和 `DreamGUI.Text.SmallTextMaxPixelSize` 为所有字体覆盖小字号设置，改动后重绘所有文字。`DreamGUI.Text.SmallTextOnMove`、 `DreamGUI.Scroll.SnapToDevicePixels` 和 `bFieldTextCorrection` 设置尝试用其他方式绘制移动中、滚动中和大号的文字，在测量之前保持关闭。 `DreamGUI.Text.IncrementalParse`、`IncrementalMeasure` 和 `InPlaceDisplayList` 各自关闭增量排版的一部分，`DreamGUI.Text.VerifyIncremental` 则让它只用于从零开始的排版。

<a id="performance"></a>

### 性能

- 渲染变换不断变化的控件会变成**渲染层**，由它们的画布在 GPU 上移动，任意多个渲染层可以共享一次绘制调用。
- 世界变换在被读取时才合成，移动每帧只通知一次。
- 只由普通属性轨道组成的控件动画，由 DreamGUI 自己的播放器播放，而不是 Sequencer 的实体系统。
- 世界空间画布在共享的渲染图 pass 里绘制，每个面板的工作移到了工作线程上。两个 5000 个按钮的基准关卡都跑在 60 FPS 的上限。
- 画布只遍历请求变化的控件，就地修补几何发生变化的网格段，控件只是移动时保留原有的绘制调用。
- 在长段落里的一次编辑只读取和测量它周围的一个窗口，文字的显示列表在原处修改，而不是重新写一遍。
- 一个世界每帧最多把 `SmallTextRepaintBudgetPerFrame`（512）段文字重绘到覆盖率字形上；一段在旋转、缩放或移动时从距离场绘制的小字号文字，会在它静止之后再被检查一次，而不是每次移动都检查。
- 增量排版让每一条退回路径都保持精确：在一个以标点、数字或 emoji 开头的长段落的开头附近编辑，或者紧跟在内联图片之后编辑，得到的字形排布与整段一起排布时完全一样。
- 在编辑器里，DreamGUI 自带的 ICU 副本会拿到引擎的 ICU 数据，所以那里的断行也按游戏的文化进行，和打包后的游戏一样；没有这些数据时，它退回到引擎的迭代器，并且只提示一次。

<a id="fixed-2"></a>

### 修复

- **距离场文字按预乘的方式合成各层**：距离场字形的衬底、发光、描边和字面被当作非预乘颜色混合，所以在什么都没有的背景上，一层的颜色会被拉向黑色，最终的透明度变成了它的平方。半透明或正在淡出的文字会变暗，渐变的透明色标会发灰，发光衰减得太快，浅色文字的边缘比 Slate 在视口里画得更细。现在每一层都叠加在它下面那一层之上。
- **游戏中的视口截取**：`UDreamUICaptureLibrary::SaveViewportToPng` 和 `ReadViewportPixels` 读取游戏的视口，而游戏视口是直接画进窗口的，帧与帧之间没有贴图：这会触发 ensure 并得到一张黑图。现在它们在这种情况下返回 false，并提示改用引擎的截图请求。
- **打包游戏中的中文回退**：游戏烘焙时使用的 ICU 数据（English 或 EFIGSCJK）没有 likely subtags，所以引擎把 `zh-CN` 展开成 `zh-CN, zh`，没有 `zh-Hans`；为 `"zh-Hans"` 或 `"zh-Hant"` 写的回退条目在编辑器里能匹配上，在包里却永远匹配不上。DreamGUI 现在会为中文文化名补回书写系统。
- **渲染线程上的崩溃**：渲染器在它的渲染命令还在排队时就被释放（那个时有时无的 all-preset 崩溃）；渲染根和渲染图 pass 原先对可能先被销毁的对象持有裸指针，现在改为按引用持有。
- **扩展**：TextAnimation 的属性会跳过没有顶点的字符，而不是越界读取；画布没有渲染目标、或者自身没有顶点的圆柱渲染目标表面、在控件离开画布之后才设置的静态网格、子节点数量发生变化的 2D 线条，以及发往一个已被替换的画布的渲染目标输入，都不再崩溃或者送错地方；圆柱的弧度为 0 时按 1 度处理，负弧度的包围盒在它弯曲的那一侧。保留框（retainer box）真正做到了保留：它把自己的画布设为渲染目标模式，用完后恢复，不碰编辑器世界，没有 `DisplayVisual` 时只警告一次。静态网格视觉对象会拒绝超出顶点预算的网格并报错，而不是截断它的索引，它的包围盒也就在画布绘制它的地方。StaticMesh 模式下的渲染目标表面（`UDreamUIRenderTargetGeometrySource`）只在运行中才把它的材质放进静态网格的 0 号槽：在编辑器里，它放在那里的瞬态实例会让保存关卡时把网格自己的材质写成 null。Pixelate 把它的目标交给它的代理；pixel sort 把 pass 数限制在 1 到 512 之间；歌词的 TTML 读取器在 256 层嵌套处停止；运行时设置的 TextAnimation 属性会开始生效，被它们替换掉的那些会停止。
- **DreamTween**：序列在回收器带走它的子项之后依然存活；重启或跳转自身序列的回调不再陷入循环，嵌套 16 层的跳转会被拒绝并报错；`Kill` 只触发一次回调；已完成和被杀掉的补间会退役，它们的句柄读作无效——`Kill`、`ForceComplete` 和 `Goto` 对已被杀掉或已退役的补间不做任何事，`Restart` 对已退役补间只会警告，在补间自己的 `OnComplete` 里调用 `Restart` 会让它继续运行；对尚未开始的补间调用 `ForceComplete` 会先启动它；`Goto` 到终点只完成一次，`Goto(0)` 会应用起始值；空曲线回退为线性并给出警告，而不是卡住；颜色和透明度补间在越界的缓动下取整并钳制，而不是回绕；InExpo 精确地停在 1；反向的 yoyo 循环停在 0；静止的弹簧会在 `SetTarget` 时醒来；次数为 0 的 `RepeatCall` 什么也不调用；时间缩放、延迟和增量都会被检查；第二个 tick 辅助对象不再让补间速度翻倍；拥有者已经不在的补间会被直接丢弃，不触发回调；布局动画和嵌入的 UMG 控件遵循与其他控件补间相同的暂停和时间膨胀规则。
- **控件**：一次审查发现的大约四十个问题，每个都配了测试——条目变化期间的列表和滚动视图行、文本框缓冲区之前的一次堆写入、文本框缓冲区之前的堆写入、持有裸指针的下拉框、按下时被关闭的按钮和选择、源对象被销毁的拖拽、按键选择器、在 IME 下按 UTF-16 偏移编辑的文本框。
- **文字**：打包后的文字样式值如果产生了非规格化浮点数——一对值中第一个为零，比如面柔度为 0 旁边是膨胀，或者效果透明度恰好是 128——会被微调到最近的规格化值，这样会把非规格化数刷成 0 的 GPU 不再把它们变成 0；长到 `FName` 装不下（1024 个字符或更多）的富文本标签名会作为文字显示，而不是触发断言。
- **渲染**：如果加上阴影副本会让网格超出顶点预算，网格会不带阴影绘制并给出一条警告，而不是完全不画。
- **字体**：位图字体在撤销和重做时重新加载；嵌入的字体文件在烘焙时会重新读取它的字节，空文件是一个烘焙错误；字体的图集贴图和它的文字列表不再被记录进撤销事务。
- **输入**：没有对应玩家的玩家索引不再被分配一个输入用户。
- **控件蓝图在未烘焙内容上运行游戏时会执行它们的图表**（`-game`，Standalone）：`DreamGUIEditor` 为 UncookedOnly。
- **编辑器**：设计器里的一次手势是一个撤销步骤；设计器把编辑写进资产指向的那个 `.dui`，并且从不覆盖在磁盘上被改过的文件；重新编译以及设计器自己重建预览，不再记录进一个打开着的事务。

<a id="platforms-and-servers"></a>

### 平台与服务器

- 只有 Win64 被构建和运行过：编辑器和自动化测试套件，以及在发布门运行过测试宿主的打包文字冒烟测试之后的 Development 打包游戏。Mac、Linux、iOS 和 Android 列在插件描述文件里，但从未被编译过（README 的 Platforms 一节如今这样说明，而不是写“Builds: yes”；见[平台](../guides/platforms.md)）。
- UI 管理器不再在专用服务器的世界里启动（包括编辑器内运行的服务器）：没有画布，没有渲染器，没有绘制行。

<a id="documentation-and-tools"></a>

### 文档与工具

- `Docs/FontsAndPackaging.md`（[字体与打包](../guides/fonts-and-packaging.md)）：彩色 emoji 字体、打包字体文件的三种方式、ICU 打包预设，以及没有它时会退化的东西。
- `Docs/Migration.md` 新增了从 2.0 迁到 2.1 的一节（[升级](../guides/upgrading.md)）。
- msdfgen 的 MIT 许可证随插件一起发布，放在它的源码旁边。
- 测试宿主有一个打包文字冒烟测试，是发布门的一部分：它的游戏模块里的一个探针记录打包游戏画出了什么，`Tools/Tests/compare_text_smoke.py` 把它与在未烘焙内容上运行的同一构建对照。
- `Tools/ModuleSplit/check_game_includes.py` 还能找出：文件用到了却没有包含其定义的引擎宏和全局变量、游戏会编译的代码里的编辑器头文件，以及依赖编辑器模块的运行时 `Build.cs` 文件。
- 渲染基准测试在七种运动下分别测量开启和关闭覆盖率时的小字号文字；文字对照运行测量笔画边缘、线性光下的墨量以及相对 Slate 的灰度，并把渐变填充与 Chrome 的 `background-clip: text` 并排报告。
- `Tools/Bench` 存放基准测试和读取它们性能数据的脚本（[基准测试](../tools/bench.md)）；测试运行器有预设、一个夜间脚本，以及一张说明每个控件用哪种输入测试过的覆盖表（[测试](../tools/tests.md)）。

<a id="changes-to-know-about"></a>

### 需要留意的变化

从 2.0 升级会改变一些默认值和行为：默认字体（文字会重新排版）、小字号文字的渲染、Tab、按键和手柄作用于焦点而不是悬停、焦点外观、玩家索引、滚动条和列表作为 Tab 停靠点、淡出的描边文字的效果透明度、文本框文字合成各层的方式、MSAA 混合、按游戏文化断行，以及对使用自定义着色器或网格修改器的人来说，带有新 `UV4` 通道的 64 字节顶点。它们都列在[升级](../guides/upgrading.md)的“从 2.0 到 2.1”里。

<a id="200-development-build"></a>

## 2.0.0（开发版）

模块化的版本（2026-09-29）。

- **模块。** 单一的运行时模块按层拆开：`DreamGUIRenderer`（视图扩展、着色器和代理）、`DreamGUI`（控件、视觉对象、画布、布局、文字、`.dui`）、`DreamGUIInput`（事件系统、射线检测器、导航、视口客户端）、`DreamGUIControls`、`DreamGUIExtensions`、`DreamGUISamples` 和 `DreamTween`，其中 `DreamGUIEditor` 和 `DreamGUIK2Nodes` 为 uncooked-only，`DreamGUITests` 仅限编辑器。较低的层从不包含较高的层。
- **重定向随插件一起发布**：`Config/DefaultDreamGUI.ini` 带有全部重定向——来自 LGUI 和 LexUI 的、来自 prefab 词汇的、来自控件改名的、来自模块拆分的（共 763 条）。
- **按玩家区分的输入**：每个本地玩家有自己的指针、焦点和文字输入目标；指针 id 有各自的范围（鼠标 0，手指 100 起，脚本 1000 起）；一个可选的 Slate 输入源在每种输入模式下都能收到输入；字符通过游戏视口客户端送达文本框。
- **渲染**：画布不创建材质实例，通过渲染线程代理回答它的材质的参数；渲染目标画布由它自己的一个渲染命令绘制；屏幕效果通过渲染图贴图上的同一条路径读写屏幕。
- **控件蓝图** 取代了 prefab 资产模型；设计器参照 UMG 的重建；控件的层级可以用文本（`.dui`）编写，带时间轴、路由和样式。
- **布局**沿着 Blink 和 Yoga 的思路实现，配有 UMG 形状的面板；Lex 布局族被移除。
- **移除**：根蓝图、`UDreamWidgetPresenterComponent`、世界空间射线检测源一族，以及那些恢复旧渲染器行为的设置和控制台变量。见[迁移](../guides/migration.md)里的“已经不存在的”一节。
