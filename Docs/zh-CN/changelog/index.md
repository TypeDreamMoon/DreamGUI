---
title: 更新日志
description: DreamGUI 1.1.0 的新功能、性能优化、行为变化和问题修复，以及历次正式版和早期开发版的记录。
---

[1.1.0 发行说明](release-1-1-0.md) · [从 1.0.0 升级](../upgrade/migration.md) · [迁移旧版资产](../upgrade/migration.md)

DreamGUI 1.0.0 是首个公开版本。2.0.0 和 2.1.0 都是早于它的开发版。本次发布将插件描述文件中的整数版本号从 100 提升到 110。

<a id="unreleased"></a>

## 未发布

### 修复

- 控件尺寸有效时，运行时将后处理切换为 `RenderTarget` 会立即提供输出。
  `PostProcessRenderElement` 无需调整大小即可更新。切回 `Screen` 或全尺寸模式会断开输出，恢复局部捕获后重新绑定。

<a id="110"></a>

## 1.1.0

2026 年 12 月 27 日发布，面向 Unreal Engine 5.8。[开发日志](https://github.com/TypeDreamMoon/DreamGUI/blob/696d8de685d35fe5afd204e361bcea7af3fddcee/CHANGELOG.md#unreleased)保留了原始技术记录和相关问题链接。

<a id="new"></a>

### 新增

<a id="building-screens-and-components"></a>

#### 编写界面和组件

- 借助[视觉状态](../features/animation.md)，同一个控件可以组合焦点、装备、品质等相互独立的状态组。可以把状态组绑定到视图模型，中断进行中的过渡，并在设计器里预览结果后写回 `.dui`。
- [组件工作室（Component Studio）](../tools/editor-debugging.md)并排运行同一组件的两个实例。可以分别设置视口、语言、输入设备和示例数据，逐步播放动画，再对比截图和基准图。
- 在 `viewmodels` 块里声明[视图模型](../authoring/bindings.md)。FieldNotify 绑定会订阅读取的字段，包括 C++ 用户控件上的成员。列表条目变化时可以只更新对应行，复用行的事件也会发给它当前显示的条目。
- 用 `@tag` 查找控件，用 `@slot Size` 同时设置期望尺寸的两项限制，用命名字段给结构体赋值。[样式](../authoring/dui.md)从左至右叠加。除 `->` 外，事件路由现在也支持用 `+=` 连接多播委托、用 `=` 连接单播委托。
- **Create Dream Widget** 节点会显示创建时可设置的属性，包括 `.dui` 中的 props。把控件添加到视口或玩家屏幕后，可以从控件引脚直接调用部件函数。编译器会检查对应部件是否仍然存在。
- [导入 Figma 选区和分层 PSD 或 PSB 文件](../tools/design-import.md)，生成可编辑的控件源文件、纹理和蓝图。可以提取可复用的 Figma 样式，映射支持的图层效果，并在重新导入前预览哪些本地改动会产生冲突。
- 可以从四套可切换的[预设](../authoring/presets.md)、适合平面或倾斜布局的[组合模块](../authoring/building-blocks.md)、完整的[起步界面](../authoring/starter-screens.md)开始。[故障排查指南](../troubleshooting/diagnostics.md)按常见现象列出解决办法。

<a id="spatial-ui-and-xr"></a>

#### 空间界面和 XR

- 把[交互区域](../spatial/world-space.md)放到 Actor、插槽、骨骼或网格表面，在关卡中用 [3D Designer](../tools/editor-debugging.md) 移动、吸附和预览。七种布局和标注求解器可以围绕物体排布标签。
- [物体检视](../spatial/world-space.md)支持刚性网格拾取、朝向相机的锚点、批量尺寸辅助线和错时展开的环形菜单。`ProjectWorldToAnchoredPosition` 可以将世界坐标点转换成画布坐标。
- `UDreamScreenWidgetComponent` 和 `ADreamScreenWidgetActor` 可以将[世界标记](../spatial/world-space.md)投影到所属玩家的屏幕，也适用于分屏视图。
- [Smart World](../spatial/world-space.md) 可以在可交互控件、合批几何体和硬件实例之间切换，同时保留同一标记的身份。[面板调度](../spatial/world-space.md)支持按距离选择细节层级、面板复用、标签聚类和共享的世界空间射线索引。
- [XR 面板](../spatial/xr.md)可固定在手腕上或悬浮在空中。可选平面、圆柱面、静态网格或能回退到平面的立体图层。[射线、指尖和注视输入](../spatial/xr.md)由本地玩家路由。双眼分别使用各自的深度和视图矩形。

<a id="motion-typography-and-input"></a>

#### 动效、排版与输入

- [Motion](../features/animation.md) 增加了可在运行中改变目标的弹簧动画、按条目标识跟踪的布局过渡、错时入场和共享元素投影。可以为偏移、旋转或整套姿态添加补间，同时保持控件布局。
- 按语言烘焙和加载[字形包](../features/glyph-packs.md)，预热已知字符串并检查文字边界。缺字警告会指出码点和字体。文字支持直排、注音、实时内嵌控件和主动设置的逐字显示。
- 可展开区域和环形菜单支持自定义字体。控件同时提供原生 C++ 事件和蓝图事件。
- `GetOnInputActivateEvent()` 报告编辑开始和结束的时机。点击期间可通过 `UUIButton::GetClickEventData()` 取得触发点击的指针。拖动时显示的控件和工具提示可以在创建时接收拖放操作或来源控件。
- 操作栏按钮可以直接执行显示的操作。`TapNavigation` 安排单步导航，重复输入可以跟随游戏时间。将指示器时长设为零即可立即切换焦点。`bIgnoreMouseUntilItMoves` 可防止静止的鼠标在界面打开时抢占悬停状态。

<a id="rendering-and-effects"></a>

#### 渲染与特效

- [矩形实例化](../features/rendering.md)能合批连续且兼容的矩形，也能跨相邻的世界空间画布合批。共享的 GPU 时钟可以驱动旋转、缩放、颜色和脉冲变化，命中检测会跟随动画姿态。大型画布通过保守包围范围缩小射线查询范围。
- `OpenScreenBudgeted` 可以分帧加载和创建界面，在交付给调用方之前可取消。在支持的 RHI 上，DreamGUI 会按目标格式和采样数将图形管线提交到引擎的 PSO 缓存。
- HDR 输出先在线性光空间按纸白亮度合成界面，再编码为 PQ 或 scRGB。边缘抗锯齿可以平滑屏幕和渲染目标上的网格轮廓，包括旋转后的图像。可在项目级或单个视觉元素上覆盖设置。
- [裁剪蒙版](../features/rendering.md)支持形状、纹理和程序生成的图案。可以反相蒙版、反转变化方向、让[整棵子树逐渐显现](../features/mask-transitions.md)，也可以用下方的同级控件裁剪当前控件。
- 可选 27 种[混合模式](../features/rendering.md)。使用 `UDreamLayerGroup` 为整棵子树统一设置不透明度、蒙版和混合模式，或直接混合 Retainer Box 缓存的纹理。
- 可应用[调整图层、贴图驱动的模糊、玻璃和风格化效果](../features/rendering.md)。矩形可以平滑地求并集、差集或交集，得到的轮廓可用作玻璃形状。风格化参数支持按名称单独制作动画。
- 用[图层样式](../features/rendering.md)添加阴影、发光、描边和叠加效果。还可添加指针光照、卡片倾斜和全息箔效果。光照设置共用一套 API，关闭效果时可以保留参数。
- [网格修改器](../features/rendering.md)支持 15 种扭曲方式、弹簧驱动的变形和沿路径排布的文字。字符调整、网格变形和后续效果分阶段执行。
- [Niagara 视觉元素](../features/rendering.md)可以在 DreamGUI 画布上绘制受支持的 CPU 粒子发射器。直接绘制的网格可以分段提交，每段单独绘制，并使用画布的着色、裁剪与混合状态。
- 矩形填充和边框支持[多色标渐变](../features/rendering.md)。文字和矩形也支持 `reflected-gradient(…)`，使渐变以中心线为轴镜像对称。

<a id="designer-and-diagnostics"></a>

#### 设计器与诊断

- 在视口中旋转控件、编辑渐变、蒙版、玻璃、阴影和灯光。可以通过提供程序或 `DreamGUI_Handle` 元数据添加自定义[属性手柄](../tools/property-meta.md)。脚本可以读取和设置设计画布的尺寸。
- 使用吸管拾取渲染结果中的颜色，维护项目调色板并保存可复用预设。图层样式对话框支持实时预览、复制、粘贴，也能把效果设置列表写回 `.dui`。
- **Add Component** 会按所选控件的能力筛选组件。详情面板按组展示图层选项，通过元数据排列属性，鼠标悬停时可以先预览混合模式再确认。
- [性能分析器](../tools/editor-debugging.md)按世界记录帧历史、绑定开销、标记为需要更新的属性和合批决策。可停在耗时较长的帧并导出 JSON。[运行时检查器](../tools/editor-debugging.md)可沿命中、指针捕获、焦点和事件处理路径追踪到控件及其源文件。
- [DreamMCP](../tools/mcp-scripting.md) 支持检查、编译、布局和预览 `.dui` 界面。诊断码 `DUI8001` 至 `DUI8010` 覆盖位置和可读性问题，包括标签越过形状边界以及面板倾斜的情况。[速查表](../authoring/cheatsheet.md)和机器可读的诊断数据与编译器共用同一套诊断码。
- 用 `DreamUICompileWidgets` 处理构建清单，用 `.skill/dui.ps1` 逐项检查，也可以在编辑器中参考随附的[编写指南](../tools/mcp-scripting.md#ai-agents)。提交问题报告时，用 `Tools/Get-DreamGUIEnvironment.ps1` 收集版本和环境信息。
- [平台说明](../troubleshooting/platforms.md)涵盖 Win64 和 Android arm64，并列出此前手机和 Quest 3 的运行记录。旧版引擎之间的差异集中在兼容性头文件中。随附资产由 UE 5.8 保存。

<a id="changed"></a>

### 变更

<a id="source-files-bindings-and-upgrades"></a>

#### 源文件、绑定与升级

- 默认[源目录](../start/install.md)为 `DreamSource/UI/`。只有 `DUI/` 的项目仍可继续使用旧目录。两个目录同时存在时，DreamGUI 读取 `DreamSource/UI/`。着色器和 Niagara 定义分别移到 `DreamSource/Shader/` 和 `DreamSource/FX/`，生成的资产路径保持不变。
- 如果源文件没有变化，`.dui` 蓝图可以加载上次保存的控件层级。[编辑器符号和诊断信息](../tools/mcp-scripting.md#vscode-symbols-and-diagnostics)现在保存在 `Intermediate/DreamSource/ui.db`，桥接程序使用 `Intermediate/DreamSource/UI/Bridge/`。
- 重新编译后，完全依赖 FieldNotify 的绑定在收到通知时更新。C++ 设置函数必须广播变更。用 `DreamUI.Binding.Dump` 检查绑定，或用 `DreamUI.Binding.ForcePoll 1` 对比轮询方式。
- 蓝图菜单里的 **Create Dream Widget Of Class** 已由 **Create Dream Widget** 取代。已有图表仍可编译。Python 脚本需要替换对 `create_dream_widget_of_class` 的调用。
- 新建属性补间会替换同一属性上较早的补间。要保留两者，请调用 `SetReplacesEarlierTweens(false)`。序列仍按自身时间安排播放。卡片倾斜会叠加在原有变换上，`.dui` 时间轴可以为 `RenderOpacity` 添加关键帧。
- 用 `BodyGradient` 和 `BorderGradient` 编辑矩形渐变的色标。旧版双色设置函数已弃用。径向渐变的椭圆会跟随角度旋转，渐变检查器可以同时编辑类型、色标和预设。

<a id="controls-and-player-input"></a>

#### 控件与玩家输入

- 开启多选的列表、平铺视图和树视图中，单击选中一行，按 Ctrl 或 Cmd 切换选中状态，按 Shift 选中一段范围。手指拖动默认滚动列表，需要拖动条目时选用 `FingerDrag = PickUpRow`。
- 按下菜单或下拉列表外的区域会关闭弹层，并将这次按下操作传给下方目标。启用 `bMenusConsumeOutsideClick` 可拦截此次操作。从世界空间面板打开的弹层会留在面板上。
- 分屏时，每位本地玩家的界面使用各自的视口区域。新建文字默认允许指针穿透。要让 `.dui` 标签自行响应按下操作，请设置 `bRaycastTarget = true`。
- 微调框获得焦点后可以用方向键逐步调整数值。键盘和手柄可以导航到富文本链接。正在使用的操作触发器会立即重新绑定。布局前发出的焦点请求可以在下一帧完成。
- 手指触碰滑条轨道后，需要拖动一定距离才会改变数值。鼠标悬停可以显示已禁用控件的工具提示，触摸会跳过工具提示。按下已禁用子控件时，父控件可以接收事件。
- 环形菜单的自定义扇区现在将模板内容放在扇区中心。此前按整圈外接正方形定位内容的模板需要复查。

<a id="performance-and-editor-workflow"></a>

#### 性能与编辑器工作流

- 大型界面为注册、选择、布局请求和等待启动的对象建立索引。已经加载的设置资产可直接复用。编辑器构建命中索引时按视觉元素的槽位分别读取，同时保持命中顺序。
- 可见范围没有移动时，虚拟列表会保留有效绑定。固定尺寸的复用视图大幅跳转时会跳过始终不可见的中间项。需要逐行回调时请设置 `DreamGUI.Scroll.SkipUnseenLines 0`。循环视图仍逐行遍历。
- [数字变化](../features/text.md)时可复用单行布局和插入光标位置。文字塑形仍会处理整个字符串。字形前进量、偏移、字体覆盖范围或图集状态发生变化时会重新排版。
- 矩形的着色和形状分别更新。同一世界内的形状记录可以合并上传，没有裁剪的画布共用空纹理。结构稳定的世界空间根节点可以在移动时保留绘制调用。
- Android 通过独立的 `AndroidAsyncGlyphSyncBudgetPerFrame` 设置完整轮廓距离场的生成预算。默认值为零，相关工作交给字体后台线程，可见文字仍可立即显示。
- 内容浏览器的“添加”菜单把 DreamGUI Widget 放到了靠前的位置。设计器按用途对控件面板分组，布局设置排在外观之前，按 Tab 可切换编辑手柄组。`DUI4005` 会提示文字和插槽应使用的对齐属性名。
- 小型组件可将根控件尺寸用作设计画布尺寸。自动编译报错会打开设计器中的 Compiler Results 面板。现在可以穿过未启用的全屏效果选中下层控件。
- 对隔离组采样的后处理效果、绕过 `MF_DreamUI_Shade` 的材质覆盖都会触发警告，提示可能丢失 DreamGUI 的蒙版、裁剪和淡入淡出效果。

<a id="fixed"></a>

### 修复

<a id="text-rendering-and-packaging"></a>

#### 文字、渲染与打包

- 可见文字会立即完成首次绘制，包括测量时已经排队的字形。后台任务在相同图集单元内细化轮廓。`Immediate Glyph Preview` 默认开启。大量新字形同时出现时，`AsyncGlyphSyncBudgetMs` 会限制当前帧同步计算轮廓的时间。
- 文字阴影现在位于整段文字下方。字体诊断会报告可能导致字形出现接缝的重叠轮廓。
- 最后一个图元消失后，请求重绘会清空渲染目标。手动刷新的渲染目标会在收到请求前保留上一幅图像。组件工作室可以在同一个编辑器帧内重绘连续状态变化和手动单步的结果。
- DX12 下，FSR 重绘 Slate 时会遵循显式指定的 UI 捕获设置。渐变绘制在记录渲染图时保持对绘制纹理的引用，也能识别替换后的纹理。窗口缩放时，绘制范围会保持在当前目标内。
- 即使缩小 UI 渲染比例，需要场景颜色的图层也会使用合适的目标。修复了半透明正片叠底、加法混合的 Substrate 材质、平铺纹理行、偏心变换后的裁剪以及纹理蒙版下的后处理问题。
- 打包游戏的默认精灵资产不会再被垃圾回收，缺失的图集页或备用材质也可以恢复。源目录迁移后，插件包仍包含全部四套 UI 预设库。性能分析器的头文件现在直接引入弱指针和计时器所需的定义，游戏目标的编译不再依赖头文件的引入顺序。
- 修正 Niagara 精灵帧混合和特效示例布局。UI 粒子激活时不再在世界中闪现。指针光照也会显示在设计器预览中。

<a id="lifecycle-input-and-layout"></a>

#### 生命周期、输入与布局

- 屏幕标记在执行绑定前向视图模型提供兼容的目标。分屏控件和弹层能正确识别所属玩家，也覆盖了没有游戏视口的测试场景。
- 控件调整大小后会保留新尺寸。滚动框在布局或视口变化后重新计算滚动范围，并按交叉轴测量换行的子控件。可展开区域会报告动画中的实际高度。按键测试显式选择菜单输入。
- 从 `NativeOnDisable` 禁用逐帧更新时，会取消待执行的访问。更换父控件会解除按下状态。销毁期间被移到仍有效父节点下的控件可以重新注册并正常工作。
- 编辑菜单能够响应指针，按钮会显示焦点环，在放置目标上滚动不再误放下正在拖动的行。淡出中的菜单重新打开时会从头播放入场效果。
- 尝试创建抽象控件类的实例会失败并给出诊断。在专用服务器世界中注册 UI 时只发出一次警告。
- [回调与对象生存期修复](https://github.com/TypeDreamMoon/DreamGUI/pull/16)覆盖列表刷新、标签页、对话框、焦点、拖动状态、动画归属、绑定、编辑器撤销和分屏渲染。组件绑定只跟踪自己引用的控件。

<a id="designer-compiler-and-tooling"></a>

#### 设计器、编译器和工具

- Slate 降低更新频率时，设计器拖动和三维变换手柄仍可响应。撤销会恢复几何形状，Zoom to Fit 会将选中内容置于视野内，从控件面板拖入的控件会落在指针下方。
- 控件蓝图缩略图可以显示自身界面。剪贴板命令作用于设计器中选中的对象。详情面板会显示已编写的事件、此前缺失的属性以及高级选项。打开序列播放器的详情面板时不再出错。
- `.dui` 绑定可以比较和拼接字符串。库文件报错会指出导入的文件。没有根节点的库可以通过校验，缺失组件包时不会留下占位对象。写回会保留单行块，构建器出错时不再额外报告 `DUI6002`。
- 编辑源文件后预览会刷新。起步界面的卡片朝向内侧，`DUI8005` 可以识别多个形状组合的小图标。文档中 `CornerRadius` 的顺序已校正为右下、右上、左上、左下。
- 测试和命令行工具会保留正在运行的编辑器诊断信息。删除或重命名源文件会清理旧记录。生成的工作区会推荐当前扩展。即使 CIM 不可用，测试工具也能识别已经打开的编辑器。

<a id="100"></a>

## 1.0.0

包含 2.1.0 开发版的全部内容，外加 `.dui` 语言长成了能用来写界面的样子：只用 `.dui` 写的组件、`use … as`、`if`、`for`、`rows`、更短的布局写法；覆盖这一切的参考；以及最早两个展示界面发现的问题的修复。2.1.0 上的项目打开后不需要任何改动（见[升级](../upgrade/migration.md)里的“从 2.1 到 1.0.0”），只有仍靠重定向才能加载的资产例外：插件不再带任何重定向。

<a id="removed"></a>

### 移除

- **CoreRedirects。** `Config/DefaultDreamGUI.ini` 和它的 763 条重定向——来自 LGUI 和 LexUI 的、来自 prefab 词汇的、来自控件和事件改名的、来自模块拆分的——都没了，引擎不再对挂载这个插件的项目应用其中任何一条。插件自己的资产和测试夹具都写着现在的类型名。按旧名字保存的资产，要把 2.1.0 的那一段借进项目的 `Config/DefaultEngine.ini`，重存一次（见[升级](../upgrade/migration.md)）。守着这个重定向文件的四个 `DreamGUI.Packaging` 测试随它一起去掉了，`DreamGUI.Packaging.ThePluginShipsNoCoreRedirects` 则保证 `[CoreRedirects]` 段不会悄悄回来。
- **模块拆分之前保存的旧资产夹具。** 它们只靠重定向才能加载；测试宿主的 `DreamGUIFixtures` 现在由 1.0.0 保存，是之后的版本都要能继续加载的基线。
- **`Tools/ModuleSplit/generate_split_redirects.py`**，它负责把一次拆分的重定向追加进那个文件。现在它叫 `moved_types.py`：列出一次拆分挪走的类型，加 `--redirects` 时打印一段给项目自己的配置用的重定向，不往插件的配置里写任何东西。`retarget_script_paths.py` 从它拿类型名。

<a id="new-1"></a>

### 新增

- **`rows`：`.dui` 中的一张实例表。** `rows Row : ListRow (Label, Description) { "City Ruins", "…" … }` 只写一次类型、样式和属性名，然后每个实例一行——同一个组件出现 N 次、只差几个值，设置页或菜单项列表就是这样构成的。表被读成它的每一行所代表的普通未命名子节点，所以下游什么都没变。每一行按它的第一个值命名（`Page_0__Row_City_Ruins`），因此插入行或调整行的顺序不会动到其他行的 id 和本地化键。一行可以以一个块结尾，写这一行在列之外还需要的东西。设计器会把一列的值写回它的单元格，而一行写不出来的东西会被拒绝并说明原因（[DUI7004](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui7xxx#dui7004)）。新增诊断码 [DUI2020](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui2xxx#dui2020) MalformedRows 和 [DUI3023](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui3xxx#dui3023) DuplicateRowKey（警告）。见 [`rows`](../authoring/dui.md)。
- **在 `.dui` 里用短名字引用组件。** `@Row Row1 { }` 是一个节点，它的类型由某个 `resources` 块里的 `Asset` 条目 `Row` 指定——本文件的，或者 `use` 带进来的——这样一族组件只在给它们定样式的库里命名一次，每个界面写 `@Row`，而不必每一行都写资产路径。条目缺失、不是 `Asset`、或者指向的不是用户控件，都会如实报出。
- **`use … as` 在 `.dui` 里。** `use "Components/Row.dui" as Row` 指名一个组件文件编译成的类——它的 `class` 行写的那个，或者把它当 Source File 的那个蓝图——`use /Game/UI/WBP_Row as Row` 则指名一个没有 `.dui` 的类；之后 `Row Row1 { }` 就是一个实例。对库写 `use "Lib.dui" as nier`，会把它的样式、资源和组件名放到 `nier.` 下面（`: nier.Label`、`@nier.Ink`、`nier.Row`），这样两个库可以并排使用；库里的 `use … as` 行会随库一起带过来。`@Row` 照样可用。见 [`use`](../authoring/dui.md)。
- **只用 `.dui` 写的组件。** 一个文件声明它的类向宿主提供什么：`props { Text Label }` （蓝图变量，可带默认值，宿主可以设置它，也可以绑定它——`Label <- GetName()`——尽管它们没有 setter；C++ 父类上的同名属性会被直接使用）、`events { Picked(Number Index) }`（事件分发器，用 `OnClick -> emit Picked(Index)` 引发，宿主像路由任何事件一样路由它），以及带布局和样式、可以标为 `default` 的 slot——嵌套进来的内容会进入它，取代对 `GetDefaultSlotName` 的重写。宿主在实例里用 `slot Detail { … }` 填充一个命名 slot。见[组件](../authoring/dui.md)。
- **`.dui` 里更短的布局写法。** 布局容器是一种节点类型（`VerticalBox Column { Spacing = 29 }`），没人引用的节点不需要 id（`HorizontalBox { … }`），slot 行可以归进 `@slot { … }`，`@fill` / `@fill 2` 代表最常写的那两种，样式可以携带 `+ Component` 块和 slot 行，于是一类列只需要一个名字。
- **`if` 和 `for` 在 `.dui` 里。** `if Cond { } else if … { } else { }` 每次只显示一个分支的控件（每个控件都绑定一个代表它所在分支的 `Shown`；隐藏的分支保留自己的状态），`Shown <- Expr` 是每个控件都有的、用是或否表示的可见性（`UDreamWidget::Shown`），`for Item in Items { … }` 在任何面板里为每一项复制一份模板，而 `each` 继续负责填充虚拟化的列表视图。见[控制流](../authoring/dui.md)。
- **语言参考。** `Docs/DuiLanguage.md`——在本站就是 [`.dui` 一节](../authoring/dui.md)—— 描述了 `.dui` 的全部内容：文件结构、类型、值、样式、`use`、组件、绑定、控制语句、时间轴，并附有每一个诊断码的表（[诊断码](../diagnostics/index.md)）。编辑器的符号导出（`DUI/.dui-symbols.json`）列出关键字、容器类型及其属性，供编辑器做补全。
- **设计器能写回新语法。** 一次编辑会落到持有那个值的行上，不管节点的类型是怎么写的；有 `@slot { … }` 块时写进块里；没有 id 的节点按为它生成的 id 定位。在设计器里新建的节点，用文件为它的类起的别名来写，或者写成它的容器类型；拖进组件命名 slot 的内容，写进那个 slot 的填充里。没有哪一行写着的东西，会说明而不是硬写：由 `if` 决定的可见性、承接不了这次改动的简写是 [DUI7004](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui7xxx#dui7004)，来自样式组件的值是 [DUI7005](https://gui.toolchain.64hz.cn/en/docs/diagnostics/dui7xxx#dui7005)。见[写回](../authoring/designer.md)。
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

- 只有 Win64 被构建和运行过：编辑器和自动化测试套件，以及在发布门运行过测试宿主的打包文字冒烟测试之后的 Development 打包游戏。Mac、Linux、iOS 和 Android 列在插件描述文件里，但从未被编译过（README 的 Platforms 一节如今这样说明，而不是写“Builds: yes”；见[平台](../troubleshooting/platforms.md)）。
- UI 管理器不再在专用服务器的世界里启动（包括编辑器内运行的服务器）：没有画布，没有渲染器，没有绘制行。

<a id="documentation-and-tools"></a>

### 文档与工具

- `Docs/FontsAndPackaging.md`（[字体与打包](../features/glyph-packs.md)）：彩色 emoji 字体、打包字体文件的三种方式、ICU 打包预设，以及没有它时会退化的东西。
- `Docs/Migration.md` 新增了从 2.0 迁到 2.1 的一节（[升级](../upgrade/migration.md)）。
- msdfgen 的 MIT 许可证随插件一起发布，放在它的源码旁边。
- 测试宿主有一个打包文字冒烟测试，是发布门的一部分：它的游戏模块里的一个探针记录打包游戏画出了什么，`Tools/Tests/compare_text_smoke.py` 把它与在未烘焙内容上运行的同一构建对照。
- `Tools/ModuleSplit/check_game_includes.py` 还能找出：文件用到了却没有包含其定义的引擎宏和全局变量、游戏会编译的代码里的编辑器头文件，以及依赖编辑器模块的运行时 `Build.cs` 文件。
- 渲染基准测试在七种运动下分别测量开启和关闭覆盖率时的小字号文字；文字对照运行测量笔画边缘、线性光下的墨量以及相对 Slate 的灰度，并把渐变填充与 Chrome 的 `background-clip: text` 并排报告。
- `Tools/Bench` 存放基准测试和读取它们性能数据的脚本（[基准测试](../tools/automation-tests.md#benchmarks)）；测试运行器有预设、一个夜间脚本，以及一张说明每个控件用哪种输入测试过的覆盖表（[测试](../tools/automation-tests.md)）。

<a id="changes-to-know-about"></a>

### 需要留意的变化

从 2.0 升级会改变一些默认值和行为：默认字体（文字会重新排版）、小字号文字的渲染、Tab、按键和手柄作用于焦点而不是悬停、焦点外观、玩家索引、滚动条和列表作为 Tab 停靠点、淡出的描边文字的效果透明度、文本框文字合成各层的方式、MSAA 混合、按游戏文化断行，以及对使用自定义着色器或网格修改器的人来说，带有新 `UV4` 通道的 64 字节顶点。它们都列在[升级](../upgrade/migration.md)的“从 2.0 到 2.1”里。

<a id="200-development-build"></a>

## 2.0.0（开发版）

模块化的版本（2026-09-29）。

- **模块。** 单一的运行时模块按层拆开：`DreamGUIRenderer`（视图扩展、着色器和代理）、`DreamGUI`（控件、视觉对象、画布、布局、文字、`.dui`）、`DreamGUIInput`（事件系统、射线检测器、导航、视口客户端）、`DreamGUIControls`、`DreamGUIExtensions`、`DreamGUISamples` 和 `DreamTween`，其中 `DreamGUIEditor` 和 `DreamGUIK2Nodes` 为 uncooked-only，`DreamGUITests` 仅限编辑器。较低的层从不包含较高的层。
- **重定向随插件一起发布**：`Config/DefaultDreamGUI.ini` 带有全部重定向——来自 LGUI 和 LexUI 的、来自 prefab 词汇的、来自控件改名的、来自模块拆分的（共 763 条）。
- **按玩家区分的输入**：每个本地玩家有自己的指针、焦点和文字输入目标；指针 id 有各自的范围（鼠标 0，手指 100 起，脚本 1000 起）；一个可选的 Slate 输入源在每种输入模式下都能收到输入；字符通过游戏视口客户端送达文本框。
- **渲染**：画布不创建材质实例，通过渲染线程代理回答它的材质的参数；渲染目标画布由它自己的一个渲染命令绘制；屏幕效果通过渲染图贴图上的同一条路径读写屏幕。
- **控件蓝图** 取代了 prefab 资产模型；设计器参照 UMG 的重建；控件的层级可以用文本（`.dui`）编写，带时间轴、路由和样式。
- **布局**沿着 Blink 和 Yoga 的思路实现，配有 UMG 形状的面板；Lex 布局族被移除。
- **移除**：根蓝图、`UDreamWidgetPresenterComponent`、世界空间射线检测源一族，以及那些恢复旧渲染器行为的设置和控制台变量。见[迁移](../upgrade/migration.md)里的“已经不存在的”一节。
