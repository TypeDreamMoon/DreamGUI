---
title: XR pointers in world space
description: Connect controller Aim, fingertip contact and gaze to DreamGUI in UE 5.8. Wire Enhanced Input, test both hands and check tracking loss on PC and Quest.
---

## Start with one button

Place a [world-space widget](../concepts/world-space.md) with a button about 120 world units in front of the player.
Give the button a visible click counter. Keep the panel and pointer on the same `TraceChannel` (Visibility by default).
A world-space canvas can take a ray directly. A render-target panel also needs a collision surface and a
`UDreamUIRenderTargetInteraction` on its actor.

1. Add **Dream XR Pointer Component** (`UDreamXRPointerComponent`) to the locally controlled pawn. For C++, add
   `DreamGUIXR` to the game module dependencies and include `DreamXRPointerComponent.h`.
2. Choose `Mode = Controller`, `Hand = Right`, and the local player's `UserIndex` (usually 0). Leave `PointerID` at -1.
3. In an OpenXR game, enable the engine's OpenXR and Enhanced Input plugins and use the mapping below.
   For a desktop check, add a Scene Component, point its local +X at the button, and call
   `SetPoseComponent` with that component on Begin Play. Bind a spare keyboard key to the same press action.
4. Once the game is running, check `IsPointerTracked` and `GetPointerHit`. Aim at the button, press and release.
   The counter should advance once. A normal mouse click should never generate a second event under the XR id.

## Choose a pose and a trigger

The component samples the pose after the usual motion-controller tick and before DreamGUI's input frame.
With no override it queries the active UE XR system. `RefreshPointer` samples immediately and returns whether
the pointer acquired its id. The next input frame performs the trace.

| Mode | Automatic source | Trigger | Automatic pointer id |
| --- | --- | --- | --- |
| `Controller` | The selected controller's Aim pose in world space | `SetTriggerPressed` | Left 2000, right 2001 |
| `Fingertip` | Index tip, pointing from `IndexDistal` to `IndexTip` | Penetrate the panel and withdraw | Left 2002, right 2003 |
| `Gaze` | HMD centre and forward direction | Stay over a widget for `DwellSeconds` | 2004 |

For a motion controller in the pawn, choose `LeftAim` or `RightAim` as its Motion Source and pass it to
`SetPoseComponent`. An offset child works too. Its +X supplies the direction and its origin supplies the ray start
or fingertip. Losing tracking on the parent motion controller cancels the pointer. For another source, such as a
tracked eye or a custom hand skeleton, update the scene component in world space and forward confidence changes
with `SetTrackingValid(false)` and `SetTrackingValid(true)`. A plain scene component cannot report a frozen pose.
Destroying the override cancels tracking. Passing null deliberately restores automatic poses.

Automatic fingertip input requires a tracker that supplies joint positions and reports the hand as tracked.
With UE OpenXR, check the **OpenXRHandTracking** extension plugin and runtime support for `XR_EXT_hand_tracking`.
The head-gaze mode works from the head pose alone. An eye-gaze rig needs its own pose provider.

## Bind Enhanced Input in UE 5.8

1. Under the game's `Content`, create two Boolean Input Actions, for example `IA_UI_Left` and `IA_UI_Right`,
   and an Input Mapping Context such as `IMC_UI_XR`. Map the two actions to the corresponding digital trigger
   keys for the controller profile being tested. Use an ordinary held button so the action spans the press.
2. In **Project Settings → Engine → Enhanced Input**, enable **Enable Default Mapping Contexts**, add the context
   to **Default Mapping Contexts**, and enable **Add Immediately**. This lets UE's OpenXR input plugin see the
   bindings while building its action sets and activates the context for the local player. Restart the XR session
   after changing bindings. If the game manages session creation itself, include this context when attaching
   the session's mappings and activate it on the player's Enhanced Input subsystem.
3. Add the other hand's component to the same pawn. Wire each action to its own component. Keep one route
   for each trigger. Mapping that same trigger to a simulated mouse click also drives the game's mouse input.

| Action event | Call on the matching pointer |
| --- | --- |
| Started | `SetTriggerPressed(true)` |
| Completed | `SetTriggerPressed(false)` |
| Canceled | `CancelPointer()` |
| Optional Axis2D thumbstick action, Triggered | `Scroll(Axis * StepsPerSecond * DeltaSeconds)`, after a dead zone |
| Thumbstick returned to centre | `Scroll((0, 0))` |

The controller holds its press between edges. Motion along the pressed plane beyond `DragThreshold` (default 1
world unit) starts a drag. A nested render-target screen uses its own canvas-space drag threshold. Wheel X is
horizontal and Y is vertical. Fingertip and gaze compute their own edges from the same trace that dispatches events.

## Contact, dwell and feedback

| Setting | Default | Effect |
| --- | ---: | --- |
| `RayLength` | 1000 | Reach of a controller or gaze ray, in world units |
| `HoverDistance` | 8 | How far the short finger probe reaches ahead of the tip |
| `ProbeDepth` | 5 | How far behind the tip the probe starts |
| `PressDepth` | 0.15 | How far the tip must cross the face to press |
| `ReleaseDistance` | 0.6 | How far back in front of the face to release |
| `DwellSeconds` | 0.85 | Continuous real time over one widget before a gaze press |

The two contact thresholds keep small movements around the surface from producing repeated clicks. A finger drag
uses the plane captured on contact. This is a short directional probe, so aim the finger through the panel.
A fast pass that skips the entire probe range between samples can miss. Tune distances for the game's world scale.

Gaze presses once and releases on the next trace. Keep looking at the widget through release to click it.
Look away to rearm. Use `GetDwellProgress` (0 to 1) for a progress ring.

For a laser, draw from `GetRayOrigin` to the point returned by `GetPointerHit`. On a miss, use
`GetRayOrigin + GetRayDirection * GetRayLength`. A blocking wall returns a hit with a null widget. A nested
surface returns its physical world point and the widget inside the texture. Bind `OnPointerEvent` and inspect
`EventType`, `UserIndex` and `PointerID` for the actual dispatch. Assign a short `PressHaptic` asset and
`HapticScale` for a widget press on the selected hand. Haptic output depends on the runtime and device.

## Ownership and cancellation

Each id belongs to one pointer per player. `GetXRPointerID` reports the resolved id. For additional pointers,
supply distinct ids of at least 1000. A duplicate cannot claim an existing pointer. The mouse, touch and
general screen raycasters are skipped for a claimed ray. To keep mouse interaction with world panels alongside
XR, place a separate `UDreamWorldSpaceRaycaster` for the player if there is no default one. An authored world
raycaster can satisfy the game's automatic world-raycaster setup.

Losing tracking, deactivating the component or calling `CancelPointer` retires that pointer. It balances an
outstanding press, ends a drag without dropping, exits hover and discards pending edges and scrolls. The other
hand remains active. Use `SetTrackingValid(false)` to keep a pointer off until the source is valid again.
A one-shot cancellation allows hover on the next tracked frame. If the game switches between hands and controllers,
disable the unused source to avoid two independent selections.

## Verification checklist

Run the `DreamGUI.XRPointer.` filter using the [automation runner](../tools/tests.md). These tests use scene
components to drive the game input pipeline without a headset. Then repeat the following checks on each target.

1. Aim at separate buttons with both hands. Hold both, release one and scroll with the other. Check the id and
   click count for each button. Drag a slider on a world panel and on a render-target surface.
2. Place a box blocking Visibility between a controller and the panel. Confirm that the reticle stops at the box
   and the counter stays put. Clear the path and repeat.
3. Call `SetTrackingValid(false)` during a drag. Check for a single Up and EndDrag, no Click or DragDrop.
   Restore tracking and check that hover returns without replaying the trigger. Repeat with an actual tracking loss.
4. Move the fingertip just through the face, oscillate inside the contact band and withdraw. Expect one click.
   Look at a gaze target briefly, look away, then dwell twice as long as the threshold. Expect only one click.
5. Record headset model, runtime, build, active input profile and which features were available. Check pointer
   alignment in each eye, hand tracking, haptics and recovery after taking the headset off.

**PC OpenXR** — Select the intended active OpenXR runtime and use VR Preview. A Quest connected over
[Meta Horizon Link](https://developers.meta.com/vr/documentation/unreal/unreal-link/) exercises the PC build.

**Standalone Quest** — [Build and launch an Android package on the headset](https://developers.meta.com/vr/documentation/unreal/unreal-ide-guide-android/)
using the project's Quest configuration. Test with Link disconnected. Check that the packaged app has the
required runtime extensions, input context and haptic assets. Repeat the checks under device rendering load.

These are acceptance steps. A desktop automation result or a phone build leaves Quest and PC headset behaviour
unverified. See [platform status](platforms.md) for the separate build and device records.
