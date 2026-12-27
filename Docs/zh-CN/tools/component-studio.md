---
title: "Component Studio"
description: "在两个隔离的世界中预览控件蓝图，试用示例数据和状态，逐步推进时间轴并比较渲染出的 PNG。"
---

<a id="open-a-component"></a>

## 打开组件

在关卡编辑器中选择 **Window → DreamGUI Component Studio**。按 **Demo** 可得到一个自包含的中继卡片。在 B 列中，选择 **Error**、**Light** 和 **Gamepad**。卡片现在显示连接丢失和手柄提示。A 列仍显示最初的键盘版本。**Copy across** 会用此列的设置替换另一列的设置，适合比较单项更改的效果。

| 来源 | 发生的情况 |
| --- | --- |
| 控件蓝图选择器 | 加载现有的 DreamGUI 控件蓝图。预览使用设计器的实例化路径，包括其隐藏控件集合。 |
| 带 `class` 行的 **Compile .dui...** | 在内存中运行常规的[源编译器](dreammcp.md)，包括依赖项。它可能创建或修改指定的控件蓝图。请先检查类路径。Studio 不会保存这些包。 |
| 不带 `class` 行的 **Compile .dui...** | 在 `/Temp` 下创建一个临时蓝图，使用默认文本控件作为父级。请先编译所有引用的组件。仅含样式的库没有可显示的界面。 |
| **Reload** | 重新读取并重新编译所选文件，或重新实例化所选蓝图。 |

每一侧都有自己的预览世界、画布、屏幕实例和渲染目标。选择示例、状态或设备会作用于该实例。重新编译蓝图会先释放受影响的树，再重新实例化，并在编译后重新构建它们。[演示源](../../../DreamSource/UI/Examples/ComponentStudio.dui) 是一个无类草稿，无需创建项目资产即可使用。

<a id="what-each-control-changes"></a>

## 各控件的作用

- **宽度、高度和 DPI** 设置物理像素和每个画布单位的像素数。1080 × 1920 的目标在 2.0 下使用 540 × 960 的布局。面板会缩放生成的画面以适应显示。PNG 文件保留目标分辨率。每个维度接受 64 到 4096 像素，缩放系数接受 0.25 到 4。
- **Language** 接受诸如 `ja` 或 `fr-CA` 的区域性设置。它设置用于文本整形、回退和换行的语言。对于带键的文本，Studio 会检查项目为该区域性及其回退已编译的游戏本地化资源，包括源哈希。未匹配的文本保留原始字符串。对于仍在审核中的翻译，请使用文本覆盖。编辑器的区域性保持不变。
- **Original、Dark 和 Light** 选择背景，并在存在时选择匹配的 `Theme` 状态。Dark 和 Light 会向使用项目样式表的控件请求对应的命名变体。输入另一个[样式变体](../controls/styles.md) 可覆盖该名称。内联样式保留其创作时的颜色。
- **Keyboard、Gamepad 和 Touch** 向该世界中的输入用户 0 报告设备，并在声明时选择对应的 `Input` 状态。演示通过显示匹配的控件来更改实际的提示文本。这些按钮仅模拟设备选择。它们不会驱动游戏玩法或发送物理输入。
- **状态按钮**来自控件声明的组。每个按钮会启动编写好的过渡。由绑定驱动的组在其来源变化时可以再次切换。请使用数据控件测试该路径。

<a id="try-different-data"></a>

## 尝试不同的数据

**Authored** 保留初始值。**Sample**、**Empty**、**Loading** 和 **Error** 会在 `Data` 组中选择同名状态（如果存在）。对于每个声明的具体 `UDreamViewModel` 槽，它们还会创建一个全新的瞬态实例，将其标记为设计时并调用 `SetViewModel`。这会在预览中替换该槽，而不会编辑共享对象。抽象类型和无关的 UObject 类型会被跳过。该列会报告已安装的示例视图模型数量。

Sample 会用示例文本、整数的 42 和浮点值的 0.75 填充可写的蓝图字段。Empty 会清空文本、数字和数组。Loading 和 Error 提供状态文本并清空数组。State 和 Status 名称会取所选情况。包含 Loading、Error、Empty、Ready 或 HasData 的布尔名称会跟随匹配的情况。这些通用值只是起点。对于特定于游戏的值，请在示例字段中提交一个扁平 JSON 对象，例如

```json
{"Player.Name":"Jin","Player.Gold":17,"Player.bIsDead":false,"Text.Title":"Relay station"}
```

每个键指定一个声明的槽和一个可写的、蓝图可见的成员，或 `Text.` 后跟文本控件的显示名称。文本覆盖作用于第一个匹配的视觉元素。支持的示例字段为 text、string、name、boolean、int32、float 和 double。缺少字段或值不兼容会显示错误。实时绑定可在其下次求值时把文本覆盖写回。请覆盖其源字段以保持稳定。

<a id="inspect-motion-and-compare-pictures"></a>

## 检查运动并比较图片

在任一列中选择一个时间轴。**Play**、**0.25x**、**Pause** 和 **Step 1/60 s** 共享一个播放速率。每列有自己的经过时间。更改配置仅重建该列。**Rewind** 会重建两列，并在应用所选状态的情况下暂停于时间零点。要检查过渡，请暂停、选择另一状态然后单步。要比较动画帧，请在每次运行时倒回并单步相同的帧数。

1. 等待材质和字体编译完成。**Capture PNG** 写入一张带时间戳的图片。截图控件会暂停两个预览。
2. **Set baseline** 会为此配置写入或替换 `baseline.png`。
3. **Compare** 会写入 `actual.png`，并在存在尺寸匹配的可读基线时写入 `diff.png`。如果某个像素的四个 8 位通道中任一通道的差值超过 2，该像素会变红。结果会报告发生变化的像素数量和最大通道误差。任何发生变化的像素都会导致比较失败。
4. **Show files** 打开 `Saved/DreamGUI/ComponentStudio/` 下的配置文件夹。键包含源、分辨率、DPI、数据情况、JSON 文本、主题、变体、设备、语言、所选状态和时间轴。它不包含播放时间，因此同一基线可以揭示时序上的变化。

Null RHI 会话支持布局、示例、状态控件和面板测试。读取渲染目标和播放世界驱动的影片场景需要渲染 RHI。在 Quick 和 Rhi 下使用[自动化套件](tests.md) 运行 `DreamGUI.ComponentStudio.` 以覆盖两种路径。

Rhi 测试 `DreamGUI.ComponentStudio.DrawsTheComponentAndItsDisabledState` 还会将完整 Slate 页面的 1560 × 1040 图片写入 `Saved/DreamGUITests/Captures/ComponentStudio.png`。它会分别检查卡片的可见像素和隐藏像素，并在两个预览窗格中查找演示的蓝色操作。
