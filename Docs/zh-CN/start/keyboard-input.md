---
title: "配置键盘字符输入与输入模式"
description: "本页说明如何让 DreamGUI 文本框在非美式键盘上打对字，并让界面在 UI-only 输入模式下仍然收到输入，包括 GameViewportClient、InputChar 转发与 Slate 输入源的配置。"
---

DreamGUI 的文本框不是 Slate 控件，它永远不在键盘焦点路径上。这个结构特点带来两个独立的配置问题：一是平台字符怎么送到正在编辑的文本框，二是游戏切到 UI-only 输入模式后 DreamGUI 怎么还能听到输入。两件事各有开关，可以分别处理，也可以一起解决。输入系统的其余部分（指针、焦点、拖放、弹层）见[输入、焦点导航、拖放与弹层](../features/input.md)。

<a id="why-it-happens"></a>

## 为什么默认会打错字

引擎在游戏里交出平台**字符**的唯一位置是虚函数 `UGameViewportClient::InputChar`，它没有可以订阅的委托。没有人接管这个函数时，`UUITextInput` 退回自己的 `FKey` → `TCHAR` 对照表，而这张表只在 **US QWERTY** 布局下正确：

- AZERTY、QWERTZ、Dvorak 会打出错误的字符；
- 西里尔等非拉丁布局打不出来；
- 死键（dead keys，如先按 `^` 再按字母）和 AltGr 组合不正确；
- IME 用户不受这张表影响——组字文本走 TSF，不经过它。

没有接上字符来源时，文本框第一次被编辑会在日志里记一条警告。看到这条警告就说明字符正在走回退表。

另一个问题是输入模式。引擎的 `SetInputMode(FInputModeUIOnly())` 会让游戏视口忽略输入，玩家控制器根本收不到；而 DreamGUI 默认是通过预设事件系统 Actor 在控制器上的绑定来听输入的，于是 UI-only 模式下它什么也听不到。DreamGUI 自己还提供一套 `UDreamUIInputModeLibrary` 的输入模式切换，它在 UI-only 下同样需要视口客户端或 Slate 输入源才能收到输入。下面分别处理。

<a id="use-dream-game-viewport-client"></a>

## 方案一：把游戏视口客户端交给插件

这是最简单、覆盖最完整的做法，适合新建项目或没有自定义视口客户端的项目。在项目的 `Config/DefaultEngine.ini` 里写：

```ini
[/Script/Engine.Engine]
GameViewportClientClassName=/Script/DreamGUIInput.DreamGameViewportClient
```

重启编辑器后，`UDreamGameViewportClient` 会成为游戏视口客户端，它做三件事：

1. 接管 `InputChar`，把平台字符交给 `DreamUITextInputRouter`，正在编辑的文本框和非 QWERTY 布局都能收到正确字符。
2. 在 DreamGUI 自己的 UI-only 输入模式（`UDreamUIInputModeLibrary::SetInputModeUIOnly`）下，把引擎原本会忽略的输入照常转给 DreamGUI。
3. 当 DreamGUI 持有焦点时，不让 Slate 自己的导航（Tab、方向键）把键盘焦点从视口带进 UMG。

使用这一方案时不需要改 C++，也不需要自己写 `InputChar`。前提是项目里没有别的代码同时覆盖 `GameViewportClientClassName`；项目已经有自定义视口客户端时，用方案二把字符转发进来。

<a id="keep-your-own-viewport-client"></a>

## 方案二：保留自己的视口客户端

项目已有自己的 `UGameViewportClient` 派生类时，有两种做法：

<a id="derive-from-dream-viewport-client"></a>

### 从 UDreamGameViewportClient 派生

把父类从 `UGameViewportClient` 换成 `UDreamGameViewportClient`，其余不变。你保留了自定义逻辑，同时获得完整的字符路由与焦点保护。

<a id="forward-in-inputchar"></a>

### 在自己的 InputChar 里转发

保留原来的基类，在 `InputChar` 重写里把字符交给 DreamGUI，**在控制台之后、基类之前**。头文件是 `Interaction/DreamUITextInputTarget.h`，模块依赖 `DreamGUIInput`：

```cpp
#include "Interaction/DreamUITextInputTarget.h"

bool UMyGameViewportClient::InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character)
{
    FString CharacterString;
    CharacterString += Character;
    // 打开的控制台会吃掉所有字符，先让它处理。
    if (ViewportConsole && ViewportConsole->InputChar(FInputDeviceId::CreateFromInternalId(ControllerId), CharacterString))
    {
        return true;
    }
    // 在基类之前：在 PIE 视口里基类对每个字符都返回 true，放在它后面文本框永远收不到。
    if (!IgnoreInput() && DreamUITextInputRouter::RouteViewportCharacter(this, ControllerId, Character))
    {
        return true;
    }
    return Super::InputChar(InViewport, ControllerId, Character);
}
```

顺序不能反：

- **控制台最先。** 控制台打开时它应拿走所有字符，否则你在控制台里打的字会被文本框接走。
- **字符路由在基类之前。** PIE 视口里的基类会对每个字符都返回 `true`，防止游戏输入漏进编辑器窗口；先调基类再判断它的返回值，文本框在 PIE 里就永远拿不到真字符，只能退回 `FKey` 表；而打包后的游戏里基类返回 `false`，又能拿到字符——于是出现“打包正常、PIE 打错”的现象。
- `!IgnoreInput()` 判断沿用引擎忽略输入的语义；输入被禁用时不要抢字符。

`DreamUITextInputRouter::RouteViewportCharacter(this, ControllerId, Character)` 的全部契约是：把字符交给 `ControllerId` 对应玩家**正在编辑的文本框**；没有文本框在编辑时，把它当作按键字符交给该玩家当前聚焦的目标；返回“两者之一是否收下了”。从第一个这样到达的字符起，该世界里 `FKey` 对照表不再合成可打印字符，避免两条路重复输入。

如果自定义视口客户端既不继承 `UDreamGameViewportClient`，也没有在 `InputChar` 里转发，那么字符只能靠回退表；同时 DreamGUI 自己的 UI-only 输入模式需要靠 Slate 输入源补上（见下一节）。焦点保护方面，世界的输入子系统会通过基类的 `OnNavigationOverride` 兜住一部分，但不涉及字符。

<a id="slate-input-source"></a>

## 让界面在任何输入模式下都能收到输入：Slate 输入源

引擎自己的 UI-only 模式（`SetInputMode(FInputModeUIOnly())`）下，视口忽略输入、控制器收不到；如果项目要在这种模式下继续操作 DreamGUI 界面，打开 Slate 输入源：

**Project Settings ▸ Plugins ▸ Dream GUI ▸ Input ▸ Use Slate Input Source**（`bUseSlateInputSource`，默认关闭）。

打开后，DreamGUI 不再通过预设事件系统 Actor 在控制器上的绑定听输入，而是由世界输入子系统创建一个 `FDreamUISlateInputSource`——一个 `IInputProcessor`，排在游戏视口之前：

- 直接接收 Slate 的鼠标、触摸、按键和摇杆，**在任何输入模式下都有效**；
- 只响应本世界的视口，不会抢别的世界的输入；
- 不接管落在 UMG 覆盖层上的指针，也不接管 UMG 持有键盘焦点时的按键；
- 预设 Actor 会自动让位，所以不会同一份输入到达两次。

相关设置：

| 设置 | 默认值 | 作用 |
| --- | --- | --- |
| `bUseSlateInputSource` | `false` | 打开 Slate 输入源；当前默认关闭，之后的版本会成为默认 |
| `SlateInputConsumePolicy` | `Never` | UI 是否从游戏那里留下输入 |
| `SlateInputStickScrollSpeed` | `1500.0` | 右摇杆推满时滚动聚焦内容的速度（画布单位/秒） |

`SlateInputConsumePolicy` 的三档：

| 取值 | UI 从游戏那里留下的 |
| --- | --- |
| `Never`（默认） | 什么都不留，游戏照常听到一切 |
| `WhenOverUI` | 落在 DreamGUI UI 上的按下、抬起和滚轮，以及 UI 收下的任何按键 |
| `WhenHandled` | 只有落在“会处理按下”的控件上的按下，以及 UI 收下的按键 |

**正在编辑的文本框里敲的键，无论哪种策略都一定留下**，不会同时被游戏收到。消耗策略只决定 UI 处理过的输入是否还要传给游戏；纯展示界面保持默认 `Never` 即可。

打开 Slate 输入源也解决了 DreamGUI 自己 UI-only 输入模式下的输入问题，因此如果同时配置了方案一和 Slate 输入源，两者不冲突：字符走 `UDreamGameViewportClient`，输入采集走 Slate，预设 Actor 退场。

<a id="ui-only-input-modes"></a>

## UI-only 输入模式的两种入口

| 入口 | 行为 | DreamGUI 要收到输入需要什么 |
| --- | --- | --- |
| 引擎的 `SetInputMode(FInputModeUIOnly())` | 游戏视口忽略输入，控制器收不到输入 | `bUseSlateInputSource = true` |
| `UDreamUIInputModeLibrary::SetInputModeUIOnly(WorldContextObject, InWidgetToFocus, UserIndex, MouseLockMode, bFlushInput)` | DreamGUI 自己的 UI-only 模式，按 `UserIndex` 操作指定玩家 | 项目使用 `UDreamGameViewportClient`（或派生类），或者打开 Slate 输入源；否则收不到输入并只警告一次 |

`UDreamUIInputModeLibrary` 按 `UserIndex` 提供 `SetInputModeUIOnly`、`SetInputModeGameAndUI`、`SetInputModeGameOnly`，以及 `SetShowMouseCursor`、`SetMouseLockMode`、`GetPlayerControllerForUser`。在 DreamGUI 自己的 UI-only 模式下，如果启用了 `bHideCursorOnGamepad`（默认 `true`），玩家用手柄时光标隐藏，切回鼠标或键盘时重新出现；其他输入模式下 DreamGUI 不碰光标。完整的输入模式与多玩家输入说明见[输入、焦点导航、拖放与弹层](../features/input.md)。

<a id="decision-table"></a>

## 该选哪个：对照表

| 你的情况 | 建议 |
| --- | --- |
| 只有美式键盘、且不做文本输入；也不需要 UI-only 模式 | 什么都不配；一旦有人编辑文本框，日志会出现回退警告 |
| 需要非美式键盘、死键、AltGr 或西里尔字母的文本输入 | 配 `UDreamGameViewportClient`（方案一），或在自己的 `InputChar` 里转发（方案二） |
| 项目已有自定义视口客户端 | 派生出 `UDreamGameViewportClient`，或在 `InputChar` 里先转发；不要直接覆盖 ini |
| 需要引擎 `SetInputMode(FInputModeUIOnly())` 下继续操作 DreamGUI | 打开 `bUseSlateInputSource` |
| 需要使用 `UDreamUIInputModeLibrary::SetInputModeUIOnly` | 方案一 +（可选）Slate 输入源；或只开 Slate 输入源 |
| 想要 UI 从游戏那里留下已处理的输入 | 打开 Slate 输入源并按需选 `WhenOverUI` / `WhenHandled` |

<a id="verify-and-failures"></a>

## 验证与失败面

验证键盘字符：启动 PIE 或独立游戏，把系统键盘布局切到目标布局（例如 AZERTY 或带死键的布局），在 DreamGUI 文本框里输入重音字符与组合字符；同时在 Output Log 里确认没有“退回 US QWERTY 对照表”的警告。打包后的 Development 版本再测一次，可以排除“PIE 打错、打包正常”的类错误。

验证输入模式：在 UI-only 模式下点击界面按钮并输入文本，确认控件有反应；如果日志里出现 DreamGUI 听不到 UI-only 输入的警告，说明既没有用 `UDreamGameViewportClient`（或派生类），也没有打开 Slate 输入源。

| 现象 | 常见原因与处理 |
| --- | --- |
| 非美式键盘打错字，日志有回退警告 | `GameViewportClientClassName` 没写进 `[/Script/Engine.Engine]`；或项目别处覆盖成了另一个类；改走方案二 |
| PIE 里打错、打包后正常 | 在自己 `InputChar` 里把转发放在了 `Super::InputChar` 之后；移到基类之前 |
| 控制台打字被文本框吃掉 | 转发放在控制台检查之前；把控制台判断放最前 |
| 引擎 UI-only 模式下界面完全没反应 | 没有打开 `bUseSlateInputSource`；预设 Actor 的控制器绑定在该模式下收不到输入 |
| DreamGUI 自己的 UI-only 模式下无反应 | 既没用 `UDreamGameViewportClient` 也没打开 Slate 输入源；日志只警告一次，别等它每帧报 |
| 打开 Slate 输入源后输入触发两次 | 项目自己另外绑定了同名动作，或在别处又启用了预设 Actor 的旧绑定；Slate 输入源开启时预设 Actor 已经让位 |
| 想点 UMG 覆盖层，Slate 输入源不接 | 这是设计行为：Slate 输入源不接管 UMG 覆盖层上的指针，也不抢 UMG 持有焦点时的按键；UMG 互操作见[在 DreamGUI 中嵌入 UMG](../features/umg-interop.md) |
| UMG 覆盖层下的 DreamGUI 元素仍收到点击 | 检查是否是 UMG 自己的输入层级处理了点击，或项目里同时有自定义视口客户端；DreamGUI 的射线检测只处理通道匹配的画布 |

<a id="next"></a>

## 与首次路径的衔接

- 安装与项目配置见[安装插件与配置项目](install.md)；设置页的完整字段见[配置 Project Settings 与默认资源](settings.md)。
- 要创建带文本框的界面并从 `.dui` 显示出来，见[创建第一个文本控件蓝图](first-widget.md)。
- 焦点、Tab 导航、确认/返回键、动作路由与模态等，统一归[输入、焦点导航、拖放与弹层](../features/input.md)。
