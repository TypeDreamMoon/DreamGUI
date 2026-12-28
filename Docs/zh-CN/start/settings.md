---
title: "配置 Project Settings 与默认资源"
description: "本页说明四个设置页各自的职责、写入的配置文件与主要默认值，以及默认资产、输入导航、文本与渲染选项的调整和验证方式。"
---

DreamGUI 的设置分布在四个项目设置页里。它们都是 `UObject` 的设置类，值保存在项目的 `Config/` 下，但落到不同的 ini 文件里。先把“哪个开关在哪一页、写进哪个文件”弄清楚，后面调默认资产、输入或渲染时就不会找错地方。

<a id="four-pages"></a>

## 四个设置页一览

| Project Settings 位置 | 设置类 | 写入文件 | ini 段名 |
| --- | --- | --- | --- |
| Plugins ▸ Dream GUI | `UDreamGUISettings` | `Config/DefaultDreamGUI.ini` | `[/Script/DreamGUI.DreamGUISettings]` |
| Plugins ▸ DreamUI | `UDreamUISettings` | `Config/DefaultEngine.ini`（`config=Engine`） | `[/Script/DreamGUI.DreamUISettings]` |
| Plugins ▸ DreamGUI Editor | `UDreamUIEditorSettings` | `Config/DefaultEditor.ini`（`config=Editor`） | `[/Script/DreamGUI.DreamUIEditorSettings]` |
| Dream Source ▸ UI | `UDreamUISourceSettings` | `Config/DefaultDreamSource.ini` | `[/Script/DreamGUI.DreamUISourceSettings]` |

几条使用规则：

- **Dream GUI 与 DreamUI 是运行时设置。** 它们都在被使用的地方读取，运行时修改后从下一帧起生效（标注了 `ConfigRestartRequired` 的编辑器项除外）。但它们是“没人指定时的兜底”：画布自带 `DefaultMaterial`、控件自带字体或样式时，不会读这里。
- **DreamGUI Editor 只影响编辑器。** 设置类声明为 `IsEditorOnly`，存进 `DefaultEditor.ini`，对打包后的游戏没有影响。
- **Dream Source 的页名是 `UI`，分类是 `Dream Source`。** 它只有 `SourceDirectory` 一项，保存项目 `.dui` 源码的位置。本页只说到入口，目录解析、旧 `DUI/` 与迁移完整放在[管理源目录与旧 DUI 目录](source-directory.md)。
- **直接在 ini 里改也是受支持的。** 手动编辑时使用上表的段名和属性名；默认资源路径写成 `(Path="...")` 或等价的软对象路径字符串。改 `bEnableDreamMCPEndpoint` 后需要重启编辑器。

<a id="dream-gui-settings"></a>

## Dream GUI 设置页

这一页管默认材质与资产、事件系统 Actor、屏幕创建预算、小字文本选项、输入与导航、提示与模态，以及编辑器里的一些预设库。

<a id="default-materials"></a>

### 默认材质

| 设置 | 默认值 | 用途 |
| --- | --- | --- |
| `DefaultUIMaterial` | `/DreamGUI/Materials/DreamUI_ImageAndFont.DreamUI_ImageAndFont` | 图片、位图字体与 SDF 文本的默认材质 |
| `DefaultRectBlockMaterial` | `/DreamGUI/Materials/DreamUI_RectBlock.DreamUI_RectBlock` | `UDreamRectBlock` 的默认材质 |
| `RenderTargetMaterial` | `/DreamGUI/Materials/DreamUI_RenderTargetMaterial.DreamUI_RenderTargetMaterial` | 控件通过渲染目标绘制时使用的材质 |
| `TextEffectPresetMaterials` | 空 | 距离场字体材质选择器里列出的预设材质，按数组顺序显示 |

只有在画布或控件没有自己指定材质时才会用到这些值。`TextEffectPresetMaterials` 默认是空数组；想要项目自己的文字效果预设，直接往这个数组里加材质。

<a id="default-assets"></a>

### 默认资产

| 设置 | 默认值 | 用途 |
| --- | --- | --- |
| `DefaultFont` | `/DreamGUI/DefaultFont_DistanceField.DefaultFont_DistanceField` | 没有单独指定字体的 `UDreamText` 使用的字体 |
| `DefaultWhiteSolidSprite` | `/DreamGUI/DreamUIPreset_WhiteSolid.DreamUIPreset_WhiteSolid` | 纯白填充精灵，`UDreamSprite` 的默认外观 |
| `DefaultFrameRectSprite` | `/DreamGUI/DreamUIPreset_Rect_Sprite.DreamUIPreset_Rect_Sprite` | 九宫格边框精灵 |
| `DefaultWhiteSolidTexture` | `/DreamGUI/Textures/DreamUIPreset_WhiteSolid.DreamUIPreset_WhiteSolid` | 纯白填充精灵背后的纹理，也用于需要单个白色像素的地方 |
| `DefaultRectBlockData` | `/DreamGUI/DefaultRectBlockData.DefaultRectBlockData` | `UDreamRectBlock` 的默认数据资产 |
| `NavigationSelectionClass` | `/DreamGUI/Controls/BP_NavigationSelectionInputHandler.BP_NavigationSelectionInputHandler_C` | 显示导航输入当前选中控件用的控件类 |
| `DefaultStyleSheet` | 未设置 | 项目的控件样式表；留空是受支持的状态，控件退回各自样式结构体的 C++ 默认值（内置主题） |

这些资产都挂在原生 CDO 的软路径上，不构成 cook 依赖；插件自带的 `Config/Game.ini` 把 `/DreamGUI` 加入 `DirectoriesToAlwaysCook`，所以显式包列表的 cook 也会捎带它们。如果某个路径写错，加载时会经 `LoadSetting` 在日志里点名设置项和路径（`failed to load`）；留空则记一条 `is not set` 警告。

<a id="event-system-actor"></a>

### 事件系统 Actor

`EventSystemActorClass` 决定“需要事件系统而关卡里没有”时自动生成的 Actor，默认是 `/Script/DreamGUIInput.DreamStandaloneInputEventSystemActor`（独立输入的原生预设，AutoReceiveInput 加直接按键绑定，开箱即用）。

项目使用 EnhancedInput 时，应把它指向插件自带的 **`/DreamGUI/Blueprints/DreamEventSystemActor_EnhancedInput`**，而不是原生类。原生 EnhancedInput Actor 的 mapping context 与鼠标动作是故意留空的，直接指过去会生成一个收不到任何点击的事件系统，屏幕输入随即失效；那个蓝图是原生类的数据子类，填好了 `IMC_DreamUIInputContext` 和四个 `IA_*` 动作。改用 Slate 输入源时，预设 Actor 会自动让位，不会重复收输入。

<a id="screen-creation-budget"></a>

### 屏幕创建预算

| 设置 | 默认值 | 范围与含义 |
| --- | --- | --- |
| `CreationBudgetMs` | `2.0` | `0.1`–`16`；一个世界的屏幕创建请求每帧共享的最少游戏线程时间（毫秒） |
| `CreationFrameTargetMs` | `33.3` | `0`–`100`；每帧最多填到多少帧时间，`0` 表示关闭，只用上一条的固定预算 |

两个值配合使用：有帧目标时，创建请求会花掉上一帧游戏线程剩余的时间（留一点余量），但不少于 `CreationBudgetMs`、也不超过目标的一半；`33.3` 大致对应 30 帧以上的开页速度。想彻底关掉分帧就只把 `CreationFrameTargetMs` 设为 `0`。

<a id="text"></a>

### 文本

这一组管的是距离场小字在屏幕上的清晰度，属于全局兜底；字体或文本可以各自覆盖。

| 设置 | 默认值 | 含义 |
| --- | --- | --- |
| `bSmallTextCorrection` | `true` | 给 24 像素/em 以下的小号距离场文字做字干加粗与对比度补偿（类似 FreeType 的 stem darkening） |
| `bSmallTextCoverage` | `true` | 小号屏幕文本改用带 hinting 的 coverage 字形绘制，而非距离场 |
| `SmallTextMaxPixelSize` | `20.0` | 使用 coverage 字形的像素/em 上限；字体或文本可覆盖 |
| `SmallTextContrast` | `1.0` | coverage 字形的对比度系数（`0`–`8`，接近 Skia 的文本对比度） |
| `SmallTextEffectFace` | `Auto` | 带描边、发光或底衬的小字用哪种字面绘制 |
| `SmallTextRepaintBudgetPerFrame` | `512` | 一帧允许把多少个文本重绘到 coverage 字形（`1`–`4096`） |
| `bFieldTextCorrection` | `false` | 对 `SmallTextMaxPixelSize` 以上的距离场文字也应用同样补偿 |

控制台变量 `DreamGUI.Text.SmallTextCoverage` 可以临时覆盖项目选择：`-1` 跟随项目设置，`0` 强制关闭，`1` 强制使用字体原本的选择。文本的排版、字体与回退细节见[文本排版、字体与富文本](../features/text.md)。

<a id="input"></a>

### 输入

| 设置 | 默认值 | 含义 |
| --- | --- | --- |
| `bUseSlateInputSource` | `false` | 从 Slate 输入预处理器而不是预设 Actor 的控制器绑定听输入，在任何输入模式下都有效 |
| `SlateInputConsumePolicy` | `Never` | Slate 输入源开启时，UI 从游戏那里留下什么：`Never`、`WhenOverUI`、`WhenHandled` |
| `SlateInputStickScrollSpeed` | `1500.0` | 右摇杆推满时滚动聚焦内容的速度（画布单位/秒） |
| `bMenusConsumeOutsideClick` | `false` | 点击打开菜单或下拉之外的位置时，关闭后这次按下是否被吞掉；`false` 表示继续穿透到下方控件 |
| `InputModeWithoutScope` | `All` | 玩家没有活动导航作用域时，按键与手柄能做什么 |
| `bHideCursorOnGamepad` | `true` | 玩家使用手柄时隐藏光标，回到鼠标时恢复（仅在 DreamGUI 自己显示光标的 UI-only 模式下） |
| `bFocusVisibleOnlyFromKeys` | `true` | 只有按键或手柄把焦点移上去时才画焦点外观，鼠标点击不画（类似 `:focus-visible`） |
| `bUsePlatformAcceptBack` | `true` | 把平台自己的确认/返回键并入 `ConfirmKeys` / `BackKeys`（Switch 等会交换键位的平台） |
| `bAutoVirtualCursorOnGamepad` | `false` | 物理设备是手柄时自动显示虚拟光标 |
| `VirtualCursorSpeed` | `1200.0` | 摇杆推满时虚拟光标的速度（视口像素/秒） |
| `VirtualCursorClass` | 空 | 虚拟光标绘制的控件类；空时画内置方块 |

`SlateInputConsumePolicy` 与 `SlateInputStickScrollSpeed` 只在 `bUseSlateInputSource` 打开时有意义。`bMenusConsumeOutsideClick` 是 1.1.0 的变更点：默认 `false`，菜单或下拉在外部点击关闭后，这次按下继续落到下方控件；设为 `true` 可以恢复旧的“只关菜单、吞掉这次点击”行为。单个下拉还能用 `UUIDropdown::bUseInteractionBlock` 单独强制留下这次按压。Slate 输入源与输入模式的完整说明见[配置键盘字符输入与输入模式](keyboard-input.md)和[输入、焦点导航、拖放与弹层](../features/input.md)。

<a id="navigation"></a>

### 导航与按键

| 设置 | 默认值 | 含义 |
| --- | --- | --- |
| `bTabNavigation` | `true` | Tab / Shift+Tab 在控件间移动焦点 |
| `TabOrder` | `Hierarchy` | Tab 遍历顺序的依据 |
| `bTabWrapsAtScreenEnd` | `true` | 走到屏幕最后一个控件后回绕到第一个（弹层与对话框总是回绕） |
| `bTabStartsTextEdit` | `true` | Tab 落到文本框时直接开始编辑并选中文本 |
| `ConfirmKeys` | `Enter`、`SpaceBar`、`Gamepad_FaceButton_Bottom` | 确认当前焦点 |
| `BackKeys` | `Escape`、`Gamepad_FaceButton_Right` | 没有绑定动作时表示“返回” |
| `DirectionKeys` | 方向键、Tab、十字键、左摇杆 | 按方向移动焦点 |
| `PageKeys` | `PageUp` / `PageDown`、左右扳机 | 按整屏滚动焦点所在容器 |
| `ExtentKeys` | `Home` / `End` | 把焦点所在容器滚到头或尾 |
| `PreviousTabKeys` / `NextTabKeys` | 左肩键 / 右肩键 | 切换当前 TabView 的页签 |

这些数组都可以在设置页里直接增删。确认键与返回键在运行时还会并入平台自己的键位（受 `bUsePlatformAcceptBack` 控制）。

<a id="tooltip-modal-cursor"></a>

### 提示、模态与虚拟光标

提示（tooltip）属于 `UDreamGUISettings` 的 `Tooltip` 分类：`TooltipDelaySeconds` 默认 `0.5` 秒，`TooltipOffset` 默认 `(18, -22)`（相对指针，X 向右、Y 向上），`TooltipMaxWidth` 默认 `420`，`TooltipFontSize` 默认 `14`。

模态遮罩颜色 `ModalScrimColor` 默认 `FColor(0, 0, 0, 160)`。虚拟光标的三项见上一节的输入表；它只在用户没有指针的导航场景里使用，需要时也能用 `ActivateVirtualCursor` 手动开启。

<a id="dream-gui-editor-switches"></a>

### 编辑器相关开关

- **`bEnableDreamMCPEndpoint`** 默认 `true`，只存在于编辑器构建里，带 `ConfigRestartRequired`：编辑器启动时决定是否开放本机 DreamMCP 端点（只绑 `127.0.0.1`，带 token）。改完要重启编辑器；由 DreamMCP 自己拉起的 host 不读取这一项。入口和鉴权见[DreamMCP、脚本与 VS Code 工作流](../tools/mcp-scripting.md)。
- **`PresetControlFolder`** 默认 `/DreamGUI/Controls/`：插件自带控件类的 Content 目录，预设菜单与调色板用它来避免预设重复出现。
- **`ProjectSwatches`**：设计器的项目调色板色板，所有作者共享同一组颜色。
- **`StylePresets`** / **`EffectPresets`**：以文本保存的图层样式预设与效果预设（键是名字，值是 `.dui` 行）；设计器的预设库会把它们和样式预设资产并排展示。
- **`GradientPresets`**：富文本 `<gradient=Name>` 按名字查找的 CSS 渐变定义。

这些文本预设属于“编辑器预设”，但在 `DefaultDreamGUI.ini` 里，跟着这批设置一起走。

<a id="dreamui-settings"></a>

## DreamUI 设置页

这一页管运行时、图集、渲染、字形，以及暂停与时间膨胀。

<a id="runtime-and-atlases"></a>

### 运行时与图集

- **`ParkedWidgetLifetimeSeconds`** 默认 `0.0`：创建后一直没加进视口的控件，超过这个秒数就会被报告并销毁。`0` 关闭这项开发期泄漏检测；排查泄漏时打开，发布时保持 `0`。
- **`DefaultAtlasSetting`**：精灵/字体图的默认图集设置，默认 `AtlasTextureMaxSize = 2048x2048`、`AtlasTextureUseSRGB = true`、`AtlasTextureFilter = TF_Trilinear`、`SpaceBetweenSprites = 2`。
- **`AtlasSettingForSpecificPackingTag`**：按 `PackingTag` 覆盖默认图集设置。

<a id="rendering"></a>

### 渲染

| 设置 | 默认值 | 说明 |
| --- | --- | --- |
| `PriorityInSceneViewExtension` | `0` | DreamUI 渲染器的场景视图扩展排序；数值越大越靠前 |
| `AutoBatchThreshold` | `0.01` | 判断一个元素在画布相对空间里是否算 2D（可合批）的阈值 |
| `bFrustumCulling` | `false` | DreamGUI 渲染器的视锥裁剪 |
| `bUseBuiltInUIShader` | `true` | 没有自定义材质的控件用内置 shader 绘制；只对 DreamUI 渲染器的画布（ScreenSpaceOverlay、RenderTarget、WorldSpace-DreamUI）生效，文字效果（描边、底衬、发光、MTSDF）需要它 |
| `AntiAliasingMethod` | `None` | DreamUI 渲染器的抗锯齿方式：`None` 或 `MSAA` |
| `MSAASampleCount` | `Four` | MSAA 采样数（`1`/`2`/`4`/`8`）；当前 RHI 不支持 MSAA 时自动退回并告警一次 |
| `bEdgeAntiAliasing` | `true` | 非文本元素（多边形、圆环、圆角或旋转过的图片等）的几何描边抗锯齿；MSAA 开启时自动让位 |

`AutoBatchThreshold` 只影响 2D 元素的合批判断——3D 元素几乎无法做重叠检查，最多只能与绘制列表中的最后一个绘制调用合批。`bUseBuiltInUIShader` 关闭后所有画布都走材质；UE 渲染器的世界空间画布始终使用材质。

<a id="text-and-glyphs"></a>

### 文本与字形

| 设置 | 默认值 | 说明 |
| --- | --- | --- |
| `bAsyncGlyphRasterization` | `true` | 帧内完整质量预算用完后，把轮廓距离场放到工作线程生成 |
| `bImmediateGlyphPreview` | `true` | 可见文本首次绘制就出墨：冷轮廓先用临时标量距离场放在最终图集格，再由工作线程原位精修 |
| `AsyncGlyphSyncBudgetPerFrame` | `24` | 一帧最多在游戏线程生成多少个新字形，其余交给工作线程 |
| `AsyncGlyphSyncBudgetMs` | `2.0` | 一帧花在完整字形生成上的游戏线程时间上限（毫秒）；`0` 只按数量限制 |
| `AndroidAsyncGlyphSyncBudgetPerFrame` | `0` | Android（含 Quest）的同步字形配额；`0` 表示全部交给工作线程 |
| `CoverageGlyphSyncBudgetPerFrame` | `48` | 一帧最多在游戏线程光栅化多少个小字 coverage 字形 |
| `MaxFontAtlasSlices` | `8` | 一个字体的字形图集最多能长到多少个 Texture2DArray 切片（`1`–`64`，受 RHI 上限钳制） |
| `MaxCoverageCells` | `4` | 字体的 coverage 字形可借用的图集格数上限（`1`–`32`），与距离场字形共用格子池 |

图集只会增长（rect-packed 图集不能无损回收单个格），达到 `MaxFontAtlasSlices` 后整块缓存被丢弃并按需重建；看到反复冲洗时可以调大这个值、调大图集纹理，或者减少不同的字号。字形包、默认字体与打包注意事项见[字形包、字体排查与打包](../features/glyph-packs.md)。

<a id="game-pause-and-time-dilation"></a>

### 暂停与时间膨胀

| 设置 | 默认值 | 说明 |
| --- | --- | --- |
| `bScreenSpaceUIAffectByGamePause` | `false` | 屏幕空间 UI 是否受游戏暂停影响 |
| `bScreenSpaceUIAffectByTimeDilation` | `false` | 屏幕空间 UI 是否受时间膨胀影响 |
| `bWorldSpaceUIAffectByGamePause` | `true` | 世界空间 UI 是否受游戏暂停影响 |
| `bWorldSpaceUIAffectByTimeDilation` | `true` | 世界空间 UI 是否受时间膨胀影响 |

默认把屏幕空间 UI 当作不受暂停与慢动作影响的界面层，而世界空间 UI 跟着场景走；需要反过来时再改。

<a id="dreamgui-editor-settings"></a>

## DreamGUI Editor 设置页

只影响设计器，写入 `Config/DefaultEditor.ini`：

| 设置 | 默认值 | 说明 |
| --- | --- | --- |
| `bDrawHelperFrame` | `true` | 在选中的 UI 元素上画辅助框 |
| `bShowLayoutDebugVisualization` | `false` | 显示选中控件的测量、排布、插槽、归属与裁剪诊断 |
| `bShowDesignResolutionGuides` | `false` | 在设计器画布上叠加常见设备分辨率参考线 |
| `bDrawSelectableNavigationVisualizer` | 瞬态、不落盘 | 画导航可视化辅助 |

前三项分别对应选中元素的辅助框、布局调试可视化与分辨率参考线；`bDrawSelectableNavigationVisualizer` 是编辑器里的临时可视化状态，不写进 ini。

<a id="dream-source-settings"></a>

## Dream Source 设置页

只有一项：`SourceDirectory`，默认 `DreamSource/UI`，相对于项目目录。入口是 **Project Settings ▸ Dream Source ▸ UI**，写入 `Config/DefaultDreamSource.ini` 的 `[/Script/DreamGUI.DreamUISourceSettings]` 段（`SourceDirectory=(Path="DreamSource/UI")`）。空值或绝对路径会被当作默认 `DreamSource/UI` 处理。

这一项管项目的 `.dui` 源根；插件的源根不可配置。目录的解析顺序、旧 `DUI/` 的回退、迁移通知与生成文件，统一见[管理源目录与旧 DUI 目录](source-directory.md)。

<a id="edit-and-verify"></a>

## 修改与验证

在编辑器里改设置：打开对应项目设置页，修改后保存；运行时设置下一次使用时生效，编辑器设置随设计器刷新。直接改 ini 时，关闭编辑器后编辑对应文件；两个运行时设置类是在使用时读取的，`bEnableDreamMCPEndpoint` 需要重启。

验证建议按用途各挑一条：

- **默认资产**：新建一个没有任何自定义材质/字体的屏幕，确认能正常绘制；若 UI 空白，先看日志里有没有 `LoadSetting` 的 `failed to load` 或 `is not set`。
- **事件系统 Actor**：在空关卡里用蓝图 `Create Dream Widget` + `Add to Viewport` 创建一个带按钮的屏幕，PIE 里点击按钮确认有响应。使用 EnhancedInput 的项目如果点不动，检查 `EventSystemActorClass` 是否指向 `DreamEventSystemActor_EnhancedInput`。
- **输入与导航**：PIE 里按 Tab 看焦点是否移动，检查 `bTabNavigation`、`ConfirmKeys`、`BackKeys`；菜单外点击的穿透行为由 `bMenusConsumeOutsideClick` 控制。
- **文本**：屏幕上放一屏 16 px 的中文与英文，观察首帧文字是否直接出现、笔画是否清晰；`bImmediateGlyphPreview` 与 `bSmallTextCoverage` 决定观感。
- **源目录**：在 Dream Source 页确认路径，随后检查 `DefaultDreamSource.ini` 的值和编辑器实际读取的目录是否一致。
