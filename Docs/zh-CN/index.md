---
title: "总览"
description: "DreamGUI 是 Unreal Engine 5.8 的 3D UI 插件：控件是挂在树上、带矩形、轴心和锚点的 UObject，由画布合批绘制，可以铺在屏幕上，也可以立在关卡里。"
---

DreamGUI 是 Unreal Engine 5.8 的 3D UI 系统。它把界面树建模为一棵 `UObject` 的树：每个控件有矩形、轴心和锚点，整棵树由一块画布（`UDreamCanvas`）合批绘制。这是 Unity uGUI 的形状，而不是 Slate 的形状。

同一棵树既可以画在屏幕上，也可以立在关卡里，从任意角度被看见和点击。一棵树就是一个控件蓝图（`UDreamWidgetBlueprint`），可以继承，也可以嵌进另一棵树；它的层级还可以写成一个 `.dui` 文本文件，并在可视化设计器里编辑。当前版本 1.1.0。

它和 UMG 的关系是“词汇沿用、结构不同”：控件、面板和属性的名字尽量沿用 UMG 的叫法，但对象模型、布局和绑定是 DreamGUI 自己的一套。它与 LGUI / LexUI 的关系是分叉，而不是直接替代；差异与来历见[它与 UMG、与上游有何不同](index.md#umg-and-lexui)。

<a id="at-a-glance"></a>

## 一眼看上去

```dui
class /Game/UI/WBP_Hello

Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)
    + Overlay {}

    Text Greeting {
        AnchorData.SizeDelta = (600, 60)
        Text     = "Hello, DreamGUI"
        FontSize = 32
        HAlign   = Center
        @slot HorizontalAlignment = Center
        @slot VerticalAlignment   = Center
    }
}
```

`Root` 锚定在四个角上、不留边，所以它铺满自己被加进去的东西；`+ Overlay` 让子节点叠在一起排布；`Greeting` 是一段 600 × 60 的文本，两行 `@slot` 是它向上一层 Overlay 提出的对齐要求。

把一个控件蓝图的 *Source File* 指向这个文件并编译，它就变成一个可以加到视口、也可以拖进关卡的类。完整步骤在[第一个界面](start/first-widget.md)。

<a id="object-model"></a>

## 对象模型

一个控件不是 `SWidget`，也不是 Actor 或 ActorComponent。`UDreamWidget` 继承自 `UObject`，带矩形、轴心和锚点，挂在另一棵 `UDreamWidget` 树上。外观、布局和行为都以组件或子对象的形式挂在控件上：

- `Visual`：画出来的东西，例如文本、图片、矩形块、网格；
- `LayoutContainer`：它怎样排布子节点，例如 Canvas、Overlay、VerticalBox；
- `LayoutSelf`：它在父容器里怎样被排布；
- `PanelSlot`：父面板为这个子节点保存的槽位；
- `Components`：挂在控件上的行为，例如 Canvas、输入、动画、样式与交互。

画布（`UDreamCanvas`）本身就是一个行为组件：它决定这棵树怎样被绘制，也决定它画在屏幕空间还是世界空间。它提供四种渲染模式：屏幕空间覆盖层、世界空间（UE 渲染器）、渲染目标，以及世界空间（DreamGUI 自己的渲染器）。屏幕 UI 的入口是 `UDreamUIBPLibrary` 的 `GetOrCreateScreenSpaceUIRoot` 与 `AddWidgetOfClassToViewport`；世界 UI 由 `ADreamWorldWidgetActor` / `UDreamWorldWidgetComponent` 承载。

布局被拆成测量和排布两个阶段，使用不可变的布局片段提交结果；布局容器是 UMG 形状的面板，而不是 Lex 时期的 FlexBox/Grid 一族。文本采用盒子优先的模型：先有作者给定的矩形，再把文字排进去，所以文字可以溢出盒子，并额外拥有 `Margin`、`LineHeightPercentage`、`WrapTextAt` 和 Best Fit 这些控制。这些取向在[控件](index.md#object-model)、[画布](features/rendering.md)与[布局](authoring/layout.md)里展开。

<a id="umg-and-lexui"></a>

## 与 UMG、LexUI 的关系

DreamGUI 的控件名字尽量沿用 UMG，但它不是 UMG 的包装层或换皮：`UDreamWidget` 是 `UObject`，视觉、布局容器、插槽与行为都挂在它上面；布局与文本也采用自己的模型。它保留了 UMG 式的控件蓝图和一些熟悉的命名，并提供一个把 UMG 控件嵌入 DreamGUI 的宿主组件。具体边界见[在 DreamGUI 中嵌入 UMG](features/umg-interop.md) 与[控件库](authoring/controls.md)。

DreamGUI 同时 fork 自 Lex Liu 的 LGUI / LexUI，而不是它的直接替代品。它重做了布局、设计器和若干运行时结构，旧的 LGUI / LexUI 资产需要按[升级旧版本与旧资产、源目录迁移](upgrade/migration.md)处理；项目按 MIT 许可证发布，上游署名保留在仓库的 `LICENSE` 中。

<a id="authoring"></a>

## 文本、设计器与 Widget Blueprint

`.dui` 是源码，不是资产。默认情况下，项目的源文件放在 `DreamSource/UI/`，插件的源文件放在插件目录的 `DreamSource/UI/`；旧项目里的 `DUI/` 仍然会被读取，两个目录同时存在时只读新目录。源文件的位置和路径解析规则见[项目布局](start/source-directory.md)。

只有继承自 `UDreamTextUserWidget` 的控件蓝图（或其 C++ 派生类）才能在类默认值里通过 `SourceFile` 指向一个 `.dui`。编译器从生成类的 CDO 读到这个路径，然后构建控件树；文件打不开、解析失败或者建树失败时，它会给出对应的 `DUInnnn` 诊断。解析失败不会清空已有的层级，下一次成功编译之前，设计器仍然显示上一版。

设计器与文本是同一个类的两个入口。设计器里的属性改动会写回 `.dui` 中对应的行；写回先以当前文本重建一棵参考树，再比较值和结构，所以没有变化的行不会被动到。不是每一种编辑都能在文本里找到一行：`if` 显示/隐藏的可见性、模板行和某些绑定或路由会被拒绝写回，并说明原因。`.dui` 在外部编辑器里保存后，已经加载的类会自动重编译；批量重建可以用工具栏或 `DreamUICompileWidgets` 命令，细节见[工作流](authoring/designer.md)与[文本写回](authoring/designer.md)。

`.dui` 能写出的东西不止节点和属性。`use` 引入另一个 `.dui` 组件；`props` 声明在生成类上暴露的值；`events` 和插槽让一个组件可以被子树填充；`rows` 把表格式数据展开成一组控件；`if` / `else`、`for` 与 `each` 写出条件和重复；绑定（`<-`、`<->`）把属性接到表达式或字段上，`viewmodels` 让多个控件共享数据源；`visual states` 描述焦点、质量之类的状态组与过渡；`timeline` 把关键帧动画定义在文件里。语言入口见[.dui 语言](authoring/dui.md)。

对于一个已经在 DreamGUI 设计器里手工搭好的控件蓝图，**Convert to Text**（或 `DreamUIConvertBlueprints` 命令）可以把它的层级、值、行为、面板、绑定、事件路由和动画导出为 `.dui`，并保留一个转换前的备份。它处理的是 DreamGUI 自己的 `UDreamWidgetBlueprint`；转换会在不能完整表达的地方先报告，确认后才继续。文本与类的关系、转换和损失检查见[设计器](authoring/designer.md)。

<a id="capabilities"></a>

## 能力全景

下面的分组按“用户要做的事”划分，而不是按源码模块划分。每个条目都指向对应的页面。

<a id="controls-layout-and-styles"></a>

### 控件、布局与样式

控件库分两层：`Dream*` 控件是在 C++ 中装配层级、并把自己需要的 `UI*` 行为挂上去的 `UDreamUserWidget` 子类；`UI*` 行为也可以单独挂在普通控件上。按钮、开关、单选、按键选择、滑块、数值框、进度条、Throbber、单行/多行文本输入、富文本、列表、平铺列表、树、滚动框、滚动条、Border、ExpandableArea、TabView、对话框、菜单锚点、下拉框、环形菜单都可以在这里找到。控件的层级是代码生成的，因此不能在编辑器里像 UMG 那样展开它改树；外观与行为入口是各自的属性和样式。

布局容器沿用 UMG 的名称，例如 CanvasPanel、Overlay、VerticalBox、HorizontalBox、GridPanel、UniformGridPanel、WrapBox、SizeBox、ScaleBox、SafeZone、ScrollBox、WidgetSwitcher、Border 与 MenuAnchor。它们都是挂在控件上的组件，所有面板共用同一个 `UDreamPanelSlot`。样式集中在 `F*Style` 结构体和 `UDreamUIStyleSheet` 数据资产中；`StyleSource` 选择项目样式表或控件自身的内联样式，命名的变体用于切换外观。

名称与 UMG 对齐的地方有表格可查：`Resources/UMGParity` 为每个 UMG 类记录哪些成员被保留、映射到另一个名字或类型、或者被有意拒绝，原因也写在表里。入口见[控件库](authoring/controls.md)、[样式](authoring/styles.md)、[UMG 对照](authoring/styles.md)与[布局](authoring/layout.md)。

<a id="input-and-events"></a>

### 输入、焦点与事件

输入系统以 `UDreamEventSystem` 为中心，配合屏幕/世界射线器和输入模块把指针事件送到控件。每个本地玩家拥有自己的指针、焦点与文本输入目标，所以分屏的第二个玩家也可以独立操作；鼠标、手指和脚本指针使用不同的 id 区间。C++ 或 Blueprint 可以在运行时设置输入模式、显示鼠标、锁定鼠标，以及查询每个玩家的控制器。

导航、焦点、模态与弹出层属于输入层。Tab 导航默认按层级顺序遍历，支持方向键、确认/返回键和手柄；模态与弹出层会限制焦点并在关闭后恢复；拖放、tooltip 和 action bar 由各自的子系统或组件负责。文本输入是一个独立问题：DreamGUI 的文本框不是 Slate 控件，所以字符需要通过 `UDreamGameViewportClient` 或自定义的 `InputChar` 路由到它所需的位置；不接时，文本框退回一张只对 US QWERTY 正确的键到字符的映射表并给出警告。更细的配置见[输入](features/input.md)与[安装](start/install.md)。

事件路由写在 `.dui` 里（`OnClicked -> HandleApply`），编译期会解析成 `EventBindings` 并挂到生成的类上；处理函数不在类上或签名不符时分别报 DUI6004 和 DUI6005。属性绑定用 `<-` 或 `<->`，其驱动方式取决于依赖：依赖完整且每一跳都能 FieldNotify 时订阅字段变化，否则每帧轮询。`viewmodels` 声明共享视图模型；`FieldNotify` 的 C++ setter 必须广播变化，绑定才能更新。相关页面是[事件与绑定](authoring/bindings.md)、[视图模型](authoring/bindings.md)与[控件蓝图](authoring/dui.md)。

<a id="text-and-fonts"></a>

### 文本、字体与本地化

文本由 `UDreamText` 绘制。它的属性覆盖溢出策略、边距、行高、换行宽度、自动换行、Best Fit 的最小字号、字形间距、下划线、删除线、富文本与语言。富文本支持粗体、斜体、下划线、颜色、字号、颜色与渐变、链接、内联图片、语言切换以及自定义样式；被过滤的标签会按字面显示。`UDreamRichTextBlock` 是建立在同一套文本能力上的控件。

字体是资产，而不是直接引用 `UFont`。距离场字体是默认选择，另外还有位图字体与 FreeType 渲染字体；距离场字体可以选单通道、多通道轮廓或 MTSDF，小字号文本可以从带 hinting 的 coverage 字形绘制，再由距离场精修。字体的回退列表、语言偏好、彩色 emoji（CBDT/CBLC、sbix、COLRv0）会影响实际的字形选择；据点和缺字会给出警告。ICU 数据随游戏打包，CJK、泰语、老挝语、高棉语与缅甸语使用不同的 ICU 预设，否则换行规则和语言切换会退化。文本生产流程可以预热已知字符串、测量一屏内的文本边界并把多语言字形预烘焙成 `.dgp` 字形包。入口见[文本](features/text.md)、[字体与打包](features/glyph-packs.md)、[文本生产](features/glyph-packs.md)。

<a id="animation-and-motion"></a>

### 动画、视觉状态与 Motion

动画有三条路。最简单的属性补间来自独立的 `DreamTween` 模块：`RenderOpacityTo`、`RenderOffsetTo`、`RenderScaleTo` 等函数操作控件的渲染变换，不改变布局；每个属性有 28 种命名缓动加曲线资源。控件动画由 `UDreamWidgetAnimation` 承载，可以存进资产并用 Sequencer 编辑，也可以由 `.dui` 的 `timeline` 块编译出来；后者由文件拥有，写 `timeline Name external` 才会把它交给资产和 Sequencer。运行时入口是 `UDreamUserWidget` 的 `PlayAnimation` 系列函数。1.1.0 起，同一对象、同一属性的新补间默认会替换旧补间；要并存就调用 `SetReplacesEarlierTweens(false)`。

`UDreamMotion` 面向的是界面之间的过渡：按 item 身份跟踪布局变化、弹簧、交错入场、共享元素投影和显式揭示。视觉状态（visual states）在组件层面把“焦点”“装备”“画质”这类独立状态组组合起来；每组由状态、过渡和触发器组成，可以绑定到 FieldNotify 属性或 view model，设置目标状态时会从当前状态平滑过渡；编辑器里可以预览结果，并把声明写回 `.dui`。相关页面是[动画](features/animation.md)、[Motion](features/animation.md)、[视觉状态](features/animation.md)与[时间线](features/animation.md)。

<a id="rendering-and-effects"></a>

### 渲染与效果

`DreamGUIRenderer` 是插件自己的渲染器：它通过视图扩展在场景之后绘制屏幕空间画布，也为世界空间画布提供 DreamGUI 渲染器后端；另一个世界空间后端把画布交给引擎管线，以便参与光照、后处理与遮挡。画布只遍历请求改变的控件，几何变化时就地打补丁，材质通过渲染线程代理传参而不是每个绘制调用创建材质实例。渲染目标画布由自己的渲染命令绘制；`OpenScreenBudgeted` 把屏幕创建拆分到多帧；图形管线可交给引擎的 PSO 预缓存。

效果覆盖 27 种混合模式、图层组（统一透明度、混合模式与遮罩）、裁切遮罩（矩形、椭圆、多边形、星形、环形与纹理遮罩，含反转与程序图案）、多停靠点渐变、渐变文本、图层样式（投影、外发光、内阴影、描边等）、背景效果（玻璃、模糊、像素化、调整层与风格化）、网格修改器、文字沿路径、Niagara 粒子和 HDR 输出。效果的具体支持取决于渲染后端：引擎世界空间后端不绘制背景效果，部分混合模式和组会降级；自定义材质只有走 `MF_DreamUI_Shade` 才会参与 DreamGUI 的裁切、遮罩和渐隐。入口见[渲染](features/rendering.md)、[混合与组](features/rendering.md)、[裁切遮罩](features/rendering.md)、[渐变](features/rendering.md)、[图层样式](features/rendering.md)、[背景效果](features/rendering.md)与[网格修改器](features/rendering.md)。

<a id="world-spatial-and-xr"></a>

### 世界空间、空间 UI 与 XR

世界空间 UI 沿用同一个控件类：把它拖进关卡就是 `ADreamWorldWidgetActor`，也可以把 `UDreamWorldWidgetComponent` 加到任意 Actor 上。组件可以选择渲染后端、设计尺寸、像素到世界的尺寸、轴心、排序与射线通道；世界空间的输入由世界射线器处理，通常不需要额外的 UI 设置。画布也可以只作为场景里的一面显示目标，由渲染目标提供内容。

空间 UI 进一步把交互区、标签和面板绑定到 Actor、Socket、骨骼或网格表面：空间锚点把位置与朝向对齐到这些目标；空间交互组件为区域生成可点击的世界面板；空间布局和标注求解器在主面板附近摆放标签或行动点；Smart World 则按距离在交互控件、合批图形与硬件实例之间切换，以支撑大量远处标记。屏幕空间标记由 `UDreamScreenWidgetComponent` 和 `UDreamScreenMarkerSubsystem` 管理，支持分屏与玩家视角。`DreamGUIXR` 模块提供面板、指针与表面组件：面板可以悬挂在手腕或空间中，指针支持射线、手指与注视，表面支持平面、圆柱、静态网格与立体层。XR 项目需要自行启用 OpenXR、头显驱动和厂商插件；插件不会在桌面项目里自动开启它们。相关入口见[世界空间](spatial/world-space.md)、[空间交互](spatial/world-space.md)、[空间布局](spatial/world-space.md)、[空间标注](spatial/world-space.md)、[Smart World](spatial/world-space.md)、[屏幕标记](spatial/world-space.md)、[XR 面板](spatial/xr.md)与[XR 输入](spatial/xr.md)。

<a id="editor-tools-and-automation"></a>

### 编辑器、自动化与 AI

设计器本身是 `.dui` 的前端：按矩形拾取、锚点与枢轴、框选、拖拽改父级、属性写回、事件路由生成和诊断都在这里；`DreamUI Source` 菜单负责选择源文件、创建起始文件、打开外部编辑器和重建。编译器把 `.dui` 诊断按阶段分成 `DUI1xxx`（词法）到 `DUI7xxx`（写回）的家族，`DUI8xxx` 是布局/预览工具给出的非编译诊断；完整列表见[诊断](diagnostics/index.md)。

工具链还包括 Component Studio（并排预览同一组件的两个实例，比较视口、尺寸、语言、输入设备与样本数据，步进动画并比较截图）、3D Designer（在关卡里摆放并对齐空间交互区）、Profiler（录制每帧的绑定、失效、批次与绘制决定，导出 JSON）、Runtime Inspector（从一次真实命中追到控件、事件路线与绑定）以及 DreamMCP 端点。DreamMCP 提供 `check`、`compile`、`diagnostics`、`lookup`、`layout`、`preview`、`info` 等动作，供外部代理检查和编译 `.dui`；它的本地端点、鉴权和启动方式见[DreamMCP](tools/mcp-scripting.md)。

工程化入口同样在插件里：`DreamUICompileWidgets` 可以从清单创建/重编译控件蓝图；`DreamUIConvertBlueprints` 把 DreamGUI 设计器搭建的控件蓝图转成 `.dui`；`DreamGUIReferenceDocs` 从反射生成 `Docs/Reference`；`DreamGlyphBake` 生成字形包；`DreamPsdImport` 导入分层设计稿。自动化测试按 preset 运行，Quick 覆盖 2986 项最低检查数、All 为 3303 项（1.1.0 的 floor），发布前还会有打包游戏的文字冒烟测试。脚本接口、Python 示例、AI 辅助和 VS Code 扩展分别见[脚本](tools/mcp-scripting.md)、[AI 辅助](tools/mcp-scripting.md)、[VS Code](tools/mcp-scripting.md)与[测试](tools/automation-tests.md)。

设计导入支持本地 Figma 导出和分层 PSD/PSB。Figma 侧需要 DreamGUI 的 Figma 选择导出插件，把选区或组件集导出为 `.fig`（或 Figma REST 选择结果），再通过 `DreamGUI Selection Export` 导入；PSD/PSB 自动图层、文本、效果和命名约定映射到 `.dui`、纹理与控件蓝图，重导入时可以预览冲突并在保留本地修改与采用设计之间选择，命令行入口是 `DreamPsdImport`。说明见[设计导入](tools/design-import.md)与[分层文档导入](tools/design-import.md)。

<a id="whats-new-in-1-1-0"></a>

## 1.1.0 的主要变化

1.1.0 于 2026-12-27 发布。这一版的重点在创作、工具与空间 UI：

- **创作面**：视觉状态、view model 绑定和字段通知订阅；Component Studio；`.dui` 的 `rows`、`@tag`、`@slot Size`、样式组合与 `+=`/`=` 事件路由；本地 Figma 导出和分层 PSD/PSB 导入。依据[1.1.0 发行说明](changelog/release-1-1-0.md)。
- **空间与 XR**：空间交互区、空间锚点、布局与标注求解器、Smart World、屏幕空间标记、XR 面板/指针/表面，以及 3D Designer。见[空间交互](spatial/world-space.md)与[XR 面板](spatial/xr.md)。
- **动效、文本与渲染**：Motion 的可重定位弹簧、按 item 身份的布局过渡和共享元素；按语言烘焙字形包、首帧文字绘制与增量排版；矩形实例化、27 种混合、遮罩与遮罩过渡、渐变与渐变文本、图层样式、背景效果、HDR、网格修改器与 Niagara 视觉。见[更新日志](changelog/index.md)与[渲染](features/rendering.md)。
- **工具与诊断**：Profiler、Runtime Inspector、DreamMCP、`DUI8001`–`DUI8010` 布局诊断、`OpenScreenBudgeted` 与 PSO 预缓存。见[工具](authoring/designer.md)。
- **升级要点**：默认源目录改为 `DreamSource/UI/`；`Create Dream Widget Of Class` 不再出现在蓝图菜单和 Python；同属性 tween 默认替换旧 tween；新建文本默认 `bRaycastTarget = false`；菜单外部点击默认穿透到下方控件。完整迁移步骤见[从 1.0.0 升级](upgrade/migration.md)。

<a id="versions-platforms-and-boundaries"></a>

## 版本、平台与边界

DreamGUI 1.1.0 面向 Unreal Engine 5.8，可以使用源码构建的引擎，也可以使用 Epic Games Launcher 安装的引擎。发行和验证目标在 Win64 上；发行版在 Editor、Development 与 Shipping 上通过 BuildPlugin，并用打包的 Development 游戏做文字冒烟对比。Mac、Linux 与 iOS 没有编译或运行过；Android arm64 与 Quest 3 的之前构建有过单独的手机和 OpenXR 冒烟测试，但不等同于完整自动化或 Shipping 验证；主机平台不在任何模块的允许列表中，专用服务器也没有构建过。完整的验证范围见[平台与状态](troubleshooting/platforms.md)。

运行时模块分为核心、渲染器、输入、控件、扩展、示例、Tween、XR 与 Niagara；编辑器与导入器在 `UncookedOnly` 模块里，测试在 Editor 模块里。项目 C++ 只需加入实际用到类型的模块，Build.cs 的对照表在[项目布局](start/source-directory.md)。源文件默认位于 `DreamSource/UI/`，旧 `DUI/` 仍会被读取；插件自带的 `Game.ini` 会把 `/DreamGUI` 加入始终 cook 的目录，避免显式包列表的 cook 丢失默认资源。

它的边界也值得明确：UMG 的控件、样式和绑定不能直接沿用，DreamGUI 有自己的一套控件库和使用 UMG 命名的对照表；LGUI / LexUI 的资产与类名需要按迁移指南重定向后再保存；文本输入、Slate 输入源、联机时 UI 只在本机创建等设置都有各自的前提。输入模式与联机部分的细节分别在[输入](features/input.md)、[安装](start/install.md)与[网络与多人游戏](features/multiplayer.md)中。

<a id="project-facts"></a>

## 项目信息

| | |
| --- | --- |
| 插件版本 | `1.1.0` · [发行说明](changelog/release-1-1-0.md) · [从 1.0.0 升级](upgrade/migration.md) |
| 引擎 | Unreal Engine `5.8`，源码引擎与 Epic 启动器安装版都可以 |
| 平台 | Win64 用于自动化与发布检查；Android 手机与 Quest 3 有单独的冒烟测试记录，见[平台](troubleshooting/platforms.md) |
| 运行时模块 | `DreamGUIRenderer`、`DreamGUI`、`DreamGUIInput`、`DreamGUIControls`、`DreamGUIExtensions`、`DreamGUISamples`、`DreamTween`、`DreamGUIXR`、`DreamGUINiagara` |
| `UncookedOnly` 模块 | `DreamGUIEditor`、`DreamGUIK2Nodes`、`DreamGUIPsd`、`DreamGUINiagaraEditor` |
| 编辑器模块 | `DreamGUITests` |
| 插件依赖 | `EnhancedInput`、`Niagara`、`SQLiteCore`；`DreamLoc` 可选 |
| 源文件 | `.dui`，位于项目或插件的 `DreamSource/UI/` 目录下（旧 `DUI/` 仍会被读取） |
| 项目设置 | *Project Settings ▸ Plugins ▸ Dream GUI*、*DreamUI*、*DreamGUI Editor* 与 *Dream Source ▸ UI* |
| 许可证 | MIT |
| 来历 | Lex Liu 的 [LGUI / LexUI](https://github.com/liufei2008/LGUI) 的分叉，不是它的直接替代品 |

<a id="chapters"></a>

## 文档导航

本手册按 9 章组织，每章下的页面可以直接翻。

- **开始使用**：[安装插件与配置项目](start/install.md) · [配置 Project Settings 与默认资源](start/settings.md) · [管理源目录与旧 DUI 目录](start/source-directory.md) · [配置键盘字符输入与输入模式](start/keyboard-input.md) · [创建第一个文本控件蓝图](start/first-widget.md)
- **编写界面**：[用 .dui 文本编写界面](authoring/dui.md) · [设计器与文本双向编辑](authoring/designer.md) · [布局容器、锚点与枢轴](authoring/layout.md) · [DreamUI 控件库](authoring/controls.md) · [控件样式与样式表](authoring/styles.md) · [事件路由、绑定与 ViewModel](authoring/bindings.md) · [把设计器搭建的控件蓝图转换成 .dui](authoring/convert-to-dui.md) · [控件树、停放与宿主](authoring/widget-tree.md) · [.dui 速查表](authoring/cheatsheet.md) · [界面预设](authoring/presets.md) · [构建块](authoring/building-blocks.md) · [起始界面](authoring/starter-screens.md)
- **交互、文本与动画**：[输入、焦点导航、拖放与弹层](features/input.md) · [文本排版、字体与富文本](features/text.md) · [字形包、字体排查与打包](features/glyph-packs.md) · [歌词](features/lyrics.md) · [动画：Tween、Timeline、Motion、视觉状态](features/animation.md) · [渲染、混合、遮罩、渐变与效果](features/rendering.md) · [自定义网格、精灵与图集](features/sprites-and-meshes.md) · [遮罩转场](features/mask-transitions.md) · [多人游戏与本地 UI](features/multiplayer.md) · [在 DreamGUI 中嵌入 UMG](features/umg-interop.md)
- **空间 UI 与 XR**：[空间 UI、世界空间与屏幕标记](spatial/world-space.md) · [XR 面板、指针与交互](spatial/xr.md)
- **编辑器工具与工程化**：[使用编辑器调试工具](tools/editor-debugging.md) · [DreamMCP、脚本与 VS Code 工作流](tools/mcp-scripting.md) · [导入 Figma 与 PSD 设计稿](tools/design-import.md) · [运行自动化测试与提交前检查](tools/automation-tests.md) · [属性的 meta 标签](tools/property-meta.md)
- **限制与排错**：[诊断、日志与排错入口](troubleshooting/diagnostics.md) · [打包、平台与已知限制](troubleshooting/platforms.md)
- **升级、迁移与卸载**：[升级旧版本与旧资产、源目录迁移](upgrade/migration.md) · [卸载、清理与残留](upgrade/uninstall.md)
- **版本记录**：[查阅 v1.1.0 相对 1.0.0 的变化](changelog/release-1-1-0.md) · [完整更新日志](changelog/index.md)
- **附录**：[API 参考](Reference/index.md) · [诊断码索引](diagnostics/index.md) · [贡献](contributing/index.md)

`/docs` 是本手册的总览；`/docs/diagnostics` 与 `/docs/reference` 是由代码与反射生成的参考页，随插件更新；`/docs/changelog` 保留完整版本记录。
