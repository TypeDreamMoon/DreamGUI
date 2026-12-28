---
title: "渲染、混合、遮罩、渐变与效果"
description: "说明 DreamGUI 的绘制路径、批处理、材质与颜色空间，以及 27 种混合模式、图层组、裁切遮罩、渐变、图层样式、背景效果、网格修改器和 Niagara 视觉的入口、默认值、后端差异与失败面。"
---

DreamGUI 的画面由 `DreamGUIRenderer` 和挂在控件上的视觉、行为组件共同决定：画布负责把控件树合批成绘制调用，渲染器负责把它画到屏幕、世界或渲染目标上；混合模式、遮罩、渐变和效果则在视觉元素这一层改变最终像素。这一页按“谁在画 → 怎么合批 → 怎么合成 → 能叠加什么效果 → 在哪些后端会降级”的顺序，说明常用入口、默认值和限制。

这是参考页，不是操作教程。实际动手前，先确认你的画布用的是哪一种渲染后端；两种世界空间后端的差别会直接决定哪些效果不可用。引擎与平台验证范围见[打包、平台与已知限制](../troubleshooting/platforms.md)，1.1.0 在渲染侧新增的内容见[1.1.0 的变化](../changelog/release-1-1-0.md)。

<a id="render-paths"></a>

## 渲染路径

<a id="who-draws"></a>

### 谁绘制一棵树

渲染器 `FDreamUIRenderer` 是 `DreamGUIRenderer` 模块里的场景视图扩展（`FSceneViewExtensionBase`）。它只依赖引擎公开头文件，通过公开的场景纹理 API 读取场景深度；它在其他视图扩展中的顺序由项目设置里的 `PriorityInSceneViewExtension` 决定，数值越大越靠前。它把日志写到 `LogDreamGUIRenderer`，`stat DreamGUI` 也会显示它的计数器。

根画布的 `RenderMode` 决定由谁来画：

| 模式 | 编辑器中的名称 | 由谁绘制 | 结果 |
| --- | --- | --- | --- |
| `ScreenSpaceOverlay` | Screen Space Overlay | DreamGUI 渲染器 | 场景之后画到视口；同一世界的多个屏幕空间根按 `SortOrder` 排序 |
| `WorldSpace_DreamUI` | World Space - DreamUI Renderer | DreamGUI 渲染器 | 场景之后按 DreamUI 的顺序绘制；无光照、不受后处理影响，可按 `BlendDepth` 被场景深度遮挡 |
| `WorldSpace` | World Space - UE Renderer | 引擎渲染管线 | 画布网格是普通场景图元，参与光照、雾、遮挡与后处理，并按半透明规则排序 |
| `RenderTarget` | Render Target | DreamGUI 渲染器 | 通过画布自己的渲染命令绘制到 `UTextureRenderTarget2D` |

嵌套画布继承根画布的渲染模式；`SetRenderMode` 只在根画布上生效。渲染器不能在两个不兼容的渲染模式之间共享渲染数据：把一棵树挂到不兼容模式画布下面时，会为它重新创建渲染数据。两种世界空间后端如何选择、世界组件如何摆放，见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。

<a id="render-target"></a>

### 渲染目标画布

`RenderTarget` 模式把画布画进目标，目标未分配时使用画布自己创建的 `AutoRenderTarget`（不保存、不复制）。它由一条独立的渲染命令绘制，在网格段变化后执行，不依赖所在世界是否被某个视图渲染，所以没有相机渲染世界时它也会更新。相关默认值：

| 属性 | 默认 | 作用 |
| --- | --- | --- |
| `RenderTargetClearColor` | 透明 | 每次更新的清屏颜色；即使最后一个可绘制控件已经消失，目标也会被清成这个颜色 |
| `RenderTargetUpdateMode` | `Automatic` | `Automatic` 有变化才画，`Always` 每帧画，`WhenRequest` 只在 `RequestUpdateForRenderTarget` 时画；在 `WhenRequest` 下，上一幅图像会一直保留到被请求更新 |
| `RenderTargetSizeMode` | `RenderTargetFitToCanvas` | 目标跟随画布；`CanvasFitToRenderTarget` 则反过来；也可设为 `None` |
| `RenderTargetResolutionScale` | 1 | 目标跟随画布时的分辨率倍数 |

要把画出来的内容显示出来，可以在另一棵树里放 `CanvasRenderTargetPreviewer` 视觉，或者在关卡里用 `UDreamUIRenderTargetGeometrySource` 生成平面、圆柱或静态网格几何，再配 `UDreamUIRenderTargetInteraction` 接收点击。`UDreamRetainerBox` 也建在渲染目标画布上（同一控件上的画布打开 `bForceRenderToTarget`，更新模式可用 `WhenRequest`）：它把子树保留进一张纹理，用 `Phase` / `PhaseCount` 把重绘分散到多帧，`RequestRender()` 强制重画；保留的子树先合成、再整体应用 `GroupRenderOpacity`，所以一组互相重叠的子控件一起淡出时不会彼此透出。

<a id="open-screen-budgeted"></a>

### 分帧打开大屏幕

屏幕 UI 子系统上的 `OpenScreenBudgeted(PageClass, OwningPlayer, SortOrder)` 把一次页面创建拆到多帧，返回一个创建请求。调用后应立即在请求上绑定 `OnFinished`；`GetPage` 只在状态为 `Ready` 时给出已发布的实例，`Failed` 与 `Cancelled` 没有页面。导航意图改变时调用 `Cancel`，取消只在调度边界生效，不会打断正在执行的回调。已在销毁中的世界会拒绝提交并返回空句柄。

分帧预算由项目设置控制：`CreationFrameTargetMs` 默认 `33.3`，表示创建过程可填充到的帧时间；`CreationBudgetMs` 默认 `2`，是每帧的最小创建预算。把目标设为 0 会使用固定的 `CreationBudgetMs`。资源加载是异步的，构建和回调仍可能超出预算；`DreamGUI` 的 Verbose 日志会记录超出的步骤，发布成功后还会记录一行 `Budgeted screen`。`Ready` 只表示页面已附加到屏幕，不表示 GPU 已经呈现了一帧；进入 `Ready` 之前应保持旧页面可用，并把焦点与导航切换放到回调里。

<a id="pso-precaching"></a>

### PSO 预缓存

控制台变量 `dreamgui.PSOPrecache` 默认 `1`（`0` 关闭，每条管线由第一次使用它的绘制帧编译；`2` 开启并把每个目标预缓存的管线记入日志）。它依附于引擎的 `r.PSOPrecaching`；该开关为 0 或 RHI 不支持 PSO 预缓存时，不会预缓存任何内容。DreamGUI 在第一次绘制到某种目标格式与采样数时，收集自己用于该目标的批次、合成、后处理、背景效果、模糊、像素排序、图层样式、HDR 编码等内置管线，一次性交给引擎的预缓存线程；在支持的平台上由 DreamGUI 主动请求，不依赖引擎全局着色器的收集器。请求时会在 `LogDreamGUIRenderer` 下写一行，报告目标格式、采样数与管线数。

它不覆盖画布绘制所用材质的管线（属于材质系统），也不覆盖第一次绘制到该目标那一帧本身就要使用的管线——请求就在那一帧发出，来不及完成。移动端首次启动可能因此卡顿，需要靠随游戏打包的引擎管线缓存（`PipelineFileCache`）；平台说明见[打包、平台与已知限制](../troubleshooting/platforms.md)。

<a id="fsr-frame-generation"></a>

### 与 FSR 帧生成共存

在 UE 5.8、DX12 与 FSR 4.1.2 的独立游戏中，如果 `ScreenSpaceOverlay` 画布隔帧消失而 UMG 仍然可见，先试 `r.FidelityFX.FI.Enabled 0`：关闭帧生成、保留超分辨率。如果闪烁消失，再打开帧生成并试 `r.FidelityFX.FI.CaptureDebugUI 1`。请在 PIE 之外的游戏窗口里验证；FSR 4.1.2 在编辑器视口里会跳过帧插值。

使用引擎交换链（`r.FidelityFX.FI.OverrideSwapChainDX12=0`）时，即使选择了 UI Extraction，FSR 仍会重绘 Slate。使用 FSR 自己的交换链时，只有同时关闭 UI Extraction 和异步工作负载，FSR 才会重绘 Slate。开启任一项都会切换到原生呈现。第二次绘制 Slate 时会绘制 UMG，但不会再次执行 DreamGUI 的场景视图扩展。`CaptureDebugUI` 会把第一次绘制的覆盖层复制到第二次。在 Slate 重绘路径下，如果捕获默认关闭，DreamGUI 会在帧生成开启且屏幕空间根节点有内容时临时启用捕获。项目显式配置的值（包括 0）优先。若要持续启用捕获，请将以下设置加入 `Config/DefaultEngine.ini`。

```ini
[ConsoleVariables]
r.FidelityFX.FI.CaptureDebugUI=1
```

<a id="batching-and-layers"></a>

## 批处理、渲染层与实例化

<a id="batching-rules"></a>

### 合批规则

画布按层级顺序收集视觉元素，把相邻且材质、纹理、混合模式都相同的元素合并进一个绘制调用。判定“相邻且可合并”的规则大致如下：

- **2D 元素**允许重叠，因此能安全合批；元素是否为 2D 在画布空间判断，要求 Z 位置以及 X、Y 旋转都低于 `AutoBatchThreshold`（*Project Settings ▸ Plugins ▸ DreamUI*，默认 `0.01`）。
- **3D 元素**无法可靠判断重叠，只能并入列表末尾的绘制调用；带深度、偏航或俯仰的控制因此会脱离 2D 路径。
- 混合模式不同的元素不会共享绘制调用；使用内置着色器的元素按视觉元素的 `BlendMode`，带材质的元素由材质决定实际混合方式。
- 文本样式（描边、发光等）按控件存放在画布的控件属性纹理中，样式不同的文本仍可合入同一绘制调用。
- `StaticMesh` 这类直接网格视觉各占一个绘制调用。

一次更新只遍历请求变化的控件：几何变化时原地修补对应区段，控件只移动时保留既有绘制调用，只更新顶点与边界。`DreamUI.Stats` 会分别统计这些路径。矩形写入按世界在根画布阶段批量处理；同一世界中未裁剪的画布共享一条只读的空裁剪行，首次出现真实裁剪或组遮罩时才会分配私有行。存放渐变行的绘制纹理增长时，进行中的渲染会继续使用旧分配，直到其渲染通道结束。

<a id="data-texture-updates"></a>

### 移动数据与相关开关

`DreamUI.Stats` 里的 `DataTextureUpdates` 是逻辑写入次数，`DataTextureCommands` 是实际提交到纹理资源的命令数，`DataTextureRegions` 与 `DataTextureRegionBytes` 统计实际更新跨度（包括合并时纳入的空隙，但不包含资源创建与增长）。`UploadedBytes` 统计全部提交负载，其中也包含网格变化。可以对照的常用开关：

| 变量 | 默认 | 设为 0 时 |
| --- | ---: | --- |
| `r.DreamUI.RectTintOnly` | 1 | 顶点着色变化时一并重建形状行 |
| `r.DreamUI.BatchRectRows` | 1 | 立即提交矩形写入，除非调用方自己拥有批次 |
| `r.DreamUI.CompactCanvasTextures` | 1 | 新建画布时每张表先分配 128 个私有行 |
| `r.DreamUI.RefreshWorldRootMoves` | 1 | 移动世界空间根时重建，而不是保留平移前的区段 |
| `r.DreamUI.DeferRefreshCombine` | 1 | 在做出补丁决策前合并区段几何体 |
| `r.DreamUI.ParallelGeometryRefreshMin` | 1024 | 在每次绘制内串行收集几何体 |
| `r.DreamUI.RecycleGeometrySnapshots` | 1 | 每次为变化的几何快照重新分配 |

做隔离比较时，可以在世界 UI 管理器上调用 `SetRectRowBatchingOverride`，关闭时恢复原来的值；该覆盖优先于项目级批处理设置。比较之间应重建场景，避免已有分配与适用性判断影响结果。

<a id="render-layers"></a>

### 渲染层

渲染变换持续变化的控件会成为画布的**渲染层**：画布把它下方的几何体保留在相对于它的坐标中，并在 GPU 上应用它的变换。旋转或移动时，下方内容不会重新变换或重新上传，只有渲染层表中的一行会变；多个渲染层可以共享一个绘制调用。代价是批处理与剔除：渲染层像 3D 元素一样只能并入紧邻它之前的绘制调用，而且不会被画布矩形剔除。

| `RenderLayer` | 行为 |
| --- | --- |
| `Auto`（默认） | 连续 `r.DreamUI.RenderLayerPromoteFrames`（默认 2）帧渲染变换有变化时升级；静止 `r.DreamUI.RenderLayerDemoteFrames`（默认 60）帧后降级 |
| `Always` | 只要能够成为渲染层就保持开启，不受是否动画影响 |
| `Never` | 从不成为渲染层，下方内容在 CPU 上随画布一起变换 |

每个画布最多保留 `r.DreamUI.RenderLayerMaxPerCanvas`（默认 8192）个 `Auto` 渲染层，`Always` 不计入这个上限。`r.DreamUI.RenderLayers 0` 关闭渲染层并回收已有层。每次升级或降级都会重建一次绘制调用。渲染层内的文字在静止 3 帧后才改走小字覆盖字形路径；更多 A/B 开关见[使用编辑器调试工具](../tools/editor-debugging.md)。

<a id="rect-instancing"></a>

### 矩形实例化

在 `UDreamRectBlock` 上调用 `SetUseRectInstancing(true)` 可以显式启用硬件实例化；它默认关闭。控件自身的布局、交互与形状数据仍保留独立身份，渲染器把兼容区段改为共享四边形加一条包含仿射位置、边界 UV、颜色与行索引的实例流。适用条件变化会让实例流失效，即使顶点字节恰好没有变化。

这条路径要求内置渲染器、默认形状资产的 Alpha 矩形和受支持的四边形；设备端支持 SM5 或更高的视图以及 Android Vulkan ES 3.1，桌面端 ES 3.1 预览和 Android OpenGL ES 使用网格路径。自定义材质、几何体修改器、形状混合或变形可能要求回退网格；不受支持的视图会自动保留 CPU 网格，`SetUseRectInstancing(false)` 可以手动返回网格渲染。在按可见性与透明排序之后，状态匹配的相邻世界空间矩形可以共享一次实例绘制，但裁剪遮罩、私有裁剪行、渲染层、纹理不匹配和不兼容变换会阻止跨画布合并。`DreamUI.Stats` 里的 `RectInstances`、`RectInstanceDraws`、`RectInstanceSections` 显示实际实例调用，`RectInstanceFallbackSections` 显示已打包但被视图拒绝的区段。

1.1.0 起矩形实例化可以把相邻世界空间画布一起合批，并支持共享 GPU 时钟驱动旋转、缩放、颜色与脉冲变化，命中检测跟随动画姿态；大型画布的射线查询也会先做保守包围范围裁剪。是否划算要实测：一个已经用单次网格绘制覆盖数千个移动元素的场景，CPU 开销可能低于每帧打包实例流。

<a id="materials-and-color"></a>

## 材质、颜色与抗锯齿

<a id="material-proxy"></a>

### 材质与渲染线程代理

大多数内容由内置着色器绘制，视觉元素也可以携带自己的材质：文本用 `OverrideMaterial`，图像用 `SetBrushFromMaterial`。默认材质来自项目设置 `DefaultUIMaterial` 与 `DefaultRectBlockMaterial`，画布上的 `DefaultMaterial` 可以覆盖它；`bUseBuiltInUIShader` 决定没有自带材质的元素是否通过内置着色器绘制。DreamGUI 自己的材质来自 DreamShader 输出，其源文件在 1.1.0 位于 `DreamSource/Shader/`（生成的资产路径不变）。

画布不会为每个绘制调用创建材质实例。主纹理、字体纹理、裁剪数据、控件属性纹理和渲染器标志等参数，通过材质的渲染线程代理（`FDreamUIMaterialProxy`）提供；你赋给控件的材质实例也不会被写入，因此你设置的参数归你所有，首次绘制之后设置的参数也能到达屏幕。需要自己响应参数的视觉可以重写 `UDreamVisual::AddMaterialParameters`，画布会让代理回答这些参数；旧的 `OnMaterialInstanceDynamicCreated` 不再使用。

<a id="premultiply"></a>

### 预乘与渲染器标志

DreamGUI 自己的渲染器输出预乘颜色（RGB 已乘 Alpha），所以 `Alpha`、`Additive`、`Multiply` 才能作为混合状态而不是着色器变体。引擎渲染器不会替材质预乘，因此画布在每次绘制时设置标量 `DreamUI_IsRenderByDreamUIRenderer`：DreamGUI 渲染器下为 `1`，否则为 `0`。可能由两种渲染器之一绘制的材质应据此在“自行预乘”和“交给渲染器预乘”之间选择；只用到这个标量的程序化材质也会被画布应答，不再出现被 DreamGUI 渲染器双重预乘的情况。

<a id="color-and-hdr"></a>

### 颜色空间与 HDR

颜色按 sRGB 编写，`.dui` 中的 `#RRGGBB` 也是 sRGB，着色器在内部把顶点色转为线性。混合发生在哪组值上取决于目标：SDR 视口中，着色器在输出时做伽马校正，DreamGUI 混合的是 sRGB 编码值；sRGB 渲染目标在混合之后才编码，因此它在线性光下混合；多重采样的 sRGB 画布同样在 sRGB 中混合。

在使用中的 HDR 显示器上，渲染器改走线性浮点工作目标：从 PQ/Rec2020 或 scRGB 解码场景，以 `1.0` 代表纸白绘制 UI，解析 MSAA 后再编码回显示传输格式。纸白来自渲染目标，可用引擎的 `r.HDR.UI.Luminance.Mode`、`r.HDR.UI.Luminance` 和 `r.HDR.UI.Level` 覆盖。这条路径只会在目标报告 HDR 输出已激活时启用，不会主动打开 Windows HDR；只带 HDR 元数据不够。在线性路径上自己做合成的材质必须按线性颜色处理。1.1.0 起这条 HDR 合成路径可用。

<a id="anti-aliasing"></a>

### MSAA 与边缘抗锯齿

`AntiAliasingMethod`（`None` 或 `MSAA`）与 `MSAASampleCount` 控制 DreamGUI 渲染器的全部三种模式。RHI 不支持 MSAA 时，渲染器会退回无抗锯齿并警告一次，而不是假装开启。

没有 MSAA 时，文本和 RectBlock 的边缘本来就在着色器中计算，裁剪边缘也会柔化；剩下需要处理的是以网格绘制的元素轮廓，例如 Polygon、Shape、Ring、Path、PolygonLine、2D 线、自定义网格，以及以 RoundedBox 或径向填充绘制的图像。**边缘抗锯齿**处理的正是这部分：

- 项目设置 `bEdgeAntiAliasing` 默认开启；每个视觉元素还有 `EdgeAntiAliasing`（`Default`、`On`、`Off`）。
- 它沿轮廓添加一个设备像素宽的透明条带，通过顶点色实现，适用于屏幕空间画布和渲染目标画布，不需要额外渲染目标或渲染通道。世界空间画布没有统一的像素尺寸，边缘仍交给 MSAA；已经像素吸附的元素本来就落在像素网格上。
- 开启 MSAA 且平台支持时，`Default` 不再添加条带，`On` 仍会强制添加。普通矩形图像只有在旋转、透视倾斜或切变时才会获得条带；未旋转时保持锐利。
- 渲染层中元素是否有条带，由最后一次生成其顶点时的变换决定；渲染层自身的移动不会重新生成这些顶点。

1.1.0 起边缘抗锯齿可用于屏幕空间与渲染目标画布，并可在项目级或单个视觉元素上覆盖。

<a id="vertex-format"></a>

### 自定义着色器与顶点约束

自己写着色器或网格修改器时，需要遵守 `FDreamUIMeshVertex` 的布局。它恰好 64 字节，源码用 `static_assert` 钉住，是顶点声明、上传与逐字节比较共用的 ABI：

| 字段 | 属性 | 说明 |
| --- | --- | --- |
| `Position` | 0 | `FVector3f` |
| `Color` | 1 | `FColor` |
| `TextureCoordinate[0..3]` | 2–5 | UV0–UV3 |
| `TangentX` / `TangentZ` | 6 / 7 | 打包法线 |
| `UV4` | 8 | 第五个纹理坐标，排在最后，不移动旧属性的位置；材质里读 `TexCoord(4)` |

通道含义与注意事项：

- `UV0` 是纹理坐标；`UV1` 是画布占用的控件属性数据坐标（x 为裁剪数据坐标，y 为纹理数组切片），网格修改器写 `UV1` 会丢数据并破坏字形查找。
- 文本四边形在 `UV2.x` 里带 paint 槽（`UV2.x += 128 * slot`），用于渐变绘制；读取它的着色器要先剥离槽，重写它的网格修改器要保住它；不绘制的槽为 0。
- 索引默认是 16 位（`FDreamUIMeshIndex` 为 `uint16`），一个绘制调用最多索引 65,535 个顶点（约 16k 个四边形）。单个元素真的超过时，要定义 `LEXUI_USE_32BIT_INDEXBUFFER`。
- 顶点数超出预算时，复制型网格修改器会按修改器只报一次错，然后跳过那个副本；阴影等副本也可能因此消失。

<a id="blend-modes"></a>

## 混合模式

<a id="the-27-modes"></a>

### 27 种模式

`EDreamUIBlendMode` 共 27 种，按 W3C 合成与混合公式计算，W3C 没有定义的模式按图像编辑器的常见定义实现：

| 分组 | 模式 |
| --- | --- |
| 正常 | `Alpha`、`Dissolve` |
| 变暗 | `Darken`、`Multiply`、`ColorBurn`、`LinearBurn`、`DarkerColor` |
| 变亮 | `Lighten`、`Screen`、`ColorDodge`、`Additive`、`LighterColor` |
| 对比 | `Overlay`、`SoftLight`、`HardLight`、`VividLight`、`LinearLight`、`PinLight`、`HardMix` |
| 反差 | `Difference`、`Exclusion`、`Subtract`、`Divide` |
| 成分 | `Hue`、`Saturation`、`Color`、`Luminosity` |

只有 `Alpha`、`Additive`、`Multiply`、`Dissolve`、`Screen`、`Exclusion` 六种不读取背后的画面（`ReadsBackdrop` 为 false）；其余模式都要读取已经画好的内容。混合在 sRGB 编码值上进行：视口目标本来就存编码值；线性渲染目标上先把两种颜色编码再混合，结果再解码。`Dissolve` 的图案跟着控件走。

<a id="how-a-mode-is-drawn"></a>

### 三种绘制方式与开销

由模式和所在视觉自动决定，不需要作者选择：

1. **混合硬件**：`Alpha`、`Additive`、`Multiply`、`Screen`、`Exclusion`、`Dissolve`。它们照常合批，直接混合目标中存的值，所以在线性渲染目标上与图像编辑器可能略有差别；`Multiply` 在任何 Alpha 下都是精确的，半透明正片叠底只变暗一半。
2. **读取背后画面的副本**：其余所有模式。绘制前先拷贝覆盖区域，着色器在副本上混合。同模式且互不重叠的元素共用一次拷贝和绘制；重叠的按顺序绘制，后一个混合在前一个留下的画面上。`Subtract` 与 `LinearBurn` 也走这条路，因为半透明时硬件会截断，而公式不会。
3. **单元素组**：带材质的元素（自带材质，或关闭内置着色器时的默认材质）使用 `Multiply` 之外的读背景模式时，先画进一张纹理，再按模式放下。带材质且模式为 `Alpha`、`Additive`、`Multiply` 的元素仍按材质自己的混合方式绘制。

<a id="blend-backend-limits"></a>

### 引擎后端上的降级

DreamGUI 自己的渲染器支持全部 27 种模式。在由引擎渲染器绘制的 `WorldSpace` 画布上，只有六种硬件模式能按原样工作：读取背后画面的模式会按 `Normal` 绘制并给出点名该画布的警告，图层组按穿透绘制。设计器和关卡编辑器的预览走 DreamGUI 自己的渲染器，行为与屏幕空间一致。

<a id="layer-groups"></a>

## 图层组

<a id="group-isolation"></a>

### 属性与隔离

`UDreamLayerGroup` 是挂在容器上的行为组件，用来把整棵子树先画进一张纹理，再作为一层放下：

| 属性 | 默认 | 作用 |
| --- | --- | --- |
| `bEnabled` | true | 关闭时子树像没有组一样绘制，其余设置保留，便于对比 |
| `Isolation` | `PassThrough` | `Isolated` 强制单独绘制；不透明度、混合模式或遮罩不是默认值时，无论这里填什么都会单独绘制 |
| `GroupOpacity` | 1 | 对合成后的子树整体乘一次；互相重叠的子项一起淡出时不会彼此透出 |
| `GroupBlendMode` | `Alpha` | 合成结果与背后画面的混合方式，27 种任选 |
| `GroupMask` | 未设置 | 按容器矩形度量的 `FDreamClipMask`，在放下时作用于整张合成结果；不参与点击检测 |

单独绘制的组里，子元素的混合只与组内已画内容发生，不会与组背后的画面发生；组可以嵌套。组内的背景类效果读取的是组纹理，而不是组背后的场景。修改组的不透明度、混合模式或遮罩只重画合成；在 `PassThrough` 与 `Isolated` 之间切换会让画布重建绘制调用。

<a id="group-cost"></a>

### 开销与适用范围

单独绘制需要一张与覆盖范围同大的纹理（取自当帧的池，帧结束归还）、一次清除和一次合成；读背景模式还要一次区域拷贝。组的边界会拆开合批。纹理沿用目标格式；视口后台缓冲的 alpha 精度不足时（例如 10:10:10:2 只有四级 alpha），会改用半精度浮点，内存翻倍，但柔边和半透明像素得以保留。

这些能力只存在于 DreamGUI 渲染器绘制的画布上：屏幕空间、渲染目标、`WorldSpace_DreamUI`，以及设计器和关卡编辑器预览。使用组或读背景模式元素的屏幕空间画布不会按降低后的 `ScreenSpaceRenderScale` 绘制，且组内会关闭屏幕空间深度测试。在 `WorldSpace_DreamUI` 画布上，组纹理通过同一个视图绘制并像其元素一样被场景深度遮挡，读背景模式会先被遮挡再混合；一个组会结束当前渲染 pass。引擎 `WorldSpace` 画布按上一节的规则降级。`UDreamRetainerBox` 的保留纹理也走同一套合成，受所在控件的 `GroupBlendMode`、`GroupRenderOpacity` 和裁剪遮罩约束；设置 `EffectMaterial` 时仍用该材质绘制。

<a id="clip-masks"></a>

## 裁切遮罩

<a id="mask-properties"></a>

### 形状、来源与阈值

控件在 `Clipping` 设为 `ClipToBounds` 或 `ClipToBoundsWithoutIntersecting` 时把子树裁到自身矩形，圆角由 `ClippingCornerRadius` 决定。`ClipMask`（`FDreamClipMask`）进一步决定矩形内哪些像素放行。默认的遮罩等于没有遮罩，开销也与没有遮罩完全相同。

| 属性 | 取值与默认 | 说明 |
| --- | --- | --- |
| `Shape` | `Rect`（默认）、`Ellipse`、`Polygon`、`Star`、`Ring` | 都贴合裁剪矩形；`Polygon` 有 `Sides` 与 `Roundness`；`Star` 有 `Sides` 与 `InnerRatio`；`Ring` 用 `InnerRatio` 做中间的洞；尖角朝正上方 |
| `Feather` | 默认 0 | 遮罩淡入的像素宽度；`Rect` 每条边用各自的宽度，其它形状用 `Left` 作为整条轮廓的羽化，以轮廓为中心 |
| `Source` | `None`（默认）、`Texture`、`Procedural` | 只看形状、读取纹理或使用程序图案 |
| 纹理字段 | `Texture`、`Channel`、`Fill` | 读取 `Alpha`、`Red`、`Green`、`Blue` 或 `Luminance`；铺法为 `Stretch`、`Fit`、`Fill` 或 `Tile` |
| `Pattern` | `Linear`、`Radial`、`Angular`、`Diamond`、`Blinds`、`Checker`、`Noise` | `Linear`/`Radial`/`Angular`（时钟擦除）/`Diamond` 在范围内从 0 走到 1；`Blinds`/`Checker`/`Noise` 重复 `Frequency` 次 |
| `Rotation`、`Scale`、`Offset` | 0、1、0 | 旋转绕裁剪中心顺时针，也决定线性渐变角度；同时缩放和平移纹理或图案 |
| `Threshold`、`Softness` | 0.5、0.5 | 来源值 `v` 命中的公式为 `saturate((v - Threshold + Softness) / (2 * Softness))`；默认值下就是 `v` 本身；Softness 很小时在阈值处硬切，可驱动 `Threshold` 做擦除或溶解 |
| `bReverse` | false | 把纹理或图案的值反向；不改形状，也不改裁剪矩形之外的部分 |
| `bInvert` | false | 连裁剪矩形之外也一起反转，聚光灯一类效果靠它用反相椭圆遮住外部 |
| `HitTest` | `Bounds`（默认）或 `Mask` | `Bounds` 按裁剪矩形命中；`Mask` 只在遮罩值至少一半处命中 |

行为组件可以在运行时用 `UDreamWidget::SetDrivenClipMask` 驱动遮罩，[遮罩过渡](#mask-transitions) 就是这样做的；被驱动的遮罩不保存、不显示、不写入 `ClipMask`，驱动期间原本不裁剪的控件也会开始裁剪（`Inherit` 按 `ClipToBounds`，`Disabled` 按 `ClipToBoundsWithoutIntersecting`）。`GetEffectiveClipMask` 返回实际用于绘制与点击检测的遮罩。

<a id="texture-masks"></a>

### 纹理遮罩与限制

一条裁剪链最多有两个纹理遮罩生效：最外层的读纹理槽 0，下一个读槽 1；同一条链上的第三个会被忽略（其形状仍然裁剪）并记录警告。同一张遮罩纹理下的内容继续合批，不同纹理遮罩下的内容分属不同绘制调用。

`HitTest = Mask` 时，DreamGUI 会尽量在 CPU 上读纹理：要求 `Texture2D` 可在 CPU 上读取且未压缩（`UserInterface2D (RGBA)` 或 `VectorDisplacementmap`）；否则按白色处理并警告，渲染目标和动态图集无法读取。遮罩值存在红、绿、蓝通道里时，请关闭 sRGB。默认遮罩没有额外开销；有遮罩或使用剪贴到下方图层的裁剪层会多占四个 texel，并且只有被它裁剪的像素才读取它们。

<a id="mask-transitions"></a>

### 遮罩过渡

除了静态 `ClipMask`，行为组件可以在运行时驱动裁剪值，把整棵子树的显现过程做成过渡。驱动期间，遮罩的形状、羽化、图案、阈值与纹理都随驱动值变化；停止驱动后，控件按自己的 `ClipMask`（或没有遮罩）绘制。`bInvert` 与 `bReverse` 的区别在此同样成立：前者连裁剪矩形外部也反转，后者只反转来源值。自定义材质只有在通过 `MF_DreamUI_Shade` 着色或调用 `DreamUI_CalculateClipData` 时才会参与遮罩；不读取裁剪数据的材质会完整绘制，看起来像没有裁剪。

<a id="clip-to-below"></a>

### 剪贴到下方图层

打开 `bClipToBelow` 后，控件及其子树只在绘制顺序中位于它之前、且自身没有打开该开关的那个兄弟（下方图层）画出的地方显示，并透过下方图层的不透明度和 `RenderOpacity`；下方图层隐藏时它也随之隐藏，前面没有兄弟时则不剪贴。连续打开的兄弟共用同一个下方图层。凡是裁剪下方图层的父级裁剪或遮罩也会裁剪当前控件；但使用 `ClipToBoundsWithoutIntersecting` 或 `Disabled` 时，外层裁剪被排除，下方图层不会。

下方图层是简单或九宫格图像、纹理、精灵，或 RectBlock（按圆角主体）时，裁剪直接跟随其形状。下方图层是文本、平铺/填充图像、自定义网格、被网格修改器改变形状的元素、容器或图层组时，屏幕空间画布和渲染目标画布会通过图层组来剪贴；在世界空间画布上不会剪贴并给出点名控件的警告。点击检测按下方图层画出的四边形（不读取纹理 alpha）或 RectBlock 的圆角主体。剪贴到下方图层是 1.1.0 新增的合成能力。

<a id="gradients"></a>

## 渐变与渐变文本

<a id="rectblock-gradients"></a>

### RectBlock 渐变

`UDreamRectBlock` 的主体和描边都能用多色标渐变代替纯色：主体由 `bEnableBodyGradient`（默认 false）打开，值为 `BodyGradient`；描边由 `bEnableBorderGradient`（默认 false）打开，值为 `BorderGradient`。两者都是 `FDreamGradient`，与文字涂色共用同一个结构、同一组 GPU 渐变行；相同渐变在 GPU 上共用一行。

`FDreamGradient` 默认使用 `Linear`、`Angle` 180、`Center` `(0.5, 0.5)`、`Spread` 为 `Pad`、`Scale` 1、`Interpolation` 为 sRGB；绘制类型有 `None`、`Linear`、`Radial`、`Conic`、`Diamond`、`Corners`、`Reflected`，最多 16 个色标。每个色标是 sRGB 颜色加位置；`Spread` 决定两端以外延伸、重复还是往返；`Interpolation` 可选 sRGB、线性光或 Oklab。主体的渐变代替 `BodyColor`，和颜色一样给主体纹理染色；描边渐变代替 `BorderColor`。

在 `.dui` 里，渐变写成细节面板显示和复制的 CSS 形式（1.1.0 起矩形主体与描边支持多色标渐变和 `reflected-gradient(...)`）：

```dui
RectBlock Card {
    bEnableBodyGradient = true
    BodyGradient = "linear-gradient(135deg, #FFF3B0, #E8B64A 55%, #9C6A12)"
    bEnableBorder = true
    bEnableBorderGradient = true
    BorderGradient = "reflected-gradient(90deg at 50% 50%, #FFFFFF, #30B0C7)"
}
```

`diamond-gradient`、`reflected-gradient`、`corners-gradient` 是 DreamGUI 为 CSS 没有的类型起的名字；`radial-gradient` 里写角度表示旋转它的椭圆。C++ 与蓝图用 `SetBodyGradient`、`SetBorderGradient` 设置，用 `GetEffectiveBodyGradient`、`GetEffectiveBorderGradient` 读取实际绘制值。细节面板的 Body · Gradient 与 Border · Gradient 行提供色带、类型下拉、`Presets` 菜单（项目里的 `UDreamGradientAsset` 和项目设置的 `GradientPresets`）、CSS 输入框、色标列表和当前类型需要的字段，也能把当前渐变存成资产或命名预设。

旧版的两色径向渐变（`BodyGradientColor`、`BodyGradientCenter`、`BodyGradientRadius`、`BodyGradientRotation` 及描边同名属性）会自动迁移：`BodyGradient` 没有色标时仍按旧的两色径向绘制，等价于换算成两个色标；旧 `.dui` 仍能编译，设计器不会动这些行，直到第一次修改渐变。第一次修改会把两个色标写进 `BodyGradient`，替换旧行。旧 setter 与补间仍可用但已标记 deprecated：渐变已有色标时，它们修改第一个色标的颜色、中心、半径和角度。有两个行为差异需要注意：有色标后中心和半径都是矩形比例，会随矩形缩放；主体纹理半透明时，渐变像主体颜色一样给纹理染色，不再额外叠加到纹理 alpha 上。

<a id="gradient-text"></a>

### 渐变文本

`UDreamText` 的字面、描边和覆盖层都可以用 `FDreamGradient` 绘制，类型与矩形共用同一套；富文本里可以写 `<gradient=Name>`，名称可以是自定义样式、项目预设或 CSS 本身。绘制用的相位、角度、中心和缩放可以做动画，不必重新排版或重画文字：可在 Sequencer 里给 `FacePaintPhase`、`OutlinePaintPhase`、`OverlayPaintPhase`、`PaintAngleOffset` 打关键帧，也可以用 `UDreamTextPaintLibrary` 的 `PaintPhaseTo`、`PaintAngleTo`、`PlayShimmer`。不通过 `MF_DreamUI_Shade` 着色的材质改为按顶点色绘制。文字部分的其余能力见[文本排版、字体与富文本](text.md)。

<a id="gradient-handles"></a>

### 视口手柄与写回

在[设计器](../authoring/designer.md)里选中 RectBlock 时，渐变会画在视口上：线性和对称渐变显示起点与终点；径向、角度和菱形显示中心与决定半径/旋转的终点；每个色标是连线旁的小方块，沿线拖动改位置，拖离足够远删除（至少保留两个），双击连线在该处添加当前颜色的色标。按住 Shift 时旋转按 15° 一档，拖动中按 Esc 还原预览，松开后一次拖动作为一步撤销写回 `.dui`。主体渐变与描边渐变是两套手柄，视口一次只显示一种，Tab 在选中内容的可用手柄之间轮换。细节面板渐变行下的 *Edit in Viewport* 可直接显示对应手柄。

视口手柄是一个可扩展框架：编辑器模块用 `FDreamDesignerHandles::Register` 注册 `IDreamDesignerHandleProvider`，属性也可以带 `meta=(DreamGUI_Handle="Kind")` 或 `"Kind:Args"` 请求手柄；渐变、裁剪遮罩、玻璃、阴影和光各自注册了种类，拖动统一处理命中、绘制、事务、Esc 还原预览与写回。属性的 meta 标签说明属于设计器/属性文档，这里不展开。

<a id="layer-styles"></a>

## 图层样式、形状融合与光

<a id="layer-effect-kinds"></a>

### 效果一览

`UDreamLayerStyle` 是一个行为组件，给控件加上图像编辑器式的图层样式（`FDreamLayerEffects`）：

| 效果 | 可调内容 |
| --- | --- |
| 投影（可多个） | 混合模式、颜色、不透明度、角度或全局光、距离、扩展、大小、等高线、杂色、图层挖空投影 |
| 外发光 | 混合模式、不透明度、杂色、颜色或渐变、柔和或精确、扩展、大小、等高线、范围、抖动 |
| 内阴影（可多个） | 同投影，扩展改为阻塞 |
| 内发光 | 同外发光，源为边缘或居中，用阻塞 |
| 斜面和浮雕 | 内斜面、外斜面、浮雕、枕状浮雕、描边浮雕；平滑、雕刻清晰、雕刻柔和；深度、上或下、大小、软化、角度和高度、光泽等高线、高光与阴影的模式/颜色/不透明度、等高线和范围 |
| 光泽 | 混合模式、颜色、不透明度、角度、距离、大小、等高线、反相 |
| 颜色叠加（可多个） | 混合模式、颜色、不透明度 |
| 渐变叠加（可多个） | 混合模式、不透明度、渐变、线性/径向/角度/对称/菱形、角度、缩放、偏移、反向、仿色 |
| 图案叠加 | 混合模式、不透明度、图案纹理、缩放、偏移 |
| 描边（可多个） | 大小、外部/内部/居中、混合模式、不透明度，颜色、渐变或图案填充 |

样式本身还有 `Scale`（缩放所有大小和距离，默认 1）、`FillOpacity`（只淡化控件自身像素，默认 1）和全局光（`GlobalLightAngle` 默认 120、`GlobalLightAltitude` 默认 30）；`bEnabled` 默认 true。数值与图像编辑器对话框一致：角度从右边起逆时针、单位度，大小用单位，百分比写成小数。绘制顺序从下到上是：投影、外发光、控件本身、图案叠加、渐变叠加、颜色叠加、光泽、内发光、内阴影、描边、斜面和浮雕；同种效果有多个时，后添加的画在前一个之上。

<a id="style-draw-paths"></a>

### 绘制路径与预设

绘制路径由 `UDreamLayerStyle::GetPath` 给出，不需要手工选择：

- **元素自己的像素**：RectBlock。着色器在它画到的位置精确测量圆角矩形，在同一 pass 里画出全部效果，并按效果外扩撑大四边形；没有样式时没有额外开销。带图案的样式改走单独绘制，因为需要绑定图案纹理。
- **单独绘制**：文字、图像、精灵、只接收点击的空视觉以及作用于自身子树的效果。它先进入自己的纹理，对 alpha 做跳跃泛洪求距离，再按距离分几层合成。这要求画布能单独绘制组；引擎 `WorldSpace` 画布和不能单独绘制的地方不会画这类样式。单独绘制时，形状按 alpha 不低于一半的像素测量，完全透明的控件不会出现投影；渐变和图案铺在控件矩形上。

`UDreamLayerStylePreset` 是共享样式的数据资产：图层样式引用预设时随预设更新，`DetachFromPreset` 把预设复制成控件自己的样式；`bIncludeBlending` 与 `Blending` 还能让设计器套用预设时顺带设置控件的混合模式与不透明度。光照值用 `DreamLayerStyleLight` 读写；`GetAngle`/`GetAltitude` 对使用全局光的效果返回全局光，`SetAngle`/`SetAltitude` 也写到对应位置；`GetShadowOffset` 把角度和距离换成相对图层的位置，`GetAngleAndDistance` 反过来。设计器里的 Shadows 手柄拖动每个阴影的落点，Lights 手柄拖动全局光；视口手柄的统一机制见[设计器](../authoring/designer.md)。

RectBlock 自带的阴影、内阴影、描边与本体渐变也可以转换成样式：`GetEffectsAsLayerStyle` 把它们写成投影、内阴影、描边和渐变叠加，`SetEffectsFromLayerStyle` 把样式里的第一个投影、内阴影、描边和渐变叠加写回去；表达不了的混合模式、等高线、杂色、外部描边与中点会丢失。RectBlock 仍按自己的属性绘制这些效果，控件上的图层样式叠加在其上。

<a id="shape-blend-and-light"></a>

### 形状融合、指针光与全息箔

- `UDreamShapeBlendGroup` 挂在容器上，把子项中的 RectBlock 用宽 `Smoothness` 的平滑最小值融成一个形状，最多 32 个成员；每个成员用 `ShapeBlendOperation` 按子项顺序参与并集、相减或相交。融合后的颜色取成员本体颜色按贡献混合，成员的纹理、描边、渐变和阴影不画；移动子项，形状随之改变。点击落在最近的、且被融合形状覆盖的成员上。`MakeShapeInFrame` 把融合形状变换到另一个控件的坐标里供着色器读取，玻璃效果可以拿它当形状。
- `UDreamPointerLight` 是一盏跟随指针、可固定位置或用动画驱动的小光，具有颜色、强度、半径和离控件的高度。它照亮其下所有图层样式的斜面（替代样式自己的光照角），并把其下描边 RectBlock 的描边渐变中心移到自己的位置。跟随指针时，指针在其控件平面且在照射范围内淡入；在设计器预览里没有指针可跟，就停在 `LightPosition`。
- `UDreamTiltCard` 让控件带弹簧地朝指针做 3D 倾斜，指针下方的边往后沉，悬停时略微放大；它走渲染变换，不改布局，放进打开 `Perspective` 的父级才有透视缩短。1.1.0 起卡片倾斜会叠加在原有变换上。
- `UDreamHoloFoil` 给图像、精灵、纹理或 RectBlock 加全息箔材质：随视角滑动的彩虹条纹、横扫卡面的高光和随转动闪烁的亮点，范围由遮罩决定。视角来自指针相对中心的偏移、同一控件上倾斜卡片的倾斜，或手动值。它使用由 `DreamSource/Shader/` 生成的 `DreamUI_HoloFoil`、`DreamUI_HoloFoilRect` 材质，单独占一个绘制调用。

指针光、卡片倾斜与全息箔都有 `bEnabled`；关闭时指针光什么都不照、倾斜卡放平、全息箔改回原材质，其余设置保留。图层样式的开关是样式自己的 `bEnabled`，形状融合组的开关是 `bBlendEnabled`。1.1.0 起图层样式、指针光、卡片倾斜与全息箔均为可用能力。

<a id="backdrop-effects"></a>

## 背景效果与后处理

<a id="backdrop-visuals"></a>

### 四种作用于背后画面的视觉

下面四种视觉读取已经画在它们背后的像素：

- `UDreamAdjustmentLayer`：按顺序执行最多 8 个调色操作，结果与原画面按 `EffectBlendMode`（27 种）和 `Opacity` 混合；
- 带 `StrengthMap` 的 `UDreamBackgroundBlur`：按位置改变模糊强度；
- `UDreamGlass`：圆角矩形玻璃，边缘折射背后画面，可磨砂、着色、打高光；
- `UDreamStylizeEffect`：最多 8 层风格化效果依次作用。

它们都是 `UDreamVisualPostProcess` 的子类，挂在控件上，矩形即控件矩形。只在 DreamGUI 渲染器绘制的画布上工作（屏幕空间、渲染目标、`WorldSpace_DreamUI` 以及编辑器预览），由引擎渲染器绘制的 `WorldSpace` 画布不会绘制它们；后处理元素的 `Tint` 与输出渲染目标不参与这四种效果。每个元素有 `bEnabled`，关闭时不画，被它覆盖的区域如同它不存在；作用于子树的调整或风格化则让子树按原样绘制。效果只在裁剪、裁剪遮罩（含纹理遮罩）和自身遮罩纹理允许的范围内生效，范围外像素不动。

<a id="adjustment-layer"></a>

### 调整图层

`UDreamAdjustmentLayer` 的 `Adjustments`（`FDreamAdjustment` 数组）按顺序执行，最多 8 个。可用操作共 15 种：`BrightnessContrast`、`Levels`、`Curves`、`Exposure`、`HueSaturation`、`Vibrance`、`ColorBalance`、`BlackAndWhite`、`PhotoFilter`、`ChannelMixer`、`Invert`、`Posterize`、`Threshold`、`GradientMap`、`LookupTable`。具体参数与图像编辑器同名项类似；例如 `Exposure` 在线性光下计算，`LookupTable` 使用 256×16 的引擎调色查找表。

操作在 sRGB 编码颜色上进行，与混合模式一致；结果与原画面按 27 种 `EffectBlendMode` 和 `Opacity`（还会乘以视觉元素自身 alpha）混合，并保留每个像素的 alpha，透明区域不会被加上 alpha。背景不透明时这与 W3C 合成一致；背景半透明时，与直接在该处叠加同模式元素的效果不同。1.1.0 起可用。

`Target` 默认 `Backdrop`，作用于自身矩形背后的画面；设为 `Children` 时作用于自身控件的子树，子树先按组画进单独纹理，再应用操作，同一控件上的 `UDreamLayerGroup` 与它合成同一个组，组的不透明度、混合模式与遮罩在效果之后应用。

<a id="progressive-blur-and-glass"></a>

### 渐进模糊与玻璃

`UDreamBackgroundBlur::StrengthMap` 乘以统一的 `BlurStrength`：

| `Kind` | 强度 |
| --- | --- |
| `None` | 处处相同，就是均匀模糊 |
| `Texture` | 拉伸铺满矩形的纹理通道 |
| `Linear` | 从 `Start` 的 `StartStrength` 到 `End` 的 `EndStrength`，坐标是矩形比例 |
| `Radial` | 距 `Start` 在 `InnerRadius` 内为 `StartStrength`，`OuterRadius` 外为 `EndStrength`，半径按矩形高度比例 |
| `Procedural` | 使用裁剪遮罩的程序化图案（`Pattern`、`Frequency`、`Seed`），从 `StartStrength` 过渡到 `EndStrength` |

强度不是 `None` 时会在拷贝上建立 dual filter 模糊金字塔（最多 `MaxLevel` 级，每级宽一倍），每个像素按强度取级并在相邻两级之间插值。当全尺寸（full-size）绘制不受支持，或效果画到输出渲染目标时，会退回均匀模糊。

`UDreamGlass` 是控件大小的圆角矩形（圆角用 `CornerRadius`，单位或较短边一半的比例），属性分为折射（`EdgeWidth`、`Refraction`、`Profile`、`Dispersion`）、磨砂（`Frost`）、色调（`GlassTint`、`GlassTintStrength`、`Saturation`、`Brightness`）和高光（`LightAngle`、`HighlightColor`、`HighlightStrength`、`HighlightWidth`、内侧的 `ShadowWidth` 与 `ShadowStrength`）。比 `EdgeWidth` 更靠内的平坦中部原样显示背后画面（磨砂与色调除外）；视觉元素的 alpha 让它淡出。`Shape` 设为 `ShapeBlend` 时玻璃取形状融合组融出的形状，自己的矩形只作为测量形状的坐标框，点击落在形状上即命中；形状融合关闭或没有 RectBlock 成员时退回自己的圆角矩形。测量融合形状要遍历所有成员，成员多、面积大时比普通玻璃贵。

<a id="stylize-pixelate-pixelsort"></a>

### 风格化、像素化与像素排序

`UDreamStylizeEffect::Layers` 最多 8 层，每层一个 pass，作用于前面各层的结果。可用类型共 8 种：`CRT`、`Glitch`、`ChromaticAberration`、`Halftone`、`Dither`、`FilmGrain`、`Vignette`、`Posterize`。`Glitch` 可用 `TriggerBurst(Duration, Intensity)` 触发一次爆发；尺寸以画布单位给出，扫描线、网点、抖动与颗粒锚定在目标像素上，元素移动时图案不动，而 CRT 弧面、暗角和径向色差按元素矩形计算。会动的效果按世界时间变化。`Opacity`、`EffectBlendMode` 与 `Target` 和调整图层相同。

`UDreamBackgroundPixelate` 是单独的后处理视觉。`PixelateStrength` 的范围是 0–100，不是块大小：

```text
block = (strength / 100)^2 * 100 + 1     // 像素；0 或更小不绘制
```

强度 10、20、30、50、70、100 对应块大小 2、5、10、26、50、101 像素。平方关系让线性淡变看起来先快后慢；需要均匀增长时，把补间值 `t` 从 0 到 1 映射为强度 `10 * sqrt(101^t - 1)`。`ApplyAlphaToStrength` 默认开启，强度还会乘以视觉元素的 alpha。`UDreamPixelSort` 是独立的像素排序视觉，`SetMaxSortPasses` 把数量限制在 1 到 512。

<a id="effects-in-groups"></a>

### 图层组内部与后处理结果

`UDreamBackgroundBlur` 或其他后处理视觉如果位于一个被单独绘制的容器内（`GroupOpacity` 小于 1、`GroupBlendMode` 不是 `Alpha`、设置了 `GroupMask`、`Isolation = Isolated`，或处在剪贴到下方图层的裁剪里），读取的是该组的纹理，其中只有组到目前为止绘制的内容，看不到组后面的场景，模糊会得到一片平坦的灰色。把效果移到组外、用一个位于其后的同级元素覆盖该区域，并用 `Kind = Texture` 的 `StrengthMap` 以组的遮罩纹理作为强度，通常能得到想要的效果。容器自身的 `ClipMask` 是在绘制容器时逐像素应用的，不会让容器变成单独的组，容器里的效果仍能看到背景并被该遮罩裁剪；容器自己的 `RenderOpacity` 也不是组的不透明度，只有组的 `GroupOpacity` 才是。

<a id="post-process-render-element"></a>

### 在另一个控件里显示后处理结果

先画背景，再画负责捕获的后处理效果，最后画显示结果的元素。给源效果设置有效的矩形，指定 `RenderType = RenderTarget` 和 `bUseFullSize = false`。下面的例子中，左侧面板的蓝黄分界保持清晰，右侧副本的分界会变模糊。

将示例保存为 `DreamSource/UI/PostProcessCopy.dui`，按[第一个控件教程](../start/first-widget.md)使用首行指定的类。`PostProcess = SourceBlur` 直接填写节点 ID，编译器会找到该节点的后处理视觉组件。省略引号、`@` 和路径前缀。

```dui
class /Game/UI/WBP_PostProcessCopy

Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)

    RectBlock BlueHalf {
        AnchorData.AnchoredPosition = (-170, 0)
        AnchorData.SizeDelta = (100, 160)
        BodyColor = #2060E0
    }
    RectBlock GoldHalf {
        AnchorData.AnchoredPosition = (-70, 0)
        AnchorData.SizeDelta = (100, 160)
        BodyColor = #FFB020
    }
    BackgroundBlur SourceBlur {
        AnchorData.AnchoredPosition = (-120, 0)
        AnchorData.SizeDelta = (200, 160)
        RenderType = RenderTarget
        bUseFullSize = false
        BlurStrength = 12
        ApplyAlphaToBlur = false
    }
    PostProcessRenderElement CopyPreview {
        AnchorData.AnchoredPosition = (120, 0)
        AnchorData.SizeDelta = (200, 160)
        PostProcess = SourceBlur
    }
}
```

运行时，如果视觉组件已经注册且控件尺寸有效，调用 `SetRenderType(RenderTarget)` 会立即提供指定的或自动创建的渲染目标。像素内容要等效果渲染后才会写入。如果控件尚无有效尺寸，请等待布局完成再读取 `GetOutputRenderTarget()`。切换到 `Screen` 或全尺寸模式会断开输出。切回来即可恢复捕获，无需调整大小。

<a id="post-process-material"></a>

#### 选择纹理参数

| .dui 标签 | 材质属性 | Texture Sample Parameter 2D | 结果来源 |
| --- | --- | --- | --- |
| `PostProcessRenderElement` | `Material` | `DreamUI_MainTexture` | 画布绑定本次绘制的主纹理。材质留空时，矩形用 `UV0` 显示完整的渲染目标。 |
| `PostProcessRenderElementText` | `OverrideMaterial` | `DreamUI_PostProcessTexture` | 文本视觉组件将结果纹理设置到自己的动态材质实例上。保留字体的字形覆盖率，按下文计算采样 UV。 |

如果要给矩形设置自定义材质，先创建材质或材质实例，再在 `CopyPreview` 内加上 `Material = /Game/UI/M_PostProcessCopy`，路径按实际资产填写。采样参数名必须与表格完全一致，否则可能仍采样默认纹理。用采样颜色的 RGB 乘以 `VertexColor.rgb`。面板透明度跟随控件时，使用 `VertexColor.a` 作为不透明度。再乘一次捕获纹理的 Alpha 可能使边缘变淡。颜色输出遵循对应渲染器的[预乘规则](#premultiply)。

文本标签对应的类是 `UDreamPostProcessRenderElement_Text`，继承自 `UDreamText`。它的 `UV3` 承载填充进度等文本数据，不能用作后处理采样坐标。

<a id="post-process-uv"></a>

#### 让材质与源矩形逐点对齐

上面的并排副本使用 `UV0`。如果要让镜片或文字叠在源区域上并采样相同的世界位置，两个视觉组件都会提供四个向量参数。每行的 RGB 保存源控件世界变换的逆变换矩阵中对应行的前三个分量。Alpha 保存矩形数据，把这四个向量直接当作齐次变换矩阵会算错。

| Vector Parameter | 接入 Custom 的 RGB | 接入 Custom 的 Alpha |
| --- | --- | --- |
| `DreamUI_World2PostProcess_Row1` | `R1` | `SizeX`（宽） |
| `DreamUI_World2PostProcess_Row2` | `R2` | `SizeY`（高） |
| `DreamUI_World2PostProcess_Row3` | `R3` | `MinX`（局部左边界） |
| `DreamUI_World2PostProcess_Row4` | `R4`（平移） | `MinY`（局部下边界） |

各向量的 RGB 输出接为 `float3`，A 输出单独接为标量。将 Absolute World Position 接到 `WP`。将下方 HLSL 粘贴到 Custom 节点，输出类型设为 `Float2`，接到纹理采样节点的 UVs。控件局部坐标的 X 表示深度，Y 向右，Z 向上。先减去由枢轴决定的左下角坐标，再除以宽高。渲染目标顶边的 V 为 0，所以最后要翻转 V。

```text
float2 localYZ = WP.x * R1.yz + WP.y * R2.yz + WP.z * R3.yz + R4.yz;
float2 uv = (localYZ - float2(MinX, MinY)) / max(float2(SizeX, SizeY), 1e-6);
return float2(uv.x, 1.0 - uv.y);
```

源矩形左上角、中心和右下角应分别得到 `(0, 0)`、`(0.5, 0.5)` 和 `(1, 1)`。矩形外的 UV 可能超出 0 到 1 的范围。如果效果应在边缘截止，请遮掉这些像素。

<a id="mesh-modifiers"></a>

## 网格修改器与路径文字

<a id="mesh-modifiers-and-text-animation"></a>

### 修改器与文字动画

修改器是挂在会生成网格的视觉上的行为组件（`UDreamMeshModifierBase : UDreamUIBehaviour`），在视觉交出几何之后改顶点、颜色或 UV，不换视觉也不改布局。基类之外共有六个具体修改器，合计“七个”：

| 类 | 模块 | 作用与关键默认 |
| --- | --- | --- |
| `UDreamMeshModifierBase` | `DreamGUI` | 抽象基类；`bEnable` 默认 true |
| `GradientColor` | `DreamGUIExtensions` | 给顶点上渐变色；`DirectionType` 五值，`Color1`/`Color2` |
| `LongShadow` | `DreamGUIExtensions` | 沿一个方向拉出长阴影；`ShadowSegment` 默认 5 |
| `Mirror` | `DreamGUI` | 绕控件矩形中心镜像；`bMirrorHorizontally` 默认 true、`bMirrorVertically` 默认 false |
| `Outline` | `DreamGUIExtensions` | 四周铺剪影描边；`OutlineSize` 默认 (1, 1)，`bUse8Direction` 默认 false |
| `Shadow` | `DreamGUIExtensions` | 偏移一份剪影；`ShadowOffset` 默认 (0, 1, -1)，`ShadowColor` 默认黑 |
| `PositionAsUV` | `DreamGUIExtensions` | 把顶点位置写进一条 UV；`UVChannel` 默认 0，`Scale` 默认 1 |

只有基类与 `Mirror` 在核心模块，其余五个和文字动画全族都在 `DreamGUIExtensions`。三个复制类（`LongShadow`、`Outline`、`Shadow`）的 `GetDuplicatesMesh()` 为 true，副本不带源文本的渐变 paint（`UV4` 为 (0,0)，paint 槽被清掉），彩色字形在副本里按剪影绘制；`PositionAsUV` 不能写 `UV1`，写 `UV0` 会替换图像，`UV2`/`UV3` 是否可用取决于具体视觉。

`UDreamMeshModifierTextAnimation` 是文字动画的修改器族：`Selector` 决定选哪些字并给出每个字 0–1 的插值（`RangeSelector`、`RandomSelector`、`RichTextTagSelector` 等），`Properties` 决定改什么、怎么改。它共有 20 个类：1 个基类、3 个中间基类（属性根、带缓动、带正弦波）、4 个选择器和 12 个属性（`Alpha`、`Color` 两种、`Position`/`Rotation`/`Scale` 各三种）。`SelectorOffset` 是选择器 `Offset` 的代理，专门给 Sequencer 打关键帧。它会登记到文本上，使文本逐字符排版并拆开连字；只改颜色的 `Alpha`、`Color` 与 `ColorRandom` 不会把文字赶出小字号覆盖字形路径。修改器按 `GetStage` 分阶段执行：Characters（文字动画、渐变色、位置转 UV、蓝图修改器）→ Layout（路径文字）→ Deform（变形与果冻）→ Copies（阴影、描边、长阴影）。复制类修改器无论组件顺序都排在就地修改之后；副本冻结前面修改器的产物，文字动画够不到。

`ModifyUIGeometry`、`ModifierWillChangeVertexData` 与 `GetDuplicatesMesh` 是你实现自定义修改器时要回答的三件事。声明多了只会多一次重算，声明少了会丢写入；文字也会根据是否移动顶点或 UV 决定是否继续走小字覆盖字形路径。蓝图侧走 `ReceiveModifyUIGeometry`，拿到 `UDreamVisualBatchMeshModifierHelper`，其中的 `UITextHelperFunction_*` 可以按字符下标改变换、颜色或 Alpha，位置参照分为 `Relative`（相对字原点）与 `Absolute`（相对文本轴心）。

<a id="warp-jelly-text-on-path"></a>

### 变形、果冻与路径文字

`UDreamMeshModifierWarp` 按命名样式或贝塞尔晶格弯曲网格。`Mode` 默认 `Style`，`Style` 默认 `Arc`，共 15 种样式（`EDreamWarpStyle` 另有 `None`）：Arc、Arc Lower、Arc Upper、Arch、Bulge、Shell Lower、Shell Upper、Flag、Wave、Fish、Rise、Fisheye、Inflate、Squeeze、Twist。`Orientation` 默认 Horizontal，`Bend` 默认 50，`HorizontalDistortion`/`VerticalDistortion` 默认 0，`Phase`/`PhaseSpeed` 默认 0，`CellLength` 默认 8，`MaxVertices` 默认 8192。`Lattice` 模式用 2–5×2–5 的贝塞尔控制点（默认 4×4），可在设计器视口里直接拖动控制网。样式看起来像图像编辑器同名项，但不是逐像素一致。静止且不弯曲时，变形不切网格也不动顶点；一旦弯曲，文字改走距离场路径。

`UDreamMeshModifierJelly` 用挂在弹簧上的晶格弯曲网格，`Columns`/`Rows` 默认 3×3，`Frequency` 默认 4，`DampingRatio` 默认 0.3，`Inertia` 默认 1，`Anchor` 默认 `Centre`，`MaxStretch` 默认 0.3，`PressSquash` 默认 0.08，`DragStretch` 默认 0.4。弹簧以固定 1/240 秒步进，与帧时间无关；按下和拖拽事件会继续传给下层控件。静止且未受碰时为静止状态，开销与静止的变形一样为零。

`UDreamMeshModifierTextOnPath` 把字形排到圆、弧或路径上，`Source` 默认 `Circle`，`Radius` 默认 100，`StartAngle` 默认 -90，`SweepAngle` 默认 180，`bClockwise` 默认开；也可以选 `Path` 并用 `PathWidget` 指向一个 `UDreamPath`。`Align` 默认 `Centre`，`StartOffset`/`OffsetSpeed` 用于沿路径移动或做跑马灯，`LetterSpacing`、`BaselineOffset` 默认 0，`Anchor` 默认 `Bottom`，`bFlip`、`bBendGlyphs`、`bHideOutside` 默认关闭。`Path` 视觉（`UDreamPath`）经过若干本地空间点，可画成折线或 Catmull-Rom 曲线，`bDrawLine` 关闭时只作为路径、不画线，点可以在设计器中拖动。

修改器的顶点预算同样适用：`Outline` 的 4 或 8 份、`LongShadow` 的每段一份会迅速消耗顶点；超出单个绘制调用的索引上限时，复制类会跳过对应副本。按矩形做点击检测的控件仍按矩形命中，把视觉元素的 Raycast Type 设为 `Mesh` 或 `Visible Pixel` 才会按弯曲后的形状命中；剪贴到下方图层不能跟随被修改器重塑过的元素。静止的变形和果冻没有开销；相位动画、运动中的果冻和滚动的文字会在运动帧重建视觉元素。1.1.0 起 15 种变形样式、弹簧变形、路径文字与分阶段执行均可用。

<a id="niagara"></a>

## Niagara 视觉

<a id="niagara-drawing"></a>

### 绘制什么

`UDreamNiagaraSystem`（`.dui` 标签 `NiagaraSystem`，位于 `DreamGUINiagara` 模块）把 Niagara 系统放到控件上。元素持有一个注册到所在世界、但不挂到任何场景对象上的 Niagara 组件：组件只负责模拟，场景中不创建代理，也不受 Niagara 可伸缩性剔除影响。画布在每帧发送网格段之前等待模拟 tick 结束，再按渲染器属性绑定读取粒子，写进自己的网格段；从这时起粒子就是 DreamGUI 几何，可以像普通元素一样被裁剪、遮罩、混合和编组。

| Niagara 侧 | DreamGUI 侧 |
| --- | --- |
| CPU 模拟的发射器 | 读取 |
| GPU 模拟的发射器、轻量发射器 | 不画，并在渲染器报告中说明 |
| Sprite 渲染器 | 一个四边形网格段 |
| Ribbon 渲染器 | 一个条带网格段 |
| Mesh、Light、Component、Decal 渲染器 | 不画，并在报告中说明 |

每个被绘制的渲染器是独立网格段和绘制调用，按 Niagara 的排序提示、发射器位置与渲染器位置排列。Sprite 按 Niagara 的 sprite 顶点工厂规则平铺、旋转、对齐、缩放 UV，并处理图集子图与子图混合；Ribbon 按 ribbon id 分条，沿 Catmull-Rom 曲线切段，支持两套 UV 与逐粒子覆盖值。每个绘制调用最多索引 65,535 个顶点（约 16,383 个 sprite），超出部分不画并只警告一次。细节面板会列出每个渲染器画成什么、使用什么贴图和混合方式，或为什么没画；`GetRendererInfo()` 也能拿到同一份报告。

<a id="niagara-space-time"></a>

### 空间与时间

模拟单位就是画布单位：一个单位等于 `PixelsPerUnit`（默认 1）个画布单位，在 `Plane` 指定的平面上。`XZ`（默认）时模拟的 X 是控件向右、Z 向上，按 -Z 重力的特效会向屏幕下方落；`XY` 时 Y 是向上、Z 是垂直屏幕向外。`bFlattenDepth` 默认开启，把粒子都画在控件平面上。本地空间发射器的粒子跟随控件，世界空间发射器的粒子留在画布上的生成位置，控件移动时拖出尾迹；`SimToCanvas` 与 `CanvasToSim` 负责换算。

时间相关设置包括 `bAutoActivate`（控件注册时自动开始）、`bPaused`/`SetPaused`、`TimeDilation`、`bTickWhenGamePaused`（默认开启，UI 一般需要）、`FixedTimeStep`（固定步长，一帧最多 8 步）、`WarmupTime` 与 `Advance(Seconds, Step)`。在游戏世界里且没有固定步长时，组件自己 tick；有固定步长时，以及在不 tick 组件的世界里（设计器预览、关卡编辑器），元素在画布绘制时自己推进模拟，所以设计器能预览。`-nullrhi` 下 Niagara 不运行任何系统。

<a id="niagara-shading-parameters"></a>

### 着色、参数与触发

每个渲染器默认使用 DreamGUI 内置着色（不使用材质）：贴图取粒子材质的 `Texture` 参数、第一个有值的贴图参数，或材质图中第一个采样贴图；都没有时使用柔和的圆点或色带。混合方式按粒子材质推断：加法材质用 `Additive`，调制材质用 `Multiply`，其余用 `Alpha`；可用 `bOverrideBlendMode`/`BlendMode` 全局覆盖，或用 `RendererOverrides` 按发射器与渲染器序号覆盖着色、贴图、混合或材质。粒子颜色可以大于 1。材质路径使用 UI 材质，要求由 DreamGUI 渲染器绘制；所有 27 种混合模式都可用，包括读取背后画面的模式。加法粒子不会改变身后的 alpha；孤立图层组中只有加色内容时，用按 alpha 加权的方式合成会显得什么都没有，这种粒子请用 `Alpha` 混合。细节面板的 **Convert Particle Materials** 可以复制并转换粒子材质：保留源材质的混合方式，把 Particle Color、SubUV、Dynamic Parameter 等映射到 DreamGUI 顶点数据，并让不透明度经过裁剪；转换不了的粒子属性与读场景节点会列出原因。

系统声明了以下用户参数时，每帧在 tick 之前写入（`bWriteUIParameters`）：`User.DreamUI_WidgetSize`、`User.DreamUI_PointerPosition`、`User.DreamUI_PointerInside`、`User.DreamUI_TargetPosition`。`SetPointerPositionOverride` 可替代真实指针；其它参数用 `SetVariableFloat`、`SetVariableInt`、`SetVariableBool`、`SetVariableVec2`、`SetVariableVec3`、`SetVariableLinearColor`、`SetVariableObject` 设置，`GetNiagaraComponent()` 返回组件本身。

- `BurstAt(LocalPosition)` 在控件某点再生成一次系统，与正在运行的系统并存，粒子在系统网格段中绘制。
- `BurstTo(Target, LocalPosition)` 生成飞行系统（`FlightSystem`，否则用 `/DreamGUI/Niagara/NS_DreamUI_FlyTo`），粒子飞向目标控件中心并每帧收到 `User.DreamUI_TargetPosition`，移动目标也能追上；只做飞行的控件不需要 `System`。`OnBurstFinished(BurstId)` 在爆发的粒子全部消失时通知。模板源文件位于 `DreamSource/FX/Niagara/NS_DreamUI_FlyTo.dfs`（1.1.0 从旧位置移来）。
- `UDreamNiagaraTrigger` 在控件的指针事件上播放系统，不需要蓝图；`OnClick`、`OnEnter`、`OnExit` 可配置为在指针处爆发、在中心爆发、飞向目标、激活、停止、重启或什么也不做。`FlightTarget` 可引用对象或按显示名查找；`ProgressWidget` 可监听 `Percent` 到 1 时执行 `OnProgressFull`；`ClickAddsProgress` 让每次点击推进进度；代码里用 `Fire(Action)` 直接触发。

调色板在 Effects 下列出 Niagara System，在 Components 下列出 Niagara Trigger；设计器可以预览系统。限制是 GPU 模拟、Mesh 渲染器和轻量发射器不会被绘制，只会在报告中说明；读场景的发射器读的是模拟世界（画布），不是关卡。1.1.0 起 Niagara 视觉可在 DreamGUI 画布上绘制受支持的 CPU 粒子，UI 粒子激活时也不再在世界中闪现。

<a id="limits-and-debugging"></a>

## 限制与排错入口

<a id="common-limits"></a>

### 最容易踩到的边界

- **自定义材质。** 只有通过 `MF_DreamUI_Shade` 着色（或调用 `DreamUI_CalculateClipData`）的材质才读取 DreamGUI 的裁剪数据；直接在材质里画而不走这条路的元素不会被遮罩、裁剪或组淡出约束，1.1.0 会给出警告。渐变文字不走 `MF_DreamUI_Shade` 的材质改用顶点色。
- **后端差异。** 引擎 `WorldSpace` 画布不绘制背景效果与后处理元素，读取背后画面的混合模式按 `Normal` 画、图层组按穿透画并告警；需要借助组的下方图层（文本、容器等）在世界空间不会剪贴并告警；边缘抗锯齿只作用于屏幕空间与渲染目标画布；HDR 线性合成只在激活的 HDR 输出上生效。
- **静默失败。** [`PostProcessRenderElement` 和 `PostProcessRenderElementText`](#post-process-render-element) 在源效果使用屏幕或全尺寸模式时无法取得捕获结果；`HitTest = Mask` 遇到不可读纹理时按白色计算并警告；同一条裁剪链上的第三个纹理遮罩被忽略；Niagara 的 GPU 发射器、Mesh 与轻量发射器不会绘制，只在渲染器报告中出现；顶点预算不足时复制型修改器跳过副本并只报一次错。
- **材质参数。** 画布不写你的材质实例，参数由渲染线程代理应答；首次绘制后修改的参数，要等实例自己的渲染代理重建后才会重新收集，因此运行中改材质实例参数时要预期这一生效时机。
- **世界空间与效果。** 世界空间画布没有统一的像素尺寸，边缘抗锯齿依赖 MSAA；背景类效果在 `WorldSpace_DreamUI` 上读取画布内容，但读不到组后的场景；组、读背景模式和单元素组会拆 pass，移动世界空间根时只有结构稳定的区段能保留。

<a id="debugging"></a>

### 诊断与验证

渲染状态与计数可以从这些入口确认：

- `DreamUI.Stats` 打印自上次调用以来各阶段（`ManagerTick`、`CanvasUpdate`、`Batching`、`DrawCallSubmit`、`RenderRecord`）的耗时与计数并清零；`stat DreamGUI` 显示插件的 stat 组；`DreamUI.Capture [Directory]` 把视口和每个渲染目标根画布写成 PNG，默认写到 `Saved/DreamUI/Captures`；`DreamGUI.Memory` 报告字体图集、精灵图集页和每个世界的画布分段与绘制行。命令的完整参数与注意事项见[使用编辑器调试工具](../tools/editor-debugging.md)。
- `r.DreamUI.VerifyPartialPrepare 1` 会让每次增量准备与全量准备对照，不一致时触发点名画布的 ensure；`r.DreamUI.VerifyKeptPointers 1` 会重新查找 DreamGUI 保留的对象，不一致时 ensure。两者默认关闭，而且都有成本。`r.DreamUI.RenderLayers`、`r.DreamUI.RenderLayerPromoteFrames`/`DemoteFrames`/`MaxPerCanvas` 可用于调整或关闭渲染层。
- `DreamUI.Stats` 的 `RectInstances`、`RectInstanceDraws`、`RectInstanceSections` 与 `RectInstanceFallbackSections` 用于确认矩形实例化是否真正生效；`dreamgui.PSOPrecache` 默认 1，可在排查 PSO 时关闭；`r.DreamUI.RectTintOnly`、`BatchRectRows` 等矩形写入开关见上文表格。
- 着色器编译、PSO、裁剪和渲染器警告写入 `LogDreamGUIRenderer`，插件其余运行日志类别是 `DreamGUI`；可用 `-LogCmds="DreamGUI Verbose"` 调到 Verbose。排错入口见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)，`.dui` 诊断码见[诊断](../diagnostics/index.md)，类与属性的完整签名见[API 参考](../Reference/index.md)。

1.1.0 把着色器与 Niagara 定义的源文件分别移到 `DreamSource/Shader/` 与 `DreamSource/FX/`，生成的资产路径不变；在升级项目时按[升级旧版本与旧资产、源目录迁移](../upgrade/migration.md)确认源目录。
