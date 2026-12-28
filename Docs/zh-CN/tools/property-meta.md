---
title: "属性的 meta 标签"
description: "用 DreamGUI_ 前缀的 meta 标签决定属性在细节面板里的分区、分组、顺序、隐藏、编辑器控件与视口手柄：标签表、分区与排序、扩展类和自定义细节布局的用法，以及 1.1.0 的实际边界。"
---

DreamGUI 的细节面板按所显示属性上的 meta 标签来排版。这些标签都以 `DreamGUI_` 开头（meta 的键不能带点，其它 Dream 插件也用自己的前缀），而且**一个都不是必需的**：

- 没有标签的属性，按引擎的做法显示在它自己的 `Category` 下；
- 只有标了 `DreamGUI_Hidden` 的属性不显示；面板不会整类隐藏 `Category`，所以给类新增属性不会因为分类起错名就在编辑器里消失；
- 扩展模块的类同样适用：一个类有标签、却没有细节定制，编辑器会自动给它一个按标签摆放的定制；自己写的定制只要最后调用 `FDreamDetailsLayout::PlaceTagged()` 也会摆放它们。

1.1.0 的细节面板用这些标签合并控件与视觉的图层区控件、摆放属性，并让属性通过 `DreamGUI_Handle` 或自制提供者请求视口手柄；这些能力见[1.1.0 的变化](../changelog/release-1-1-0.md)。面板本身与设计器视口的关系见[设计器与文本双向编辑](../authoring/designer.md)。

<a id="the-tags"></a>

## 标签一览

| 标签 | 取值 | 作用 |
| --- | --- | --- |
| `DreamGUI_Section` | `Layer`、`Layout`、`Visual`、`Appearance`、`Effect`、`Behavior`、`Advanced` | 放进控件细节面板的这个顶层区。不区分大小写，无法识别的值按没写处理。 |
| `DreamGUI_Group` | 路径，例如 `Glass/Refraction` | 放进所在区的这个组；没写区时放进属性自己 `Category` 的组；每个 `/` 嵌套一层。 |
| `DreamGUI_Order` | 数字 | 在区或组里的位置，小的在前；没写按 0、保持声明顺序。不是数字的值忽略。 |
| `DreamGUI_Advanced` | 无值（开关） | 放在所在位置的“高级”展开项下。 |
| `DreamGUI_Hidden` | 无值（开关） | 完全不显示：内部状态，或者由面板里另一行编辑的值（在属性注释里写明是哪一行）。 |
| `DreamGUI_Editor` | 控件名，选项在冒号后（`AngleWheel:CW`） | 当属性的类型本身说明不了时，指定 DreamGUI 用哪种控件编辑它。1.1.0 实际接通的只有 `AngleWheel`，见下文。 |
| `DreamGUI_Handle` | 手柄种类，参数在冒号后（`Kind:Args`） | 选中控件时，设计器视口为这个属性显示哪种手柄；种类由视口手柄框架注册（`FDreamDesignerHandles::RegisterKind`）。 |
| `DreamGUI_LayerToggle` | 无值（开关） | 整个效果的总开关：层级面板和图层区里的那只“眼睛”。写在结构体成员上的开关也算（如 `Style.bEnabled`）。 |

开关类标签（`DreamGUI_Advanced`、`DreamGUI_Hidden`、`DreamGUI_LayerToggle`）只要写了且值不是 `false` 或 `0` 就算打开；写成 `DreamGUI_Hidden="false"` 等于没写。

“只有另一个属性取某个值时才显示”继续用引擎的 `EditCondition` 和 `EditConditionHides`：行始终在，条件一满足就出现。

```cpp
// 放到控件的 Layer 区，排在 RenderOpacity（Order 10）之后
UPROPERTY(EditAnywhere, Category = "DreamGUI", meta = (DreamGUI_Section = "Layer", DreamGUI_Order = 20))
EDreamUIBlendMode BlendMode = EDreamUIBlendMode::Alpha;

// 效果总开关：层级和图层区里的“眼睛”控制它
UPROPERTY(EditAnywhere, Category = "DreamGUI|Holo Foil", meta = (DreamGUI_LayerToggle))
bool bEnabled = true;

// 角度属性配一个圆盘，按顺时针约定
UPROPERTY(EditAnywhere, Category = "DreamGUI", meta = (UIMin = "-360", UIMax = "360", DreamGUI_Editor = "AngleWheel:CW"))
float Angle = 0.0f;

// 只在 DrawType 为 Filled 时出现
UPROPERTY(EditAnywhere, Category = "DreamGUI", meta = (EditCondition = "DrawType == EDreamUISpriteDrawType::Filled", EditConditionHides))
float FillAmount = 1.0f;
```

**子分类里的 `AdvancedDisplay` 是一个特例。** 引擎在画子分类（例如 `Category = "DreamGUI|Pointer Light"`）时不会画它的高级行，不管“显示全部高级项”开没开；DreamGUI 面板因此把这类属性当成子分类里的普通行，排在其它行后面，而不是收进折叠项。要把属性折叠起来，用 `DreamGUI_Advanced`，或者放进没有子分类的分类。

<a id="sections-groups-order"></a>

## 分区、分组与顺序

区是面板里名字、标题和位置固定的分类，也就是控件细节面板从上到下的几块：

| 区（`ESection`） | 分类名 | 顺序 | 说明 |
| --- | --- | --- | --- |
| `Layer` | `DreamLayer` | −110 | 控件的图层区：不透明度、裁剪、遮罩、混合等。 |
| `Layout` | `DreamLayout` | −90 | 布局。 |
| `Visual` | `Visual` | −80 | 视觉自身。 |
| `Appearance` | `DreamAppearance` | −60 | 外观。 |
| `Effect` | `DreamEffect` | −55 | 显示名是 *Effects*。 |
| `Behavior` | `DreamBehavior` | −50 | 行为。 |
| `Advanced` | `DreamAdvanced` | 100 | 默认折叠。 |

**视觉的 `Layer` 属性由控件的图层区画，不出现在视觉自己的行里。** 例如 `UDreamVisualBatchMesh::BlendMode` 标了 `DreamGUI_Section = "Layer", DreamGUI_Order = 20`，所以混合模式紧挨着控件的 `RenderOpacity`，而不是散落在视觉自己的分类下。视觉显示在所属控件的细节面板里，其 `Layer` 区由宿主控件绘制；`FDreamDetailsLayout::IsDrawnByHost` 和 `PlaceSection` 负责把宿主与托管控件的同一区合并起来。

`DreamGUI_Group` 的路径以 `/` 分层；没有 `DreamGUI_Section` 时，组建在属性 `Category` 里面。`DreamGUI_Order` 只在同一区或同一组内比较，没有标签的算 0 并保持声明顺序。未知的区名 `ParseSection` 返回 `None`，属性退回它自己的分类。

1.1.0 的控件 `Layer` 区就是一个用这些标签拼起来的例子：`DreamWidgetLayerSection` 先用 `PlaceSection` 放下带 `DreamGUI_Section="Layer"` 标签的控件与视觉属性，再自己补上开关和列表行（界面见[设计器与文本双向编辑](../authoring/designer.md)）。

<a id="editors-and-handles"></a>

## 编辑控件与视口手柄

<a id="editor-tag"></a>

### `DreamGUI_Editor`：细节面板用哪种控件

`DreamGUI_Editor` 的选项写在冒号后。1.1.0 里真正按这个标签分发控件的只有 `AngleWheel`：

- `AngleWheel` 给浮点角度属性在数字旁加一个圆盘。`AngleWheel:CW` 按顺时针、`AngleWheel:TopCW` 按时钟约定（0 在十二点方向）、不写或 `AngleWheel:CCW` 按图像编辑软件约定（0 在三点钟方向、逆时针）。按住 Shift 拖动按 15° 吸附。
- 例：`UDreamMaskTransition` 的 `Angle` 用 `AngleWheel:CW`，玻璃高光角度与路径文字起始角度用 `AngleWheel:TopCW`，图层样式里的多个角度用默认约定。

插件文档的标签表还列了 `Curve`、`Gradient`、`BlendMode`、`Color`、`Slider` 几个取值，但 1.1.0 的源码里没有按这些名字读取 `DreamGUI_Editor` 的消费方（渐变、混合模式、曲线与缓动由各自的属性类型布局或类定制显示）。给属性写这些值目前不会换编辑器；确实需要别的控件时，用属性类型定制，或者另写标签并在自己的定制里 `DreamPropertyMeta::UsesEditor` 读取。

<a id="handle-tag"></a>

### `DreamGUI_Handle`：设计器视口的手柄

`DreamGUI_Handle` 命名一种设计器视口手柄。视口会为选中控件的每个带标签属性建立一个提供者：控件自己的属性、它的视觉和各个行为的属性，以及普通结构体属性向下一层的成员。提供者的名字是 `Kind.Property`（例如 `Gradient.BodyGradient`）；冒号后的内容作为 `Args` 原样交给这种手柄的工厂。

1.1.0 注册的种类：

| 种类 | 标在哪个属性上 | 手柄 |
| --- | --- | --- |
| `Gradient` | `UDreamRectBlock` 的 `BodyGradient`、`BorderGradient` | 渐变的端点、中心和色标（见[渐变的视口手柄](../features/rendering.md#gradient-handles)）。 |
| `MaskShape` | 控件的 `ClipMask` | 裁剪矩形的四条边、矩形遮罩的圆角、多边形的圆角、星形或圆环的内径、羽化（见[裁切遮罩](../features/rendering.md#clip-masks)）。 |
| `GlassShape` | 玻璃的 `CornerRadius` | 圆角、边缘宽度、光从哪边来。 |
| `Shadow` | 图层样式的 `Style`；`UDreamRectBlock` 的 `OuterShadowAngle` | 样式的阴影；RectBlock 自带的两个阴影，都画在落下的位置。 |
| `Light` | 指针光的 `LightPosition`；图层样式的 `Style.GlobalLightAngle` | 光站在哪里、照到多远；全局光画成圆盘。 |

模块用 `FDreamDesignerHandles::RegisterKind` 注册自己的种类，工厂按单个带标签属性创建提供者：

```cpp
FDreamDesignerHandles::RegisterKind(TEXT("MyKind"),
    [](const FDreamDesignerHandleBinding& InBinding) -> TSharedPtr<IDreamDesignerHandleProvider>
    {
        // InBinding.Owner 是对象，InBinding.Property 是带标签的属性，InBinding.Args 是冒号后的内容。
        return Cast<UMyVisual>(InBinding.Owner.Get())
            ? MakeShared<FMyHandles>(InBinding.Property)
            : nullptr;
    });
```

在模块启动时注册、停止时 `UnregisterKind`。视口查找提供者时会看控件自身、视觉与行为的带标签属性，以及普通结构体属性的一层成员；标签写在更深层或非普通结构体里时不会被找到。手柄的交互、绘制与写回由提供者实现，见[设计器与文本双向编辑](../authoring/designer.md)与[渲染](../features/rendering.md#gradient-handles)。

<a id="layer-toggle-tag"></a>

### `DreamGUI_LayerToggle`：效果的总开关

一个带 `DreamGUI_LayerToggle` 的布尔属性，表示“这个效果整体开关”。1.1.0 用它做两件事：设计器层级面板里，每个效果（图层样式、图层组、形状融合组、遮罩转场、网格修改器、全息箔、指针光、倾斜卡等）旁的标记点一下就能关掉；控件 `Layer` 区里的眼睛也控制同一个开关。关掉只改这个布尔值，效果的全部设置都保留，再打开即恢复。

结构体成员上的开关也算：`FindLayerTogglePath` 先找结构体自己的直接属性，再向一层普通结构体成员里找，返回像 `Style.bEnabled` 这样的路径；只取找到的第一个。给新效果加总开关时，把标签标在它自己的 `bEnabled` 上（不要只标在别的相关属性上），并让这个布尔真的控制整个效果是否生效。`UDreamMaskTransition` 的 `bEnabled` 就是一个例子，见[遮罩转场](../features/mask-transitions.md)。

<a id="extensions-and-customizations"></a>

## 扩展类与自己的细节定制

<a id="automatic"></a>

### 什么都不写

一个类只要有 `DreamGUI_` 标签而没有细节定制，就会被自动套上一个只负责摆放的定制：编辑器模块最后调用 `FDreamDetailsLayout::RegisterForTaggedClasses()`，为当前及之后加载的模块里“有标签、且自身与父类都没有定制”的类注册 `PlaceTagged`。因此扩展类不用写 C++ 定制，也能直接享受分区、分组、排序与隐藏。

<a id="own-customization"></a>

### 写自己的定制

定制先建自己的行，最后调用 `PlaceTagged()`：

```cpp
void FMyCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
    FDreamDetailsLayout Layout(DetailBuilder);

    // 自己画的行
    Layout.Section(DreamPropertyMeta::ESection::Behavior).AddCustomRow(...);

    // 是否显示不取决于另一个属性（例如“这个画布是不是根”），不能用 EditCondition：
    // 保留这一行，只在条件成立时显示
    Layout.ShowWhen(TEXT("ReferenceResolution"),
        TAttribute<bool>::CreateLambda([...]() { return IsRoot(); }));

    // 最后：所有还没被摆放、也没被藏起来的带标签属性各归其位，Hidden 的隐藏
    Layout.PlaceTagged();
}
```

规则：

- **标签摆放与手工摆放二选一，不要都做。** 定制已经加过或藏过的属性，`PlaceTagged` 不会再按标签挪动它。
- 定制自己为某个属性画行（例如数值旁带单位按钮）时，用 `HideProperty` 藏掉默认行；在这一行上顺带编辑的其它属性（例如单位）标 `DreamGUI_Hidden`，并在注释里写明由哪一行编辑。
- 不符合 `EditCondition` 的显示条件用 `ShowWhen(属性名, TAttribute<bool>)`：它保持属性在面板里，条件为真时才出现；属性已经被摆放或隐藏时返回空。
- 只建模某一区、其余留给 `PlaceTagged` 时用 `PlaceSection(ESection, InHosted)`：把当前对象和被托管控件（例如控件里的视觉）在该区的带标签属性按顺序合并摆放，返回属性名到行的映射，便于改名或微调。
- 注册定制时套上 `FDreamDetailsLayout::Wrap`（引擎的 `RegisterCustomClassLayout`），它在原定制之后补一次 `PlaceTagged`；DreamGUI 自己的类定制和 `Layer` 区都走这条路。

可用的读取与摆放接口：

| 接口 | 头文件 | 作用 |
| --- | --- | --- |
| `DreamPropertyMeta::GetSection` / `GetGroup` / `GetOrder` / `IsAdvanced` / `IsHidden` / `IsLayerToggle` / `GetEditor` / `UsesEditor` / `GetHandle` / `HasPlacement` / `FindLayerTogglePath` | `DetailCustomization/DreamPropertyMeta.h` | 读取标签值；`ParseSection` 把字符串转成 `ESection`，`GetSectionInfo` 给出分类名、显示名、排序与是否默认折叠。 |
| `FDreamDetailsLayout` 的 `Section`、`Group`、`PlaceSection`、`PlaceTagged`、`ShowWhen`、`IsDrawnByHost`、`PropertiesInOrder`、`Wrap`、`RegisterForTaggedClasses` | `DetailCustomization/DreamDetailsLayout.h` | 按标签摆放属性、建分区/分组、合并宿主区、按显示条件保留行。 |

<a id="guard-test"></a>

## 守住它的测试

自动化测试 `DreamGUI.Editor.Details.EveryEditablePropertyHasARowUnlessTaggedHidden` 按编辑器的方式显示插件各模块的每个类：控件在它自己的细节面板里，它的视觉、布局和导航在控件面板里，组件在它自己的面板里，面板插槽放在每种面板下，其余按类默认值；每个结构体也单独显示。任何可编辑属性只要没有行、又没有标 `DreamGUI_Hidden`，或者同一个属性出现两行，测试就失败。

这意味着给 DreamGUI 类或结构体新增属性时只有两条路：写 `DreamGUI_Hidden`（并说明哪一行编辑它），或者让它有一条可见行（回到自己的 `Category` 也算）。加新标签时按 `DreamGUI_` 前缀实现并补上对应的摆放与测试，步骤见[贡献](../contributing/index.md)；运行测试的方式见[运行自动化测试与提交前检查](automation-tests.md)。

<a id="limits"></a>

## 边界与常见坑

- **没有标签不会被丢掉，但也不会被摆到自定义位置。** 未写标签的属性照引擎默认显示在自己的 `Category` 下；`Category` 不是 DreamGUI 分区，不会被合并进 `Layer` 等区，也不会按 `DreamGUI_Order` 排。
- **只有 `DreamGUI_Hidden` 会让属性消失。** 给分类起名不在表里不是问题；反过来，`Hidden` 是全局隐藏，写了就没有默认行，确实要一个别的行负责编辑它。
- **子分类里的 `AdvancedDisplay` 不收起。** 要么用 `DreamGUI_Advanced`，要么把属性放到非子分类的分类里；否则引擎和 DreamGUI 都会把它画成普通行。
- **`DreamGUI_Editor` 在 1.1.0 只实现 `AngleWheel`。** 写 `Curve`、`Gradient`、`BlendMode`、`Color`、`Slider` 目前没有效果，别把它当成“可用的编辑器清单”。
- **`DreamGUI_Handle` 只认已注册的手柄种类，而且只向下看一层结构体成员。** 没注册种类时不会报错，只是视口不画手柄；提供者工厂要检查 `Owner` 的类型，属性不在预期对象上时返回空。
- **`DreamGUI_LayerToggle` 只取第一个。** 一个类/结构体里放多个总开关时，层级面板与图层区只认找到的第一个；总开关必须真的控制整个效果的生效路径，而不只是 UI 上的一个布尔。
- **标签与手工摆放不能混在同一属性上。** 定制已经 `AddProperty` 或 `HideProperty` 的属性，`PlaceTagged` 会跳过；如果同时又写了 `DreamGUI_Section`，那这个标签不会生效，容易造成“看起来有标签却没排到区里”的困惑。
- **meta 的键不能带点。** 统一用 `DreamGUI_` 前缀；别的 Dream 插件用自己的前缀，新标签要配套读取、摆放、文档与测试。
