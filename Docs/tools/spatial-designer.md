---
title: DreamGUI 3D Designer
description: Place world widgets and interaction zones in a level, edit their anchors with the viewport gizmo, preview a layout and open the source Widget Blueprint.
---

Open **Window → DreamGUI 3D Designer** in the Level Editor. Select one unlocked actor with a root
component, outside play mode. The tab edits that level instance. Save the level to keep its changes.

Before play, the level stores [zones](../guides/spatial-interaction.md) on a component. Each zone combines
an [anchor](../guides/spatial-anchors.md) and the widget shown there. Use [layouts](../guides/spatial-layouts.md)
when you need several zones at regular intervals.

## Place the first button

1. Select a mesh actor. Choose **+ Interaction** to attach a spatial interaction component with one zone.
   The new zone starts at the target origin. Turn on **X-ray** if the mesh covers it.
2. Click the zone in the viewport or pick it by ID from the tab's component menu. **F** frames it.
   The selected outline turns gold. The short line from the centre points out of the front (local −X).
3. **Ctrl-click** a visible surface to place the zone one centimetre above it. Use **W**, **E** and **R**
   to translate, rotate and scale. Local Y is width and Z is height. The gizmo edits the anchor,
   so moving the actor still carries its zones with it.
4. Expand the zone in Details. Give it a unique **Id**, a **Label** and an **Action**. If Action is
   empty, it uses the ID. Set **Size** in centimetres before scale. Add **Context Actions** for
   the runtime context menu. The built-in button needs no widget asset.
5. Turn on **Zone preview** to see the selected button or assigned Widget Class in the level.
   This creates a temporary editor host. Use Play to check pointer routing, actions and occlusion.

**+ Zone** appends a new button. **Duplicate** copies the selected zone's settings, issues a new ID
and offsets it along its right edge. **Remove** deletes the selected array entry. Undo and redo use
the level editor's transaction history. A complete gizmo drag is one edit.

## When a component is read-only

The tab and viewport follow Level Editor permissions. A placed component inherited from a Blueprint
with **Editable When Inherited** disabled stays read-only. Edit it in the parent Blueprint. If a
construction script creates the component or assigns **Zones**, change that script to keep your
edits through the next reconstruction. When only specific properties are assigned by the script, the
other editable properties remain available. A native component exposed as a visible property can
still be edited even when the pointer itself is read-only.

## Pick an attachment

The target is the component's **Target Component**, its attach parent, the actor root or the component
itself, in that order. This target is shared by all zones on the component. Use a separate interaction
component if a second group needs another target.

| Gesture or setting | Result |
| --- | --- |
| Ctrl-click | Trace the Visibility channel with complex collision. Align the front with the hit normal and update the current anchor's offsets. Clicking another actor does not reparent the zone. |
| Ctrl-Shift-click | Pick a triangle on the target static mesh's CPU-readable render LOD 0 and store its three local vertices and barycentric position. This rigid anchor follows the mesh component without requiring collision. |
| Component | Follow the target or a named socket or bone. |
| Spline | Resolve a distance along the target spline. |
| Triangle | Use three stored positions local to the target. |
| Static Mesh Triangle or Skinned Triangle | Follow the specified render LOD, triangle and barycentric coordinates. Check these again after changing mesh topology. |

The viewport uses the same resolved frames as the interaction component. An unresolved zone can still
be chosen from the component menu to repair the target or anchor. Empty IDs and repeated IDs should be
fixed before play. **Labels** shows names, scaled dimensions and camera distance. **X-ray** draws
and picks the outlines through other geometry. Neither setting changes game rendering or input.

## Arrange a group

Expand **Arrange all zones**, choose the layout and adjust its settings. **Preview** draws green
guides for the whole array in order. The tab also fits the candidate frames into an oblique view.
The selected frame is gold and each short centre line points out of the panel. This view uses
the target axes, so it stays readable when the level camera looks along a row or through a wall.
Preview again after changing settings or moving the target.
**Clear preview** removes the guides. **Apply to all** replaces the anchors together, preserving
the zone data and world scale. A failed projection leaves the existing anchors in place.

- **Grid** uses columns and spacing. **Mesh Surface** projects the grid along target +X. Adjust
  projection range and surface offset to reach the mesh and clear its faces.
- **Radial**, **Cylinder**, **Sphere** and **Helix** use radius, start angle and sweep. A full
  circle skips the repeated endpoint. Flip Facing turns the panels around.
- **Spline** uses the target spline or one on the owner. The mesh projection can also use a mesh on
  the owner. When several are available, set the interaction target explicitly.

## Edit an existing world widget

Select its actor and choose **Edit component** under the world widget in the component menu.
The ordinary Level Editor gizmo controls that component. Its Details view exposes Widget Class,
Use Design Size, Draw Size, Pivot, Backend and sorting. The outline follows the loaded root's actual
transform and pivot, including an off-centre pivot.

**Open Widget** opens the assigned Widget Blueprint in the [widget designer](designer.md).
This changes the shared class when you save the asset. Native classes and the built-in zone button
have no Blueprint to open. A widget whose hierarchy is owned by a `.dui` file keeps the usual
source-file editing rules.
