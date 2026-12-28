---
title: "Multiplayer and local UI"
description: "Where DreamGUI interfaces should be created in standalone, listen-server, dedicated-server and PIE multiplayer modes, when a UIManager exists, and steps for creation, replicated state updates and verification."
---

A DreamGUI interface belongs to the machine that is looking at it. Widgets are not replicated: each client builds its own interface, and a server that is not playing builds none. Once you understand this rule, multiplayer UI questions usually come down to two checks: which machines this creation code runs on, and whether the world it uses has a UI manager. This page gives the rules and entry points first, then step-by-step verification in PIE.

For creation and display entry points of interfaces themselves see [Creating your first text widget Blueprint](../start/first-widget.md); for each local player's input, focus and text targets see [Input, focus navigation, drag and drop and popups](input.md).

<a id="not-replicated"></a>

## Rule: UI is not replicated

`UDreamWidget` and its subtree are local objects and do not take part in network replication. Each client loads, builds and draws its own interface; the server only has something to show when it is also a local player. Therefore:

- Do not treat "the server creates the UI and the client sees it" as a synchronization method — clients cannot see widgets on the server.
- Do not have the server send RPCs asking clients to modify their UI; replicate game state instead, and let each client update its own interface from that state.
- Whether a UI manager exists on the server is decided by the world type, not by whether a creation function was called.

<a id="manager-presence"></a>

### Which worlds have a UI manager

`UDreamUIManagerWorldSubsystem`'s `ShouldRunForWorld` and `ShouldCreateSubsystem` decide whether a world has a manager: every net mode except `NM_DedicatedServer` has one; if the current process itself is a dedicated server process (`IsRunningDedicatedServer()` is true), it is handled as `NM_DedicatedServer` regardless of the world's own net mode.

| World | Has UI manager | Widgets created there |
| --- | --- | --- |
| Standalone, client | Yes | Layout, drawing, input and ticking work normally |
| Listen server (the host also plays) | Yes | Displayed normally on the host's screen |
| Dedicated server | **No**, by design | No layout, drawing, ticking or input; code that asks for the manager gets null |

A dedicated server's world has no player viewing it, so no manager is created, and there is no draw data, render resources or paint rows. A widget tree a level already holds is still built there (similar to the situation in a commandlet) but produces no picture; your own code asking for the manager there must treat it as possibly null. The six interaction subsystems also refuse creation in a server process (`ShouldCreateSubsystem` returns false) and step aside in PIE server worlds when they cannot find a manager. In 1.1.0, dedicated server worlds include servers started in the editor; the UI manager does not start there either.

<a id="where-to-create"></a>

## Where to create interfaces

<a id="by-player-controller"></a>

### Creating from the player controller

A player controller's `BeginPlay` runs on **every machine that holds that controller**, and the server holds one for every player that joins. So unconditional creation runs in multiple places:

- On a **dedicated server**, widgets do not show; only one warning is produced for that server world;
- On a **listen server**, every joining player adds another copy of the interface on the host's screen, because the server is also a local machine with a UI manager.

Put creation behind the "is this a local player" check:

```cpp
// 在 PlayerController::BeginPlay 里
Super::BeginPlay();

if (!IsLocalController())
{
    return;
}

// 再用 Create Dream Widget 创建，并把 Owning Player 设为 this，
// 然后把返回的控件 Add to Viewport / Add to Player Screen。
```

`Create Dream Widget` (replaces the old node **Create Dream Widget Of Class** since 1.1.0) points the widget at the `Owning Player` passed in when creating it, and **rejects a non-local controller**, returning null in that case, just as UMG's Create Widget does. So even if the `Is Local Controller` check is missing, as long as you pass Owning Player, dedicated-server and remote-player controllers still get no interface; an explicit check is clearer and also avoids pointless creation calls. If you also need split screen, create one copy per local player and do not share a single widget instance.

<a id="by-hud"></a>

### Creating in the HUD

An `AHUD` is spawned only for local players, never for a remote player's controller on the server. So UI built in the HUD's `BeginPlay` is already on the right machine and does not need a local-controller check:

```text
AHUD::BeginPlay
  └─ Create Dream Widget（Owning Player 传 HUD 所属的本地 PlayerController）
       └─ Add to Viewport / Add to Player Screen
```

If the interface needs to know which player it belongs to (for example split screen, multiple local players or input routing), passing the owning `PlayerController` explicitly as Owning Player is safest. Do not use a server-side shared "current player" or the default player index to guess the owner.

<a id="creation-entry"></a>

### Creation entry points and parameters

| Entry point | Purpose |
| --- | --- |
| `UDreamUIBPLibrary::GetOrCreateScreenSpaceUIRoot` | Gets (creating if needed) the current world's screen-space root canvas |
| `UDreamUIBPLibrary::AddWidgetOfClassToViewport` | Instantiates a widget class and adds it to the screen root, optionally with a `SortOrder` |
| `UDreamScreenUISubsystem::AddToViewport`, `AddToPlayerScreen`, `RemoveFromViewport` | Adds pages to or removes them from the screen per local player |
| `Create Dream Widget` (Blueprint node) | Creates a widget and specifies its Owning Player; returns null for a non-local controller |

The screen UI root canvas is created on demand per local player by `UDreamScreenUISubsystem`; with split screen each local player has its own root canvas, screen raycaster and page stack. For screen page sorting see [Rendering, blending, masks, gradients and effects](rendering.md); for world-space canvas sorting see [Spatial UI, world space and screen markers](../spatial/world-space.md). On a dedicated server these entry points produce no manager, so do not treat "get the root canvas and create" as a way to prepare an interface on the server.

<a id="servers"></a>

## Dedicated servers and listen servers

<a id="dedicated-server"></a>

### Dedicated server: no manager and no picture

When a widget is registered in a dedicated server world, DreamGUI logs one message per world:

```text
<widget>: created in <world>, a dedicated server's world. A dedicated server has no DreamUI manager by design ...
```

It names the first widget created; widgets created later in the same world are not reported again. This is a warning, not an error: the widget staying there is harmless, just useless. 1.1.0 fixed the behavior so the same world warns only once. On the other hand, a world that **should have a manager but does not** — a client, standalone or editor world — still triggers an ensure, because that is a state DreamGUI needs explained.

Do not try to work around this on a dedicated server: without a manager there is no layout, drawing, input or ticking, and a widget created there will not appear on any client because the server did extra work. When server state needs to take part in the UI, replicate the state (see the next section).

<a id="listen-server"></a>

### Listen server: the host is also a player

A listen server has a UI manager, and the host's screen belongs to a local player, so the host's interface displays normally. But the listen-server process also holds the `PlayerController` of every remote player:

- Creating UI unconditionally in every `PlayerController::BeginPlay` makes the host draw a copy of the same interface for every joining player;
- A remote player's UI should be created on that player's own client; the host's screen only needs the host's own copy;
- Checking `Is Local Controller`, or creating only through the HUD, naturally distinguishes the two cases.

<a id="level-held-widgets"></a>

### Widget trees on the server

DreamGUI widget trees placed in a level or held by it are still built on a dedicated server, but there is no manager to run them — similar to widget trees built in a commandlet. Do not rely on those level objects running UI initialization logic or gameplay logic on the server, and do not assume they are in sync just because "the client has this tree too".

<a id="replicated-state"></a>

## Driving the interface from replicated state

The server changes game state; clients draw it. UI updates should be built on replicated properties or `RepNotify`, not on UI commands sent from the server such as "change this text to...":

1. **Change the replicated property on the server.** Put the property on a replicated Actor, Component or PlayerState, written by the server.
2. **Receive the change on the client.** Read the new value in a `RepNotify` function when the client receives it; or read the replicated property in local logic. UI operations run only where the local player and local UI exist; do not put them on server-side paths.
3. **Update the local widget.** On the client, write the value to the widget's properties, a ViewModel, or a bound data source. A read-only FieldNotify variable can drive binding updates after assignment and broadcast; for details see [Event routes, bindings and viewmodels](../authoring/bindings.md); with `.dui` bindings, do not put the concrete update code on the server.
4. **Do not send UI state back.** Interactions such as sliders and switches modify the local widget first, then send the result to the server as gameplay intent (for example, changing server state through an RPC); after the server confirms, replicated state flows back. Otherwise the server and client each maintain a copy of UI state and end up inconsistent.

Since 1.1.0, the creation pins of `Create Dream Widget` show properties that can be set at creation time (including `.dui`'s `props`), so initial data can be passed once when creating on the client; after creation, replicated state should still be authoritative rather than treating the initial value as a synchronization mechanism.

<a id="pie"></a>

## Verifying in PIE

<a id="pie-modes"></a>

### The three multiplayer modes

| PIE net mode | World structure | Where UI appears |
| --- | --- | --- |
| Play Standalone | One standalone world | Yes, and only one copy |
| Play As Listen Server | `UEDPIE_0` is the host, the rest are clients | Each local window shows its own player's UI |
| Play As Client | `UEDPIE_0` is a **dedicated server**, clients start at `UEDPIE_1` | Only in the client windows; the server window has no UI |

`Play As Client` is the mode that simulates a dedicated server in the editor. With *Run Under One Process* enabled, the server runs in the editor process; with it disabled, it runs as a separate server process. Either way, `UEDPIE_0` has no UI manager, so server-side behavior is only visible in logs and ensures.

<a id="verification-steps"></a>

### Verification steps

1. Set Play's Number of Players to 2 in the editor and pick a multiplayer mode. Run **Play Standalone** first as a baseline: confirm the interface shows only one copy in the local window, then move on to a multiplayer mode.
2. Choose **Play As Listen Server**. Trigger the same entry point (for example entering the game or opening a menu) in the host window and the client window separately. Expected: the host window shows only the host's own interface, the client window shows the client's own interface; the listen server does not create an extra copy on the host's screen for a remote player. If the host window shows a duplicate interface per player, go back to [Creating from the player controller](#by-player-controller) and check `Is Local Controller` and Owning Player.
3. Choose **Play As Client**. Expected: the client windows show the interface normally; the `UEDPIE_0` dedicated server log shows one warning about the world having no DreamUI manager, not one per widget; client and standalone worlds should not show a "should have a manager" ensure. If server-side code needs a manager, check whether null is handled.
4. Check the level-held widgets on the dedicated server: they do not lay out, draw or receive input; if server gameplay logic relies on them, move that logic to replicated state or real server objects.
5. Change a replicated state once (for example change the player name, health or a toggle on the server) and confirm the client updates its own interface through `RepNotify` instead of waiting for a UI command from the server; then disconnect and reconnect, and confirm the client rebuilds its own interface and reads the current state.

<a id="logs-and-platforms"></a>

### Logs and platform boundaries

Multiplayer-related logs use the `DreamGUI` category; the warning for registration in a dedicated server world is an ordinary warning, not an error. For logs, console and troubleshooting entry points see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md). The 1.1.0 release and verification target is Win64, and dedicated server targets have not been built or run; the multiplayer rules above therefore follow the documentation and subsystem conditions, and for platform status see [Packaging, platforms and known limits](../troubleshooting/platforms.md).

<a id="common-mistakes"></a>

## Common mistakes

| Symptom | Cause and fix |
| --- | --- |
| Multiple copies of the interface on the listen server's host | Creating unconditionally in `PlayerController::BeginPlay`; check `Is Local Controller` or create in the HUD, and pass the correct Owning Player |
| "no DreamUI manager" repeatedly in the dedicated server log | Server-side code tries to create UI per player and per widget; move it behind a local check, and if needed accept one warning |
| Client does not see an interface created by the server | UI is not replicated; the server should replicate state and the client should create and update its own interface |
| Client UI updates lag or revert | UI state is overwritten directly by server RPCs; change to replicated properties + RepNotify driving local UI |
| Crash accessing the UI manager on the server | A dedicated server has no manager; the result may be null, so null-check it |
| Both split-screen players see the same state | A widget instance or the default player is shared; create per local player, pass each player's own Owning Player, and use each player's independent input and focus |
