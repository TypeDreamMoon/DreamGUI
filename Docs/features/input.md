---
title: "Input, focus navigation, drag and drop and popups"
description: "DreamGUI's per-player input model: the event system, raycasters and input modules, focus and Tab/gamepad navigation, modals and popups, tooltips, drag and drop, action routing and input mode entry points."
---

DreamGUI's input lives in the `DreamGUIInput` module above the core and is isolated **per local player**: each local player has its own pointers, focus, text target and popup stack, so the second player in a split screen does not borrow the first player's input state. This page is the reference for the input layer; for how keyboard characters are wired in and which viewport client a UI-only input mode needs, see [Configuring keyboard character input and input modes](../start/keyboard-input.md).

<a id="pieces"></a>

## The pieces of the input system

| Piece | Representative types | Role |
| --- | --- | --- |
| World input subsystem | `UDreamUIInputSubsystem` | One per world. Holds a `UDreamUIInputUser` for each local player and advances one frame per player in `TG_PostPhysics`; it also runs while paused, after the player controller has processed input and before UI layout and drawing |
| Player event system | `UDreamEventSystem` | A player's "facade" in the level: the Details panel stores that player's settings, functions read and write that player's state, and delegates relay that player's events |
| Event system preset actors | `ADreamEventSystemActor`, `ADreamStandaloneInputEventSystemActor`, `ADreamEnhancedInputEventSystemActor` | Carry the event system and input bindings. `EventSystemActorClass` defaults to `/Script/DreamGUIInput.DreamStandaloneInputEventSystemActor`; when none is placed in the scene, the input subsystem spawns one of that class |
| Input modules | `UDreamPointerInputModule`, `UDreamStandaloneInputModule` | Turn raw key, pointer, touch and navigation input into DreamUI pointer events and navigation actions |
| Raycasters | `UDreamScreenSpaceRaycaster`, `UDreamWorldSpaceRaycaster` | Screen-space and world-space hit testing, one set per player |
| Interaction services | `UDreamUINavigationStack`, `UDreamUIPopupLayer`, `UDreamUIModalSubsystem`, `UDreamUITooltipSubsystem`, `UDreamUIDragDropSubsystem`, `UDreamUIVirtualCursorSubsystem`, `UDreamUIActionRouter` | Scope stack, popups, modals, tooltips, drag and drop, the virtual cursor and action routing |

Use `UDreamEventSystem::GetDreamEventSystemInstance(WorldContextObject, UserIndex)` to get the event system for a player; `GetPlayerControllerForUser` and `GetLocalPlayerForUser` are the unified mapping from the same `UserIndex` to a local player. `UserIndex=0` falls back to the first player controller when no local player is registered, so single-player projects work before the local player is ready.

Two preset actors ship with the plugin: `ADreamStandaloneInputEventSystemActor` takes input directly through the engine's legacy key bindings, so a project does not need to configure mappings first; `ADreamEnhancedInputEventSystemActor` replaces only mouse buttons and the wheel with Enhanced Input actions, while navigation and touch still use the inherited bindings, corresponding to the Blueprint `/DreamGUI/Blueprints/DreamEventSystemActor_EnhancedInput`. When using the Enhanced Input preset, clicks in paused frames require the action to have `bTriggerWhenPaused` enabled; the plugin's own `IA_*` actions already have it enabled.

The input source can also be switched to Slate: `UDreamGUISettings::bUseSlateInputSource` defaults to `false`; when enabled, `FDreamUISlateInputSource` acts as an input preprocessor and receives mouse, keyboard, joystick and touch before the game viewport, while the preset actor steps aside. It works in any input mode (including UI-only), but it does not take over pointers on UMG overlays and does not grab keys while UMG holds keyboard focus. `SlateInputConsumePolicy` defaults to `Never`, with `WhenOverUI` and `WhenHandled` as the other options; for the concrete configuration see [Configuring keyboard character input and input modes](../start/keyboard-input.md).

<a id="per-player"></a>

## Per local player: UserIndex, pointers and events

`UserIndex` is the player number used throughout: the event system, pointer events, raycasters, action bar, popups, modals, input modes and action triggers all use it to distinguish players. `UserIndex = -1` on a control usually means "follow the player that owns the control", as with `UDreamUIActionBar`, `UDreamUIActionTrigger` and `UDreamUINavigationScope`.

**Pointer ids have three fixed ranges:** the mouse and the virtual cursor that stands in for it are `0`, fingers are `100 + index` (obtain one with `DreamUIPointerIds::ForTouch`), and pointers created by a project or test start at `1000`. `DreamUIPointerIds::IsTouch` treats only `[100, 1000)` as touch. That way the mouse, the first finger and the navigation pointer no longer compete for the same pointer `0`.

Each player's `UDreamUIInputUser` also stores its own text input target (`GetTextTarget` / `SetTextTarget`) and current input device; whichever player owns the text box being edited receives the platform's character events. In split screen the two players can each edit their own fields without inserting characters into each other's; for how characters are routed from the viewport into DreamGUI, see [Configuring keyboard character input and input modes](../start/keyboard-input.md).

Which control a press lands on is decided by the pointer hit; the release goes to the control that took the press, and a click is emitted when the click criteria are met. `UDreamPointerEventData` also records `UserIndex`, `PointerID`, the hover stack, the pressed control, world point and normal, wheel axis, drag state, drag operation and double-click count; `UDreamKeyEventData` uses `bHandled` to mean "someone handled this", defaults to `false`, and carries `FocusedWidget`, modifier keys and `AnalogValue`; `UDreamGestureEventData` carries `Pinch` or `Swipe`. All three kinds of event derive from `UDreamBaseEventData`.

Pointer events bubble up the parent chain from the hit control until a handler returns `false`; `UDreamUserWidget::bAllowEventBubbleUp` is on by default. Key events use `bHandled` to stop bubbling, which is the semantic difference between keys ("did anyone catch it") and pointers ("can bubbling continue"). `DoubleClickTime` defaults to `0.3` seconds and `LongPressTime` defaults to `0.5` seconds.

The three pointer timestamps (`PressTime`, `ReleaseTime`, `ClickTime`) all come from the **pointer clock** of `UDreamEventSystem::GetPointerClockSeconds`: it is the world's real time, which does not stop when paused and is not stretched by time dilation. Long presses and double clicks in a pause menu are therefore still judged in real seconds; do not use the game clock when comparing times.

<a id="focus"></a>

### Focus

Focus is stored per player. `UDreamWidget` provides `SetFocus(UserIndex, PointerId)`, `HasFocus`, `ClearFocus`, and the UMG-named `SetKeyboardFocus`, `SetUserFocus`, `ClearKeyboardFocus`, `HasKeyboardFocus`, `HasUserFocus`, `HasFocusedDescendants`, `SupportsKeyboardFocus`. `SetKeyboardFocus` / `HasKeyboardFocus` use the index of the player that **owns** the control; `SetUserFocus` / `HasUserFocus` use the local player index corresponding to the `PlayerController` passed in. Neither asks about "the current first controller".

Taking focus requires the control to be focusable (`bIsFocusable=true`, or focus provided by selectable-control behavior); turning off `bIsFocusable` invalidates any focus the control already holds. Hidden or non-interactive controls cannot take focus; when focusing through navigation, `FocusSelectable` also rejects selectable controls that are currently not navigable. `bFocusVisibleOnlyFromKeys` is on by default and behaves like CSS's `:focus-visible`: only when keyboard, directional keys or a gamepad move focus there is the Focused look and focus ring drawn; a mouse click does not leave the focus look on the button. The focus ring is drawn by the control class specified by `NavigationSelectionClass`, whose default is `/DreamGUI/Controls/BP_NavigationSelectionInputHandler`; leave the setting empty and no ring is drawn; `UUISelectable::SetUseFocusRing(false)` lets controls with their own focus look opt out of the ring.

<a id="raycasters-and-modules"></a>

## Raycasters and input modules

Hit testing is done by "raycasters". The screen-space raycaster projects from the pointer position onto the canvas; the world-space raycaster emits from that player's viewpoint. The key defaults for both are as follows:

| Property | `UDreamScreenSpaceRaycaster` | `UDreamWorldSpaceRaycaster` |
| --- | --- | --- |
| `RayLength` | `100000` | `100000` |
| `DragThreshold` | `5`, in canvas units of the target's local space, converted at runtime by canvas scale | `5`, likewise measured in the target's local space |
| `bHoldToDrag` / `HoldToDragTime` | `false` / `0.5` seconds | `false` / `0.5` seconds |
| Pointer source | Pointer screen position | `PointerSource` defaults to `Mouse`, and can be set to `ScreenCenter` as a first-person crosshair |
| World occlusion | — | `bOccludeByWorld=true`, `Visibility` channel by default |

The drag threshold and double-click distance use the same measure: moving far enough counts as a drag, and two presses too far apart do not count as a double click. The world-space raycaster is **one per player, not one per panel**; any world-space root whose `TraceChannel` matches will be hit, so adding, removing or moving panels does not require notifying the raycaster. When none is placed manually, the input subsystem creates one on a temporary `DreamInteractionHost_P*` actor. When `bOccludeByWorld` is enabled, the nearest blocking hit is both the occluder and the target; turning it off, or placing your own world raycaster with a `UserIndex`, can change this.

The hit shape is determined by the visual component's `RaycastType`: `Rect` (default), `Mesh`, `VisiblePixel`, `Custom`. `VisiblePixel` reads pixels from the main texture, with the threshold controlled by `VisiblePixelThreshold` (default `0.1`), and applies only to visuals whose texture pixels can be read; sprites using dynamic atlases and text drawn with dynamic fonts are not supported and fall back to a geometric hit. `Custom` can be attached to `UDreamVisualCustomRaycast`; the ring menu's `UDreamRingSectorRaycast` hits a ring sector clockwise from twelve o'clock, and `OuterRadius <= 0` means unbounded.

`UDreamPointerInputModule` is the abstract base class of pointer input modules; `UDreamStandaloneInputModule` provides entry points for mouse, touch, wheel, keyboard navigation and the virtual cursor, such as `InputScroll`, `TapNavigation`, `SetOverridePointerPosition`. The Enhanced Input preset replaces only the sources of mouse buttons and the wheel; navigation and touch are still handled by this module. The raycaster's coarse pass, tree resolution and exact hit testing proceed in three steps: candidate broad phase may run on a worker thread, tree merging and exact tests return to the game thread, sorted in draw order.

<a id="navigation"></a>

## Focus and navigation

<a id="tab"></a>

### Tab and Shift+Tab

Navigation defaults in Project Settings (*Project Settings ▸ Plugins ▸ Dream GUI*):

| Setting | Default |
| --- | --- |
| `bTabNavigation` | `true` |
| `TabOrder` | `Hierarchy` (depth-first, siblings by `TabIndex`); `LegacyGeometric` keeps the old geometric order |
| `bTabWrapsAtScreenEnd` | `true` |
| `bTabStartsTextEdit` | `true`, Tabbing onto a text box starts editing immediately |
| `bFocusVisibleOnlyFromKeys` | `true` |
| `bUsePlatformAcceptBack` | `true`, adds the platform's own accept/back keys at runtime |
| `InputModeWithoutScope` | `All` |

Each control's Tab-related properties default to `bIsTabStop=true`, `TabIndex=0`, `TabNavigation=Continue`. The five `TabNavigation` values are: `Continue` finishes the current stop and continues; `Cycle` loops inside; `Contained` stops at the end; `Once` treats the whole block as one stop, entered by Tab from the selected row or the position specified by `ResolveTabEntry`, and the next Tab leaves; `None` has no stops inside, but directional keys, pointers and code can still reach it. Lists, tile views and tree views are `Once`. Stops scrolled out of view are scrolled into view; tooltips, popup panels and scrollbars are never stops; modals, dialogs with a dimmed background and cyclic popups keep Tab inside.

Navigation keys are configured as a table in Project Settings: the directional keys default to the arrow keys, gamepad d-pad and left stick; the accept key defaults to `Enter`, `SpaceBar`, `Gamepad_FaceButton_Bottom`; the back key defaults to `Escape`, `Gamepad_FaceButton_Right`; the page keys are `PageUp`/`PageDown` and the left/right triggers; `Home`/`End` scroll to the ends; the left/right shoulder buttons by default switch tabs on the current `IDreamUITabSwitchTarget`. A key rebinding takes effect on the next key press. When a player has DreamGUI focus or a Tab stop, Slate's Tab/directional navigation initiated from the bare viewport is intercepted and will not move focus into UMG.

<a id="directional-navigation"></a>

### Directional keys, gamepads and navigation rules

Directional navigation by default finds its destination by control position and `DirectionKeys`. `UDreamWidget::GetOrCreateNavigation()` can attach a `UDreamWidgetNavigation` to any control, in which the six directions `Up`, `Down`, `Left`, `Right`, `Next`, `Previous` each have a rule: `Escape` (default, delegated to the global scan), `Stop`, `Wrap`, `Explicit`, `Custom`, `CustomBoundary`. `SetRule`, `SetExplicitTarget`, `SetCustomDelegate`, `SetAllNavigationRules` are the common entry points. `bCanNavigateHere` allows the control as a destination by default, but it is still judged together with focusability, visibility and interactivity.

`bRestrictNavigationArea` defaults to `false`; when enabled, directional navigation is confined to the control's subtree. At the boundary, `NavigationBoundaryRule` decides: `Stop` (default, stay put), `Wrap` (continue from the other side of the same area) or `Escape` (hand off to the outer layer, like a list handing movement back to the page). Lists and grids can use rules to separate step-by-step movement inside from page flipping at the boundary.

<a id="scopes"></a>

### Navigation scopes and input modes

`UDreamUINavigationScope` represents a screen, panel or dialog: it takes focus when pushed, returns focus when popped, and remembers where focus was when it was last handed out. `UDreamUINavigationStack` orders scopes by push order rather than widget tree order, so a dialog opened from a page is in front of the page wherever it is attached. Scopes can set `ConfineNavigation` (whether to keep directional keys inside), `DesiredFocusTarget`, `RestoreLastFocus`, `CloseOnBack` and `InputMode`.

`InputMode` has three levels:

| Value | Meaning |
| --- | --- |
| `All` | Built-in navigation, accept, back, paging and tab switching are all active; the game hears keys the UI did not keep |
| `Menu` | UI behavior is the same as `All`, but the project's own gameplay input should ask `GetEffectiveInputMode` and ignore that player when it sees `Menu` |
| `Game` | Built-in navigation, accept and back are off for that player; HUD buttons cannot be reached with the gamepad d-pad or pressed with the jump key; bindings explicitly registered by controls, pointers and typing still work |

When there is no active scope, `InputModeWithoutScope` (default `All`) is used. With neither a scope nor focus, navigation keys only look for destinations on that player's own screen-space canvas. `UDreamUINavigationStack`'s `HandleBack` order is: a text box being edited first cancels editing, then the player's topmost popup, and finally each scope is asked in turn.

<a id="action-router"></a>

## Action routing and the Action Bar

`UDreamUIActionRouter` decides "which screen's actions hear which key". An action is one data table row (`FDreamUIInputActionData`), carrying a display name, keyboard/gamepad keys, modifier requirements, keycap icons, an optional `InputAction`, `HoldTime` and `bDisplayInActionBar`. `RegisterAction(Scope, Action, Callback, UserIndex=0, bDisplayInActionBar=true)` registers a binding, and `UnregisterAction` removes it; only the topmost scope receives the key, and bindings explicitly registered as global (empty Scope) have lower priority. Hold actions advance in the router, which ticks even while the game is paused.

`UDreamUIActionTrigger` binds a button or any control to an action, making "the screen's accept key" and "the screen's accept button" the same binding. By default it binds to the current scope of the player that owns the control (`UserIndex=-1` follows the owner), and `bBindGlobally` is off by default. When triggered, the control is treated as clicked and broadcasts `OnActionTriggered`; when hidden, disabled or destroyed, the binding is revoked.

`UDreamUIActionBar` is the bottom hint bar, but it does not passively receive strings — it reads the router directly: when `EntryClass` is empty it shows nothing, while `GetPrompts` can still read the currently resolved prompts; `UserIndex` defaults to `-1` (the player that owns the control), and `MaxEntries` defaults to `8`. It rebuilds only when bindings are added or removed, the player switches input device, or the gamepad model changes. When an entry has a button, the button executes the action it displays; disabled entry buttons cannot be clicked and the gamepad skips them. When the screen has swappable tab views, "previous/next tab" hints for the left/right shoulder buttons are appended at the end.

<a id="popups-modals-tooltips-drag"></a>

## Popups, modals, tooltips and drag and drop

<a id="popups"></a>

### Popups

`UDreamUIPopupLayer` has one layer per player. Controls such as menus and dropdown lists are raised to that player's screen root through `Push(FDreamPopupParams)` (world-space interfaces raise them to the top of the tree of the canvas they live in), keeping their world position, excluded from ancestor clipping and layout, and following the opener while open. `Elevate` / `Restore` only do "move up, move back"; `Push` / `Dismiss` additionally provide focus restoration, outside-click dismissal, Back, menu nesting and following.

`FDreamPopupParams` defaults: `OutsideClick=Consume`, `bFocusOnOpen=true`, `bRestoreOnDismiss=true`, `TabBehavior=Cycle`; when `InitialFocus` is empty, the first navigable control in the popup is used. `EDreamPopupOutsideClick` has three values: `Consume` closes and consumes the press; `PassThrough` closes and lets the press continue to the control underneath; `Ignore` does nothing. Since 1.1.0, outside clicks on menus and dropdown lists default to `PassThrough` (project setting `bMenusConsumeOutsideClick=false`), so clicking elsewhere with a menu open closes the menu and completes the original click; set it to `true` to restore "close the menu and swallow the press", and an individual dropdown can still force consumption with `bUseInteractionBlock`.

The dismiss reason is reported to the owner by `EDreamPopupDismissReason`: `Explicit`, `OutsideClick`, `Back`, `ParentClosed`, `Replaced`, `OpenerLost`, `WorldTeardown`, `Tab`. `DismissAll(UserIndex, Reason)` closes all of a player's popups from newest to oldest. `Push` returning `true` only means the popup is still open **at the moment the call returns**: if some handler closes it again while focus moves in, `Push` returns `false`, and the owner should rely on its own `OnDismissed`. `GetHomeSlot` returns a copy of the original slot; writes are not propagated back to the control.

<a id="modals"></a>

### Modals

`UDreamUIModalSubsystem` provides `ShowModal(DialogClass, OnResult, UserIndex=0)`, `CloseTopModal(Result, UserIndex)`, `CloseAllModals`, `IsModalActive`, `IsAnyModalActive`, `GetModalDepth`, `GetActiveModalWidget`. Modals are stored per player and can be nested; the backdrop consumes that player's pointer events, the navigation scope keeps focus inside the dialog and restores it on close; Back closes with the result "Back". Before opening a modal, close that player's existing popups so they do not take the modal's first click or Back.

`OnResult` fires exactly once, including for the three failures: no dialog class, no screen root, class cannot be instantiated; on failure the result is `Invalid`. `UDreamDialogScope` is only for the standalone case where a dialog is placed as a normal control in a .dui and no modal subsystem sits above it; when opening with `ShowModal`, do not stack another `UDreamDialogScope`, or the Back result will be overwritten.

<a id="tooltips-and-drag-drop"></a>

### Tooltips and drag and drop

Each control has `ToolTipText` and `ToolTipWidgetClass`. When both are set, the class wins: it is instantiated when the bubble appears and destroyed when it disappears. `UDreamUITooltipSubsystem` maintains each player's own bubbles, drawn on a separate canvas, with raycasting turned off for the whole thing so it never steals the pointer. Project defaults are `TooltipDelaySeconds=0.5`, `TooltipOffset=(18, -22)`, `TooltipMaxWidth=420`, `TooltipFontSize=14`. **A finger never triggers a bubble**: tap, long press and finger drag-in do not show a tooltip; a finger press only dismisses a bubble already shown and restarts the dwell timer. To show a tooltip on touch long press, call `ShowTooltipFor(Source)` in your own long-press handler.

Drag and drop has three layers: `UDreamDragDropOperation` carries the payload, tag and drag visual; `UDreamUIDragDropSubsystem` tracks dragging, hover feedback and the drag visual per player and pointer; `UDreamUIDragSource` and `UDreamUIDropTarget` are the two ends. The source creates an operation at drag start and writes it onto the pointer event; the target filters by `RequiredTag` and `RequiredPayloadClass`, and once it accepts, marks the event handled and broadcasts `OnDropAccepted`; if it rejects, bubbling continues. Without a drag source, dragging is only a geometric move. List row drag and drop reuses this path; lists themselves default to `bAllowDragging=false`, `bAllowDragDrop=false` (deliberately separate), and finger dragging scrolls the list by default; to pick up a row, set `FingerDrag` to `PickUpRow`.

<a id="input-modes"></a>

## Input modes and the virtual cursor

`UDreamUIInputModeLibrary` is the entry point for handling input modes and the cursor by `UserIndex`:

| Function | Defaults and key points |
| --- | --- |
| `SetInputModeUIOnly(WorldContext, InWidgetToFocus=nullptr, UserIndex=0, MouseLockMode=LockInFullscreen, bFlushInput=false)` | Only the UI hears input. The project must use `UDreamGameViewportClient` (or a derived class); otherwise the game viewport swallows input, DreamGUI receives no events, and it warns once |
| `SetInputModeGameAndUI(WorldContext, InWidgetToFocus=nullptr, UserIndex=0, MouseLockMode=DoNotLock, bHideCursorDuringCapture=true, bFlushInput=false)` | Game and UI both receive input; the common mode for clickable HUD parts |
| `SetInputModeGameOnly(WorldContext, UserIndex=0, bFlushInput=false)` | Only the game receives input; the cursor is hidden and locked |
| `SetShowMouseCursor`, `GetShowMouseCursor`, `SetMouseLockMode`, `GetPlayerControllerForUser` | Separate entry points for the cursor, lock and player mapping, without resetting the whole input mode |

In UI-only mode, `bHideCursorOnGamepad` is on by default: the cursor hides while the player uses a gamepad and reappears when they return to the mouse or keyboard. `UDreamUIVirtualCursorSubsystem` provides a virtual cursor for players without a pointer: it integrates the left stick into a screen position, substitutes for the mouse through the override seam of that player's input module, and treats the accept key as left-click; raycasting, hover, click, drag and tooltips cannot tell the difference. `bAutoVirtualCursorOnGamepad` is off by default and `VirtualCursorSpeed` defaults to `1200` pixels/second; use `ActivateVirtualCursor` / `DeactivateVirtualCursor` (and the `ForUser` variants) to switch it on and off explicitly. There is one virtual cursor per player, each drawn on its own screen, running while paused too.

Screen-space UI is by default unaffected by game pause and time dilation (`bScreenSpaceUIAffectByGamePause=false`, `bScreenSpaceUIAffectByTimeDilation=false`); world-space UI is by default affected by both (the two corresponding settings are `true`). The UI input subsystem still advances player input on paused frames, and `UDreamUIActionRouter` advances hold progress while paused too; this is what lets clicks, navigation and "hold to exit" work in a pause menu.

<a id="failures"></a>

## Failure surfaces and troubleshooting

- **UI-only receives no input**: the project still uses the default `UGameViewportClient`. Switch to `UDreamGameViewportClient`, or wire it up as described in [Keyboard character input configuration](../start/keyboard-input.md); the log explains once.
- **Wrong characters on a non-US keyboard**: the text box's fallback `FKey`-to-character table is correct only for US QWERTY and warns once on first edit; this is a viewport character routing issue, not a navigation issue — still see [Configuring keyboard character input and input modes](../start/keyboard-input.md).
- **A popup does nothing when you click outside it, or the click is swallowed**: check `OutsideClick` and `bMenusConsumeOutsideClick`; the 1.1.0 default is pass-through, and older projects may rely on the old consume behavior.
- **A modal's `OnResult` never arrives**: check whether the callback opens another modal, or whether the player index is wrong when calling `CloseTopModal`; the failure path calls back with `Invalid` and never omits the callback.
- **`Push` returns `false`**: there may be no screen root to raise into, or focus may have been closed during opening by the control's handler chain; record whether a popup is open based on `OnDismissed` and your own state.
- **Tooltips do not appear on touch**: this is by design; use `ShowTooltipFor` to show them explicitly.
- **Focus does not move**: the target may be hidden, disabled, out of navigable reach, or blocked by a scope's `ConfineNavigation` / `Game` mode; check `GetEffectiveInputMode` and `FindConfiningScopeFor`.

To trace at runtime which control a click actually hit and which events and bindings it went through, use the Runtime Inspector in [Editor debugging tools](../tools/editor-debugging.md); if clicks, holds or long presses misbehave while the game is paused, first check the project's `bScreenSpaceUIAffectByGamePause` and the paused-frame input settings. For the full set of diagnostic codes and log categories, see [Diagnostics and logs](../troubleshooting/diagnostics.md).
