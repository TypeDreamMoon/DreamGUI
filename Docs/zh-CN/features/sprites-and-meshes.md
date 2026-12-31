---
title: "自定义网格、精灵与图集"
description: "说明 DreamGUI 视觉元素背后的几何与图像数据：自定义网格和网格源、画布网格与直接网格、精灵数据与两种图集、序列播放器、数据化纹理和静态网格缓存，以及各自的默认值、开销与失败面。"
---

一个视觉元素回答“画成什么”，这一页回答“顶点和图像数据从哪里来”。三者最容易混在一起：

- `Sprite` 视觉本身不含图，它引用一份精灵数据，才知道该画图集里的哪一块；
- `StaticMesh` 在运行期读不到 `UStaticMesh` 的网格数据，得先有一份编辑期烘好的缓存；
- `CustomMesh` 的几何不一定是矩形，由“网格源”在几何更新时现场生成。

`.dui` 能直接写出的相关视觉标签只有 `Sprite`、`Texture`、`StaticMesh`（2D 线条是 `Line2DRaw` / `Line2DChildren`）；`CustomMesh` 故意没有标签，其余大多是 C++ 与资产类型。视觉的绘制路径、合批、后端差异与效果见[渲染、混合、遮罩、渐变与效果](rendering.md)，`.dui` 节点写法见[用 `.dui` 文本编写界面](../authoring/dui.md)。

<a id="custom-mesh"></a>

## 自定义网格

<a id="mesh-and-source"></a>

### 网格与网格源

`UDreamCustomMesh`（`UDreamVisualBatchMesh` 的子类）自己不拼矩形：它把几何生成外包给 `CustomMesh` 属性，也就是一个 `UDreamUICustomMeshSource`（抽象基类，`EditInlineNew`，可内联建）。类是 `NotBlueprintable` 的，但网格源是 `Blueprintable` 的，可以写成蓝图类再填进属性。

| 方法（`UDreamUICustomMeshSource`） | 蓝图事件 | 作用 |
| --- | --- | --- |
| `OnFillMesh(...)` | `ReceiveOnFillMesh`，显示名 *OnCreateMesh* | 往画布几何里填顶点与三角形。 |
| `GetHitUV(...)` | `ReceiveGetHitUV`，显示名 *GetHitUV* | 把命中三角形的点换算成 UV；默认可用 `GetHitUVbyFaceIndex(InDreamMesh, FaceIndex, HitPoint, OutUV)` 做重心插值。 |
| `SupportDrawcallBatching()` | `ReceiveSupportDrawcallBatching`，显示名 *SupportDrawcallBatching* | 这种网格能否和 2D 元素合批；默认 `false`。 |

这些钩子被调用时，`InDreamMesh` 是被画的那个 `UDreamVisualBatchMesh`。基类默认实现什么都不做；源码只在“类是蓝图编译出来的”或非原生类上转发到蓝图事件，C++ 子类直接重写虚函数。填几何用基类 `UDreamUIGeometryHelper` 的工具：

- `AddVertexSimple(Position, Color, UV0)`、`AddVertexStruct(Vertex)` 加顶点；
- `AddTriangle(Index0, Index1, Index2)` 加三角形；
- `SetMesh(Vertices, Indices)` 整块替换；
- `AddVertexTriangleStream(VertexStream)` 追加三角形流。

**几何按控件尺寸缩放。** 两个内置源都读取 `Widget->GetWidth()`、`GetHeight()` 和 `GetPivot()` 来生成顶点，而不是读源自己的矩形，所以控件矩形变化时图形会跟着拉伸；需要固定形状就把控件尺寸控住。

| 内置源（显示名） | 属性与默认 | 说明 |
| --- | --- | --- |
| `DreamCustomMeshSource Cylinder` | `CylinderArcAngle`：−180…180，默认 `45` | 把矩形弯成一段圆柱面：半径等于控件宽度除以弧角（弧度），段数在 4 到 32 之间按弧角插值。 |
| `DreamCustomMeshSource CurvyPlane` | `Segment`：1…200，默认 `10`；`ShapeCurve`，默认三键 `(0,0) → (0.5,1) → (1,0)`；`CurveScale` 默认 `100` | 沿宽度方向按曲线抬高或压低平面；`Segment` 越大越平滑。 |

两个内置源都是三维几何，源默认 `SupportDrawcallBatching()` 返回 `false`，所以不会和平面 2D 元素合进同一个绘制调用。它们会使用边缘抗锯齿；没有 MSAA 时轮廓由网格边缘路径平滑，见[渲染页的抗锯齿说明](rendering.md#anti-aliasing)。

<a id="no-dui-tag"></a>

### 为什么没有 `.dui` 标签

`UDreamCustomMesh` 没有 `DECLARE_DREAM_GUI_VISUAL`。源码给出的原因很直接：它画的是“源递给它的东西”，而 `.dui` 语言没有把源写进去的办法；如果给一个 `CustomMesh` 标签，写出来的控件只会“什么都不画，还不说明原因”。派生类 `UDreamUMGWidget` 有 `UMGWidget` 标签，因为它托管的是属性。

这个取舍由自动化测试 `DreamGUI.Text.EveryVisualIsSpellableOrIsDeliberatelyNot` 双向守着：所有具体视觉要么有 `.dui` 标签，要么列在“刻意不提供标签”的例外名单里（附原因）；名单里的类哪天有了标签，测试也会失败。设计器调色板里仍能添加 *Custom Mesh* 视觉，只是不能写进 `.dui`。UMG 互操作见[在 DreamGUI 中嵌入 UMG](umg-interop.md)。

<a id="canvas-mesh"></a>

## 画布网格与直接网格

<a id="mesh-component"></a>

### 装几何的那块网格

`UDreamUIMeshComponent` 不是给作者挂的视觉，而是画布用来装几何的 `UMeshComponent`。它把渲染段分成五类：

| 段类型 | 用途 |
| --- | --- |
| `Mesh` | 画布合批出来的普通 2D 几何。 |
| `DirectMesh` | 直接网格视觉，例如 `StaticMesh`、`NiagaraSystem`。 |
| `PostProcess` | 后处理视觉。 |
| `ChildCanvas` | 嵌套的子画布。 |
| `Group` | 图层组或合成组的开合标记，组内内容会先画进自己的纹理。 |

几何刷新在这里做原地修补（`TryPatchMeshSection`）与认领池化段（`ClaimPooledMeshSections`）；`DreamGUI.Memory` 报的网格段计数和顶点/索引字节数来自它。`DreamUI.Stats` 里的绘制与数据更新统计见[使用编辑器调试工具](../tools/editor-debugging.md)。

<a id="direct-mesh"></a>

### 直接网格的多段与逐帧顶点

`UDreamVisualDirectMesh` 是直接网格视觉的基类。它默认每视觉一个绘制调用，但可以重写 `GetSegmentCount()` 拆成多个段，每段一个网格段和绘制调用；每段可以重写 `GetSegmentShading()` 让画布来设定色（内置着色器或材质、裁剪数据、遮罩纹理与混合模式），也可以重写 `WantsFrameRefresh()` / `RefreshMeshSegments()` 在画布发送网格段之前每帧写自己的顶点。

`StaticMesh` 走这条路；Niagara 视觉也建在它上面，所以一个 Niagara 系统里的每个渲染器都是独立段，见[Niagara 视觉](rendering.md#niagara)。直接网格不参与 2D 合批，纹理遮罩、图层组与渲染层对它的具体限制见[渲染](rendering.md#batching-rules)。

<a id="2d-lines"></a>

### 2D 线条

`UDream2DLineRendererBase`（`DreamGUIExtensions`，抽象，`NotBlueprintable`）是 `Line2DRaw`、`Line2DChildren` 两个 `.dui` 标签的公共基类。它继承 `UDreamImage`：线条也是用刷子（图像或材质）画的，只是顶点沿点列生成，不是矩形。

| 属性 | 默认 | 说明 |
| --- | --- | --- |
| `LineWidth` | `10` | 线宽，最小 0；`LineWidthTo(值, 时长, 延迟)` 可补间。 |
| `EndType` | `Cap` | `None`、`Cap`（两端各加一块端帽）、`ConnectStartAndEnd`（首尾相连，至少 3 个点）。 |
| `bEndCapSizeAffectByLineWidth` | `false` | 仅 `Cap` 时有效：线宽大于或小于刷子宽度时，端帽是否跟着缩放。 |
| `LineWidthOffset` | `0.5` | 0…1；沿行进方向把可见线宽“推”过去，做流动感。 |

基类对首选宽高“弃权”（`GetPreferredWidth` / `GetPreferredHeight` 取消 `UDreamImage` 的答案），因为刷子说明不了线有多长，长度由点决定；`Line2DRaw` 的点是作者给的，会重新给出真实尺寸。它的轮廓不是矩形轮廓，边缘抗锯齿按它自己的轮廓处理。

<a id="sprite-data"></a>

## 精灵数据

**精灵就是“大图集里的一小块图”。** `UDreamUISpriteData`（基类 `UDreamUISpriteData_BaseObject`，抽象）保存这一块的来源与打包方式：

| 成员 | 说明 |
| --- | --- |
| `SpriteTexture` | 源图；静态打包时用来生成图集，动态图集在运行期从它拷贝像素。 |
| `SpriteInfo` | `FDreamUISpriteInfo`：`Width` / `Height`（`uint16`）、`Border` / `Padding`（`FMargin`），以及 `MinUV` / `MaxUV` 与九宫格边框用的 `BorderMinUV` / `BorderMaxUV`。 |
| `PackingType` | `Static` 或 `Dynamic`（默认）。 |
| `PackingAtlas` / `AtlasTextureIndex` | 仅 `Static`：进哪张 `UDreamUIStaticSpriteAtlasData`，以及在它的纹理数组里的下标。 |
| `PackingTag` | 仅动态打包：同标签的精灵打进同一组动态图集，默认 `"Main"`。 |
| `bUseEdgePixelPadding` | 默认 `true`：图集里相邻精灵之间保留边缘像素填充，避免采样串色。 |

颜色不在精灵数据上，在渲染它的视觉上；`UDreamSprite` 的 `DrawType`（`Normal`、`Sliced`、`SlicedFrame`、`Tiled`、`Filled`）、`PixelsPerUnitMultiplier`、`FillMethod`、`FillAmount` 等属于视觉，不属于数据。九宫格的边距由 `SpriteInfo` 的 `Border` 决定。

几个入口：

- `CreateDreamUISpriteData(Outer, Texture, Border, PackingTag = "Main")` 可以在运行期按一张 `UTexture2D` 造精灵数据；
- `GetDefaultWhiteSolid()` / `GetDefaultFrameRect()` 是内置的纯白与边框精灵；
- `ReloadTexture()` 在源图变化后重新解析纹理与 UV（不支持静态图集）；
- `GetPackingTag()` / `HavePackingTag()` 读取标签。

<a id="packing-tag-none"></a>

### `PackingTag = None` 与失败回退

- 动态打包的精灵在 `PackingTag` 为 `None`（且没有 `PackingAtlas`）时 `IsIndividual()` 为真：这个精灵不再被打包，视觉把 `SpriteTexture` 当普通纹理直接采样，行为接近 `Texture` 视觉。`PackingTag` 的默认行被 `DreamGUI_Hidden` 藏起来，在 `Dynamic` 下改由 `AtlasPacking` 分类里的一行编辑：可以直接输入标签，也可以从已有标签下拉选择；旁边还有 *Open Atlas Viewer* 按钮。
- **源图必须是 `BGRA8`。** 图集是 `PF_B8G8R8A8`；源图格式不是 `BGRA8` 时无法拷贝进图集，源码会警告并自动把 `PackingTag` 清成 `None`，退回单独纹理。
- 动态打包放不下时（例如源图比该标签允许的最大图集还大），`PackSprite` 返回失败，源码同样警告、把 `PackingTag` 清成 `None` 并重新加载纹理。
- `PackingType = Static` 而 `PackingAtlas` 为空时不会回退到动态打包：`InitSpriteData` 的静态分支只在有图集时取图集纹理，也不会改读源图，结果是视觉拿不到纹理。静态精灵务必指定图集。

<a id="atlas-types"></a>

## 两种图集

<a id="static-atlas"></a>

### 静态图集

`UDreamUIStaticSpriteAtlasData`（`NotBlueprintable`、`NotBlueprintType`，只能当资产）在编辑器里和 cook 时把加入的精灵打进一张或一组图集纹理（`AtlasTextureArray`），并把合并好的像素数据与尺寸一起存进资产。运行期没有打包开销，支持 mipmap；代价是运行期不能再往里加精灵，源图变化或增删精灵都会让图集在编辑器里重打。

| 设置 | 默认 | 说明 |
| --- | --- | --- |
| `AtlasTextureUseSRGB` | `true` | 生成的图集纹理是否按 sRGB 使用。 |
| `AtlasTextureFilter` | `Trilinear` | 生成的图集纹理过滤方式。 |
| `SpaceBetweenSprites` | `2` | 精灵之间的像素间距。 |
| `EdgePixelPadding` | `2` | 边缘像素填充宽度。 |
| `MaxTextureSize` | `2048×2048` | 单张图集纹理的上限；从 `32×32` 开始按需翻倍，装不下就开下一页。 |

图集按页打包，超出单页容量会生成下一个纹理数组元素，直到装下所有精灵；如果某个精灵在 `MaxTextureSize` 内都放不下，`PackAtlas` 直接返回失败，本次打包不产出图集，并在编辑器和日志里报错一次（同一轮打包只提示一次），需要移除过大的精灵或拆到多个图集。静态图集自己缓存了一份 mip 像素数据（`TexturePixelData` 与 `TexturePixelDataMD5`），用来在重打时恢复纹理。

<a id="dynamic-atlas"></a>

### 动态图集

动态图集按 `PackingTag` 分组，由 `UDreamUIDynamicSpriteAtlasManager`（`UEngineSubsystem`）持有，`AtlasMap` 的键就是标签。每组是若干页 `UTexture2D`（每页一张正方形纹理），每页配一个 MAXRECTS 装箱器；数据在 `FDreamUIDynamicSpriteAtlasData` 里：`AtlasTextureArray`、`AtlasBinPackArray`、按最近最少使用排序的 `SpriteDataArray`、记录当前正在采样本组的 `RenderSpriteArray`。

图集大小与纹理参数来自项目设置 *Project Settings ▸ Plugins ▸ DreamUI* 的 `DefaultAtlasSetting`（`FDreamUIAtlasSettings`），可以按标签在 `AtlasSettingForSpecificPackingTag` 里单独覆盖；配置见[配置 Project Settings 与默认资源](../start/settings.md)。默认值：

| 设置 | 默认 |
| --- | --- |
| `AtlasTextureMaxSize` | `2048×2048` |
| `AtlasTextureUseSRGB` | `true` |
| `AtlasTextureFilter` | `Trilinear` |
| `SpaceBetweenSprites` | `2` |

**打包顺序是“先复用、再回收、最后加页”。** `PackSprite` 先试已有页；放不下就按 `RenderSpriteArray` 判断谁还在用，回收没人用的精灵，把页按幸存精灵重排后重试；仍然放不下才加一页。判断“没人用”不是猜的：`RenderSpriteArray` 记录所有正在从这张图集取图的元素，每个元素能说出自己画的是哪个精灵，没被点名的精灵才可回收。

**重排的机制和代价：**

- 装箱器 `MAXRECTS` 没有“还回一个矩形”的操作，所以回收只能把存活的精灵重新装进已有的页（`RepackPages`），按 LRU 顺序从最旧的开始挑；`TouchSprite` 维持这个顺序。
- 重排会移动存活精灵的矩形，它们的 UV 全部过期；`NotifyRenderSpritesAtlasChanged` 逐个通知仍在画的元素重新取 UV（`ApplyAtlasTextureChange`）。
- 重排不清像素：被回收精灵的位置没有元素采样，下一个落进去的精灵会覆盖；整页清一次要整页上传，源码刻意不做。
- `DropEmptyPages` 只丢尾部的空页，**第一页永远保留**。
- 精灵下一次被用到时会重新打包；重排后装不下的精灵会打一条警告并退回“未打包”，下次用时再装。

对外主动释放内存有三档：

| 入口 | 作用 |
| --- | --- |
| `DisposeAtlasByPackingTag(Tag)` | 释放该标签的图集纹理并删除映射条目（精灵本身保留）。头文件注释写明默认 `Main` 不允许释放；1.1.0 的实现里没有额外的 `Main` 保护，调用前要保证屏幕上没有元素在画这些页。 |
| `TrimAtlasByPackingTag(Tag)` | 仅当 `RenderSpriteArray` 已经为空（没有任何元素在画）时释放该标签的页；保留条目，标签设置还在。没有可释放的页时返回 `false`。 |
| `TrimUnusedAtlases()` | 对所有标签执行上面这一操作，返回释放了多少个图集的页。 |
| `EvictUnusedSpritesByPackingTag(Tag)` | 只回收没人画的精灵并重排，不清空整组，返回被回收的精灵数；页腾空后顺带丢掉尾部空页。 |

**动态图集不会自己缩小。** 只有“要加页但先回收”这条路径会自动重排；要确定把显存还给系统，需要在关卡切换、关闭拥有某标签的界面等时机主动调用 `TrimAtlasByPackingTag` 或 `TrimUnusedAtlases`（或对要保留的标签用 `EvictUnusedSpritesByPackingTag`）。调用 `DisposeAtlasByPackingTag` 后，组里的精灵会被标回“未初始化”，下次被使用时会重新加入并按需打包。

1.1.0 的修正：打包后的游戏会保住默认精灵资产不被垃圾回收，并能在图集页缺失或材质回退时恢复。`DreamGUI.Memory` 会报告每个精灵图集的页数。

<a id="sequence-players"></a>

### 序列播放器

精灵和纹理都可以逐帧播放。三个类共用 `UDreamImageSequencePlayer`（抽象行为组件）的时钟：

| 类 | 模块 | 要求的视觉 |
| --- | --- | --- |
| `UDreamImageSequencePlayer`（抽象） | `DreamGUI` | — |
| `UUISpriteSequencePlayer` | `DreamGUI` | `Sprite` 视觉 |
| `UUISpriteSheetTexturePlayer` | `DreamGUIExtensions` | `Texture` 视觉 |

基类默认：`Fps = 24`（ClampMin 0.0001，注释写明必须保持大于零；用到 `Fps` 的入口会把它拉回大于零）、`bLoop = true`、`bPlayOnStart = true`、`bAffectByGamePause = false`、`bAffectByTimeDilation = false`、编辑器里的 `bPreviewInEditor = true`。入口有 `Play()`、`Stop()`、`Pause()`、`SeekFrame(Frame)`、`SeekTime(Seconds)`、`GetIsPlaying()`、`GetDuration()`、`SetFps()`、`SetLoop()`。它借助一个 `UDreamTweener` 的更新回调推进时间，所以没有补间管理器时不会自己走，见[动画](animation.md)。

- `UUISpriteSequencePlayer`：`SpriteSequence` 是 `UDreamUISpriteData_BaseObject` 数组；`bSnapSpriteSize` 默认 `true`，播到某帧时顺便把控件尺寸设成该精灵的尺寸；`SetSpriteSequence` / `SetSnapSpriteSize` 可运行期修改。设计器调色板里添加它时会要求视觉是 `Sprite`。
- `UUISpriteSheetTexturePlayer`：把一个网格贴图当序列，`WidthCount` / `HeightCount` 默认都是 `8`，表示横向、纵向几格；两份计数派生出每格的 UV 尺寸和一整轮时长，`SetWidthCount` / `SetHeightCount` 会立刻重新派生并影响正在播的动画。要求视觉是 `Texture`。

<a id="data-textures"></a>

## 数据化纹理

GPU 侧的着色器要读 CPU 每帧为每个控件、每个裁剪层、每个矩形块算出的数据，DreamGUI 把这些数据放进一张“数据纹理”，由着色器用 `Load` 按行或块读取。

| 类型 | 角色 |
| --- | --- |
| `UDreamUIDataAsTexture` | `UDataAsset`，按块分发纹理行：`Init(BlockSizeInByte, PixelFormat, InitialTextureHeight = 32)`、`RegisterBuffer()` 取一块、`UpdateBlock(位置, 数据)` 写入、`UnregisterBuffer(位置)` 归还；批模式下 `PrepareForBatchUpdate()` → 多次 `UpdateBlock` → `Flush()` 一起送出。`GetDataTexture()` 给出底层纹理。 |
| `UDreamUIDataTexture` | 底下那张真纹理，`UTexture` 子类，`Transient`、非蓝图类型，只在运行期创建、不保存不复制。入口：`Initialize(Width, Height, Format, BytesPerPixel)`、`Grow(Height)`（只增不减）、`Upload(Updates)`、`MakeReadOnly()`、`GetTextureForDraws()`。 |

像素格式是 `EDreamUIDataAsTexturePixelFormat`：`R8`、`R16`、`R32`、`R8G8B8A8`、`R16G16B16A16`、`R32G32B32A32`。一次 `Upload` 接收一批 `FDreamUIDataTextureUpdate`，每条描述一行上的若干像素，或同一段像素在连续多行上的重复（`Rows`）。

**它换掉了 `UTexture2DDynamic` 的“换对象”做法。** 行用完时，渲染线程把数据搬进一张更高的新纹理；在同一条命令里把材质、材质实例和内置着色器绑定的纹理引用指向新分配，所以采样这张纹理的东西会自动跟着走——不需要重设参数、重建绘制调用或刷新 RHI。旧的 `UTexture2DDynamic` 是换成一个新对象，每个材质实例、每份渲染线程副本都很容易被漏通知，拿到已经被回收的纹理。`UDreamUIDataTexture` 的尺寸刻意不放在 UPROPERTY 里：它在 transient 包里创建，不保存、不复制；即使被复制到别处，副本也没有尺寸，不会创建资源。它也不会缩小。

别和[材质与渲染线程代理](rendering.md#material-proxy)混淆：材质代理解释“谁回答材质参数”，数据化纹理解释“数据放在哪张纹理上”；数据更新的统计与批处理开关见[移动数据与相关开关](rendering.md#data-texture-updates)。

<a id="static-mesh-cache"></a>

## 静态网格缓存

`UDreamStaticMesh` 想在 UI 里画一个 `UStaticMesh`，但运行期读不到引擎的网格数据，所以在编辑器里先烘一份 `UDreamUIStaticMeshCacheData` 资产：

- 在细节面板给它指定 `MeshAsset`；它把网格烘成 `VertexData`（`FDreamUIStaticMeshVertex`：`Position`、`TangentX`、`TangentZ`、`Color`、`UV0`–`UV3`）、`IndexData`、`Material` 和 `MeshBounds`。
- `EnsureValidData()` 在编辑器里按 `MeshAsset` 重烘；cooked 构建里什么都不做，因为数据已随资产保存。`InitFromStaticMesh` / `ClearMeshData` 供编辑器内部使用。
- 首选尺寸从网格包围盒摊到 UI 平面得到；`UDreamStaticMesh` 是直接网格视觉，每实例一个绘制调用。

`UDreamStaticMesh` 的旋钮：

| 属性 | 默认 | 说明 |
| --- | --- | --- |
| `MeshCache` | 空 | 必填的静态网格缓存资产。 |
| `VertexColorType` | `NotAffectByUIColor` | `MultiplyWithUIColor` 把网格顶点色乘上 DreamGUI 的颜色参数；`ReplaceByUIColor` 用 UI 颜色替换网格顶点色；`NotAffectByUIColor` 只用网格自己的顶点色，不理会 UI 颜色。 |
| `ReplaceMaterial` | 空 | 默认情况下，网格使用其缓存材质。设置 `ReplaceMaterial` 可覆盖它。在 Details 中清空该字段或调用 `SetReplaceMaterial(nullptr)` 可恢复当前的缓存材质。`GetRenderMaterial()` 返回正在使用的材质。没有可用材质时，`GetOrCreateDynamicMaterialInstance()` 会发出警告并返回 null。 |

要在运行时为可见网格着色，请使用读取顶点颜色的材质，并选择 `ReplaceByUIColor` 或 `MultiplyWithUIColor`。对 `Color`、alpha、继承的色调或不透明度的更改会在下一次画布更新时生效。相乘始终从缓存的顶点颜色开始，因此重复更改不会累积。切换到 `NotAffectByUIColor` 可恢复原始颜色，而无需更改网格或材质。

缓存为空、顶点或索引为空、或顶点数达到一个绘制调用能索引的上限（`LEXUI_MAX_VERTEX_COUNT`，默认 `65535`）时，`HaveValidData()` 返回 `false`，不画；超限的情况每个网格只报一次错，并提示改用更小的网格，或在 `DreamGUI.Build.cs` 里打开 32 位索引缓冲（源文件里 `LEXUI_USE_32BIT_INDEXBUFFER` 的定义默认被注释掉，需要重新编译插件）。这个视觉带 `Experimental` 标记，调色板里的显示名是 *Static Mesh (Experimental)*；`.dui` 标签是 `StaticMesh`。

<a id="limits"></a>

## 边界与排错

- `CustomMesh` 在 `.dui` 里不存在，这是有测试守着的决定；自定义网格源为空时不会画任何东西，也不会自动报错，记得给 `CustomMesh` 指定源。
- 自定义网格源读的是控件的宽高和枢轴，图形随控件矩形缩放；两个内置源是 3D 几何，默认不合批。
- 精灵源图必须是 `BGRA8`；静态打包的精灵应使用 `PackingType = Static` 并指定 `PackingAtlas`，不要指望自动退回动态打包。
- 动态打包失败会把 `PackingTag` 自动清成 `None`，此后该精灵作为独立纹理绘制；需要重新打包时在编辑器里把标签设回去并保存，或换一张 `BGRA8`、放得下的源图。
- 静态图集运行期不能加精灵；单个精灵超过 `MaxTextureSize` 会让整次打包失败（错误一次）；`MaxTextureSize` 只在编辑器和 cook 阶段生效。
- 动态图集不会自动缩页；用 `TrimAtlasByPackingTag` / `TrimUnusedAtlases` / `EvictUnusedSpritesByPackingTag` 释放，调用前确认屏幕上没人画这些页。`DisposeAtlasByPackingTag` 对默认标签 `Main` 的保护只写在头文件注释里，1.1.0 实现没有拦截。
- 动态图集的 `RenderSpriteArray` 决定谁算“还在用”；只创建了精灵数据但没有任何视觉在画，该精灵就可能被回收；下次用到会重新打包。
- `UDreamUIDataTexture` 只增不减，`Grow` 不会缩小；`UDreamUIDataAsTexture` 的数据块要在不再使用时 `UnregisterBuffer`。
- `StaticMesh` 缓存必须在编辑器里烘；运行期改 `MeshAsset` 不会自动重烘，要回到编辑器保存。顶点超限时先减面，或在插件源码里打开 32 位索引缓冲后重编。
- 序列播放器靠 `UDreamTween` 更新回调推进；检查这个世界是否有补间管理器，静止不动的序列通常不是 `Fps` 的问题（`Fps` 小于等于零会被拉回）。查看 `DreamGUI` 日志类别、统计与内存报告见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)与[使用编辑器调试工具](../tools/editor-debugging.md)。
