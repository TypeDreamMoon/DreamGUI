---
title: Spatial interaction zones
description: Place a clickable label or widget Blueprint on a moving object, respond to pointer input and offer actions at a surface hit.
---

Use **Dream Spatial Interaction** for a set of individually clickable panels on one actor. For example, a machine can
have a power button, a display authored in `.dui` and a paint menu on its casing. The component creates world widgets
when play begins. The level stores the zone settings and widget classes.

Use [3D Designer](../tools/spatial-designer.md) to edit anchors in the Level Editor. To move a label clear of
other labels as the camera turns, combine the zone with [callout placement](spatial-callouts.md).

## Place a button

1. Add **Dream Spatial Interaction** to an actor. Attach it to the mesh to follow, or set **Target Component**
   explicitly. With neither set, the component uses the actor's root, falling back to itself.
2. Add a **Zones** entry. Set **Id** to `Power`, **Label** to `Start` and **Action** to `StartMotor`.
   Give each zone a distinct, nonempty ID. The first valid entry for an ID owns the panel.
3. Set **Size** to `(200, 64)` and **Anchor → Scale 3D** to `(0.1, 0.1, 0.1)`. With a unit-scale parent,
   this gives a 20 × 6.4 cm button. Its centre is the anchor, local +Y is right, +Z is up and −X faces the viewer.
   Place it just clear of the surface. For a switch on a moving handle, enter its socket or bone name on the anchor.
4. Leave **Widget Class** empty for the built-in button. **Color** sets its background. **Label Font** applies to
   built-in labels and menu rows. Choose a font covering each language you ship. Keep labels short so they fit on
   one line. Longer captions use an ellipsis.
5. Bind **On Zone Activated**. Switch on the action name to start the motor, then call **Set Zone Appearance**
   with ID `Power`, a new label and a new colour. An empty action defaults to the zone ID.

To use a full widget instead, choose the compiled DreamGUI widget Blueprint in **Widget Class**. This includes a
Blueprint with a [`.dui` source](../language/index.md). Give its content root `: Fill` so it follows the zone size.
Use **Get Zone Widget** and cast the result to that class to update it. The class controls its own text, colours and
child events. The zone receives events at the root, including those that bubble up from children. A child control
that consumes a click can handle its own command without also activating the zone.

## Offer a choice

For a paint selector, set **Context Actions** to two entries with IDs `Ocean` and `Coral`. Give each a localized
label and a colour. Right click, hold, or call **Show Zone Context** to open the choices beside the button. The
menu follows the panel. Set **Context on Left** on a zone to open its menu on the left (local −Y) and
**Context Close Label** on the component to customize the final **Close** row. This row dismisses the menu without
issuing a command.

| Event | What the listener receives |
| --- | --- |
| **On Zone Hover Changed** | Zone ID, enter or exit flag and pointer data |
| **On Zone Activated** | Zone ID, primary action name and pointer data |
| **On Zone Held** | Zone ID, primary action name and pointer data when the input user's long-press threshold is reached |
| **On Context Action** | Zone ID, selected action including its ID, label and linear colour, and pointer data |

A drag that has already started prevents the long press. Releasing after a long press does not also fire the zone's
primary command. The menu closes before **On Context Action** runs, so the handler can open the next menu. Apply
the chosen colour or command to the game object in that handler.

To open the same menu on bare geometry, run a gameplay trace and pass the blocking hit and choices to **Show
Context at Hit**. Keep the hit or material slot in the calling Blueprint if the handler will need it. This menu
reports an empty zone ID. It follows the hit component or bone, faces along the impact normal and starts 0.5 cm off
the surface. **Surface Menu Scale** sets centimetres per design unit. A missing target, a penetrating start, an
invalid normal or a list with no usable IDs fails without replacing the existing menu. Each component owns one menu.
Call **Dismiss Context** to close it explicitly.

## Update zones at runtime

C++ projects add `DreamGUIExtensions` to the module dependencies and include
`Extensions/DreamSpatialInteractionComponent.h`. Here `Spatial` is the actor's interaction component and `Mesh`
is the target scene component.

```cpp
Spatial->TargetComponent = Mesh;
FDreamSpatialZone Paint;
Paint.Id = TEXT("Paint");
Paint.Label = NSLOCTEXT("Workshop", "Paint", "Paint");
Paint.Anchor.SocketName = TEXT("PaintPoint");
Paint.Anchor.Scale3D = FVector(0.1);
auto& Ocean = Paint.ContextActions.AddDefaulted_GetRef();
Ocean.Id = TEXT("Ocean");
Ocean.Label = NSLOCTEXT("Workshop", "Ocean", "Ocean");
Ocean.Color = FLinearColor(0.015f, 0.24f, 0.48f);
Spatial->UpsertZone(Paint);
```

- **Upsert Zone** adds or replaces one entry by ID. **Remove Zone** releases its panel. Use **Set Zone Enabled**
  to leave the panel visible while disabling input. **Set Zones Visible** hides or shows the group and closes any
  open menu when hiding it.
- The component resolves [anchors](spatial-anchors.md) after physics. A missing socket or unavailable surface hides
  the panel until it resolves again. Changing an anchor directly takes effect on the next tick. **Set Zone World
  Transform** converts a world pose back to the existing attachment and updates live panels.
- After editing the array, widget classes, labels or font directly, call **Refresh Zones**. It preserves existing
  instances with the same ID and class, closes a zone menu and coalesces nested refresh requests until the next tick.
  Deactivation and teardown release the generated panels. Dedicated servers create none.
- **Hit Test Zones** returns the nearest enabled, visible rectangle along a world ray, within the supplied range in
  centimetres. It ignores scene occlusion and child visual shapes. Use the normal DreamGUI world raycaster for
  pointer delivery and the [surface picker](spatial-anchors.md#pick-with-a-pointer-or-aim-ray) for mesh triangles.
- Each zone owns a world canvas. Use [spatial layouts](spatial-layouts.md) for placement and consult
  [world performance](world-performance.md) before adding large populations of passive markers.
