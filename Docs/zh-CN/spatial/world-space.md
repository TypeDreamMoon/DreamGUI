---
title: "空间 UI、世界空间与屏幕标记"
description: "把同一棵 DreamGUI 界面树放进关卡、挂到 Actor 或投影到屏幕上：世界控件与两种渲染后端、世界射线输入、空间锚点、交互区、布局、标注、Smart World、面板 LOD 与验证范围。"
---

DreamGUI 的世界空间界面不是把一张离屏图贴到平面上：世界控件承载的还是同一棵控件树，由根画布选择世界空间渲染模式，命中测试沿真实几何进行。与之相对，屏幕空间标记每帧把一个世界点投影到所属玩家的屏幕上，保持屏幕尺寸。这一页从把控件蓝图拖进关卡开始，依次讲渲染后端、输入、锚点、交互区、布局、标注、Smart World、LOD，最后是屏幕标记和验证范围。

本页涉及的运行时模块：世界控件与屏幕标记在 `DreamGUI` 里；空间交互、锚点、布局、标注、Smart World、`UDreamWorldBatch` 与 `UDreamWorldInstancesComponent` 在 `DreamGUIExtensions` 里；世界射线检测器在 `DreamGUIInput` 里。C++ 用到对应类型时，把模块加入项目的 `Build.cs`，模块对照见[安装插件与配置项目](../start/install.md)。

<a id="place-in-a-level"></a>

## 把界面放进关卡

两种做法结果相同：从内容浏览器把一个控件蓝图拖进关卡，或从 Place Actors 放一个 **DreamUI World Widget Actor**。两者都会得到一个 `ADreamWorldWidgetActor`，它唯一的根组件是 `UDreamWorldWidgetComponent`（组件列表里叫 **DreamUI World Widget**）。这个组件也可以加到任意 Actor 上，像普通场景组件一样移动、旋转、挂接。

组件承载树，但不改写树：树从 `WidgetClass` 实例化，控件蓝图自己根画布上的设置原样保留，没有画布时补一个；组件只把渲染模式、排序顺序和射线通道写到根画布上。除了更换 `WidgetClass` 会重建树，其余属性都是实时的，改尺寸、轴心、后端或排序会重新应用到已加载的树上。

| 属性 | 默认值 | 作用 |
| --- | --- | --- |
| `WidgetClass` | 空 | 要实例化的控件蓝图；只有改它会重建树 |
| `Backend` | `DreamUIRenderer` | 由哪一种后端绘制，见下一节 |
| `bUseDesignSize` | 开 | 尺寸取控件蓝图设计时所用的画布尺寸 |
| `DrawSize` | `(1920, 1080)` | 关闭设计尺寸时根组件的世界单位尺寸 |
| `Pivot` | `(0.5, 0.5)` | 组件原点落在矩形上的位置；`(0.5, 0.5)` 让面板以 Actor 为中心 |
| `SortOrder` | `0` | 世界空间画布之间的绘制顺序，写到根画布 |
| `TraceChannel` | `TraceTypeQuery1`（Visibility） | 世界射线检测器必须匹配的通道，也是遮挡追踪使用的通道 |

运行时入口是 `SetWidgetClass`、`SetBackend`、`SetUseDesignSize`、`SetDrawSize`（给出显式尺寸并关闭设计尺寸）、`SetPivot`、`SetSortOrder`、`SetTraceChannel`；`GetDrawSize` 返回根组件实际得到的尺寸。

**根节点要填满用户控件。** `Pivot` 和尺寸作用于该类的用户控件，而不是 `.dui` 根节点本身。根节点如果还带有固定的 `SizeDelta` 和 `Pivot`，它会在用户控件内部再被放一次，最终整体偏离 Actor。世界控件用的页面应把根写成锚点 `(0, 0)` 到 `(1, 1)`、`SizeDelta = (0, 0)`：

```dui
Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)
    // ...
}
```

默认开启设计尺寸，是因为屏幕画布会拉伸到视口，而世界面板没有可拉伸的视口；设计时选定的尺寸是唯一有依据的尺寸，按它落地面板在关卡里才和设计器里一致。这个设计尺寸保存在生成的控件类里，烘焙后的版本也保留。

也可以完全用代码：先用 `UDreamUIBPLibrary::ConstructWidget` 创建带 `UDreamCanvas` 的根节点，设置画布渲染模式，再用 `AttachWidgetToSceneComponent` 把它挂到场景组件。根节点必须带画布且没有父级，否则调用返回 `false`，不做任何修改；没有挂接的根不会被绘制，也不会被命中。

`ADreamWorldWidgetActor` 可以被 Level Sequence 占有，组件上的 `WidgetOpacity`、`WidgetOffset` 与 `bWidgetVisible` 都可以打关键帧；树内部的动画走控件自己的动画入口，见[动画、Tween、Motion 与视觉状态](../features/animation.md)。

<a id="render-backends"></a>

## 两种渲染后端

`Backend`（`EDreamWorldWidgetBackend`）对应根画布的两种渲染模式：

| 后端 | 画布渲染模式 | 特点 |
| --- | --- | --- |
| `DreamUIRenderer` | `WorldSpace_DreamUI` | DreamGUI 自己的渲染器：场景绘制之后由视图扩展绘制，按 DreamUI 的顺序排序。文字更锐利、绘制顺序精确；不参与场景光照和后处理 |
| `UERenderer` | `WorldSpace` | 画布作为场景中的普通图元：参与光照、投影、雾、深度与遮挡，按半透明规则排序，后处理会生效 |

用 `DreamUIRenderer` 时，根画布上的 `BlendDepth` 决定场景深度遮挡它的程度：`0` 被场景深度遮挡、`1` 完全可见、`0.5` 半透明；`DepthFade` 额外加一层深度渐隐。世界空间画布在共享渲染图的 pass 中绘制，绘制工作分派给工作线程。

用 `UERenderer` 时，效果按引擎渲染器的规则降级：背景效果与后处理元素不绘制；27 种混合里只有六种不读取背后画面的硬件模式按原样工作，其余按 `Normal` 绘制并给出点名画布的警告；图层组按穿透绘制；自定义材质只有经过 `MF_DreamUI_Shade` 才会保留 DreamGUI 的裁切、遮罩和渐隐。设计器和关卡编辑器的预览走 DreamGUI 自己的渲染器。完整清单以[渲染、混合、遮罩、渐变与效果](../features/rendering.md)为准。

<a id="world-space-input"></a>

## 世界空间输入

按下 Play 就能点击世界面板里的按钮，不需要给每个面板加交互组件。组件的 `BeginPlay` 会为每个本地玩家确保一个事件系统和一个 `UDreamWorldSpaceRaycaster`：事件系统按 `UDreamGUISettings::EventSystemActorClass` 生成，射线检测器放在临时 Actor `DreamInteractionHost_P%d` 上（`UDreamUIInputSubsystem::EnsureInteractionForPlayer`）。

射线检测器是**每个玩家一个**，不是每个面板一个：射线按该玩家的视角瞄准，它查询管理器中 `TraceChannel` 与自己相同的世界空间根。新增、移动或销毁面板都不需要通知它。

| 射线检测器属性 | 默认值 | 作用 |
| --- | --- | --- |
| `PointerSource` | `Mouse` | `Mouse` 从指针的屏幕位置发射（鼠标、触摸、虚拟光标）；`ScreenCenter` 从该玩家视口的正中央发射，适合第一人称准星 |
| `bOccludeByWorld` | 开 | 实体几何像挡住线追踪一样挡住点击 |
| `TraceChannel` | Visibility | 只命中同在通道上的世界空间根；开启遮挡时也是遮挡追踪的通道 |
| `RayLength` | `100000` | 射线长度 |
| `DragThreshold` | `5` | 拖拽阈值，在目标的局部空间里计算 |
| `bHoldToDrag` / `HoldToDragTime` | 关 / `0.5` | 是否按住才开始拖拽，以及按住多久 |

在任意 Actor 上放一个同 `UserIndex` 的自定义射线检测器，系统就不会再叠加一个——它检查的是“是否已经存在”，不关心是不是插件创建的。这样就能换用自己的指针来源、射线长度、遮挡或拖拽行为。

**被世界遮挡。** 开启 `bOccludeByWorld` 后，每个指针每帧沿用于命中测试面板的射线，在 `TraceChannel` 上做一次单次线追踪。挡在前面的对象如果不带控件，但距离更近，后面的面板就收不到指针；被命中的 Actor 会收到进入、离开、按下、抬起、点击、双击、长按、滚动等指针事件，它的组件也可以实现指针接口接收事件。渲染目标表面上的 `UDreamUIRenderTargetInteraction` 就靠这次追踪拿到指针。不实现任何接口的墙只是遮挡物。

哪些东西会挡：静态网格组件默认的 `BlockAllDynamic`、放置的静态网格 Actor 默认的 `BlockAll` 都会挡。不会挡的有：Pawn 的胶囊体和角色网格（引擎的 Pawn、CharacterMesh、Spectator 配置忽略 Visibility）、触发器，以及裸的盒、球、胶囊组件（默认 `OverlapAllDynamic`，而这里是单次线追踪，重叠不算遮挡）。射线检测器所在的 Actor 本身会被跳过；如果摄像机周围有别的图元挡住了这个通道，它会在距离为零处被命中，导致所有世界面板都点不到，这时要么把射线检测器挂到那个 Pawn 上，要么让该 Pawn 忽略这个通道。关闭遮挡会让指针穿墙点到玩家看不见的面板，也会漏掉渲染目标表面；如果不需要，可以在射线检测器上取消，或对玩家调用 `SetOccludeByWorld(false)`，代价是每个指针每帧少一次追踪。

被指向的 Actor 及其实现了指针接口的组件会收到事件（`FDreamUIPointerWorldTarget`）。门、把手这类会动的物体，适合把交互绑定到 Actor 或组件上，而不是把面板留在原地。

<a id="spatial-anchors"></a>

## 空间锚点与表面拾取

`FDreamSpatialAnchor` 描述一个面板贴在什么上、贴在哪、朝向哪里。它和面板一起保存，目标每次移动时用 **Resolve Anchor** 重新解析（使用 Actor 根组件）或 **Resolve Actor Anchor**；C++ 从 `DreamGUIExtensions` 包含 `Extensions/DreamSpatialAnchor.h`，调用 `Anchor.Resolve(Target, World)`，只有返回 `true` 才使用结果。

| 附加方式 | 目标与输入 | 跟随的内容 |
| --- | --- | --- |
| 组件 | 任意场景组件；`SocketName` 留空表示本地点，也可以指定插槽或骨骼名称 | 组件或插槽的变换，包括缩放 |
| 样条线 | 样条线组件与以厘米计的 `SplineDistance` | 切线坐标系，被限制在样条线两端；点的缩放被忽略 |
| 三角形 | 组件与三个本地位置 `LocalA`、`LocalB`、`LocalC` | 所选面的刚性副本 |
| 静态网格三角形 | 静态网格组件、`LODIndex`、`TriangleIndex` | 从所请求渲染 LOD 读取的三个位置 |
| 蒙皮三角形 | 蒙皮网格组件与同样的两个索引 | 按当前骨骼姿势在 CPU 上蒙皮的三个顶点 |

三角形模式用重心坐标 `Barycentric`，顺序是 A、B、C，权重非负且和为 1，例如 `(0.5, 0.5, 0)` 是 AB 的中点。渲染 LOD 的三角形 7 使用索引缓冲区的第 21、22、23 项，换资产、改拓扑或换 LOD 都会改变同一索引的含义，所以请固定 LOD。

面板正面是本地 −X；在三角形上它朝绕序法线，开启 `bFlipNormal` 时反向。本地 +Y 沿 AB 方向；坐标系由变换后的边构建，组件非均匀缩放时法线仍保持垂直。三角形偏移以世界厘米计，不受网格缩放影响；把 `LocalPosition.X` 设为 `-1` 得到 1 cm 间隙。`LocalRotation` 与 `Scale3D` 在附加坐标系里生效。`Anchor.SetFromWorld(Target, World)` 会保留附加关系、只更新三个偏移字段。

**用指针或瞄准射线拾取表面。** 在蓝图里用 **Construct Object from Class** 创建 **Dream Spatial Surface Snapshot**（`UDreamSpatialSurfaceSnapshot`）并保存。刚性网格调用一次 **Build Static Mesh**；程序化网格把组件局部位置和从零开始的索引三元组传给 **Build Triangles**，可选的整数标签每个三元组一个值。然后对玩家指针反投影，或使用控制器的瞄准位置和朝向，调用 **Trace**（组件、世界原点、世界方向、最大距离）。成功时保存返回的锚点；最近的面从任一侧胜出，面板朝向射线原点，结果包含标签、原始三角形索引、权重、局部点、世界点、法线和距离。遮挡要另外测其他对象。目标移动后重新解析锚点；几何变了才需要重建快照和重新拾取，重建失败时保留上一个可用快照。偶尔拾取可以用 **Trace Static Mesh** 一步完成。两种追踪都返回刚性 **Triangle** 锚点；想每次解析都重新采样静态渲染缓冲区，把返回模式改成 **Static Mesh Triangle**。程序化快照的源索引到渲染三角形的映射由调用方维护。

如果游戏逻辑手里已经有阻塞性的 `FHitResult`，用 **Anchor From Hit** 并针对命中组件解析，它会保留相对命中骨骼或组件的撞击点与表面法线；起点穿透或缺少法线会失败。碰撞面编号可能与渲染三角形索引不同，这条路径不保存它。

自定义面板可以直接使用结果：

```cpp
FDreamSpatialAnchor Pick;
FDreamSpatialHit Hit;
if (Snapshot->Trace(Target, Origin, Direction, 1500., Pick, Hit))
{
    Pick.LocalPosition.X = -1.; // 1 cm 间隙
    FTransform World;
    if (Pick.Resolve(Target, World))
    {
        Panel->SetWorldTransform(World);
    }
}
```

**数据与时机。** 这些 API 在游戏线程使用；骨骼目标要在姿势更新后解析，移动的角色最省事的是插槽或骨骼。蒙皮三角形只按骨骼权重计算，不含布料、变形目标、材质置换和 GPU 变形器。静态快照与实时网格三角形要求网格或所请求 LOD 启用 **Allow CPU Access**，且所请求 LOD 必须已驻留并带有可读的位置、索引和所需蒙皮权重；编译、流送中或缺少缓冲区时函数返回 `false`，不会强制 GPU 回读或改动 CPU 访问设置。静态网格拾取读取 CPU 上可用的渲染索引缓冲，Nanite 情况下可能是回退网格；实例化网格组件和样条线网格组件需要调用方自己提供变换后的三角形。无效目标、缺少插槽、奇异变换、空样条线或退化三角形都会让解析失败；C++ 解析失败时保留原有输出，由调用方决定隐藏面板还是下次重试。

<a id="spatial-interaction-zones"></a>

## 空间交互区：一个 Actor 上的一组可点面板

一台机器上一个电源按钮、一块 `.dui` 做的显示器、机壳上的涂装菜单，各自是可单独点击的面板。**Dream Spatial Interaction**（`UDreamSpatialInteractionComponent`）把这些区域放在同一个 Actor 上，运行时为每个区域创建世界控件；区域设置和控件类保存在关卡里。

1. 把 **Dream Spatial Interaction** 加到 Actor 上。要跟随哪个网格，就把它挂到那个网格下，或显式设置 **Target Component**；两者都没有时用 Actor 的根组件，再退回组件自身。
2. 添加一个 **Zones** 条目。**Id** 设为 `Power`、**Label** 设为 `Start`、**Action** 设为 `StartMotor`。每个区域的 ID 必须唯一且非空；同一个 ID 只有第一个有效条目拥有该面板。
3. 设 **Size** 为 `(200, 64)`、**Anchor → Scale 3D** 为 `(0.1, 0.1, 0.1)`；父级缩放为 1 时，这是一个 20 × 6.4 cm 的按钮。区域中心就是锚点：局部 +Y 向右、+Z 向上、−X 朝向观察者。放在表面外侧一点；移动手柄上的开关，在锚点里填它的插槽或骨骼名。
4. **Widget Class** 留空时使用内置按钮，**Color** 是它的背景色，**Label Font** 用于内置标签和菜单行；字体要覆盖你发布的每种语言。标签保持简短，长标题会用省略号。要完整控件时，在 **Widget Class** 里选编译好的 DreamGUI 控件蓝图（包括带 `.dui` 源的）；把它的内容根设为填满，用 **Get Zone Widget** 取得实例、转换成该类后更新它的文本、颜色和子事件。
5. 绑定 **On Zone Activated**，按动作名分支启动电机，再用 **Set Zone Appearance** 以新标签和新颜色更新区域。Action 为空时默认用区域 ID。

区域根部接收事件，包括从子控件冒泡上来的事件；消耗了点击的子控件可以处理自己的命令，而不触发区域。想给出选项时，设置 **Context Actions**（每项有 ID、本地化标签和颜色）。右键、按住，或调用 **Show Zone Context** 打开菜单；**Context on Left** 让它在左侧（本地 −Y）打开，**Context Close Label** 改最后的 Close 行。菜单在 `On Context Action` 之前关闭，处理函数里可以接着打开下一个菜单。

| 事件 | 携带内容 |
| --- | --- |
| `On Zone Hover Changed` | 区域 ID、进入/退出标志、指针数据 |
| `On Zone Activated` | 区域 ID、主动作名、指针数据 |
| `On Zone Held` | 达到该输入用户长按阈值时的区域 ID、主动作名、指针数据 |
| `On Context Action` | 区域 ID、所选动作（ID、标签、线性颜色）、指针数据 |

已经开始的拖动会阻止长按；长按后松开不会再触发主动作。要在裸几何体上打开同样的菜单，做一次玩法追踪，把阻挡命中和选项传给 **Show Context at Hit**；这个菜单报告空的区域 ID，跟随命中的组件或骨骼，沿撞击法线朝向，从表面外 0.5 cm 开始。**Surface Menu Scale** 设置每设计单位对应的厘米数。目标缺失、起点穿透、法线无效或选项里没有可用 ID 时会失败且不替换现有菜单。每个组件只有一个菜单，用 **Dismiss Context** 显式关闭。

运行时入口（C++ 包含 `Extensions/DreamSpatialInteractionComponent.h`）：**Upsert Zone** 按 ID 添加或替换；**Remove Zone** 释放面板；**Set Zone Enabled** 让面板保持可见但禁用输入；**Set Zones Visible** 隐藏或显示整组，隐藏时关闭已打开的菜单。组件在物理更新之后解析锚点；插槽缺失或表面不可用时隐藏面板，直到再次解析成功。直接改锚点会在下一个 tick 生效；**Set Zone World Transform** 把世界姿态转换回现有附加关系并更新活动面板。直接改 Zones 数组、控件类、标签或字体后调用 **Refresh Zones**：它会保留 ID 与类都相同的现有实例，关闭区域菜单，并把嵌套的刷新请求合并到下一个 tick。停用和销毁会释放生成的面板；专用服务器不创建任何面板。

**Hit Test Zones** 沿世界射线返回给定厘米范围内最近的一个已启用、可见矩形，它忽略场景遮挡和子可视形状。指针分发仍走常规的 DreamGUI 世界射线检测器，网格体三角形拾取用上面的表面快照。每个区域拥有一个世界画布；大量被动标记请看后面的 Smart World，布局请看空间布局。

<a id="spatial-designer"></a>

## 3D Designer：在关卡里摆放交互区

打开 **Window → DreamGUI 3D Designer**，在非播放模式下选择一个已解锁、带根组件且可编辑的 Actor；这个页签编辑的是关卡实例，改动要保存关卡才保留。它只在关卡编辑器里可用，PIE 中、选中的 Actor 不可编辑或关卡已锁时不会进入编辑；从父蓝图继承且关闭了 *Editable When Inherited* 的组件保持只读，要到父蓝图里改。

| 操作 | 结果 |
| --- | --- |
| **+ Interaction** | 给选中的网格 Actor 附加带一个区域的空间交互组件；新区域从目标原点开始，网格挡住它时打开 **X-ray** |
| **+ Zone** / **Duplicate** / **Remove** | 追加区域；复制设置并生成新 ID、沿右边缘偏移；删除数组条目 |
| 视口中点选区域，或从组件菜单按 ID 选；按 **F** | 选中区域，轮廓变金色，短中心线指向正面（本地 −X）外侧 |
| **Ctrl 单击**可见表面 | 用复杂碰撞追踪 Visibility 通道，把区域放到表面上方 1 cm，并更新锚点偏移；单击另一个 Actor 不会改父级 |
| **Ctrl-Shift 单击** | 在目标静态网格体的 CPU 可读渲染 LOD 0 上选一个三角形，保存三个本地顶点与重心位置；这种刚性锚点跟随网格体，不需要碰撞 |
| **W** / **E** / **R**、**Duplicate** | 平移、旋转、缩放；局部 Y 是宽、Z 是高。Gizmo 编辑的是锚点，所以移动 Actor 时区域跟着走 |
| **Zone preview** | 在关卡里查看所选按钮或指定控件类的临时预览；指针路由、动作和遮挡仍要用 Play 验证 |
| **Arrange all zones** | 选择布局并调整设置；**Preview** 画参考线，**Clear preview** 移除，**Apply to all** 在一个撤销事务里替换所有锚点 |
| **Edit component** / **Open Widget** | 编辑世界控件组件的属性；在控件设计器里打开指定的控件蓝图。原生控件和内置区域按钮没有可打开的蓝图 |

区域的目标按 **Target Component** → 组件附着父级 → Actor 根组件 → 组件自身的顺序确定，所有区域共享这个目标；需要第二个目标时用另一个交互组件。空 ID、重复 ID、不可解析的锚点应在 Play 前修好。**Labels** 显示名称、缩放后的尺寸和相机距离，**X-ray** 让人能透过几何体看见并拾取轮廓；两者都只影响编辑器显示，不改游戏渲染或输入。组件由构造脚本创建或赋值时，要改脚本，否则下次重建会覆盖编辑器里的改动。

<a id="spatial-layouts"></a>

## 空间布局

把一组区域沿网格、弧线、球面、螺旋、样条线或网格表面排开。蓝图节点在 **DreamGUI → Spatial → Layout** 下，C++ 从 `DreamGUIExtensions` 包含 `Extensions/DreamSpatialLayout.h`，核心是 `UDreamSpatialLayoutLibrary::ComputeSpatialLayout`（只算位置）与 `ApplySpatialLayout`（写入锚点并刷新组件）。布局按组件现有 `Zones` 数组的顺序处理，包括被禁用的区域；每个区域都要有唯一且非空的 ID。应用成功会整体替换锚点，保留每个区域的世界缩放、尺寸、ID、控件、标签、颜色、动作与启用状态；旧的插槽、骨骼和表面绑定被替换。

面板正面 −X、右侧 +Y、上方 +Z。**Flip Facing** 绕面板自身向上轴翻转。除样条线外，**Center** 是沿解析后目标未缩放轴的厘米偏移，**Rotation** 绕该中心旋转布局。半径和间距按世界厘米计算，即使目标已缩放也一样；间距是中心到中心的距离，要给缩放后的区域宽高留出余量。

| 布局 | 放置与朝向 |
| --- | --- |
| Grid | 行沿 −Z 向下、列沿 +Y 排列；Spacing X / Y 是两个节距；较短的最后一行居中 |
| Radial | 位于 YZ 平面的直立菜单；0° 是 +Y，90° 是 +Z；所有面板面向 −X |
| Cylinder | 每行从 +X 向 +Y 绕 Z 轴环绕；面板面向轴线；Spacing Y 是行距 |
| Sphere | 每行在指定的 Latitude Span 内绕赤道展开，行内跨越水平弧段；面板朝向中心 |
| Helix | 面板朝向 Z 轴，每步按 Spacing Y 上升；720° 扫掠形成两圈，两端在不同高度 |
| Spline | 沿样条线按距离采样；面板右侧沿切线；Center 在样条线坐标系里偏移每个点，Rotation 在局部调整面板 |
| Mesh Surface | 沿网格体 +X 投影；面板朝向入射射线并遵循表面法线 |

**Columns** 为 0 时，网格、网格投影和球面取区域数量平方根的上取整，圆柱默认一行。每条弯曲行把该行条目均分到弧段上；负扫掠反转顺序。开放弧段包含两个端点，只有一个条目时放在中点；整圆和闭合样条线省略重复的端点。球面多行时，纬度跨度应严格在 0° 到 180° 之间。

附到样条线时，把交互组件的 **Target Component** 设为样条线，锚点就会保留在各自的采样距离上；样条线至少两个点、长度为正，改长度后重新应用。附到刚性表面时，把 **Target Component** 设为静态网格组件；投影沿网格体 +X 投射，必要时调整 **Projection Range** 和 **Surface Offset**（默认 1 cm 间隙）。没有设置 **Surface Snapshot** 时，每次布局读取驻留、CPU 可访问的 LOD 0，烘焙构建要在网格体上启用 **Allow CPU Access**。程序化表面用 `UDreamSpatialSurfaceSnapshot` 的 **Build Triangles** 或 **Build Static Mesh** 提供，再把 **Surface Snapshot** 设成它；快照相对于另一个网格组件时，同时提供 **Surface**。改几何后重建快照并重新应用。显式指定的样条线或表面优先；否则取兼容目标或所有者上的第一个兼容组件，多个候选时应显式设置来源。表面命中保存三个局部三角形位置和重心权重，跟随组件的刚性运动。

`ComputeSpatialLayout` 与 `ApplySpatialLayout` 都必须在游戏线程调用，支持 1–4096 个区域。每个旧锚点都必须能解析才能保留缩放；非法设置、不可用的来源或任何一次漏射都会让全部锚点保持不变；C++ 预览失败时也保留上次输出。编辑器操作开始一个 `FScopedTransaction`，应用前对事务性组件调用 `Modify()`，失败时取消事务，成功时通知编辑器 `Zones` 已变。

```cpp
FDreamSpatialLayoutSettings Settings;
Settings.Layout = EDreamSpatialLayout::Cylinder;
Settings.Radius = 480.;
Settings.StartAngle = -60.;
Settings.SweepAngle = 120.;
FString Error;
if (!UDreamSpatialLayoutLibrary::ApplySpatialLayout(Menu, Settings, Error))
{
    // 所有锚点保持不变；Error 形如 "Zone [3] ..."
}
```

在 3D Designer 里，这个流程对应 **Arrange all zones**：选择布局、看绿色参考线、再一并应用。七个形状对应源码里的 `EDreamSpatialLayout`，参数名与蓝图节点一致。

<a id="object-inspection"></a>

## 物体检视：表面拾取与环形菜单

指针可以从刚性网格体上开始，在那里打开一个环形菜单，再通过常规世界射线检测器与菜单交互。这些辅助函数不需要物理体或渲染目标，C++ 把 `DreamGUIExtensions` 加入依赖：

- **表面拾取**：`FDreamSurfacePicker`（`Extensions/DreamSurfacePicker.h`）用局部位置、三角形索引和可选整数标签构建，可以包含窗户等遮挡面。用当前组件变换追踪，跨组件找到最近的面之后再选择操作。局部几何变了要重建快照，刚性运动只更新变换。
- **朝向视图的姿态**：`FDreamWorldGuide::FacePoint`（`Extensions/DreamWorldGuide.h`）沿视线方向留出间距，给出视图对齐的姿态；焦距用设计单位，保持恒定的表观大小。立体模式下双眼共用一个头部姿态；点位于视图后方时返回 `false`，可见性、关闭与遮挡由调用方判断。
- **尺寸辅助线**：把线段、圆弧和刻度追加到 `FDreamWorldGuide`，再把 `GetItems()` 交给 `UDreamWorldBatch`。这些是局部 Y/Z 平面里的非交互四边形；新引导默认从 ID 0 开始，除非指定不同起始 ID。替换内容项数更少时先清空现有批次。
- **错时环形菜单**：`DreamGUIControls` 的 `FDreamRingReveal`（`Controls/DreamRingReveal.h`）用 `Apply(Menu, Phase, FirstIndex)` 把 Phase 从 0 驱动到 1；关闭时用所选索引反转相位，让该扇区最后消失。它给内置扇区的渲染缩放和不透明度做动画。显示完成前让父面板保持不可被射线检测，关闭过程中禁用它；菜单自身的 Open/Close 仍负责焦点和整个环形动画。

```cpp
FDreamSurfaceHit Hit;
if (Picker.Trace(RayOrigin, RayDirection, ComponentTransform, 5000., Hit))
{
    // Hit.Distance 是世界单位，即使组件有非均匀缩放
    const FVector Anchor = ComponentTransform.TransformPosition(Hit.LocalPoint);
    FTransform Facing;
    if (FDreamWorldGuide::FacePoint(Eye, CameraRotation, Anchor, FocalUnits, 8., Facing))
    {
        MenuMount->SetWorldTransform(Facing);
    }
}
```

<a id="spatial-callouts"></a>

## 空间标注：标签避让与引导线

`UDreamSpatialCalloutSolver` 处理同一视图里的一批投影点，例如爆炸视图模型的零件。调用方提供哪些目标可见、量到的标签尺寸、遮挡结果和目标分组；求解器返回标签矩形与引导线几何，标签控件、文字和交互仍由你负责。它的用途是让标签避开彼此和已保留的屏幕区域，并在主面板周围摆放。只需要自动投影和页面池化的被动标记时，用后面的屏幕空间标记。

在蓝图中的设置顺序：

1. 用 **Construct Object from Class** 创建 **Dream Spatial Callout Solver** 并保存在视图里；每个本地玩家一个。
2. 在玩家的屏幕根画布上，对每个目标调用 **Project World to Anchored Position**（`UDreamCanvas::ProjectWorldToAnchoredPosition`），跳过失败的投影（包括相机后方的点）。成功的位置是画布单位，从中心起算、Y 向上；给每个点一个稳定的整数 `Id` 和一个足以容纳最终标签（含聚簇计数）的 `Size`。
3. 用 **Make Box 2D** 构建 `SafeRect`。例如居中的 1920 × 1080 画布、24 单位边距，用最小值 `(-936, -516)`、最大值 `(936, 516)`；把现有面板以相同坐标加入 `Reserved`。视图变化时同时更新这两个值。
4. 每个视图向 **Solve** 传一次数组、设置和以秒计的帧时间；对每个返回的 `Id`，把中心锚定控件的锚定位置设为 `Center`，应用 `Size` 和 `Opacity`，`Count > 1` 时显示，结果里没有的 ID 对应控件要隐藏。
5. 用 `UDreamWorldBatch` 在标签后方画引导线：调用 **Make Leader Items**，用正的厚度、可见着色、零原点和关闭的 **Flip Y**；项目减少时先 **Clear Items** 再 **Set Items**。批次会更新匹配的 ID，并保留缺失的 ID 直到你移除。如果源坐标是左上角、Y 向下，保持求解器输入在这个空间，并在绘制批次时把画布大小的一半作为 `Origin` 并开启 `bFlipY`。

放置规则：

- 较大的 `Priority` 优先，其次是较小的 `Id`；重复 ID 按这个顺序取第一个符合条件的条目，并列时按输入顺序。为选中项提高优先级以保护它的空间。
- 首选位置是 `Anchor + PreferredOffset`；求解器会尝试镜像偏移和附近位置，让每个矩形留在 `SafeRect` 内并避开自己的锚点。`Padding` 分隔标签与保留区域。缩小 `SafeRect` 可以得到外部边距。
- 已经放入的标签优先尝试相对当前锚点的上一个位置。`Response` 控制中心与不透明度的指数平滑，设为 0 是即时运动；碰撞时阻尼后的位置直接跳到无遮挡目标位置。镜头切换时调用 **Reset**。
- 每个标签最多检查 16 个位置，都不合适就丢弃。求解器用空间网格把矩形检查限制在邻近占用者上，较大的保留面板单独测试。引导线从 `Anchor` 经 `Elbow` 到标签边界上的 `Port`，可以穿过其他引导线或保留区域；请画在标签和面板后面。

| 设置 | 效果 |
| --- | --- |
| `bClampOffscreen` | 把安全中心到投影点的射线与安全边缘求交并设置 `bOffscreen`；关闭则丢弃屏幕外目标 |
| `CompactDistance` / `CompactSize` / `bCompact` | 达到或超过该距离时改用 `CompactSize`；`bCompact` 让控件切换为图标或短文本；0 保持完整细节 |
| `MaxDistance` / `FadeDistance` | 在最后 `FadeDistance` 个单位内淡出，到 `MaxDistance` 丢弃标签；最大值为 0 时两者都关闭 |
| `OccludedOpacity` / `bDashOccluded` | 输入里 `bOccluded` 为真时乘以该不透明度，并可把引导线改为虚线；不透明度为 0 的目标在打包前移除 |
| `ClusterRadius` | 以设计单位计的正半径，把同组非空 `Group` 且显示锚点在范围内的目标合并进第一个已放置的代表项；代表项保留自己的数据，成员不扩展半径，所以视图移动时聚簇可能拆开；要单独显示某个成员，在求解前清掉它的 `Group` |

C++ 中把 `DreamGUIExtensions` 加入依赖，包含 `Extensions/DreamSpatialCallouts.h`，在视图所有者上保存 `UPROPERTY(Transient) TObjectPtr<UDreamSpatialCalloutSolver> Solver`，创建视图时 `NewObject`。`FDreamSpatialCallout::AppendLeader(Guide, Thickness, Color)` 会把放置不透明度应用到线条上，标签的不透明度要单独应用。密集视图可以读 `GetLastOverlapTests()` 看最近一次求解的精确矩形比较次数。自动化筛选器 `DreamGUI.Spatial.Callouts` 覆盖打包、聚簇、运动、边缘投影、引导线几何和稀疏布局。

<a id="smart-world"></a>

## Smart World：大量标记在控件、合批与实例之间切换

一支巡逻队可能有数千个生命条，只有少数附近目标需要名字和按钮。**Dream Smart World Component**（`UDreamSmartWorldComponent`）在每个 tick 里统一评估这些标记，并按距离在三种表示之间切换，同时保留同一个标记的身份。单个面板的 LOD 由世界控件的 World LOD 负责，见下一节。

1. 给每个接触目标一个稳定的整数 `Marker.Id`，游戏状态按这个键保存；渲染器索引和活动控件在任意一次评估后都可能变化。
2. 用 **Dream Smart World Item** 调用 **Set Item** 或 **Set Items**，坐标是组件的局部空间。标记中心是变换原点，宽度沿 Y、高度沿 Z，正面指向 −X；旋转和缩放（含任何朝向相机的行为）由调用方提供。
3. 只有能接受内置不透明外观时才设 **Allow Instances**；否则远距离仍留在共享画布。自定义 **Widget Class** 只有在简单的条或图标足以传达信息时才启用 **Allow Widget Summary**。
4. 用 **Set Progress**、**Set Item Transform** 或再次 **Set Item** 修改现有标记，最后一个有效值生效；无效尺寸、变换或非有限值保留之前的记录。**Remove Item** 立即停用某个键；**Clear Items** 还会释放池化和共享的呈现器。

```cpp
FDreamSmartWorldItem Contact;
Contact.Marker.Id = 42;
Contact.Marker.LocalTransform.SetTranslation(FVector(600., 30., 180.));
Contact.Marker.Size = FVector2D(100., 8.);
Contact.Marker.Progress = 0.72f;
Contact.bAllowInstances = true;
Markers->SetItem(Contact);

// 受伤时
Markers->SetProgress(42, 0.45f);
```

默认 tick 在 Post Update Work 中运行，取最近的本地相机原点（含分屏与立体眼），距离是世界单位、量到标记中心；缺失或不完整的透视数据会请求完整细节，但仍受预算约束。想手动调度就关闭组件 tick，移动相机后调用 **Refresh**，或用所有相关世界空间原点调用 **Refresh For Views**；空列表与缺少相机同样处理。组件不做线追踪，也不做玩法剔除；游戏逻辑或遮挡查询决定标记该消失时，在记录上设 **Visible**。

| 距离递增（默认） | 请求的表示 | 绘制内容 |
| --- | --- | --- |
| 不超过 `1000` | 控件 | 自带画布和用户控件树的世界控件 |
| 高于 `1000`、不超过 `3000` | 批处理 | 一个共享视觉，用于被动的条和图标 |
| 高于 `3000` 且允许实例 | 实例 | 轨道、非空填充和图标的 UE 实例化网格体 |

10% 迟滞意味着返回时分别要越过 2700 和 900。距离与经过预算后保留的表示无关；远处的记录不会因为近处接触目标借走槽位而振荡。**Batch Distance** 被钳制为不小于 **Full Distance**。**Full Budget** 默认 24；被锁定或必需的控件优先占槽，可以超出预算。可选槽先给 `Priority` 最高的，再给距离最短的，最后给 ID 最小的；超出的附近目标保留批处理摘要。内置呈现器池默认容纳 8 个，重新绑定前会抑制渲染和输入；自定义树在降级时销毁、升级时重建。

**保留交互与外观。** 对活动根节点的聚焦、悬停、按下或拖动会保留它，即使可见性变化；脚本化交互前用 **Set Interaction Lock**，结束后释放；立即命中测试前先 **Refresh**，显式移除和拆卸始终优先。**Requires Input**、**Requires Material**、**Requires Clip**、**Requires Order** 以及任何非零 **Sort Order** 都要求使用控件；自定义控件即使没有这些标志也保守地以控件形式起步。这些标志描述需求：项目控件自带材质、输入行为与裁剪，被动摘要无法与单个控件交错，也保留不了私有裁剪或接受输入。自定义树在评估后按 ID 读 **Get Full Widget**，返回的根节点变了就重新绑定数据；根节点尺寸是 `Marker.Size`。内置控件自动绑定进度、色调与 UV，把它当作组件拥有的子树。**Set Atlas** 接收纹理与实心条几何的白色色块 UV；图集图标和半透明颜色留在画布上。内置实例网格只用三种固定颜色，精确色调重要时不要启用实例。缺少实例流时会回退到共享批处理。编辑要在刷新或拆卸回调之外的游戏线程上进行，重入修改会被拒绝；隐藏组件、反注册或结束播放会释放所有呈现器，记录保留到下一次可见刷新。

**检查结果。** **Get Path** 描述某个 ID 最近一次提交；未知和隐藏的 ID 都报 Hidden，用 **Get Item** 区分。**Get Last Stats** 报告一次已完成的评估：Items / Locked / Forced Full / Budget Demotions / Instance Fallbacks / Transitions / Created / Reused / Pooled。C++ 还可以读 `GetBatch()->GetBatchStats()` 和 `GetInstances()->GetInstanceStats()`；这些计数是游戏线程的记录与提交，实际绘制调用和时间要看 GPU 捕获。编辑器自动化筛选器 `DreamGUI.SmartWorld.` 覆盖迁移、指针捕获、池化、5000 条记录的工作负载和单次稀疏填充编辑。

<a id="world-lod-and-performance"></a>

## 面板 LOD 与大量世界 UI 的开销

先选表示方式：少量可交互的页面树用世界控件；许多只在近处需要细节的面板打开 World LOD；密集的条或图集图标用 `UDreamWorldBatch`；固定屏幕尺寸的标签用托管标记；很少变化的曲面仪表板用 XR 表面。没有一种表示适合所有情况，混用时按各自的裁剪、输入和绘制顺序边界拆开。

世界控件默认全速更新。给一个面板打开 **World LOD Settings**（`FDreamWorldLODSettings`）后，面板会在管理器轮询绑定之前检查所有本地视图，包括双眼；没有可用透视数据的视图会让它保持完整细节；当前的聚焦、悬停、按下或拖动，以及 `SetWorldInteractionPriority(true)`（脚本化交互前设置，之后释放）也会请求完整细节。

| 设置 | 默认值 | 含义 |
| --- | --- | --- |
| `bEnabled` | 关 | 现有面板上的 World LOD 默认关闭 |
| `bSleepOutsideView` | 开 | 是否允许在所有本地视图之外休眠；只在场景捕获里显示的面板要关闭 |
| `ReducedDistance` | `1500` | 距离超过该值进入精简（量到包围球近边缘）；0 关闭距离阈值 |
| `ReducedBelowDegrees` | `3` | 视角张角小于该值进入精简；0 关闭角度阈值 |
| `SleepDistance` / `SleepBelowDegrees` | `0` / `0` | 休眠阈值；默认关闭 |
| `Hysteresis` | `0.1` | 10% 迟滞，避免在边界来回切换 |
| `SleepDelay` | `0.2` 秒 | 在所有视图之外多久后休眠 |
| `ReducedRefreshInterval` | `0.1` 秒 | 精简状态下的刷新间隔 |
| `BoundsPadding` | `5` cm | 给超出边界的子级、效果和跟踪运动留的包围盒余量 |

距离量到根包围球体的近边缘，角度使用其以度数为单位的直径，任一阈值命中就会降级；最近的相关视图决定层级。完整、精简、休眠三种状态的工作量：

| 状态 | 绘制与输入 | 调度的工作 |
| --- | --- | --- |
| 完整 | 作者设置的设置 | 正常轮询，每个 UI tick 一次内容回调 |
| 精简 | 作者设置的设置 | 进入时以及 `ReducedRefreshInterval` 之后刷新 |
| 休眠 | 布局可见性被抑制，无命中 | 不调度内容回调，也不求值轮询的绑定 |

移动始终以全速跟随父级；被调度的刷新控制轮询和 `OnWorldContentRefresh`，FieldNotify 事件、自定义游戏 tick、补间和外部代码仍可能继续工作，所以重汇总逻辑应放进回调。`RequestWorldContentRefresh()` 请求一次完整更新，包括休眠中的面板。`.dui` 页面用 `UDreamWorldWidgetUserWidget` 作为父类，用 `Shown <- ShowWorldDetails` 与 `Shown <- ShowWorldSummary` 切换细节组和紧凑组，两者都是通知字段；现有类也可以监听 `OnWorldLODChanged`。场景捕获或延伸很远的几何体要禁用视图外休眠，或让面板不受管理。

**重复几何体。** 一个画布下的 `UDreamWorldBatch` 用 `FDreamWorldBatchItem`（唯一整数 ID、中心放在 `LocalTransform`、宽度沿局部 Y、高度沿 Z、条形的 TrackColor / Color / 归一化 Progress，图标的 Shape 与 UV）提交被动条和图标，`SetProgress`、`SetItemTransform`、`RemoveItem` 按稳定 ID 更新。它保持插入顺序，每个网格段最多打包 2048 项，连续静态记录按 128 一组、变化记录按 8 一组；一次变更只需修补受影响的块。`GetBatchStats` 报告提交和区段修补。不同的裁剪、纹理或必须交错的内容要用不同的视觉元素；这些项没有单独的聚焦和指针命中。把 **Dream World Instances Component**（`UDreamWorldInstancesComponent`）加到场景 Actor 上，则用三组 UE 实例化静态网格体分别画轨道、非空填充和图标，不需要画布，也不需要自定义美术；`GetInstanceStats` 查看计数。实例顺序由引擎决定，没有 DreamGUI 裁剪、单独输入或稳定的半透明顺序；自定义美术用 `SetAppearance` 提供居中网格（沿 Y 宽 100、沿 Z 高 100、朝 −X，默认深度 100 单位等于局部 0.1 单位）。

**指针查询。** `r.DreamUI.WorldRayIndex` 为世界指针启用共享的保守空间索引，设为 0 可与全量扫描比较；大量移动的根会重建索引，少量变更只重新拟合。画布内部在达到 512 个视觉元素时由 `r.DreamUI.CanvasRayIndexMinVisuals` 启用局部索引，设为 0 保持扫描。比较开销用 `UDreamBaseRaycaster::GetCanvasRaycastStats()` 的快照相减，关注 `VisualsTested`、`Visuals`、`IndexBuilds`、`IndexReuses`、`IndexRefits` 与 `GatherCycles`；`GatherCycles` 包含索引维护，总体收益要看挂钟帧时间。Development 构建和 PIE 中可用的控制台命令：`DreamUI.WorldStats`（世界计数、LOD 轮询、标记池、稀疏上传、每个射线检测器的最后一次查询）、`DreamUI.WorldStats csv`、`DreamUI.WorldDebug 1|2|0`（显示面板与表面边界：Full 绿、reduced 黄、sleeping 红、surface 青；`2` 还显示缓存的射线、候选数与 XR 命中点）、`DreamUI.Stats`、`DreamUI.Binding.Dump`。检查批次边界时看相邻的材质、混合、纹理与遮罩差异；`MeshRectCoveragePct` 累加裁剪后的局部矩形，真实开销要看 GPU 捕获。

<a id="screen-space-markers"></a>

## 屏幕空间标记

目标上方的名牌、路径点提示这类 UI 画在屏幕上而不是关卡里，每帧由一个世界位置投影而来，保持固定的屏幕尺寸。两种添加方式结果相同：从 Place Actors 放 **DreamUI Screen Widget Actor**（`ADreamScreenWidgetActor`，唯一根组件 `UDreamScreenWidgetComponent`），或把 **DreamUI Screen Widget**（`UDreamScreenWidgetComponent`，继承 `USceneComponent`）加到任意 Actor 上。组件自己的 `GetComponentLocation()` 就是被追踪的世界点，把它移到或挂到目标上即可。

`WidgetClass` 指向一个 `UDreamUserWidget` 蓝图（由 `.dui` 编译的类也可以）。默认在 `BeginPlay` 时在所属玩家的屏幕根上创建层级，在 `EndPlay` 时用 `RemoveFromViewport` 移除并销毁整棵树。

| 属性 | 默认值 | 作用 |
| --- | --- | --- |
| `WidgetClass` | 空 | 要呈现的控件蓝图；修改只在重建时生效 |
| `SortOrder` | `0` | 屏幕页面之间的绘制顺序，传给 `AddToPlayerScreen` |
| `MarkerSize` | `(256, 256)` | 标记在画布单位下的屏幕尺寸，通过 `SetDesiredSizeInViewport` 应用 |
| `bFollowTarget` | 开 | 每帧从 `GetComponentLocation()` 刷新锚定位置 |
| `bHideWhenProjectionFails` | 开 | 投影失败（目标在相机后方、世界到屏幕转换失败）时折叠控件 |
| `PlayerIndex` | `0` | 哪个本地玩家拥有页面**并**定义投影相机 |
| `ViewModelName` | 空 | `WidgetClass` 上用于接收本组件作为目标的视图模型条目名 |
| `TargetSetterFunctionName` | `SetTarget` | 在该视图模型上调用的函数名 |
| `LoadedWidget` | 只读 | 创建出的屏幕页面，托管时可能处于待处理或池化状态 |

运行时 `RefreshScreenPosition()` 重新计算一次位置（Tick 会调用），`GetLoadedWidget()` 返回活动页面。

**页面怎么放置。** 通过普通视口路径添加的页面是全铺满的，屏幕栈刷新时会重新套用全铺满几何布局，把标记位置重置；这个组件显式退出该行为：

1. 在 `UDreamScreenUISubsystem::GetOrCreateScreenRoot(OwningPlayer)` 上创建控件，用 `AddToPlayerScreen(LoadedWidget, OwningPlayer, SortOrder)` 注册；
2. 给出点锚点 `(0.5, 0.5)`–`(0.5, 0.5)`（与 `ProjectWorldToAnchoredPosition` 的原点一致）、居中轴心 `(0.5, 0.5)` 和由 `MarkerSize` 决定的尺寸；
3. 对页面调用 `SetPageHasCustomPlacement(LoadedWidget, true)`，屏幕栈的全铺满刷新就不会动它。

每帧 `RefreshScreenPosition()` 调用 `UDreamCanvas::ProjectWorldToAnchoredPosition(Player, GetComponentLocation(), AnchoredPosition)`，再用 `SetPositionInViewport` 写入；标记保持屏幕尺寸，没有 3D 变换。`.dui` 根节点仍然要填满父级（锚点 `(0,0)`–`(1,1)`、`SizeDelta` 为零），否则 `MarkerSize` 会再加上页面内部的第二次放置。

**分屏与 ViewModel 目标。** `PlayerIndex` 同时决定页面的所属玩家和投影相机：页面建在该玩家的屏幕根上，投影用同一个玩家的 `APlayerController`，所以分屏时页面的视口与相机始终属于同一个玩家。视图模型的 `SetTarget` 必须是实例函数、参数是能接受此场景组件的对象引用、无返回值，不能是相机组件之类的参数；`ViewModelName` 为空时绑定保持禁用。标记会在页面解析完视图模型之后、`OnInitialized` 和第一次属性绑定求值之前调用 setter；通用注册前回调更晚，初始化之后才提供的视图模型收不到这次调用。getter 请用 `IsValid` 保护并给模板、预览和未绑定目标安全的默认值；缺少条目时按 Verbose 记录，setter 缺失或不兼容时记警告，两者都留下普通标记。

**托管标记。** 大量被动标签同时开启 `bManagedMarker` 与 `bFollowTarget`：调度器在 Actor tick 之后接管更新，每个本地玩家共享一次投影，遵循玩家的投影覆盖设置与画布坐标转换。在视口外、相机后方或超过 `MaxDisplayDistance`（0 不限）的标签会被隐藏。托管页面在可见并取得创建槽位之前可能为空，用 `OnMarkerPresented(Page, GroupSize)` 在分配时和组大小变化时提供数据；`DisplayPriority` 高的先分配；非空 `ClusterGroup` 会把同一玩家屏幕上重叠的矩形合并，同优先级按注册顺序，未命名组不做重叠处理。`UDreamScreenMarkerSubsystem` 提供 `Track` / `Untrack` 管理被托管标记，`SetMarkerLimits` 设置每帧新建页面数（`CreationBudget` 默认 16）和空闲池上限（`PoolBudget` 默认 64）；创建槽位为 0 时仍允许复用；`bPoolPresentation` 允许同控件类、玩家、排序顺序的无状态页面重新分配，请在呈现回调里重置所有可见状态。带命名 ViewModel 的页面保留它原来的目标。隐藏的私有页面会停用并保留到所有者结束播放。用 `GetMarkerStats` 或 `DreamUI.WorldStats` 查看积压与复用。

**投影失败不等于屏幕外剔除。** `ProjectWorldToAnchoredPosition` 只在目标位于相机后方或转换失败时返回 `false`，此时 `bHideWhenProjectionFails` 按 `SetShown(false)` 折叠控件。对相机前方但投影到视口外的点，API 仍返回 `true`，所以这个开关不会剔除或钳制屏幕外标记；需要边缘钳制或剔除时要在控件里自己做。自动化筛选器 `DreamGUI.ScreenWidget.*` 用编译好的 `.dui` 夹具覆盖分屏归属与手放几何、setter 签名与默认跳过绑定、投影失败只按开关折叠。

<a id="platform-validation"></a>

## 平台与验证范围

- 1.1.0 的发布与验证目标是 **Win64 上的 UE 5.8**；随附资产用 5.8 保存。Mac、Linux、iOS 从未编译或运行；主机平台不在任何模块的允许列表；专用服务器没有构建过，也不会为空间交互区域创建面板。
- Android arm64 和 Quest 3 只做过 Development 构建的冒烟记录，Shipping 和完整自动化没有验证。世界空间与空间 UI 没有独立的设备验证清单；目标平台上的布局、射线命中、遮挡和输入仍需自测。XR 的设备检查项见 [XR 面板、指针与交互](xr.md)。
- 源码里的自动化筛选器（`DreamGUI.Spatial.Callouts`、`DreamGUI.SmartWorld.`、`DreamGUI.ScreenWidget.` 等）验证的是求解、池化、投影和清单等逻辑，不替代实机渲染与设备验收。编辑器工具（3D Designer）只在 Win64 编辑器的验证范围内。
- 平台与打包的完整口径见[打包、平台与已知限制](../troubleshooting/platforms.md)；相关配置与诊断入口见[配置 Project Settings 与默认资源](../start/settings.md)、[诊断、日志与排错入口](../troubleshooting/diagnostics.md) 与 [API 参考](../Reference/index.md)。

相关页面：[XR 面板、指针与交互](xr.md)、[使用编辑器调试工具](../tools/editor-debugging.md)、[渲染、混合、遮罩、渐变与效果](../features/rendering.md)、[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)。
