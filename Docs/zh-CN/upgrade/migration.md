---
title: "升级旧版本与旧资产、源目录迁移"
description: "按资产保存的版本走完升级：1.0.0 到 1.1.0 的重建与行为检查、2.x 到 1.0.0 的临时 CoreRedirects 与重存、LGUI/LexUI 迁移，以及把旧 DUI/ 迁到 DreamSource/UI/ 的步骤和验证。"
---

升级的第一步是确认资产由哪个版本保存，而不是直接替换插件。**1.0.0 是首个公开版本**；更早的 2.0.0、2.1.0 和单模块的 1.x 都是开发版。插件描述符里的整数 `Version` 在 2.1.0 是 3、1.0.0 是 100、1.1.0 是 110。当前发布版本是 1.1.0，面向 Unreal Engine 5.8。

| 上次保存资产的版本 | 阅读顺序 |
| --- | --- |
| 1.0.0 | 先做[从 1.0.0 升级到 1.1.0](#from-1-0-0-to-1-1-0) |
| 2.1.0 | 先做[从 2.x 到 1.0.0](#from-2-x-to-1-0-0) 的临时 CoreRedirects 与重存，再做 1.0.0 → 1.1.0 |
| 2.0.0 | 先读[从 2.0 升级](#from-2-0)，到 2.1.0，再依次做 2.1.0 → 1.0.0 和 1.0.0 → 1.1.0 |
| LGUI、LexUI 或单模块 1.x 开发版 | 先做[从 LGUI 或 LexUI 迁移](#from-lgui-lexui)，再继续后面的步骤 |

动手前把项目提交到版本控制，或复制一份。升级不会自动回退：用新插件打开后，第一次保存会把新类型名写进资产，保存过的新版本资产也无法被旧版本读取。源目录、字段位置与 `.dui` 文本请和控件蓝图一起纳入版本控制，下面任何一步出错都可以回退重来。

<a id="from-1-0-0-to-1-1-0"></a>

## 从 1.0.0 升级到 1.1.0

<a id="rebuild-and-recompile"></a>

### 重建与重新编译

1. 把每个控件蓝图和它的 `.dui` 源文件一起纳入版本控制。关闭编辑器，把插件更新到 `v1.1.0`，重新生成项目文件，并重新编译编辑器目标。
2. 用 1.0.0 保存的资产保留原类型名，不需要重定向表；打开项目后重新编译受影响的控件蓝图。
3. 检查源目录：默认已改为 `DreamSource/UI/`。只有 `DUI/` 的项目仍能使用；两者同时存在时只读 `DreamSource/UI/`，要合并后删除旧目录（详见[源目录迁移](#source-directory-migration)）。
4. 用项目支持的每种输入设备（鼠标、键盘、触摸、手柄；有分屏就分别测玩家）测试同一个界面。新增的 `viewmodels` 块、成员路径、`+=` 和 `=` 事件路由与旧语法可以并存。

**只重新编译还不够。** 绑定驱动、文本命中、列表选择、菜单外点穿透这些变化发生在运行期或重新编译之后，要按下一节逐项确认。完整变更清单位于[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)。

<a id="behavior-checks-1-0-0-to-1-1-0"></a>

### 需要逐项检查的行为变化

| 主题 | 1.1.0 的行为 | 需要做的事 |
| --- | --- | --- |
| FieldNotify 绑定 | 完全由 FieldNotify 变量驱动的绑定在重编译后改为订阅通知，不再每帧求值；C++ 里给这些变量赋值但不广播的 setter 不再带动界面更新 | 用 `DREAM_VM_SET` 或 `BroadcastFieldValueChanged` 广播；`DreamUI.Binding.Dump` 看每个绑定如何驱动，`DreamUI.Binding.ForcePoll 1` 暂时把轮询放回来做对照 |
| 文本命中 | 新建文本默认 `bRaycastTarget = false`，与 UMG 文本一样让指针穿透；旧版本保存的文本按对象版本保持 `true`；`.dui` 重编译会重建文本，所以它自己也丢掉了旧默认值 | 本身要处理按下的标签、链接、行标题在 `.dui` 里显式写 `bRaycastTarget = true` |
| 菜单与下拉的外点 | 按下菜单或下拉外的位置会先关闭它，再继续传给下方控件（按钮被点击、输入框开始编辑）；`UUIDropdown::bUseInteractionBlock` 现在默认关闭并把决定权让给项目设置 | 需要旧行为时在 **Project Settings ▸ Plugins ▸ Dream GUI** 打开 `bMenusConsumeOutsideClick`；个别下拉需要保留按下的，单独打开 `bUseInteractionBlock` |
| 多选列表/平铺/树 | 普通点击只选一行；Ctrl（Mac 为 Cmd）切换行；Shift 选范围；手指轻点只加选、不取消其他行；手柄确认等同于普通点击 | 靠手柄逐项确认来累积多选的界面要自己维护集合（`OnItemClicked` 中切换，用 `SetSelectedIndices` 恢复） |
| 触摸拖动 | 列表、平铺、树在 `bAllowDragging` 下默认用 `FingerDrag = ScrollList`，手指拖动滚动列表；滑块轨道要拖动一段后才改值；手指不显示 tooltip | 需要拖行时设 `FingerDrag = PickUpRow`；触屏滑块让玩家拖手柄；要长按显示 tooltip 的触屏游戏在长按处理里调用 `UDreamUITooltipSubsystem::ShowTooltipFor` |
| 旋转框 | 获得焦点的 `UDreamSpinBox` 保留方向键，上/右增加、下/左减少，每次按压提交一次 | 原本用方向键离开旋转框的界面改用 Tab、十字键或摇杆；`NativeOnKeyDown` 的 C++ 子类调用 `Super` |
| 禁用控件与链接 | 禁用控件上的按压会传给周围最近的可用控件；带 `UUITextHyperlink` 的文本中每个链接都是焦点停靠点 | 若面板依赖禁用控件吞掉按压，给面板处理器加检查或用 `UUIEventBlocker` 包住；旧顺序可在该文本上关闭 `bLinksAreFocusStops` |
| 分屏 | 每个本地玩家的屏幕只占自己在视口里的部分，锚点和缩放器基于这块尺寸；不再铺满整个视口、再压缩进各自矩形 | 为整个视口设计的像素定位布局会落进玩家区域；改为相对屏幕锚定并设尺寸，或检查是否需要 `UDreamCanvas::SetViewportPlayerIndex` |
| 弹出层 | 从世界面板或渲染目标画布打开的菜单/下拉留在该面板根画布之上，按面板裁剪与透视绘制，外部按下时关闭 | 依赖列表平铺在 HUD 上的游戏改从屏幕空间控件打开；不用再按屏幕根查找它们 |
| 补间 | 属性补间默认替换同对象同属性上更早的补间（`bReplacesEarlierTweens = true`）；`UDreamTweenerSequence` 内不受影响 | 需要共存的（例如悬停呼吸循环）调用 `SetReplacesEarlierTweens(false)` |
| 滚动与列表复用 | 固定尺寸的复用视图大幅跳转时跳过从未可见的中间项；循环视图仍逐行遍历 | 依赖每个中间项都执行赋值回调时设置 `DreamGUI.Scroll.SkipUnseenLines 0`，或把操作移出行回调 |
| 渐变 | 矩形渐变色标改由 `BodyGradient` / `BorderGradient` 表达；旧的 `SetBodyGradientColor` 等两色 setter 已弃用但仍工作；径向渐变的椭圆随 `Angle` 旋转 | 新代码用 `SetBodyGradient` / `SetBorderGradient`；检查依赖旧径向角度或两色补偿的画面 |
| 文本首绘 | 可见文本第一遍立即出墨，后台再精修同一图集格；**Immediate Glyph Preview** 默认开启 | 需要逐字出现时显式写动画；检查字形同步预算相关设置 |
| 蓝图与脚本 | `Create Dream Widget Of Class` 从蓝图菜单和 Python 中移除，旧图仍能编译；调色板分类名改读 `DreamUIPaletteCategory`；Add Component 拒绝不允许的组件；线框缩略图到下次保存才更新 | 新图用 **Create Dream Widget**；Python 把 `create_dream_widget_of_class` 换成 `add_widget_of_class_to_viewport` 或自行从 C++ 暴露的函数；扩展代码改分类名，特殊组件用 `FDreamUIComponentSupport` 注册 |

`DUI4005` 现在会对文本和槽位给出正确的对齐名；设计器 palette 按用途分组，布局设置排在外观设置前。其余细节与修复见[版本记录](../changelog/index.md)。属性绑定的写法与驱动规则见[事件路由、绑定与 ViewModel](../authoring/bindings.md)，输入相关见[输入、焦点导航、拖放与弹层](../features/input.md)。

<a id="verify-1-1-0"></a>

### 升级到 1.1.0 的验证

1. 编辑器目标重建成功，项目能打开，受影响的控件蓝图编译无错误。
2. 所有处理 C++ FieldNotify 成员赋值的路径都发送通知；`DreamUI.Binding.Dump` 里关键绑定显示为订阅；打开 `ForcePoll 1` 时显示的值与关闭时一致。
3. 每个自己接收按下的 `.dui` 文本都写了 `bRaycastTarget = true`；按钮上的装饰标签不再拦截悬停和点击。
4. 菜单、下拉、多选列表、触摸拖动、旋转框与分屏在你支持的设备上逐项测过；需要旧行为的地方已经设好项目开关或控件属性。
5. 同时运行的补间按预期共存或替换；渐变与文字首绘没有出现画面回归。
6. 蓝图/脚本中不再有 `Create Dream Widget Of Class` 的依赖；源目录提示符合预期。

<a id="from-2-x-to-1-0-0"></a>

## 从 2.x 到 1.0.0：临时 CoreRedirects 与重存

从 2.1.0 到 1.0.0 没有任何类型改名，2.1.0 按当前类型名保存的资产可以直接加载；1.0.0 新增的 `.dui` 能力也是与旧语法并存的新语法。唯一必须处理的是 **1.0.0 起插件不再携带 CoreRedirects**：2.1.0 在 `Config/DefaultDreamGUI.ini` 里带了 763 条，1.0.0 一条都不带，这个文件也被移除。

<a id="assets-needing-resave"></a>

### 哪些资产需要重存

只靠其中某条 redirect 才能加载的资产要重存，例如：

- 按 LGUI 或 LexUI 的类型名保存的资产；
- 早期单模块 1.x 构建保存的资产；
- 模块拆分之前保存的资产；
- 控件或事件改名之前保存的资产。

这些资产如果直接用 1.0.0 打开，引用旧类型的部分会丢失。2.1.0 之后没有改名，所以 2.1.0 的 redirect 块可以原样借给 1.0.0 使用，用完就删。

<a id="resave-steps"></a>

### 重存步骤

1. 从 2.1.0 的 `Config/DefaultDreamGUI.ini`（提交 `3049561a`）复制 `[CoreRedirects]` 段，贴进项目的 `Config/DefaultEngine.ini`。项目里如果已有更旧的副本，先删掉再放，避免同一旧名指向两个不同新名。
2. 用 1.0.0 打开项目，把每个使用 DreamGUI 的资产重存一遍：在编辑器中打开后 *File ▸ Save All*，或对内容运行 `ResavePackages` commandlet。重存会把当前类型名写进资产。
3. 从 `Config/DefaultEngine.ini` 删除该段，重启编辑器，确认资产仍能加载。没有需要重存的资产（项目一开始就在 2.1 上，或已经重存过）时这三步都可以跳过。

> 不要把这个 redirect 段留在项目里当作兼容层；1.0.0 起插件不保留自己的副本，留着会在下一次版本变化时变成陈旧映射。

<a id="visible-differences-2-1-to-1-0-0"></a>

### 2.1.0 到 1.0.0 的可见差异

这些不是改名，但升级后画面或行为会变，并各自对应一个被修掉的问题：

- 画笔材质如果唯一用到的画布参数是 `DreamUI_IsRenderByDreamUIRenderer`，现在会被告知渲染器。以前会被双重预乘、边缘偏暗；做过补偿的材质现在会偏亮，需要去掉补偿。
- 赋给图像的材质实例，在第一次绘制之后再改参数现在会生效。以前为绕过它而每帧重建实例的代码可以保留，也可以改为直接设参数。
- 在屏幕和渲染目标画布上，跟在一个用材质绘制的图像之后的文本和块会重新正常绘制；为此把它们挪出合批的布局可以改回来。
- 焦点框现在贴合它标记的控件，并可按控件拒绝（`UUISelectable::bUseFocusRing`，默认开，运行时用 `SetUseFocusRing`）；未设置 `NavigationSelectionClass` 时全局没有焦点框，也不再每次焦点变化都告警。
- 新增 `DreamTween.MaxStepSeconds`，默认 0（关闭）：一帧超过它时，世界驱动的补间只前进这个上限，手动 tick 不受限。

<a id="from-2-0"></a>

### 从 2.0 升级

2.0.0 要先到 2.1.0，再到 1.0.0。2.0 → 2.1 没有改名、没有新增 redirect，2.0 保存的名字都能加载，但有几处会改变：

- 被 2.1 重存过的资产无法在 2.0 打开（包里的 `FDreamGUIObjectVersion` 更新了），升级前保留版本控制。
- `UDreamDialog::DimmerBehaviour` 被移除且没有 redirect；读过它的蓝图会编译失败。遮罩改由 `bShowDimmer` 和 `bCloseOnDimmerClick` 配置。
- 加载时会变的资产：字体 `FallbackFontArray` 迁入 `Fallbacks`；emoji 数据键补全序列；在 `SdfSource` 出现前保存的距离场字体会加载到轮廓多通道场（更锐利的角、BGRA 图集、约四倍图集内存，想保留旧观感把 `SdfSource` 设回去）；颜色等于自身 `BrushColor` 的 Border visual 注册时重置为白色；`UDreamMeshModifierPositionAsUV` 的 UV 通道默认已改为 0，通道 1 被拒绝并告警。
- 默认值会变：默认字体改为 Roboto 加 DroidSansFallback 的多通道距离场（所有使用它的文本会重新排版）；小字号文本改为 hinted 覆盖率字形；连字、`TabSize 8`、彩色 emoji、`RenderLayer Auto`、禁用 Border 的背景以 45% 绘制；滚动条不再是焦点目标；列表/平铺/树整体是一个 Tab 停靠点；玩家索引默认变为控件所属玩家；Tab 与焦点的一组默认值、按键表也更新了。这些默认值从 2.1.0 起生效，升级前请按官方 2.1.0 升级说明逐项核对。

2.0 的资产请按“2.0 → 2.1 → 1.0.0 → 1.1.0”的顺序处理。

<a id="from-lgui-lexui"></a>

## 从 LGUI 或 LexUI 迁移

单模块的 1.x 开发版也适用这一节：它保存的资产同样依赖旧类型名的 redirect，需要临时重定向块并重存。

<a id="before-opening"></a>

### 打开项目之前

1. 确认引擎是 5.8。插件只针对 5.8 构建，没有 5.7 分支。
2. 先把项目纳入版本控制，或复制一份。用新插件打开不会立刻改写磁盘，但第一次保存资产后无法回到旧插件。
3. 移除 `Plugins/` 下的 LGUI 或 LexUI 旧插件。旧类名仍然能解析时，重定向永远不生效；**必须先拿走旧插件**。
4. 把 2.1.0 的 `[CoreRedirects]` 段复制进项目的 `Config/DefaultEngine.ini`，只放一次。如果里面已经有一份旧块，先移除；同一个旧名指向两个不同新名是错误，先注册的生效。
5. 把 DreamGUI 克隆到 `Plugins/DreamGUI`，重新生成工程文件并编译编辑器目标。插件会启用 `EnhancedInput`、`Niagara`、`SQLiteCore`，`DreamLoc` 可选。

<a id="what-redirects-carry"></a>

### 重定向块覆盖什么

2.1.0 的块在第一个包加载之前由引擎应用，共 763 条：

| 种类 | 条数 | 覆盖内容 |
| --- | ---: | --- |
| Package | 4 | `/LGUI/` 内容挂载点到 `/DreamGUI/`，以及 `/Script/LGUI`、`/Script/LGUIEditor`、`/Script/LTween` 到 DreamGUI 的模块名 |
| Class | 395 | 每个 LGUI/LexUI 类；被类模型取代的 prefab 词汇；控件重命名（如 `UIButtonComponent` → `UIButton` 及其十三个同类）；模块拆分后从核心移出的类 |
| Struct / Enum | 96 / 124 | 与类同名的数据 |
| Function | 74 | 被重命名或移动的函数，例如 `UDreamUIBehaviour::Update` → `Tick`、`UDreamUINavigationScope` 的事件 |
| Object | 70 | 随类一起被模块拆分移动的委托签名 |

<a id="resave-and-remove"></a>

### 重存与移除临时的块

项目打开、界面正常之后，重新保存使用 DreamGUI 的资产（*File ▸ Save All*，或对内容运行 `ResavePackages` commandlet），让它们按当前类型命名；然后从 `Config/DefaultEngine.ini` 删除 `[CoreRedirects]` 段并重启验证。重定向在每次加载需要它的资产时都会应用，所以删除之前一定要完成重存。此后不再需要该段，1.0.0 起的插件也不会保留自己的副本。

<a id="what-no-longer-exists"></a>

### 已不存在、无法重定向的内容

这些对象没有可供指向的新目标，仍然引用它们的资产会在加载时丢掉对应部分，引擎会记一条点名它的警告：

- 根蓝图 `WorldSpaceRoot_DreamRenderer`、`WorldSpaceRoot_UERenderer`、`ScreenSpaceRoot` 和 `DreamWorldSpaceRaycasterSource_Mouse`。放了它们的关卡会丢弃该 Actor；把控件蓝图重新拖进关卡，或通过自己 Actor 上的 `UDreamWorldWidgetComponent` 重新挂接。
- `UDreamWidgetPresenterComponent`；抽象基类 `UDreamWidgetPresenterComponentBase` 仍在，实际放置的是 `UDreamWorldWidgetComponent`。
- `UDreamWorldSpaceRaycasterBase` / `ForWorldTrigger` / `Source` 一族，已被 `UDreamWorldSpaceRaycaster` 吸收。
- 插件设置 `ScreenSpaceRootClass`、`WorldSpaceRootClass`、`WorldSpaceUERendererRootClass`、`WorldSpaceRaycasterSourceClass`、`bLegacyTouchPointerIds`。
- Lex 布局家族 `ULexLayoutContainerFlexBox`、`ULexLayoutContainerGrid`、`ULexLayoutSelfFlexBox`、`ULexLayoutSelfGrid` 与 `ELexUILayoutMode`。它们由 UMG 形状的面板取代，用这些排布的树要手工重排。
- prefab 机制及其类型，已由控件类模型取代。
- 控制台变量 `r.DreamUI.MaterialWrappers`、`r.DreamUI.RTDrawer` 及其恢复的旧行为。

<a id="behaviour-and-cpp"></a>

### 行为与 C++ 需要复查

**输入与焦点：**

- 指针 ID 有了区间：鼠标是 0，手指是 100 加序号，脚本创建的是 1000 起。以前第一根手指与鼠标共用 0、会抢悬停和选中；按手指序号读触摸指针的代码改用 `DreamUIPointerIds::ForTouch`，旧设置已删除。
- Enhanced Input 预设按原样绑定拿到的动作，不再每帧改写动作副本的 `bTriggerWhenPaused`。游戏暂停且 `UDreamUISettings::bScreenSpaceUIAffectByGamePause` 开启时，预设丢弃到达的输入；自己的动作要在暂停那一帧也能触发，就设 `bTriggerWhenPaused`（插件自带的 `IA_*` 动作已设）。
- 焦点与文本输入属于具体玩家（`UUITextInput::GetActiveTextInputForPlayer` / `GetActiveTextInput`）；分屏第二个玩家自己聚焦、自己打字。
- 字符通过游戏视口客户端到达文本框：使用 `UDreamGameViewportClient`，或在自有视口客户端的 `InputChar` 中、控制台之后基类之前调用 `DreamUITextInputRouter::RouteViewportCharacter`；不接时回退到仅 US QWERTY 正确的键表并告警一次。设置见[配置键盘字符输入与输入模式](../start/keyboard-input.md)。
- Slate 输入源默认关闭、按需开启：在视口之前监听每个指针、按键和摇杆，并让 UI 在引擎的 UI-only 输入模式下也能工作；开启后预设 Actor 让位，`SlateInputConsumePolicy` 决定它从游戏保留哪些输入。

**渲染：**

- 画布不再自己创建材质实例。它通过材质在渲染线程上的代理回答主纹理、字体纹理和数据纹理等参数；你交给控件的材质实例也这样回答且不被写入，所以参数设置始终归你。画布绘制用的对象不再是关卡对象，不会被复制进 play session 或粘贴。
- 渲染目标画布不管有没有世界在渲染它都会绘制，由自己的 render command 与渲染图完成，不依赖某个视图。
- 背景模糊、像素化和像素排序修了两处：多重采样画布上的全尺寸模糊现在能显示，输出到目标的全尺寸模糊现在模糊屏幕而不是空纹理。

**C++：** 运行时已拆成多个模块，用到哪个模块的类型就把它加入 `Build.cs`：

| 模块 | 放什么 |
| --- | --- |
| `DreamGUIRenderer` | 绘制、效果的渲染代理 |
| `DreamGUI` | 控件、visual、画布、布局、文本与 `.dui`、动画、`UDreamUIBPLibrary` |
| `DreamGUIInput` | 事件系统、射线检测器、导航、视口客户端、文本输入路由 |
| `DreamGUIControls` | `Dream*` 控件与 `UI*` 行为 |
| `DreamGUIExtensions` | 空间组件、线/环/效果、渲染目标辅助、Smart World、WorldBatch |
| `DreamGUIXR` | XR 面板、指针与表面 |
| `DreamTween` | 独立补间 |
| `DreamGUINiagara` | Niagara 视觉 |
| `DreamGUISamples` | 示例 |
| `DreamGUIEditor`、`DreamGUIK2Nodes`、`DreamGUIPsd`、`DreamGUINiagaraEditor` | 编辑器、蓝图节点、PSD 导入、Niagara 编辑器（仅编辑器） |

随模块拆分挪走或改名的调用：

| 原来 | 现在 |
| --- | --- |
| `UDreamVisual::OnMaterialInstanceDynamicCreated(UMaterialInstanceDynamic*)` | `UDreamVisual::AddMaterialParameters(FDreamUIMaterialParameters&)`，由画布代它向材质代理回答参数 |
| `DreamUITextInputRouter::RouteCharacter(TCHAR)` | 视口客户端里用 `RouteViewportCharacter`，或 `RouteCharacter(WorldContext, UserIndex, Character)` |
| `UDreamGUISettings::bLegacyTouchPointerIds` | 已删除；用 `DreamUIPointerIds::ForTouch` |
| `ADreamEnhancedInputEventSystemActor::GetOriginalAction` | 已删除；Actor 持有的动作就是它拿到的动作 |
| `FDreamUIRenderer::IsRenderTargetDrawerEnabled` | 已删除；渲染目标画布总由 `DrawRenderTarget_GameThread` 绘制 |
| `UDreamUIMeshComponent::OnSceneProxyCreated` | `OnRenderRootCreated`，带保存画布分段的 render root |
| `FDreamVisualPostProcessRenderProxy::RenderMeshOnScreen_RenderThread` 接收 RHI 纹理 | 改为接收渲染图纹理（`FRDGTextureRef`）；用 `ReadScreen_RenderThread`、`GrabRegion_RenderThread`、`CreateWorkTexture`、`WriteBack_RenderThread` 读写 |

控件与 API 的完整清单见 [API 参考](../Reference/index.md)。如果游戏模块同时使用 `DreamGUI`、`DreamGUIInput`、`DreamGUIControls`，可以用 `PublicDependencyModuleNames.AddRange(new string[] { "DreamGUI", "DreamGUIInput", "DreamGUIControls" })` 起步，再按用到的空间或 XR 类型补 `DreamGUIExtensions`、`DreamGUIXR`。

<a id="verify-lgui"></a>

### LGUI/LexUI 迁移的验证

- 项目能打开，所有使用 DreamGUI 的资产都成功加载且重存过；`Config/DefaultEngine.ini` 里不再有临时的 `[CoreRedirects]` 段。
- 放有已删除根蓝图或 presenter 组件的关卡会在加载日志里留下点名警告；重新拖入控件蓝图并检查。
- 插件自带的自动化测试会加载插件保存的资产并对照保存时的内容（`DreamGUI.Compatibility.*`、`DreamGUI.Assets.*`）；redirect 段曾由 2.1.0 的测试检查过每条都到达引擎、没有旧名字仍是活类型。块还在时某个资产仍加载失败，保留引擎的警告并报告——DreamGUI 改了名却没给 redirect 是插件的 bug。
- 对比迁移前后的界面：`DreamUI.Capture` 把视口和每块渲染目标画布写成 PNG，`DreamUI.Stats` 逐阶段打印开销；有东西画错或没画出来时，开 `r.DreamUI.VerifyPartialPrepare 1` 跑一遍，把触发的 ensure 一起附上。

<a id="source-directory-migration"></a>

## 源目录迁移与旧 `DUI/` 目录

1.1.0 的默认源目录是 `DreamSource/UI/`，可在 **Project Settings ▸ Dream Source ▸ UI ▸ Source Directory** 修改，值写入 `Config/DefaultDreamSource.ini`。只存在 `DUI/` 的项目继续有效（没有终止日期），但已弃用；两个目录同时存在时**只读 `DreamSource/UI/`**。

迁移步骤：

1. 关闭编辑器。把 `DUI/` 下的文件**保持相对路径不变**移到 `DreamSource/UI/`；例如 `DUI/Panels/Settings.dui` → `DreamSource/UI/Panels/Settings.dui`。两个目录都有内容时，先把旧目录里新目录没有的文件合并过去，再删除旧目录。
2. 也可以用编辑器通知里的 **Migrate**（把 `DUI/` 移到配置目录；目标目录已存在时拒绝），或 VS Code 扩展命令 **DreamUI: Migrate DUI/ to DreamSource**。通知的 **Don't show again** 只在本机关闭通知，Output Log 里的警告仍然保留；**Later** 下次会话再提示。插件自己的旧 `<Plugin>/DUI/` 只记日志，不弹通知。
3. 清理旧生成物：`DUI/.dui-symbols.json` 与 `DUI/.dui-diagnostics.json`（Migrate 会自动删除两个 json），以及不再使用的 `Saved/DreamGUI/Bridge/`。新的符号和诊断写入 `Intermediate/DreamSource/ui.db`，桥接目录是 `Intermediate/DreamSource/UI/Bridge/`。
4. 重新打开项目，确认会话的弃用/忽略警告消失，打开几个由文本支撑的控件蓝图重新编译，层级正常。

移动不会改变文件内容或资产引用：蓝图的 `SourceFile` 和 `use` 里存的是相对源根的路径，解析到新目录后结果相同。插件的源根不可配置，固定为 `<Plugin>/DreamSource/UI/`。路径的三种写法、设计器选文件时的可移植路径和更多细节见[管理源目录与旧 DUI 目录](../start/source-directory.md)。

<a id="final-checklist"></a>

## 升级后的总检查

| 检查 | 适用版本 |
| --- | --- |
| 编辑器重建成功，项目与控件蓝图编译无错误 | 所有来源 |
| 受影响的 1.0.0 资产在 1.1.0 下重新编译，运行时行为逐项检查 | 1.0.0 → 1.1.0 |
| 临时 `[CoreRedirects]` 已复制、资产全部重存、段已从 `DefaultEngine.ini` 移除 | 2.1.0 → 1.0.0 |
| 旧名称资产能脱离 redirect 加载；已删除的根蓝图/presenter 已替换 | LGUI、LexUI、2.x |
| `.dui` 都在 `DreamSource/UI/` 或配置的目录里，旧 `DUI/`、旧 json、旧 Bridge 已清理 | 所有使用文本源的项目 |
| 键盘/鼠标/触摸/手柄（以及分屏）分别测过界面 | 所有来源 |
| 不再依赖 `Create Dream Widget Of Class` 与旧的 C++ 调用，模块依赖补齐 | 1.0.0 → 1.1.0 与迁移项目 |

如果接下来要移除插件，清理清单与官方口径见[卸载、清理与残留](uninstall.md)。版本变化细节见[查阅 v1.1.0 相对 1.0.0 的变化](../changelog/release-1-1-0.md)与[更新日志](../changelog/index.md)，安装与模块见[安装插件与配置项目](../start/install.md)。
