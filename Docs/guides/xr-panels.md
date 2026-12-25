---
title: Spatial panels and stereo output
description: Show a DreamGUI page at a fixed location, within reach of a tracked hand, on a curved surface or in an XR compositor. Verify the two eye images separately.
---

## Pick the host

All four hosts take a DreamGUI widget class. A page authored in [the designer or .dui](../getting-started/workflow.md)
can be used unchanged when its root fills the host. Add `DreamGUIXR` to a game module that uses the XR components
from C++. This runtime module ships with DreamGUI. It uses UE tracking interfaces, creates no automatic pointers
and does not enable OpenXR, a headset driver or a vendor plugin in a desktop project.

| Intended result | Component and settings |
| --- | --- |
| Instrument mounted on a vehicle, wall switch | [Dream World Widget](../concepts/world-space.md) with the desired render backend |
| Inventory left in the world where it opened | `UDreamXRPanelComponent`, Floating |
| Menu that comes back into view when the player turns away | `UDreamXRPanelComponent`, SoftFollow |
| Watch that appears on turning the wrist | `UDreamXRPanelComponent`, Wrist |
| Curved dashboard or a physical mesh with a UI material | `UDreamXRSurfaceComponent`, Cylinder or StaticMesh |
| Independent world-locked compositor quad | `UDreamXRSurfaceComponent`, StereoLayer |

Use [XR pointers](xr-input.md) for controller Aim, touch and gaze. Test on a local pawn. A panel visual and an
input ray are separate components. A single page instance services both eyes.

## Place a floating menu

1. Add **DreamUI XR Panel** as a movable child of an actor in the level. Pick the widget class and set
   `Placement = Floating`, `DistanceMetres = 1.2`, `WidthMetres = 0.65`. A zero width keeps the component scale.
   Physical sizes use the world's WorldToMeters setting.
2. With XR tracking, leave the view source unset. To preview on desktop, pass a camera or another scene component
   to `SetViewSource`. The viewing ray is local +X. Set a source outside the panel's own subtree.
3. Open the menu with `SetPanelOpen(true)`. Turn 45 degrees. The menu stays at its world anchor.
   `RecenterPanel` finds a new pose in front of the view. Closing hides and deactivates the page.
4. Try SoftFollow. Small changes within the cone leave the anchor alone. On leaving it, the component samples one
   target and interpolates to that pose over approximately `FollowSeconds`. Pair `HoldPanelPose(true)` on grab
   with false on release **and cancellation** to keep a dragged item still.

In World placement the component respects its authored transform. Keep that mode for a stationary object
that does not need head tracking. Ordinary world widgets can also use [distance LOD](world-performance.md).

## Raise a watch

Use Wrist, choose a hand with `bRightWrist`, and set a small physical width such as 0.12 metres.
For automatic tracking the runtime must supply the wrist joint. Alternatively pass a tracked component with
`SetWristSource`. For a skeletal socket, attach a scene component there and pass that component.
`WristOffset` rotates the dial to account for the tracked joint's axes. Its translation is in metres.

The panel's local Y is across, Z is up and +X points away from the reader. On entering the viewing cone both the
view direction and the dial axis must align with the line from the eye to the watch. The exit angle is wider by
`WristHysteresisDegrees`. The defaults are 45 degrees in and 55 degrees out. Toggle
`bGateWristByFacing` to inspect placement. Observe `OnPresentationChanged` when the watch appears or disappears.
Loss of tracked pose hides it. A generic transform supplied by the game carries no tracking confidence, so the
game should close a watch on loss of that external source.

## Draw to a surface

An XR surface owns a single widget tree and render target. `SetSurfaceSettings` validates the configuration.
Use `GetGeometry`, `GetInteraction`, `GetRenderTarget` and `IsUsingStereoLayer` to inspect the result.

- Plane and Cylinder take a local width and pixel resolution. A cylinder's width is arc length. Start with
  1024 × 512, width 100 world units and an arc of 60 degrees. Check hits near both horizontal edges.
- StaticMesh uses material slot 0. For hits, use a mesh with collision and UV0 and enable **Support UV From Hit Results**
  in the host project. Check its collision channel against the world raycaster. A surface without usable UVs can
  still display the page.
- StereoLayer uses an engine world-locked quad when available. A coincident plane continues to answer input and
  displays the texture if no layer is available. `bSupportsDepth` requests depth support from the compositor.
  Actual occlusion and ordering depend on the runtime. Verify them on the intended device.
- Use Automatic for a live panel. With WhenRequest, call `RequestRedraw` after changing content. Moving the host
  alone can reuse the previous image. A static target will also retain stale hover and animation frames unless redrawn.

## Render the two eyes

The native world renderer and compositor layers use different submission paths. DreamGUI's view extension draws
once per eye. In Instanced Stereo the engine can instance the scene while UI still records each view separately.
For packed targets or a Mobile Multi-View texture array, the extension isolates the active eye before sampling the
backdrop, resolving UI MSAA or encoding HDR. Depth uses the raw rendered rectangle. The output uses the actual
output rectangle. Each eye copy adds bandwidth and temporary storage.

The extension requires a readable, resolved colour target and a separately bindable slice for arrays. A target
that fails those checks is skipped with a warning to protect the other eye. Missing readable depth and depth
auxiliary data leave the UI without scene occlusion. Compare the UE renderer backend or a plane surface on devices
where the extension cannot draw. Inspect both eyes on an actual headset before enabling a configuration in a game.

## Launch the development test panel

Use a dedicated test map or the minimal [test host](../tools/tests.md#the-test-host) with
`/Engine/Maps/Entry`. Pass `-game -DreamXRSmoke` to an editor build or add the following to
DefaultEngine.ini for a dedicated Development package.

```ini
[DreamGUI.XRSmoke]
Enabled=True
```

This opt-in scene supplies its own camera and world canvas. It takes the local view target. Leave it
off in a production project. The subsystem is disabled in Shipping. An XR device gets controller Aim
and one-second head-gaze dwell. Trigger input depends on the host mapping the corresponding Oculus
Touch trigger keys. Point at LEFT, GAZE or RIGHT, wait for the fill, look away and return.
The selected tile changes colour and increments its counter exactly once per dwell.

For a desktop simulation use `-game -NoHMD -DreamXRSmoke`. The arrow keys turn the camera.
`-DreamXRSmokeCapture` additionally requests a screenshot of this **desktop preview** after the second
report and exits the game process after the next report. It does not take a screenshot of a tracked headset.
The log category `LogDreamXRSmoke` records stereo and tracking availability, trigger or gaze source,
cumulative hit and click counts, and average application frame interval. The timing includes the whole
application. For device evidence look for `stereo=1 hmdTracked=1 preview=0`, then verify a click from
each intended source. A launch event alone establishes none of those checks.

For an Android test host enable OpenXR, Start in VR, arm64, Vulkan and **Package for Meta Quest** in the
host. Use a separate application ID and a single APK with game data inside. A file-only check is available
before installation.

```powershell
pwsh -NoProfile -File Tools/Tests/Test-DreamGUIQuestPackage.ps1 -Apk '<path to development APK>' -Package '<test application id>'
```

The check reads the package signature, name, activity, manifest, arm64 libraries and embedded game data.
It never contacts a device. Restore the regular host settings before running the desktop automation suite.

## Verify a device build

Run the `DreamGUI.XR.` and `DreamGUI.XRPointer.` automation filters. The synthetic pixel fixture needs a real RHI.
It renders two different eye colours, tests edge isolation and samples depth in packed and array layouts.
The input fixtures use scene components. Neither test substitutes for tracking or compositor measurements.

| Configuration | Acceptance checks |
| --- | --- |
| PC OpenXR, Instanced Stereo off and on | Look past each edge of a physical occluder. Text, the wall and the ray hit agree in both eyes. Repeat at two screen percentages. |
| Standalone Android Vulkan, Mobile Multi-View off and on | Verify both eye slices, depth and the fallback plane. Inspect the device log for rejected targets. Measure frame time on the device. |
| Both controllers | Drag independent controls simultaneously. Break tracking, release, then return. No pending click, captured item or stale hover remains. |
| Wrist and hand tracking | Turn the wrist through both thresholds, remove the hand, restore tracking and check the first press. |
| Quad layer | Check the runtime creates a layer, the fallback plane does not double the image, and moving the parent keeps the hit plane aligned. |

Record headset, runtime, RHI, refresh rate, pixel density, antialiasing and thermal state alongside the timing.
At 90 Hz the whole application has 11.11 ms per frame. Compare GPU and CPU separately and report dropped frames.
