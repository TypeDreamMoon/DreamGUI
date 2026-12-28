---
title: "XR panels, pointers and interaction"
description: "Using DreamGUIXR's Panel, Pointer and Surface components to hang panels in a headset, connect ray, fingertip and gaze input, and draw onto curved surfaces or stereo layers, along with defaults, pointer IDs, depth fallback and device verification scope."
---

`DreamGUIXR` is a runtime module shipped with DreamGUI (loading phase `Default`) that provides three classes of components: XR panels that put a widget tree into the world (`UDreamXRPanelComponent`), XR pointers that connect controllers, fingers and gaze to DreamGUI input (`UDreamXRPointerComponent`), and XR surfaces that draw the interface onto a plane, cylinder, mesh or stereo layer (`UDreamXRSurfaceComponent`). It uses the engine's tracking interfaces, creates no automatic pointers, and does **not** enable OpenXR, a headset driver or a vendor plugin for a desktop project; an XR project has to set those up itself.

To use these types from C++, add `DreamGUIXR` to the game module's `Build.cs` and include `DreamXRPanelComponent.h`, `DreamXRPointerComponent.h` and `DreamXRSurfaceComponent.h` respectively. Blueprint projects can find them in the component list once the plugin is enabled. For module responsibilities see [Installing the plugin and configuring your project](../start/install.md).

| Intended result | Component and settings |
| --- | --- |
| Instrument mounted on a vehicle, wall switch | [World widget](world-space.md), with the required render backend |
| Inventory that stays in the world in the position where it was opened | `UDreamXRPanelComponent`, `Floating` |
| Menu that returns to view when the player turns back | `UDreamXRPanelComponent`, `SoftFollow` |
| Watch that appears when you raise your wrist | `UDreamXRPanelComponent`, `Wrist` |
| Curved dashboard or physical mesh with a UI material | `UDreamXRSurfaceComponent`, `Plane`, `Cylinder` or `StaticMesh` |
| Independent world-locked compositor quad | `UDreamXRSurfaceComponent`, `StereoLayer` |

A panel's visual component and its input ray are two separate components; one page instance serves both eyes at once. Rays, fingertips and gaze are connected by the pointer component below. First place things in the level as described in this section, then wire input and devices per [Project setup and device validation](#project-setup-and-validation).

<a id="xr-panel-component"></a>

## The panel component and Placement

`UDreamXRPanelComponent` inherits `UDreamWorldWidgetComponent`, so it has all world widget properties (`WidgetClass`, `Backend`, `DrawSize`, `Pivot`, `SortOrder`, `TraceChannel`, etc.) plus placement modes and wrist tracking. The default `Placement` is `Floating`.

| `Placement` | Behavior |
| --- | --- |
| `World` | Uses the transform set in the editor; suited to stationary objects that need no head tracking; ordinary world widgets can also use World LOD |
| `Floating` | Hovers in front of the view; `DistanceMetres` sets the distance, `WidthMetres` sets the physical width (0 keeps the component scale). Physical sizes use the world's WorldToMeters setting |
| `SoftFollow` | Small changes inside the cone do not move the anchor; when the view leaves the cone, it samples a new target and interpolates to it over about `FollowSeconds`. Freeze while grabbed with `HoldPanelPose(true)`, and pass `false` on both release and cancel |
| `Wrist` | Follows the wrist joint. `bRightWrist` chooses the left or right hand; the wrist joint is supplied by the runtime or by `SetWristSource` |

| Property | Default | Purpose |
| --- | --- | --- |
| `Placement` | `Floating` | The four placements above |
| `DistanceMetres` | `1.2` | Placement distance for `Floating` |
| `WidthMetres` | `0` | Physical width for `Floating`; 0 uses the component's own scale |
| `bStartOpen` | on | Whether the panel starts open |
| `FollowConeDegrees` | `40` | Cone half-angle for `SoftFollow` |
| `FollowSeconds` | `0.25` | Interpolation time after `SoftFollow` leaves the cone |
| `WristConeDegrees` | `45` | Angle at which the wrist panel enters the view cone |
| `WristHysteresisDegrees` | `10` | How much larger the exit angle is than the entry angle; default 45° in, 55° out |
| `bGateWristByFacing` | on | Whether to also check alignment between the view direction and the dial axis |

Common Blueprint API: `SetViewSource` (pass a camera or another scene component as the view source for desktop preview; leave empty for XR tracking), `SetWristSource` (pass the tracked wrist component; for a skeletal socket you can attach a scene component first and pass that), `SetPanelOpen`, `RecenterPanel` (find a new pose in front of the view), `IsPanelPresented`, `HoldPanelPose`, `RefreshPanel`, and the `OnPresentationChanged` notification. `SetPanelOpen(true)` opens it, closing hides and deactivates the page; `RecenterPanel` only re-places it and does not change the open state.

**View and facing.** Local +X is the viewing ray direction, so the source passed to `SetViewSource` should be outside the panel's own subtree. A wrist panel's local Y is across, Z is up, and +X points away from the reader; on entering the view cone both the view direction and the dial axis must align with the line from the eye to the watch. `WristOffset` rotates the dial to fit the tracked joint's axes, and its translation is in metres. Lost tracking pose hides the watch; if the game supplies a generic transform through `SetWristSource`, this path carries no tracking confidence, so the game has to close the watch itself when the external source loses tracking.

When a panel is in `SoftFollow`, small changes inside the cone do not move the anchor; a new pose is sampled only after leaving the cone; grabbing freezes soft follow with `HoldPanelPose(true)`, while wrist tracking is always live. To pause updates of a world widget, use [World LOD](world-space.md#world-lod-and-performance); a panel's page tree is like an ordinary world widget: write its root to fill its parent.

<a id="xr-surface-component"></a>

## The surface component: plane, cylinder, mesh and stereo layer

`UDreamXRSurfaceComponent` provides a render target for a single widget tree and maps the result onto geometry according to the selected mode. `SetSurfaceSettings` validates the configuration; use `GetGeometry`, `GetInteraction`, `GetRenderTarget`, `GetStereoLayer` and `IsUsingStereoLayer` to inspect the result.

| Property | Default | Notes |
| --- | --- | --- |
| `Mode` | `Plane` | `Plane`, `Cylinder`, `StaticMesh`, `StereoLayer` |
| `Resolution` | `1024 × 512` | Render target pixel size |
| `Width` | `100` | Local width of the plane; arc length in cylinder mode |
| `CylinderArcAngle` | `60` | Cylinder arc angle in degrees |
| `bInteractive` | on | Whether the surface receives hits |
| `TraceChannel` | Visibility | Channel used for hit testing |
| `UpdateMode` | `Automatic` | `Automatic` refreshes live; `WhenRequest` waits for `RequestRedraw` |
| `LayerPriority` | `0` | Stereo layer priority |
| `bSupportsDepth` | off | Requests depth support from the compositor |

- **Plane and Cylinder** use local width and pixel resolution; a cylinder's width is arc length. You can start with `1024 × 512`, width 100 world units and a 60° arc, and focus on hits near the two horizontal edges.
- **StaticMesh** uses material slot 0. To make hits work, the mesh needs collision and UV0, enable **Support UV From Hit Results** in the host project, and match the collision channel to the world raycaster. A surface without usable UVs can still display the page; hits simply cannot get texture coordinates.
- **StereoLayer** uses the engine's world-locked quad when available; when no layer is available it falls back to a coincident plane, which still responds to input and displays the texture. `bSupportsDepth` only requests depth support from the compositor; actual occlusion and sorting are decided by the runtime, and must be verified on the target device.
- **Update modes**: use `Automatic` for live panels; with `WhenRequest`, call `RequestRedraw` after changing content. Moving only the host may reuse the previous image; a static target that does not redraw keeps stale hover and animation frames.

With `Mode` = `StaticMesh` and a material override enabled, at runtime the material instance is put into slot 0 of the static mesh component only while the game is running; in the editor slots are no longer temporarily replaced. A surface owns a single widget tree and render target; hit testing and widget-internal coordinates are both based on that target.

<a id="xr-pointer-component"></a>

## The pointer component: controller, fingertip, gaze

`UDreamXRPointerComponent` inherits `UDreamWorldSpaceRaycaster`; it is a world raycaster that, by the selected mode, shoots from the controller Aim, the index fingertip or the head gaze, or detects touch. Add it to the locally controlled Pawn.

A minimal verification scene can be set up like this: place a [world widget](world-space.md) with a button about 120 world units in front of the local player, add a visible click counter to the button, and keep the panel and the pointer on the same `TraceChannel` (Visibility by default). A world-space canvas accepts rays directly; a render-target panel also needs a collision surface on the Actor and a `UDreamUIRenderTargetInteraction`.

| `Mode` | Pose source | Trigger | Automatic ID when `PointerID = -1` |
| --- | --- | --- | --- |
| `Controller` | The selected controller's world-space Aim pose | `SetTriggerPressed` | Left 2000, right 2001 |
| `Fingertip` | Index fingertip, direction from `IndexDistal` to `IndexTip` | Penetrate the panel and withdraw | Left 2002, right 2003 |
| `Gaze` | HMD centre and direction | Stay on a widget for `DwellSeconds` | 2004 |

Defaults are `Mode = Controller`, `Hand = Right`, `PointerID = -1`. Additional pointers must use distinct IDs of at least 1000; a duplicate ID cannot take over an existing pointer. A ray occupied by an XR pointer is no longer used by mouse, touch or the general screen raycaster; a tracked pointer does not replace the ordinary world raycaster, so mouse and touch can still use it. `ProvidesDefaultWorldPointer` is `false`, so it does not replace the automatically created default world pointer; a custom general world raycaster can still replace the automatically created one.

| Property | Default | Purpose |
| --- | --- | --- |
| `Mode` | `Controller` | The three modes above |
| `Hand` | `Right` | Which hand for controller/fingertip |
| `PointerID` | `-1` | Automatically picks an ID from the table above |
| `RayLength` | `1000` | Reach of the controller or gaze ray, in world units |
| `HoverDistance` | `8` | Distance the short finger probe extends in front of the fingertip |
| `ProbeDepth` | `5` | How far behind the fingertip the probe starts |
| `PressDepth` | `0.15` | Depth the fingertip must pass the surface when pressing |
| `ReleaseDistance` | `0.6` | Distance the fingertip must back off in front of the surface when releasing |
| `DwellSeconds` | `0.85` | Actual time spent on a single widget before a gaze press |
| `HapticScale` | `1` | Scale of haptic output |

Common API: `SetPoseComponent`, `SetTrackingValid`, `RefreshPointer`, `SetTriggerPressed`, `Scroll`, `CancelPointer`, `GetPointerHit`, `GetDwellProgress`, `GetRayOrigin`, `GetRayDirection`, `OnPointerEvent`, `PressHaptic`, and `GetXRPointerID` to read the resolved ID. `RefreshPointer` samples immediately and returns whether an ID was acquired; the actual raycast happens on the next DreamGUI input frame.

**Pose and tracking.** The component samples the pose after the usual motion-controller tick and before the DreamGUI input frame; with no override set it queries the currently active UE XR system. For a motion controller in the Pawn, pass the pose component corresponding to the Motion Source (`LeftAim` or `RightAim`) to `SetPoseComponent`; its +X is the ray direction, and its origin is the ray start or fingertip position. An offset child component also works. Losing tracking on the parent motion controller cancels the pointer; for sources such as a tracked eye or a custom hand skeleton, the game needs to update the scene component in world space and pass confidence changes with `SetTrackingValid(false)` / `SetTrackingValid(true)`, because an ordinary scene component cannot report a frozen pose. Destroying the override cancels tracking; deliberately passing `null` restores automatic poses.

Automatic fingertip input requires a tracker that provides joint positions and reports both hands as tracked; with UE OpenXR, check the **OpenXRHandTracking** extension plugin and whether the runtime supports `XR_EXT_hand_tracking`. Head gaze works from the head pose alone; eye gaze needs the project to provide its own pose source. An ordinary scene component cannot report "tracking lost", so the game must also call `SetTrackingValid(false)` when the external source is unavailable.

**Contact and gaze.** The two contact thresholds (`PressDepth`, `ReleaseDistance`) prevent repeated clicks from small jitter near the surface. Fingertip dragging uses the plane captured at contact; the probe is a short directional ray, so point the fingertip into the panel, and fast movement that skips the whole probe range between two samples can miss. Distances scale with the game's world scale. Gaze presses and releases on the next raycast; to click a widget you need to keep looking at it during the release, and looking away re-arms it; `GetDwellProgress` returns 0 to 1, so you can draw a progress ring. The controller stays pressed between press and release; moving more than `DragThreshold` (default 1 world unit) along the pressed plane starts a drag, and nested render-target screens use their own canvas-space threshold. Scroll wheel X is horizontal, Y is vertical.

**Feedback and events.** The laser is drawn from `GetRayOrigin` to the point returned by `GetPointerHit`, or to `GetRayOrigin + GetRayDirection * RayLength` when nothing is hit. A hit on a wall returns a hit with an empty widget; a nested surface returns physical world coordinates and the widget inside the texture. Bind `OnPointerEvent` and check `EventType`, `UserIndex` and `PointerID` to know what was actually dispatched. Assign a short `PressHaptic` asset and `HapticScale` to the selected hand; haptic output depends on the runtime and device.

<a id="enhanced-input"></a>

## Connecting Enhanced Input and desktop verification

OpenXR projects in UE 5.8 drive the trigger through Enhanced Input. A minimal working wiring:

1. Create two Boolean Input Actions in the game's `Content` (for example `IA_UI_Left`, `IA_UI_Right`) and an Input Mapping Context (for example `IMC_UI_XR`), map the actions to the digital trigger key of the controller under test, and use an ordinary hold-style button so the action covers the whole press.
2. In **Project Settings → Engine → Enhanced Input**, enable **Enable Default Mapping Contexts**, add the context to **Default Mapping Contexts**, and enable **Add Immediately**, so the UE OpenXR input plugin can see these bindings while building its action sets and the local player also activates it. Restart the XR session after changing bindings; when the game manages session creation itself, add this context when attaching session mappings and activate it on that player's Enhanced Input subsystem.
3. Add the other hand's component to the same Pawn, wiring each action only to the matching hand's component. Keep one path per trigger — mapping the same trigger to a simulated mouse click as well drives the game's mouse input too.

| Action event | Call on the matching pointer |
| --- | --- |
| Started | `SetTriggerPressed(true)` |
| Completed | `SetTriggerPressed(false)` |
| Canceled | `CancelPointer()` |
| Axis2D stick action, Triggered | `Scroll(Axis * StepsPerSecond * DeltaSeconds)` (after the dead zone) |
| Stick returns to centre | `Scroll((0, 0))` |

A desktop check needs no headset: attach a scene component to the locally controlled Pawn, make its local +X point at the button, call `SetPoseComponent` with that component on Begin Play, and bind a spare keyboard key to the same press action. Once running, check `IsPointerTracked` and `GetPointerHit`: aim, press, release; the counter advances once, and an ordinary mouse click does not generate a second event under the XR ID. These checks cannot replace tracking and compositor behavior on a headset.

<a id="input-ownership"></a>

## Input ownership, cancellation and tracking loss

Each ID belongs to only one pointer per player. Losing tracking, disabling the component or calling `CancelPointer` unregisters that pointer: balances incomplete presses, ends drags without triggering a release (no Drop is produced), exits hover, and discards pending edge events and scroll; the other hand stays active. `SetTrackingValid(false)` keeps the pointer off until the source is valid again; after a one-off cancel, the next tracked frame allows hovering again. When the game switches between controller and hand tracking, disable the source not in use to avoid two independent selections.

**Expected behavior of cancellation and re-entry** (the automation `DreamGUI.XRPointer.` drives scene components without a headset): with both hands pressing two buttons, release one and scroll with the other; during a drag, calling `SetTrackingValid(false)` should produce one Up and one EndDrag, no Click or DragDrop; after tracking recovers, hover resumes without replaying trigger events; waving the fingertip back and forth within the surface contact band should produce only one click; a brief dwell, looking away, then dwelling again for twice the threshold time should also produce only one click. Repeat these steps on a device for real tracking loss.

<a id="stereo-depth-fallback"></a>

## Stereo rendering, depth and fallback

The native world renderer and the compositor layer take different submission paths. DreamGUI's view extension draws each eye once. Under Instanced Stereo the engine can instance the scene, while the UI still records each view separately; on packaged targets or Mobile Multi-View texture arrays, the extension isolates the currently active eye before sampling the background, resolving UI MSAA or encoding HDR. Depth uses the raw render rectangle, output uses the actual output rectangle; each eye copy increases bandwidth and temporary storage. Each eye uses its own depth and viewport.

The extension requires a readable, resolved color target, and texture arrays must be able to bind slices individually. Targets that fail the check are skipped with a warning to protect the other eye; missing readable depth and depth auxiliary data make the UI lose scene occlusion. If the extension cannot draw on a device, compare the `UERenderer` backend or a plane surface as a fallback. Before enabling a configuration in the game, check both eyes separately on the actual headset. A `StereoLayer` surface also has a coincident plane as fallback when no stereo layer is available; `bSupportsDepth` only requests depth and does not guarantee occlusion.

<a id="project-setup-and-validation"></a>

## Project setup and device validation

**The project must have XR set up first.** `DreamGUIXR` does not enable OpenXR or any vendor plugin for the project. The project needs at least the engine's OpenXR plugin, the runtime/driver and vendor plugin for the headset in use, and Enhanced Input; hand tracking needs the `OpenXRHandTracking` extension plugin and runtime support for `XR_EXT_hand_tracking`, and eye gaze needs the project's own pose provider. Enabling DreamGUIXR in a desktop project does not create pointers automatically, nor does it enable these plugins.

**Development test panel.** Use a dedicated test map, or a minimal test host with `/Engine/Maps/Entry`. Pass `-game -DreamXRSmoke` to an editor build to launch it; a dedicated Development package can enable it in `Config/DefaultEngine.ini`:

```ini
[DreamGUI.XRSmoke]
Enabled=True
```

This optional scene provides its own camera and world canvas and uses a local view target; it exists only in Development and is disabled in Shipping — do not leave it in a production project. On an XR device you can use controller Aim and a one-second head-gaze dwell; trigger input depends on whether the host mapped the Oculus Touch trigger keys. For desktop simulation use `-game -NoHMD -DreamXRSmoke`, with arrow keys turning the camera; `-DreamXRSmokeCapture` requests a screenshot of the desktop preview after the second report and exits after the next report. It does not capture the tracked headset. The log category `LogDreamXRSmoke` records whether stereo and tracking are available, the trigger/gaze sources, cumulative hit and click counts, and the average application frame interval; device evidence should include `stereo=1 hmdTracked=1 preview=0` and verify clicks from each expected source. The launch event alone does not prove these checks passed.

**Verification scope.** The official release target is UE 5.8 on Win64; Android arm64 and Quest 3 have only Development build smoke records, and Shipping and full automation are unverified. The XR-related automation filters `DreamGUI.XR.` and `DreamGUI.XRPointer.` drive input with scene components when no headset is present, and compositor pixel tests require a real RHI; none of them replaces measurement of tracking and compositor behavior on a device. `Tools/Tests/Test-DreamGUIQuestPackage.ps1` only performs static checks on the APK file (signature, name, Activity, manifest, arm64 libraries, embedded game data) and does not connect to a device.

When building a Quest test host, the project needs OpenXR, **Start in VR**, arm64, Vulkan and **Package for Meta Quest**, with a separate application ID and a single APK containing the game data; before installing, run the script above for a read-only check, then test with Link disconnected.

Device acceptance should cover at least:

| Configuration | Checks |
| --- | --- |
| PC OpenXR, Instanced Stereo off/on | Look outward from the edge of a physical occluder; text, walls and ray hit points agree in both eyes; repeat at two screen percentages |
| Android Vulkan (Quest), Mobile Multi-View off/on | Check the per-eye slices, depth and fallback plane, inspect rejected targets in the device log, and measure frame time |
| Two controllers | Drag mutually independent widgets at the same time; after interrupting tracking, releasing and recovering, there should be no pending clicks, captured items or stale hover |
| Wrist and hand tracking | Turn the wrist past both thresholds, move the hand away, recover tracking, and check the first press |
| Quad layer | Confirm the runtime created the layer, the fallback plane causes no ghosting, and the hit plane stays aligned when the parent moves |

When recording results, also note the headset, runtime, RHI, refresh rate, pixel density, anti-aliasing and thermal state; at 90 Hz the whole application has an 11.11 ms budget per frame — compare GPU and CPU separately and report dropped frames. For the remaining project setup see [Packaging, platforms and known limits](../troubleshooting/platforms.md); for the world widget itself see [Spatial UI, world space and screen markers](world-space.md).
