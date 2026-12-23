---
title: Screen-space markers
description: UDreamScreenWidgetComponent and ADreamScreenWidgetActor — a screen-space DreamUI hierarchy that follows a world position every frame, with owning-player split-screen, hand-placed page geometry, and optional ViewModel target binding.
---

A marker over a target, a nameplate, a waypoint indicator: a small UI that stays a fixed size on
screen and tracks a point in the world, always facing the camera. Where
[World-space UI](world-space.md) draws a panel *into* the level, a screen-space marker draws *on*
the screen and is projected from a world location each frame.

## Adding one

Two ways, one result:

- place a **DreamUI Screen Widget Actor** (`ADreamScreenWidgetActor`) from the Place Actors panel —
  its root component is a single `UDreamScreenWidgetComponent`;
- or add **DreamUI Screen Widget** (`UDreamScreenWidgetComponent`) to any actor of your own. It is
  a `USceneComponent`, so its own `GetComponentLocation()` is the world point the marker tracks.
  Move or attach the component to follow whatever you want the marker over.

Set `WidgetClass` to a `UDreamUserWidget` Blueprint (a `.dui`-compiled class works). On `BeginPlay`
the component creates the hierarchy on the owning player's screen root; on `EndPlay` it removes it
through `RemoveFromViewport`, which also destroys the tree.

## Properties

| Property | Default | Does |
| --- | --- | --- |
| `WidgetClass` | — | The widget Blueprint to present. Changing it only takes effect on a rebuild |
| `SortOrder` | `0` | Draw order among screen pages, passed to `AddToPlayerScreen` |
| `MarkerSize` | `(256, 256)` | The marker's screen size in canvas units, applied with `SetDesiredSizeInViewport` |
| `bFollowTarget` | on | Refresh the anchored position every frame from `GetComponentLocation()` |
| `bHideWhenProjectionFails` | on | Collapse the widget when the target is behind the camera or projection fails (see below) |
| `PlayerIndex` | `0` | Which local player owns the page **and** defines the projection camera |
| `ViewModelName` | `None` | Viewmodel entry on `WidgetClass` to receive this component as its target; opt in by name |
| `TargetSetterFunctionName` | `SetTarget` | Function called on that viewmodel to hand it this component |
| `LoadedWidget` | — | The created screen page, valid between `BeginPlay` and `EndPlay` (read-only) |

At run time, `RefreshScreenPosition()` recomputes the position once (Tick calls it), and
`GetLoadedWidget()` returns the live page.

## How it places the page

A page added through the normal viewport path is full-bleed, and the screen stack re-applies
full-bleed geometry on refresh. That would reset a marker's position. This component opts out
explicitly:

1. creates the widget on `UDreamScreenUISubsystem::GetOrCreateScreenRoot(OwningPlayer)` and
   registers it with `AddToPlayerScreen(LoadedWidget, OwningPlayer, SortOrder)`;
2. gives it hand-placed geometry — point anchors `(0.5, 0.5)`–`(0.5, 0.5)` (matching the origin of
   `ProjectWorldToAnchoredPosition`, the canvas centre), a centred pivot `(0.5, 0.5)`, and an
   explicit `MarkerSize` via `SetDesiredSizeInViewport`;
3. sets `SetPageHasCustomPlacement(LoadedWidget, true)`, so the stack's full-bleed refresh leaves
   the marker's geometry alone.

Each frame, `RefreshScreenPosition()` calls
`UDreamCanvas::ProjectWorldToAnchoredPosition(Player, GetComponentLocation(), AnchoredPosition)`
and writes the result with `SetPositionInViewport`. The marker keeps a fixed screen size and no
3D transform.

**Author the `.dui` root to fill its parent** — anchors `(0, 0)`–`(1, 1)` and a zero `SizeDelta` —
so `MarkerSize` is the single source of truth for the marker's box. A root that fixes its own size
and pivot as well is placed a second time inside the page and ends up offset by the difference, the
same way as a [world-space panel](world-space.md#the-components-properties).

## Split-screen

`PlayerIndex` names **one** local player for both halves of the job: the page is created on that
player's screen root via `GetOrCreateScreenRoot(OwningPlayer)` / `AddToPlayerScreen`, and the same
player's `APlayerController` drives `ProjectWorldToAnchoredPosition`. The page's viewport and the
projection camera therefore always belong to the same player, even with `PlayerIndex > 0`.

## Binding a ViewModel target

A marker's own world position is the natural "target" for any data binding the hierarchy declares
— for example a distance readout. If `WidgetClass` declares a viewmodel entry named
`ViewModelName` with a function `TargetSetterFunctionName` (by default `SetTarget`) taking one
`USceneComponent`-derived object parameter and no return value, the component hands itself to it
**in the creation callback** of `CreateDreamWidget` — after `Initialize` (viewmodels already
resolved) but before `RegisterDreamWidgetHierarchy`, so before any behaviour's `Awake` or first
binding evaluation. A binding that reads the target never sees an unset value.

The binding is best-effort and reflection-based:

- `ViewModelName` defaults to `None` — ordinary widgets skip the binding with no log noise. Set it
  to the entry name (e.g. `"TargetVM"` in the `ScreenSpaceIndicator` example) to opt in.
- The setter's **full parameter signature** is checked (no return value, exactly one by-value
  object parameter of a `USceneComponent`-derived class, no out/reference parameters) before
  `ProcessEvent`, so a misconfigured `TargetSetterFunctionName` cannot corrupt the parameter frame.
- A missing viewmodel logs `Verbose`; a present viewmodel with a missing or mismatched setter logs
  a `Warning` and skips the binding. The component keeps working as a plain marker either way.

Because the binding depends on the setter's signature, a hierarchy that binds to a viewmodel field
should still guard its getter against a null target (e.g. `IsValid` + a safe default) — the
`ScreenSpaceIndicator` example's `VM_IndicatorTarget.GetTargetLocation` does this, so the CDO and
any binding evaluated before the component's callback are safe too.

## Projection failure and off-screen targets

When `ProjectWorldToAnchoredPosition` returns `false` (the target is behind the camera or the
world-to-screen conversion fails), `SetShown(false)` collapses the widget if
`bHideWhenProjectionFails` is on. The API returns `true` for a point in front of the camera even
when it projects outside the viewport rectangle, so **this flag does not cull off-screen targets**;
a marker for a target just off the edge stays visible at its projected position. If you need
edge-clamping or off-screen culling, do it in the widget or a subclass of
`RefreshScreenPosition()`.

## Automated verification

`DreamGUI.ScreenWidget.*` in `Source/DreamGUITests` covers the four contracts above with compiled
`.dui` fixtures, real local players on a game instance, and `NewObject`-created components:

- `SplitScreenOwnershipAndHandPlacedGeometry` — `PlayerIndex=1` gives the page player 1's owning
  controller and screen root, point anchors / centred pivot / `MarkerSize` survive a stack push and
  pop, the VM target is already bound at hierarchy registration, `SetTarget` ran once, and
  `EndPlay` removes the page.
- `SetterSignatureIsCheckedAndDefaultSkipsBinding` — the default `ViewModelName=None` makes no
  binding call, and `WrongArity`, `WrongReturn`, `WrongType` and a missing function are all rejected
  without invoking them; a matching `SetTarget` is called once.
- `ProjectionFailureRespectsHideFlagOnly` — a failed projection collapses the page when
  `bHideWhenProjectionFails` is on and leaves it shown when it is off.

Run them with:
`UnrealEditor-Cmd.exe <project>.uproject -ExecCmds="Automation RunTests DreamGUI.ScreenWidget" -unattended -nopause -NullRHI -TestExit="Automation Test Queue Empty"`
