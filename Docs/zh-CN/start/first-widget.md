---
title: "创建第一个文本控件蓝图"
description: "本页从复制一份 .dui 开始，走完创建 UDreamTextUserWidget 蓝图、指定源文件、编译并显示到屏幕和世界的首次路径。"
---

这一页走完“从一份 `.dui` 到屏幕、再到世界”的首次路径：复制样例、创建以 `UDreamTextUserWidget` 为父类的控件蓝图、把类的层级来源指向文件、编译、显示。读完还能知道样例文件里每一类写法在做什么，以及接下来往事件、绑定与动画走时该看哪一页。

<a id="before-you-start"></a>

## 开始前

需要先完成两件事：

- **已经安装并启用 DreamGUI 1.1.0**，编辑器里能看到 Add 菜单的 DreamGUI Widget。做法见[安装插件与配置项目](install.md)。
- **知道项目的源目录在哪里**，默认是 `<Project>/DreamSource/UI/`。`.dui` 是源码，不能放进 `Content/`；目录规则与旧 `DUI/` 的处理见[管理源目录与旧 DUI 目录](source-directory.md)。

其余不用配置：屏幕根画布、射线检测器和事件系统会按需创建。如果界面里要输入文本，先按[配置键盘字符输入与输入模式](keyboard-input.md)处理非美式键盘和输入模式。

<a id="copy-the-sample"></a>

## 第一步：把样例复制进项目

插件自带一个样例 `Content/Samples/HelloDreamGUI.dui`。把它复制到项目源目录下，例如 `<Project>/DreamSource/UI/HelloDreamGUI.dui`，然后只编辑这一份副本：

- 插件目录里的那份是参考文件，插件更新会覆盖它；
- 文件选在源根内，路径才会被存成相对路径（项目根下的存成 `HelloDreamGUI.dui`，插件根下的存成 `Plugin.X:…`）。落在所有源根外的文件只能存绝对路径，只能在一台机器上使用。

`.dui` 是源码不是资产，不要复制到 `Content/`，也不要把它加进内容浏览器。

<a id="create-the-blueprint"></a>

## 第二步：创建控件蓝图

在内容浏览器的 **Add** 菜单（或在空白处右键）里选择 **DreamGUI Widget**，它位于最上面一组，与 Blueprint Class、Material 排在一起；**DreamGUI** 子菜单里它也是第一个。随后会依次弹出两个选择：

1. **父类**：选 **DreamUI Text User Widget**（`UDreamTextUserWidget`）。只有以这个类为父类的控件蓝图才会从 `.dui` 构建层级；父类是其他类时，设计器上不会出现源文件按钮。
2. **根布局**：任意选，选 **None** 也可以。编译时文件里的树会替换整个层级。

把资产放在 `/Game/UI`，命名为 `WBP_HelloDreamGUI`。样例文件第一行 `class /Game/UI/WBP_HelloDreamGUI` 说的就是这个位置。两边不一致时编译只给警告 DUI6003（不会失败），详见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)。

<a id="set-the-source-file"></a>

## 第三步：把蓝图指向 `.dui`

打开 `WBP_HelloDreamGUI`，设计器工具栏的源文件按钮显示 **No Source File**。打开它的下拉菜单：

- **Set Source File...**：选中刚才复制进项目的 `HelloDreamGUI.dui`。选完后类立即重新编译，按钮上显示文件名，悬停提示是解析后的完整路径。
- **Create Source File...**：仅当类还没有源文件时出现；写一个含根节点与居中标签的起始 `.dui`，让类指向它并编译。
- **Open in Default Editor**、**Show in Explorer**，安装了 VS Code 扩展时还有 **Reveal in VS Code**。

选择文件时，绝对路径会按源根转成可移植的写法（项目源根下的相对路径、插件源根下的 `Plugin.X:…`）。

<a id="compile"></a>

## 第四步：编译并认识层级

从文件构建的层级编译完成后，层级面板里是文件描述的树：`Root`、`Card`、`Backdrop`、`Column`、`Heading`、`Subheading`。设计器编辑的就是同一个类：在画布里改的属性会写回文件，在外部编辑器保存文件又会触发重新编译。编译状态与文件的关系：

- **源文件读不到**：报 DUI6001，消息同时给出作者写的路径、实际解析到的路径和搜索过的源根；层级保留上一版。
- **解析成功但建不出树**：如果没有其他错误，报 DUI6002；层级同样保留上一版。空文件没有根节点属于解析阶段的 DUI2006，不是 DUI6002。
- **`class` 行与蓝图包路径不一致**：只警告 DUI6003；要么移动资产，要么改文件第一行。
- **设计器里的未落盘修改还没写回文件**：编译报 DUI6023 并保留当前层级与编辑，待写回成功后重新编译即可。

全部诊断的编号、原因与处理在[诊断、日志与排错入口](../troubleshooting/diagnostics.md)与 `/docs/diagnostics`。

<a id="show-on-screen"></a>

## 第五步：显示到屏幕上

在关卡蓝图（例如 `BeginPlay`）或角色/控制器蓝图里：

1. 放一个 **Create Dream Widget** 节点，**Class** 选 `WBP_HelloDreamGUI`。
2. 把返回值接到 **Add to Viewport**。这与 UMG 的 Create Widget 类似。

选好类之后，Create Dream Widget 节点会为类上的每个 **Expose on Spawn** 属性开引脚：`.dui` 里的每个 `props` 与 `viewmodels` 条目各一个，另有一个 **Owning Player** 引脚。这些引脚在控件初始化**之前**赋值，所以 `On Initialized` 和绑定的第一次取值都能看到它们。Create Dream Widget 只接受本地控制器，传进非本地控制器会被拒绝。Add to Viewport 的 **ZOrder** 决定它与其他屏幕页的前后；移除用 **Remove from Parent**。

C++ 里只需一个调用（模块依赖 `DreamGUI`）：

```cpp
#include "DreamUIBPLibrary.h"

// HelloClass 是 TSubclassOf<UDreamUserWidget>，例如保存 WBP_HelloDreamGUI 的 UPROPERTY。
UDreamUIBPLibrary::AddWidgetOfClassToViewport(this, HelloClass);
```

它返回加到屏幕上的根控件（`UDreamWidget*`）；第三个参数 `SortOrder` 控制前后顺序；移除调用 `UDreamUIBPLibrary::RemoveFromViewport(this, Root)`。专用服务器不创建 UI 管理器，控件不会上屏；联机时在每个本地玩家所在的一端各自创建，见[多人游戏与本地 UI](../features/multiplayer.md)。

<a id="same-class-in-the-world"></a>

## 把同一个类放进世界

同一个 `WBP_HelloDreamGUI` 也可以变成关卡里的一块表面。直接把控件蓝图从内容浏览器拖进关卡，或从 **Place Actors** 面板放置 **DreamUI World Widget Actor**。两种方式都得到 `ADreamWorldWidgetActor`，它的唯一根组件是 `UDreamWorldWidgetComponent`，可以像其他场景组件一样移动、旋转和挂接。

| 属性 | 作用 |
| --- | --- |
| `WidgetClass` | 要加载的控件类；改它是唯一会重建整棵树的编辑 |
| `Backend` | `DreamUIRenderer`（默认）：DreamGUI 自己的渲染器，平面、不受光、不受后处理影响，绘制顺序精确；`UERenderer`：走引擎管线，受光、雾、遮挡与后处理 |
| `bUseDesignSize` / `DrawSize` | 布局落地尺寸。默认开启 `bUseDesignSize`，沿用蓝图设计尺寸；关闭后使用 `DrawSize`（默认 `1920 × 1080`，世界单位） |
| `Pivot` | Actor 原点落在这块矩形内的位置，默认 `(0.5, 0.5)` |
| `SortOrder` | 多块世界空间画布的先后顺序 |
| `TraceChannel` | 这块画布应答的碰撞通道，默认 `Visibility`；射线检测器只看通道一致的画布 |

这些属性修改后会实时作用到已加载的树上。**交互无需配置**：组件在 `BeginPlay` 时为每个本地玩家索取一个事件系统和一个 `UDreamWorldSpaceRaycaster`，缺哪个补哪个，所以按下 Play 就能点击悬挂在世界里的按钮。`bOccludeByWorld` 默认开启，实心几何体会像挡住 line trace 一样挡住点击；要穿墙点击，在自己的射线检测器上关闭它。C++ 里用 `UDreamUIBPLibrary::ConstructWidget` 构造，再用 `AttachWidgetToSceneComponent` 挂到场景组件上（根需带有 `DreamCanvas`）。`ADreamWorldWidgetActor` 还能被 Level Sequence 持有，组件上的 `WidgetOpacity`、`WidgetOffset`、`bWidgetVisible` 可以打关键帧。世界空间与空间交互的完整说明见[空间 UI、世界空间与屏幕标记](../spatial/world-space.md)。

<a id="read-the-file"></a>

## 逐段读懂这个文件

下面把样例分成几段看。它是合法、可直接编译的 `.dui`：

```dui
class /Game/UI/WBP_HelloDreamGUI

style Title {
    Font     = /DreamGUI/DefaultFont_DistanceField
    FontSize = 28
    Color    = #E6E9F0
    HAlign   = Center
}

style Body {
    Font     = /DreamGUI/DefaultFont_DistanceField
    FontSize = 15
    Color    = #8C93A6
    HAlign   = Center
}

Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)

    + Overlay {}

    Widget Card {
        AnchorData.SizeDelta = (420, 220)
        @slot HorizontalAlignment = Center
        @slot VerticalAlignment   = Center

        + Overlay {}

        Image Backdrop {
            Brush.TintColor = #1B1E26FF
            @slot HorizontalAlignment = Fill
            @slot VerticalAlignment   = Fill
        }

        Widget Column {
            @slot HorizontalAlignment = Fill
            @slot VerticalAlignment   = Fill

            + VerticalBox {
                Spacing = 10
                Padding = (24, 28, 24, 28)
            }

            Text Heading : Title {
                AnchorData.SizeDelta = (0, 34)
                Text = "Hello, DreamGUI"
                WrapTextAt = 372
                @slot HorizontalAlignment = Fill
                @slot SizeRule = Auto
            }

            Text Subheading : Body {
                AnchorData.SizeDelta = (0, 46)
                Text = "This screen is a text file. Edit it, compile, and the class changes with it."
                WrapTextAt = 360
                @slot HorizontalAlignment = Fill
                @slot SizeRule = Auto
            }
        }
    }
}
```

<a id="class-and-style"></a>

### `class` 与 `style`

- `class` 行说明这份文件是哪个控件蓝图的源码，一个文件最多一行。它同时是文件内所有本地化字符串的命名空间，所以文件改名不会改变本地化键。没有 `class` 时用文件名作命名空间。
- `style` 是一组有名字的属性行，通过 `Text Heading : Title` 这样的写法套到节点上。节点自己写的属性行优先于样式行，顺序自由（样式可以声明在使用它的节点之后）。这里两段文字共用字体路径、对齐等，只把字号与颜色分开。

<a id="widget-root-and-components"></a>

### `Widget Root`、组件与子节点

- 节点写作 `Type Id { … }`。`Widget` 是没有任何可视部分的节点，只用来装东西；`Text`、`Image` 是带 visual 的节点。id 就是控件的名字、蓝图里的成员变量名、绑定解析用的键，也是本地化键；它必须是合法的 C++ 标识符，并在文件内不区分大小写地唯一（否则报 DUI3001）。
- `Root` 的 `AnchorData.AnchorMin = (0, 0)`、`AnchorMax = (1, 1)`、`SizeDelta = (0, 0)` 表示四边贴住父级，铺满它被加进去的屏幕。
- `+ Overlay {}` 是挂在节点上的**组件**：布局住在组件里，而不是节点类型里，所以同一节点可以按一种方式排布、按另一种方式绘制。一个节点只有一个布局容器。Overlay 按声明顺序叠放子节点，所以 `Backdrop` 写在文字前面，就画在文字后面。`Column` 上的 `+ VerticalBox` 让标题与副标题竖排，`Spacing` 与 `Padding` 是它的属性。
- 属性名可以写点分路径，伸进结构体属性里，例如 `Brush.TintColor`；颜色是 sRGB 十六进制（3、4、6、8 位都可以）；`(24, 28, 24, 28)` 这样的元组由属性决定它对应哪个结构体。

<a id="anchordata-versus-slot"></a>

### `AnchorData.*` 与 `@slot`

这是整个文件里最值得分清的一对：

- `AnchorData.*` 是**节点自己的矩形**。`Card` 的 `AnchorData.SizeDelta = (420, 220)` 就是它的大小。
- `@slot …` 是**这个节点对父面板提出的要求**。`Card` 上面的 `@slot HorizontalAlignment = Center`、`VerticalAlignment = Center` 让它在父 Overlay 里居中；`Column` 用 `Fill` 填满卡片。

`AnchorData` 与锚点/枢轴的计算方式、各面板 slot 的约束见[布局容器、锚点与枢轴](../authoring/layout.md)。

<a id="why-wrap-text-at"></a>

### `WrapTextAt` 为什么写成 372

`Column` 是竖排布局：它在给子节点分配宽度**之前**先问子节点想要多高。一段没有 `WrapTextAt` 的文本会按自己的宽度折行；放在 `Fill` 插槽里的文本此时还没有宽度，会被量成“一行一个字”。所以这里给标题一个折行宽度 `372`（卡片宽 `420` 减去列两侧各 `24` 的内边距），副标题也用 `360` 明确给出换行宽度。文本的盒模型、换行与溢出规则见[文本排版、字体与富文本](../features/text.md)。

**更短的写法。** 布局容器可以直接当节点类型（`Overlay Card`、`VerticalBox Column`），slot 行可以合进 `@slot { … }` 块，`@fill` 代替 `@slot SizeRule = Fill`。样例用长写法，是为了把“组件”和“插槽”分开看清。语言全貌从[用 .dui 文本编写界面](../authoring/dui.md)开始；设计器与文本的双向编辑见[设计器与文本双向编辑](../authoring/designer.md)。

<a id="save-and-recompile"></a>

## 保存、重编译与批量重建

`.dui` 是这类蓝图层级的唯一来源。外部编辑器保存后，编辑器会自动处理：

- 用 `.dui` 构建的**已加载**类在外部保存后重新编译。编辑器保存文件时会多次写入，所以变化先收集约 `0.75` 秒再执行。
- 编译失败会弹通知，带 **Open the file** 链接；层级保留上一版。
- 一次改动超过 8 个文件（切分支、批量重写）时**不会**自动编译，通知提供 **Rebuild them now**，文件保留不丢。
- 源文件被删除或重命名时，通知会列出因此失去来源的类。
- **Tools ▸ Rebuild DUI** 会先询问，再重新编译项目里所有以文本为层级的控件蓝图（未加载的也加载）。

没有编辑器时（构建脚本、CI）用 `DreamUICompileWidgets` commandlet：

```text
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -Manifest=Tools/widgets.json [-Only=WBP_A,WBP_B]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -All [-Path=/Game/UI]
```

```json
{ "widgets": [
    { "asset": "/Game/UI/WBP_Row",    "parent": "/Script/MyGame.MyRow", "source": "UI/Row.dui" },
    { "asset": "/Game/UI/WBP_Screen", "parent": "/Script/MyGame.MyScreen", "source": "UI/Screen.dui" } ] }
```

命令必须给 `-Manifest` 或 `-All`。清单里的条目会创建缺失的蓝图（父类默认 `UDreamTextUserWidget`）、在父类不同时重设父类、把类指向 `source` 指定的 `.dui`，再编译并保存；任一操作失败则退出码非零。诊断格式是 `File.dui(line,col): error DUI3001: …`，首位数字表示拒绝阶段（1 词法、2 解析、3 语义、4 值、5 建树、6 编译进蓝图、7 写回；8 是布局工具）。详见[诊断、日志与排错入口](../troubleshooting/diagnostics.md)。

<a id="next-steps"></a>

## 继续往前走

- **改属性或搭建控件。** 在设计器里改会写回 `.dui`；有些编辑在文件里没有可写的行（例如 `if` 决定的可见性），设计器会在动手前拒绝并给出 DUI7004。见[设计器与文本双向编辑](../authoring/designer.md)。
- **接交互。** 事件路由写成 `OnClicked -> Handler`，`Handler` 是控件类上的函数；属性绑定写成 `Text <- GetTitle()` 或 `<->` 双向镜像。处理函数缺失或签名不符分别报 DUI6004、DUI6005。见[事件路由、绑定与 ViewModel](../authoring/bindings.md)。
- **做动画。** `.dui` 里的 `timeline` 块编译成 `UDreamWidgetAnimation`，由 `PlayAnimation` 播放；给控件加视觉状态、Tween 或 Motion 的入口见[动画：Tween、Timeline、Motion、视觉状态](../features/animation.md)。
- **看它画了什么。** `DreamUI.Capture` 把视口与每块渲染目标画布写成 PNG；`DreamUI.Stats` 打印各阶段耗时；`DreamGUI.Memory` 打印字体、图集与画布占用的内存；绘制异常时可用 `r.DreamUI.VerifyPartialPrepare 1` 复现。见[使用编辑器调试工具](../tools/editor-debugging.md)。

<a id="verification-and-troubleshooting"></a>

## 验证与常见问题

按顺序核对第一次上屏的结果：

1. 内容浏览器 Add 菜单里有 **DreamGUI Widget**；蓝图父类是 `UDreamTextUserWidget`。
2. 设计器源文件按钮显示 `HelloDreamGUI.dui` 而不是 **No Source File**；层级里出现 `Root`/`Card`/`Column` 等节点。
3. 编译结果里没有 error；`class` 行与资产路径不一致会有 DUI6003 警告。
4. PIE 里屏幕中央出现卡片，标题与副标题没有竖着挤成一字一行；按 Add to Viewport 的 ZOrder 可调整前后。
5. 拖进关卡或用 World Widget Actor 后，卡片能显示在世界里；给其中接受指针的节点（按钮，或显式开启 `bRaycastTarget` 的控件）接好交互后，按下 Play 即可点击，无需额外配置射线器（1.1.0 起新建文本默认 `bRaycastTarget = false`，要让文本自己处理按下需在 `.dui` 里显式打开，见[输入、焦点导航、拖放与弹层](../features/input.md)）。

| 现象 | 常见原因与处理 |
| --- | --- |
| 设计器上没有源文件按钮 | 蓝图父类不是 `UDreamTextUserWidget`（或其子类）；只有这种父类才从 `.dui` 构建层级 |
| 选完文件层级没变或编译报错 | 看通知与诊断：DUI6001 文件路径不对、DUI2006 文件缺根节点、DUI6002 建树失败、DUI6023 写回未落盘；先解决再重新编译 |
| 有 `class` 行警告，但界面正常 | 只是 DUI6003 警告；把资产移到 `class` 写的路径，或改文件第一行 |
| PIE 里加了视口却看不到 | 确认 `Class` 选了 `WBP_HelloDreamGUI`、World Context 有效；若是专用服务器则不会创建 UI；联机时注意只在本地玩家一端创建 |
| 标题一行一个字 | 竖排容器里的 `Fill` 文本没有设置 `WrapTextAt`；给它一个折行宽度 |
| `Create Dream Widget` 没有 Expose on Spawn 引脚 | 选好类之后引脚才会出现；`.dui` 的 `props` 与 `viewmodels` 条目各一个，另有 `Owning Player` |
| 世界里的按钮点不到 | 检查 `TraceChannel` 是否为射线检测器读取的通道、`bOccludeByWorld` 是否被实心几何挡住；先用默认值排除配置问题 |
