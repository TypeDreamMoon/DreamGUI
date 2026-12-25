---
title: 渲染
description: 渲染器如何工作——DreamGUIRenderer 视图扩展、世界画布的两种渲染器、绘制调用批处理、渲染图层、视觉元素上的材质（渲染线程代理、DreamUI_IsRenderByDreamUIRenderer、在 sRGB 编码值上混合且由渲染器自行预乘）、渲染目标画布、屏幕效果，以及 r.DreamUI.Verify* 检查。
---

<a id="the-renderer"></a>

## 渲染器

DreamGUI 自己的渲染器是 `FDreamUIRenderer`，一个场景视图扩展（`FSceneViewExtensionBase`），位于底层 `DreamGUIRenderer` 模块中。它对控件一无所知：视图扩展、绘制渲染目标画布的渲染命令、着色器、顶点和索引格式、画布用来应答其参数的材质代理、屏幕效果共用的后处理代理，以及 `DreamUI.Stats` 背后的阶段计时都位于该模块中；核心模块注册它所需的内容，渲染器负责执行。

它仅针对引擎的公开头文件进行编译：场景深度通过公开的场景纹理 API 读取，并且静态检查会拒绝任何指向 `Runtime/Renderer/Private` 或 `Internal` 的 include 路径。它在其他视图扩展中的顺序由 `PriorityInSceneViewExtension` 决定（*Project Settings > Plugins > DreamUI*；数值越大越靠前）。它记录日志到 `LogDreamGUIRenderer`，`stat DreamGUI` 仍然显示其计数器。

由谁绘制一棵树取决于其根画布的渲染模式（参见[画布](canvas.md)）：

| 渲染模式 | 由谁绘制 |
| --- | --- |
| `ScreenSpaceOverlay` | DreamGUI 的渲染器，在场景之后绘制到视口上 |
| `WorldSpace_DreamUI` | DreamGUI 的渲染器，在场景之后按 DreamUI 的顺序绘制，按 `BlendDepth` 的说明被场景深度遮挡；无光照、无后处理 |
| `WorldSpace` | 引擎的渲染器：画布的网格是普通场景图元，接受光照、雾、遮挡和后处理，并按半透明规则排序 |
| `RenderTarget` | DreamGUI 的渲染器，通过其自己的渲染命令绘制到目标中 |

在两种世界空间后端之间如何选择见[世界空间 UI](world-space.md)。渲染器不能共享渲染数据：一个画布挂到渲染模式与之不兼容的另一个画布下时，其渲染数据会被重新创建。

<a id="flicker-with-fsr-frame-generation"></a>

### FSR 帧生成时的闪烁

如果 `ScreenSpaceOverlay` 画布在隔帧消失，而 UMG 保持可见，请在独立游戏中尝试 `r.FidelityFX.FI.Enabled 0`。保持超分辨率启用。如果闪烁停止，请重新开启帧生成并尝试 `r.FidelityFX.FI.CaptureDebugUI 1`。请在 PIE 之外的游戏窗口中测试。FSR 4.1.2 插件在编辑器视口中跳过帧插值。

在 UE 5.8 搭配 FSR 4.1.2 和 DX12 时，即使选择了 UI Extraction，引擎交换链（`r.FidelityFX.FI.OverrideSwapChainDX12=0`）每个游戏帧仍会重绘 Slate 两次。使用 FSR 自己的交换链时，只有在 UI Extraction 和异步工作负载都关闭时，它才会重绘 Slate。第二次绘制包含 UMG，但不会重新运行 DreamGUI 的场景视图扩展。`CaptureDebugUI` 允许 FSR 将覆盖层从第一次绘制复制到第二次绘制。FSR 4.1.2 默认在 Shipping 中关闭此设置，在开发构建中开启。

在使用此路径的独立 DX12 游戏中，DreamGUI 会检查是否存在带有一个可视元素或子控件的活动屏幕空间根。如果 FSR 默认未开启捕获，DreamGUI 会将其启用，直到最后一个此类根消失或帧生成停止。显式的项目值（包括零）优先。

即使没有活动的 DreamGUI 覆盖层也要保持捕获启用，请在 `Config/DefaultEngine.ini` 中的 `[ConsoleVariables]` 下添加此设置。请在 UI 后方有移动内容的打包构建中检查。

```ini
[ConsoleVariables]
r.FidelityFX.FI.CaptureDebugUI=1
```

<a id="batching"></a>

## 批处理

画布按层级顺序收集其元素，并将可以合并的相邻元素——相同材质和纹理、相同混合方式——合并为一个绘制调用：

- **2D 元素**容易检测重叠，因此它们可以在不改变绘制内容的情况下批处理。一个元素是否为 2D 是在画布的相对空间中决定的：其 Z 位置以及 X 和 Y 旋转必须低于 `AutoBatchThreshold` （*Project Settings > Plugins > DreamUI*）。
- **3D 元素**几乎不可能检测重叠，因此只能批处理到列表的最后一个绘制调用中。这就是为什么渲染变换带有深度、偏航或俯仰的控件会脱离 2D 路径——一张翻转的卡片会多花一个绘制调用。
- 混合方式不同的元素永远不会共享绘制调用。由内置着色器绘制的元素使用其视觉元素的 `BlendMode`（`Alpha`、`Additive`、`Multiply`）；带有材质的元素从材质获取其混合方式，而该枚举仍然参与批处理决策。
- 文本样式（描边、发光……）按控件存储在画布的控件属性纹理中，因此具有不同样式的文本仍会批处理到一个绘制中。
- 诸如 `StaticMesh` 之类的直接网格视觉元素各占一个绘制调用。

一次更新只遍历请求更改的控件，原地修补几何体发生变化的区段，并且当控件只是移动时保留其绘制调用，并将移动后的顶点和边界交给它们。`DreamUI.Stats` 统计每帧执行的是其中哪一种（参见[画布](canvas.md)）。

内置绘制会保留渲染器收集批次时用于存放其渐变行的绘制纹理。如果世界添加足够多的行以使纹理增长，即使画布的绘制列表已冻结，下一次绘制也会使用更高的分配。较早的绘制会保留其原始分配，直到其渲染通道完成。

<a id="updating-rectangles-without-rebuilding-the-tree"></a>

### 在不重建树的情况下更新矩形

使用 `UDreamVisual::SetColor` 设置的顶点着色会与表面颜色相乘。它可以在每一帧变化，而无需重写形状记录。使用 `UDreamRectBlock::SetBodyColor` 可更改表面本身。显式更改主体、渐变、阴影、圆角或尺寸仍会写入记录，即使同一帧中顶点着色也发生变化。

每个世界在根画布阶段按数据资产批量处理矩形写入。已经开启批次的调用方保留所有权。稀疏写入会跳过未触及的行。对于密集突发写入，渲染器可基于其完整的 CPU 副本将小间隙纳入同一个跨度。比较 `DreamUI.Stats` 中的三个级别：`DataTextureUpdates`（逻辑写入）、`DataTextureCommands`（在纹理资源上执行的命令）和 `DataTextureRegions`（实际更新跨度）。`DataTextureRegionBytes` 统计这些跨度，包括任何间隙。它不包括资源创建和增长。`UploadedBytes` 统计提交的负载，包括网格变更。

同一世界中未裁剪的画布共享一个只读的空裁剪行。第一个实际裁剪或组遮罩会在根上分配四个私有行，并更新树中保留的区段。第零行仍表示不裁剪。新的控件属性表从八行开始。每个私有表就地增长，并回收已释放的行。

移动世界根时，只要其区段的顺序、布局、裁剪、剔除和材质仍然一致，就可以保留这些区段。即使局部顶点保持不变，渲染器也会更新其边界和变换。布局发生变化或重叠不确定时会走重建路径。对于大型固定批次，刷新可在工作线程上收集不同的视觉快照。只有在最后一个读取方释放存储后，存储才可复用。

| 设置 | 默认值 | 设为 0 时的比较 |
| --- | ---: | --- |
| `r.DreamUI.RectTintOnly` | 1 | 顶点着色变化时一并重建形状行 |
| `r.DreamUI.BatchRectRows` | 1 | 立即提交矩形写入，除非调用方拥有批次 |
| `r.DreamUI.CompactCanvasTextures` | 1 | 新建画布每张表初始包含 128 个私有行 |
| `r.DreamUI.RefreshWorldRootMoves` | 1 | 移动世界根时重建 |
| `r.DreamUI.DeferRefreshCombine` | 1 | 在做出补丁决策前合并区段几何体 |
| `r.DreamUI.ParallelGeometryRefreshMin` | 1024 | 在每次绘制内串行收集几何体 |
| `r.DreamUI.RecycleGeometrySnapshots` | 1 | 每次都为变更的几何快照重新分配 |

对于隔离比较，请在世界的 UI 管理器上调用 `SetRectRowBatchingOverride`，并在关闭时恢复之前的可选值。该覆盖优先于批处理设置。请在两次运行之间重新创建测试场景，以免现有分配和适用性判定延续下来。

<a id="instancing-compatible-rectangles"></a>

### 实例化兼容矩形

在 `UDreamRectBlock` 上调用 `Face->SetUseRectInstancing(true)`，使其选择启用硬件路径。该控件及其布局、交互和形状数据保持各自的标识。渲染器为兼容的区段使用共享四边形以及由仿射位置、边界 UV、颜色和行索引组成的流。适用性发生变化会使该流失效，即使顶点字节恰好未发生变化也是如此。

此路径在设备上支持 SM5 或更高版本的视图以及 Android Vulkan ES 3.1。静态和动画顶点着色器都会为 Android Vulkan 进行烘焙。桌面端 ES 3.1 预览和 Android OpenGL ES 使用网格路径。实例化要求使用内置渲染器、使用默认形状资产的 Alpha 矩形以及受支持的四边形。自定义材质、几何体修改器、形状混合或变形可能要求使用网格路径。对于不受支持的视图，渲染器会保留 CPU 网格。使用 `SetUseRectInstancing(false)` 可返回普通网格渲染。

在按视图可见性和透明排序之后，状态匹配的相邻世界矩形可以共享一次实例绘制。渲染器会保持它们的顺序。深度和合成的通道边界仍然适用。裁剪遮罩、私有裁剪行、变换层、纹理不匹配和不兼容的变换会阻止跨画布合并。单个画布仍可使用实例流。在选择启用前，请测量具有代表性的场景。一个已经批处理数千个移动元素的单次网格绘制，其 CPU 开销可能低于每帧打包实例流。

使用 `DreamUI.Stats` 检查 `RectInstances`、`RectInstanceDraws` 和 `RectInstanceSections`，以查看实际的实例调用。`VerticesRecorded` 统计逻辑网格顶点。`RectInstanceUploadBytes` 单独跟踪实例缓冲区数据。`RectInstanceFallbackSections` 统计已经打包但因视图而被拒绝的区段。它不包括从未符合打包条件的几何体。

<a id="render-layers"></a>

## 渲染图层

渲染变换持续变化的控件会成为其画布的**渲染图层**：画布将其下方的几何体保持为相对于它的坐标，并在 GPU 上应用其变换。当它旋转或滑动时，其下方的任何内容都不会再次变换或再次上传——只有它的世界渲染图层表（`UDreamUIRenderLayerTable`）中的那一行发生变化。任意数量的图层都可以共享一个绘制调用。

代价在于批处理：图层的元素像 3D 元素一样批处理，只能批处理到紧挨其前的绘制调用中，并且永远不会被画布矩形剔除。因此画布只在划算时才生成图层：

| 控件上的 `RenderLayer` | 行为 |
| --- | --- |
| `Auto`（默认） | 一旦其渲染变换连续 `r.DreamUI.RenderLayerPromoteFrames` (2) 帧发生变化，就成为一个图层；静止 `r.DreamUI.RenderLayerDemoteFrames` (60) 帧后不再是图层，这样其下方的元素会重新与其画布的其余部分一起批处理 |
| `Always` | 只要能成为图层就始终是图层，无论是否动画 |
| `Never` | 从不：其下方的元素在 CPU 上随其画布的其余部分一起变换 |

一个画布最多生成 `r.DreamUI.RenderLayerMaxPerCanvas` (8192) 个 `Auto` 图层，而 `Always` 忽略该数量； `r.DreamUI.RenderLayers 0` 不生成任何图层并回收已有的图层。每次提升或降级都会让画布重建一次绘制调用。图层内的小号文本只有在图层静止 3 帧后才会使用覆盖字形绘制（参见[文本](text.md)）。`Tools/Bench` 中 5000 个旋转按钮的屏幕正是衡量这一情况（参见[基准测试](../tools/bench.md)）。

<a id="materials-on-visuals"></a>

## 视觉元素上的材质

内置着色器绘制大多数内容；视觉元素也可以携带自己的材质（文本的 `OverrideMaterial`，图像的 `SetBrushFromMaterial`）。默认材质是项目设置（`DefaultUIMaterial`、`DefaultRectBlockMaterial`），可由画布上的 `DefaultMaterial` 覆盖，而 *Use Built-in UI Shader*（`bUseBuiltInUIShader`）决定没有自己材质的元素是否通过内置着色器绘制。DreamGUI 自己的材质是 DreamShader 输出，由插件 `DreamSource/Shader/` 下的源构建。

<a id="a-canvas-answers-parameters-through-render-thread-proxies"></a>

### 画布通过渲染线程代理应答参数

画布**不会为每个绘制调用创建材质实例**。它赋予材质的参数——主纹理和字体纹理、其数据纹理（裁剪数据、控件属性……）、渲染器标志——通过该材质的渲染线程代理（`FDreamUIMaterialProxy`）应答。你赋予控件的材质实例也以同样的方式应答，并且永远不会被写入，因此你在其上设置的参数归你所有，你在其首次绘制之后设置的参数也会到达屏幕。画布用于绘制的任何内容都不是关卡中的对象，其中任何内容都不会被复制到游玩会话或粘贴中。

你自己的、需要自己参数的视觉元素重写 `UDreamVisual::AddMaterialParameters(FDreamUIMaterialParameters&)`，画布会为其代理应答它们（这取代了旧的 `OnMaterialInstanceDynamicCreated`）。

<a id="premultiplying-and-dreamui_isrenderbydreamuirenderer"></a>

### 预乘，以及 `DreamUI_IsRenderByDreamUIRenderer`

DreamGUI 的渲染器**自行预乘**：内置着色器输出预乘颜色（rgb 已乘以 alpha），这正是三种混合模式成为三种混合状态而非三种着色器变体的原因。引擎的渲染器则不这样做。可能由两者之一绘制的材质必须知道是哪一方在绘制它，因此画布在每次绘制时设置标量 `DreamUI_IsRenderByDreamUIRenderer`：在 DreamGUI 的渲染器下为 `1`，否则为 `0`。DreamGUI 自己的材质用它来在 `rgb * opacity`（用于引擎的渲染器）和普通 `rgb`（用于 DreamGUI 的渲染器，它自行相乘）之间进行 lerp。

**注意：**

  画布会应答使用其任何参数的材质——包括仅使用 `DreamUI_IsRenderByDreamUIRenderer` 标量的程序化材质。在 1.0.0 之前，画布只查看纹理参数，因此这种材质从未获得该标志，在 DreamGUI 的渲染器下被预乘了两次，边缘更暗；为此进行补偿的材质现在绘制出来会过亮，因此请移除该补偿（参见[升级](../guides/upgrading.md)）。

<a id="colour-and-blending"></a>

### 颜色与混合

颜色按 sRGB 编写（`.dui` 中的 `#RRGGBB` 是 sRGB），着色器在内部把顶点色转为线性。混合发生在哪些值上取决于目标：在 SDR 视口中，着色器会做伽马校正，DreamGUI 混合的是 **sRGB 编码值**；在渲染目标中，其 sRGB 格式在混合之后才编码，因此它在线性光下混合。所以，一个在自身内部对已知底色做合成、并且必须与 DreamGUI 的混合结果一致的材质，会在视口中对 sRGB 编码值做运算，只把最终的直通色转为线性。目标为 sRGB 的多重采样画布同样在 sRGB 中混合。

处于活动状态的 HDR 显示器使用线性的浮点工作目标。渲染器从 PQ/Rec2020 或 scRGB 解码场景，以 `1.0` 代表纸白绘制 UI，解析 MSAA，再把结果编码回显示传输格式。这样可保留场景高光，并在线性光下混合半透明 UI。纸白来自渲染目标，并可用引擎的 `r.HDR.UI.Luminance.Mode`、`r.HDR.UI.Luminance` 和 `r.HDR.UI.Level` 覆盖。在这条路径上自行做合成的材质必须使用线性颜色。仅靠 HDR 元数据不会激活此转换：目标必须报告已激活 HDR 输出。线性 EXR 捕获保持其原有语义。这条路径不会启用 Windows HDR。

抗锯齿由 `AntiAliasingMethod`（`None` 或 MSAA）和 `MSAASampleCount` 控制，作用于 DreamGUI 渲染器的全部三种模式；当 RHI 报告不支持 MSAA 时，渲染器会回退为无抗锯齿并警告一次，而不是假装开启。哪些平台已经构建并运行过，见[平台](../guides/platforms.md)。

在没有 MSAA 时，DreamGUI 绘制的大部分内容本来就已经平滑：文本和 RectBlock 在着色器中计算各自的边缘，裁剪区域的边缘会按其自身宽度柔化。剩下的就是以网格绘制的元素轮廓——Polygon、Shape、Ring、Path、PolygonLine、2D 线条、自定义网格，以及以 RoundedBox 绘制或径向填充的 Image——而 **边缘抗锯齿**（项目设置中的 `bEdgeAntiAliasing`，默认开启，且每个元素上的 `EdgeAntiAliasing`：`Default`、`On`、`Off`）平滑的正是这部分。元素的几何体会沿其轮廓获得一条一个设备像素宽的条带：轮廓顶点向内移动半个像素，纹理保持在原位，而它们的透明副本向外伸出半个像素，因此被边缘切过的像素会按部分覆盖绘制，而位于像素网格上的边缘保持锐利。它通过顶点颜色实现，因此所有材质和平台都能使用它，无需渲染目标，也无需额外渲染通道。它适用于屏幕空间画布和渲染目标画布；世界空间画布没有统一的像素尺寸，其边缘保留 MSAA，而处于像素吸附下的元素已经位于网格上。当 MSAA 开启（且平台支持多重采样）时，采样会平滑这些轮廓，而条带只会让它们更加柔和，因此 `Default` 不启用它；而 `On` 无论如何都会添加它。普通矩形——即以普通方式、九宫格切片、平铺或线性填充方式绘制的 Image、Texture 或 Sprite——只有在其各边偏离像素行和像素列时才会获得条带：在画布平面内旋转、在透视中倾斜，或处于切变之下。未旋转时，其各边沿像素行和像素列分布，保持原有的锐利；随着其变换跨过这条界线，它会获得条带，也会失去条带。当控件以这样一张图像作为下一层进行裁剪时，它读取的是图像绘制时的四边形，早于条带移动其角点。保留在渲染层中的元素，其条带（或没有条带）由最后一次生成其顶点时的变换决定：图层自身的移动不会重新生成这些顶点。

<a id="render-target-canvases"></a>

## 渲染目标画布

渲染目标画布由**它自己的一个渲染命令**画，用一张它自己的渲染图，在它的网格段变化之后执行，而不是在它所在世界的某个视图里 —— 所以不管有没有东西在渲染那个世界，它都会更新。以前把旧行为放回来的开关（`r.DreamUI.RTDrawer`、`r.DreamUI.MaterialWrappers`）连同旧行为一起删掉了。

`UDreamRetainerBox` 行为就建在这上面。它是 UMG 的 `URetainerBox`：把控件的子树渲染进一张纹理、在中间的帧里重用（`Phase` / `PhaseCount` 把重渲染分散到多帧，`RequestRender()` 强制一次），用的是同一控件上画布的 `bForceRenderToTarget` 和 `WhenRequest` 更新模式。被保留的子树先合成、再对结果一次性应用 `GroupRenderOpacity`，所以淡出一组互相重叠的孩子时不会彼此透出 —— 这正是逐控件的 `RenderOpacity` 做不到的。

<a id="screen-effects"></a>

## 屏幕效果

`DreamGUIExtensions` 里有三种读写屏幕的视觉，都是 `UDreamVisualPostProcess` 的子类：

| `.dui` 标签 | 类 | 效果 |
| --- | --- | --- |
| `BackgroundBlur` | `UDreamBackgroundBlur` | 模糊它下面的画面 |
| `BackgroundPixelate` | `UDreamBackgroundPixelate` | 像素化 |
| `PixelSort` | `UDreamPixelSort` | 像素排序（`SetMaxSortPasses` 把数量限制在 1 到 512） |

它们共用一套读取、裁剪、写回屏幕的方式，全在渲染图的纹理上。自己写的效果也走这条路：在 `FDreamVisualPostProcessRenderProxy` 里，用 `ReadScreen_RenderThread` 和 `GrabRegion_RenderThread` 读屏幕，在 `CreateWorkTexture` 建的纹理里干活，用 `WriteBack_RenderThread` 写回。

<a id="grabbing-the-result-back-postprocessrenderelement"></a>

### 把结果抓回来：`PostProcessRenderElement`

上面三种是**读屏幕**的视觉。另有两个反过来 —— 把**后处理算出来的结果图像抓回来**，当一块几何显示在它所在的位置：

| `.dui` 标签 | 类 |
| --- | --- |
| `PostProcessRenderElement` | `UDreamPostProcessRenderElement` |
| `PostProcessRenderElementText` | `UDreamPostProcessRenderElement_Text` |

⚠️ **一条必须知道的前提**（源码用 `NOTE!!!` 标出）：**只有目标后处理的 `RenderType` 是 `RenderTarget`、且 `bUseFullSize` 为 `false` 时才有效**。不满足时**它什么都不显示，而且不报错**。

`UDreamPostProcessRenderElement` 的 UV 约定：`UV0` 是矩形 UV（(0,0) 到 (1,1)）；`UV1` 见下面的[顶点格式](#vertex-format)。它通过四个静态矩阵参数（`DreamUI_World2PostProcess_Row1` … `Row4`）把「世界 → 后处理」的变换交给材质 —— 这就是结果图像对齐到这块几何上的方式。

⚠️ `PostProcessRenderElementText` **不是它的子类** —— 它在**独立文件**里、**继承 `UDreamText`**：它是「宿主是一段文本视觉」的那个版本。注意它的标签名比类名**少一个下划线**。

<a id="vertex-format"></a>

## 顶点格式

自己写着色器或网格修改器的人只需要这一个结构体：`FDreamUIMeshVertex`，**恰好 64 字节**。源码里有一条 `static_assert` 钉住它 —— 顶点声明、上传和几何的逐字节比较都假定没有填充，**所以这是 ABI**。

| 字段 | 属性 | 说明 |
| --- | --- | --- |
| `Position` | 0 | `FVector3f` |
| `Color` | 1 | `FColor` |
| `TextureCoordinate[0..3]` | 2–5 | UV0…UV3 |
| `TangentX` / `TangentZ` | 6 / 7 | 打包法线 |
| `UV4` | **8** | 第五个纹理坐标，**排在最后** |

`UV4` 是 2.0 新加的（顶点从 56 变 64 字节）。它**排在属性 8 而不是插在中间**，是为了让之前的属性一个都没挪位。材质里当 `TexCoord(4)` 读；**文本用它装渐变绘制**（一个被绘制的字形四边形在它那个渐变盒子里的位置），其它一切写 `(0, 0)`。用构造函数、`SetNum` 或整结构拷贝造出来的顶点自动是对的；**只有「先把顶点数组撑大、再逐字段填」的代码必须自己写 `UV4`**。

两个默认 UV 通道另有含义：

- **`UV0` 是纹理坐标**；
- **`UV1` 是控件属性数据的坐标** —— x 是数据纹理里的剪裁数据坐标，y 是纹理数组的切片下标，主要给字体渲染用。

⚠️ `UV1` 被画布占着（画布还会在同一次重建的后面把 x 盖回去），所以**一个把顶点位置写进 `UV1` 的网格修改器会丢一半、还破坏字形查找**。其余通道由各自的视觉定义（`DreamText`、`DreamRectBlock` 等等）。

**文本四边形在 `UV2.x` 里带一个 paint 槽**：`UV2.x += 128 * slot`。不绘制的文本槽是 0，它的顶点就是 2.0 写的那套。**要解码 `UV2.x` 的着色器必须先剥掉槽**（`DreamUIText.ush` 里的 `DreamUIText_UnpackPaintSlot`）；**要重写文本四边形 `UV2.x` 的网格修改器必须把它保住**。

另有**五个全局缓冲资源**：全屏 quad 的顶点缓冲、索引缓冲、切片 quad 的索引缓冲（**三个都是 `TGlobalResource`、全局各一份** —— 用 `static` 会给**每个包含它的 `.cpp` 各造一份**、各占一组 GPU 缓冲），加上网格顶点缓冲 `FDreamUIMeshVertexBuffer` 与顶点声明 `FDreamUIMeshVertexDeclaration`。

<a id="indices-are-16-bit"></a>

### 索引是 16 位的

索引默认 **16 位**（`FDreamUIMeshIndex` = `uint16`）：半个索引的内存与带宽，代价是**一个 draw call 最多 65535 个顶点**（约 16k 个 quad）。真要单个元素超过，就得定义 `LEXUI_USE_32BIT_INDEXBUFFER`。

这条也是「顶点预算」的出处：顶点多到一个绘制调用的索引装不下时，网格修改器会**每个只报一次错、然后不画那个副本**。

<a id="checks"></a>

## 检查

报告"画错了"或"没画出来"时，这两个控制台变量很有用（测试套件运行时两个都开着）：

| 变量 | 检查内容 |
| --- | --- |
| `r.DreamUI.VerifyPartialPrepare 1` | 画布每次基于上一次准备所做的部分准备，都会与每个控件的一次准备进行对照，不一致就会触发一个说出画布名字的 ensure。代价是每次都要做一次完整的准备 |
| `r.DreamUI.VerifyKeptPointers 1` | DreamGUI 保留下来、不每帧重新查找的对象——控件的画布、画布的渲染层、UI 管理器的画布、动画属性的对象——在每次使用时同样会重新查找，不一致就是错误，并触发一个 ensure 指明是哪一个 |

`DreamUI.Capture` 会把视口和每个渲染到目标的根画布写成 PNG，`DreamUI.Stats` 打印每个阶段的耗时，`DreamGUI.Memory` 则列出字体图集、精灵图集页以及每个世界的画布网格段。完整的流程见[调试](../tools/debugging.md)。

自定义着色器和网格修改器请从上面的[顶点格式](#vertex-format)开始。
