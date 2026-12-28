---
title: "Keyboard character input and input modes"
description: "This page explains how to make DreamGUI text boxes type correctly on non-US keyboards and how to keep the interface receiving input in UI-only input modes, including GameViewportClient, InputChar forwarding and Slate input source setup."
---

DreamGUI's text boxes are not Slate widgets and are never on the keyboard focus path. This structural trait brings two separate setup problems: first, how platform characters reach the text box being edited; second, how DreamGUI can still hear input after the game switches to a UI-only input mode. The two have separate switches and can be handled one at a time or together. For the rest of the input system (pointers, focus, drag and drop, popups) see [Input, focus navigation, drag and drop and popups](../features/input.md).

<a id="why-it-happens"></a>

## Why typing comes out wrong by default

The only place the engine hands out platform **characters** in a game is the virtual function `UGameViewportClient::InputChar`, which has no delegate to subscribe to. When nothing takes over that function, `UUITextInput` falls back to its own `FKey` → `TCHAR` table, and that table is only correct for a **US QWERTY** layout:

- AZERTY, QWERTZ and Dvorak produce wrong characters;
- non-Latin layouts such as Cyrillic cannot be typed;
- dead keys (for example pressing `^` then a letter) and AltGr combinations are handled incorrectly;
- IME users are not affected by this table — composed text goes through TSF and does not pass through it.

When no character source is connected, the first time a text box is edited it logs a warning. Seeing that warning means characters are going through the fallback table.

The other problem is input mode. The engine's `SetInputMode(FInputModeUIOnly())` makes the game viewport ignore input, so the player controller never receives it; DreamGUI by default listens through the preset event system Actor's bindings on the controller, so in UI-only mode it hears nothing. DreamGUI also provides its own input mode switching in `UDreamUIInputModeLibrary`, which likewise needs the viewport client or the Slate input source to receive input in UI-only mode. These are handled separately below.

<a id="use-dream-game-viewport-client"></a>

## Option 1: Hand the game viewport client to the plugin

This is the simplest option with the most complete coverage, suitable for new projects or projects without a custom viewport client. In the project's `Config/DefaultEngine.ini`, write:

```ini
[/Script/Engine.Engine]
GameViewportClientClassName=/Script/DreamGUIInput.DreamGameViewportClient
```

After restarting the editor, `UDreamGameViewportClient` becomes the game viewport client and does three things:

1. Takes over `InputChar` and passes platform characters to `DreamUITextInputRouter`, so both the text box being edited and non-QWERTY layouts receive the correct characters.
2. In DreamGUI's own UI-only input mode (`UDreamUIInputModeLibrary::SetInputModeUIOnly`), passes input that the engine would otherwise ignore on to DreamGUI as usual.
3. When DreamGUI holds focus, keeps Slate's own navigation (Tab, arrow keys) from moving keyboard focus from the viewport into UMG.

Using this option needs no C++ changes and no custom `InputChar`. It requires that no other code in the project also overrides `GameViewportClientClassName`; if the project already has a custom viewport client, use option 2 to forward characters in.

<a id="keep-your-own-viewport-client"></a>

## Option 2: Keep your own viewport client

If the project already has its own `UGameViewportClient` subclass, there are two approaches:

<a id="derive-from-dream-viewport-client"></a>

### Derive from UDreamGameViewportClient

Change the parent class from `UGameViewportClient` to `UDreamGameViewportClient`, leaving everything else alone. You keep your custom logic and gain full character routing and focus protection.

<a id="forward-in-inputchar"></a>

### Forward in your own InputChar

Keep the original base class and forward characters to DreamGUI in your `InputChar` override, **after the console and before the base class**. The header is `Interaction/DreamUITextInputTarget.h`, and the module dependency is `DreamGUIInput`:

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

The order cannot be reversed:

- **The console comes first.** When the console is open it should take all characters, otherwise characters you type in the console are taken by the text box.
- **Character routing comes before the base class.** The base class in a PIE viewport returns `true` for every character to keep game input from leaking into the editor window; if you call the base class first and check its return value, the text box never gets real characters in PIE and falls back to the `FKey` table, while a packaged game returns `false` from the base class and does get characters — hence "works in a packaged build, wrong in PIE".
- `!IgnoreInput()` follows the engine's ignore-input semantics; do not steal characters when input is disabled.

The full contract of `DreamUITextInputRouter::RouteViewportCharacter(this, ControllerId, Character)` is: deliver the character to the text box **being edited** by the player corresponding to `ControllerId`; when no text box is being edited, deliver it as a key character to that player's currently focused target; return whether either of them accepted it. From the first character that arrives this way, the `FKey` table in that world no longer synthesizes printable characters, avoiding duplicate input from both paths.

If the custom viewport client neither derives from `UDreamGameViewportClient` nor forwards in `InputChar`, characters can only rely on the fallback table; at the same time DreamGUI's own UI-only input mode needs to be covered by the Slate input source (see the next section). For focus protection, the world's input subsystem covers part of it through the base class's `OnNavigationOverride`, but that does not involve characters.

<a id="slate-input-source"></a>

## Make the interface receive input in any input mode: Slate input source

Under the engine's own UI-only mode (`SetInputMode(FInputModeUIOnly())`), the viewport ignores input and the controller receives none; if the project needs to keep operating the DreamGUI interface in that mode, turn on the Slate input source:

**Project Settings ▸ Plugins ▸ Dream GUI ▸ Input ▸ Use Slate Input Source** (`bUseSlateInputSource`, off by default).

Once on, DreamGUI no longer listens through the preset event system Actor's controller bindings; instead the world input subsystem creates an `FDreamUISlateInputSource` — an `IInputProcessor` placed before the game viewport:

- receives Slate mouse, touch, key and stick input directly, **working in any input mode**;
- responds only to this world's viewport, and does not steal input from other worlds;
- does not take over pointers landing on UMG overlays, nor keys while UMG holds keyboard focus;
- the preset Actor steps aside automatically, so the same input does not arrive twice.

Related settings:

| Setting | Default | Purpose |
| --- | --- | --- |
| `bUseSlateInputSource` | `false` | Turn on the Slate input source; off by default for now, and will become the default in a later version |
| `SlateInputConsumePolicy` | `Never` | Whether the UI keeps input from the game |
| `SlateInputStickScrollSpeed` | `1500.0` | Speed at which focused content scrolls with the right stick fully pushed (canvas units/second) |

The three levels of `SlateInputConsumePolicy`:

| Value | What the UI keeps from the game |
| --- | --- |
| `Never` (default) | Nothing; the game hears everything as usual |
| `WhenOverUI` | Presses, releases and wheel events landing on DreamGUI UI, and any keys the UI accepts |
| `WhenHandled` | Only presses landing on a widget that "handles presses", and keys the UI accepts |

**Keys typed in a text box being edited are always kept, whatever the policy**; the game never receives them too. The consume policy only decides whether input the UI processed is also passed to the game; a display-only interface can keep the default `Never`.

Turning on the Slate input source also solves input in DreamGUI's own UI-only input mode, so if option 1 and the Slate input source are configured together they do not conflict: characters go through `UDreamGameViewportClient`, input capture goes through Slate, and the preset Actor steps aside.

<a id="ui-only-input-modes"></a>

## Two entry points for UI-only input modes

| Entry point | Behavior | What DreamGUI needs to receive input |
| --- | --- | --- |
| Engine's `SetInputMode(FInputModeUIOnly())` | The game viewport ignores input; the controller receives none | `bUseSlateInputSource = true` |
| `UDreamUIInputModeLibrary::SetInputModeUIOnly(WorldContextObject, InWidgetToFocus, UserIndex, MouseLockMode, bFlushInput)` | DreamGUI's own UI-only mode, operating on the specified player by `UserIndex` | The project uses `UDreamGameViewportClient` (or a subclass), or the Slate input source is on; otherwise it receives no input and warns once |

`UDreamUIInputModeLibrary` provides `SetInputModeUIOnly`, `SetInputModeGameAndUI`, `SetInputModeGameOnly` by `UserIndex`, along with `SetShowMouseCursor`, `SetMouseLockMode` and `GetPlayerControllerForUser`. In DreamGUI's own UI-only mode, if `bHideCursorOnGamepad` is enabled (default `true`), the cursor is hidden while the player uses a gamepad and reappears on switching back to mouse or keyboard; in other input modes DreamGUI does not touch the cursor. For the complete explanation of input modes and multiplayer input see [Input, focus navigation, drag and drop and popups](../features/input.md).

<a id="decision-table"></a>

## Which to choose: comparison table

| Your situation | Recommendation |
| --- | --- |
| US keyboard only, no text input, and no UI-only mode needed | Configure nothing; once anyone edits a text box, the log shows a fallback warning |
| Need text input for non-US keyboards, dead keys, AltGr or Cyrillic | Configure `UDreamGameViewportClient` (option 1), or forward in your own `InputChar` (option 2) |
| The project already has a custom viewport client | Derive from `UDreamGameViewportClient`, or forward first in `InputChar`; do not override the ini directly |
| Need to keep operating DreamGUI under the engine's `SetInputMode(FInputModeUIOnly())` | Turn on `bUseSlateInputSource` |
| Need to use `UDreamUIInputModeLibrary::SetInputModeUIOnly` | Option 1 + (optionally) the Slate input source; or the Slate input source alone |
| Want the UI to keep processed input from the game | Turn on the Slate input source and choose `WhenOverUI` / `WhenHandled` as needed |

<a id="verify-and-failures"></a>

## Verification and failure surface

To verify keyboard characters: start PIE or a standalone game, switch the system keyboard layout to the target layout (for example AZERTY or a layout with dead keys), and type accented and composed characters into a DreamGUI text box; at the same time confirm the Output Log has no warning about "falling back to the US QWERTY table". Test once more in a packaged Development build to rule out "wrong in PIE, normal when packaged" errors.

To verify input modes: in UI-only mode click interface buttons and type text, and confirm widgets respond; if the log shows a warning that DreamGUI cannot hear UI-only input, it means neither `UDreamGameViewportClient` (or a subclass) is used nor the Slate input source is on.

| Symptom | Common cause and fix |
| --- | --- |
| Wrong characters on a non-US keyboard with a fallback warning in the log | `GameViewportClientClassName` was not written into `[/Script/Engine.Engine]`, or the project overrides it to another class elsewhere; switch to option 2 |
| Wrong in PIE, fine in a packaged build | Forwarding in your own `InputChar` is placed after `Super::InputChar`; move it before the base class |
| Typing in the console is eaten by a text box | Forwarding is placed before the console check; put the console check first |
| No response at all in engine UI-only mode | `bUseSlateInputSource` is not on; the preset Actor's controller bindings receive no input in that mode |
| No response in DreamGUI's own UI-only mode | Neither `UDreamGameViewportClient` nor the Slate input source is used; the log warns only once, so do not wait for it to report every frame |
| Input fires twice after turning on the Slate input source | The project itself also binds an action of the same name, or the preset Actor's old bindings are enabled elsewhere; the preset Actor already steps aside when the Slate input source is on |
| Trying to click a UMG overlay and the Slate input source does not take it | This is by design: the Slate input source does not take over pointers on UMG overlays, nor keys while UMG holds focus; for UMG interop see [Embedding UMG in DreamGUI](../features/umg-interop.md) |
| DreamGUI elements under a UMG overlay still receive clicks | Check whether UMG's own input hierarchy handled the click, or the project has both a custom viewport client; DreamGUI's raycasting only handles canvases with matching channels |

<a id="next"></a>

## Connection to the first-time path

- For installation and project setup see [Installing the plugin and configuring your project](install.md); for all fields on the settings pages see [Project Settings and default assets](settings.md).
- To create an interface with a text box and show it from `.dui`, see [Creating your first text widget Blueprint](first-widget.md).
- Focus, Tab navigation, Confirm/Back keys, action routing and modality are all covered in [Input, focus navigation, drag and drop and popups](../features/input.md).
