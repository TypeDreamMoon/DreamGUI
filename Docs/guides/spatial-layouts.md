---
title: Spatial layouts
description: Arrange DreamGUI interaction zones on a grid, an arc, a sphere, a helix, a spline or a mesh. Preview all placements and apply them together.
---

## Make a curved menu

Add a **Dream Spatial Interaction Component** to an actor. Give it five zones with distinct IDs and
assign a label and action to each one. Place the actor at the centre of the viewing arc. The viewer
looks along the target's local +X axis.

In **DreamGUI 3D Designer**, select the actor and expand **Arrange all zones**. Choose **Cylinder**
and enter the values below. **Preview** shows guides in the level viewport, **Clear preview** removes
them, and **Apply to all** writes the placement in a single undo transaction.

To arrange the same menu in Blueprint, use the nodes under **DreamGUI → Spatial → Layout**.

1. Make a **Dream Spatial Layout Settings** value. Choose **Cylinder**, set **Radius**
   to 480, **Start Angle** to −60 and **Sweep Angle** to 120. Leave **Columns** at zero for one row.
2. Call **Compute Spatial Layout** with the component and those settings. Draw a debug point at
   each returned world location. The middle panel is 480 cm ahead of the target and the two end
   panels are 60 degrees to either side.
3. Call **Apply Spatial Layout** with the same inputs. Branch on its return value. On failure,
   display **Out Error**. A projection error such as `Zone [3]` identifies the fourth array entry.

Both calls use the component's existing `Zones` array in order, including disabled zones. Give each
zone a unique nonempty ID so the interaction component can display it. Apply replaces the anchors
together and refreshes the component. It keeps each zone's world scale, size, ID, widget, label,
colour, actions and enabled state. Applying a new layout replaces previous socket, bone and surface bindings.

## Choose a shape

A panel's front is −X, its right is +Y and its top is +Z. **Flip Facing** turns it around its own
up axis. Except on a spline, **Center** is an offset in centimetres along the resolved target's
unscaled axes and **Rotation** turns the layout around that centre. At placement time radius and
spacing are world centimetres, even on a scaled target. Spacing measures centre to centre.
Allow room for the scaled zone widths and heights.

| Layout | Placement and facing |
| --- | --- |
| Grid | Rows descend along −Z. Columns run along +Y. Spacing X and Y set the two pitches. A short last row stays centred. |
| Radial | An upright menu in the YZ plane. Zero degrees is +Y and 90 degrees is +Z. All panels face −X. |
| Cylinder | Each row wraps around Z from +X toward +Y. Panels face the axis. Spacing Y sets the row pitch. |
| Sphere | Rows span the specified Latitude Span about the equator. Each row spans the horizontal arc. Panels face the centre. |
| Helix | Panels face the Z axis and climb by Spacing Y per step. A 720 degree sweep makes two turns and includes both ends at different heights. |
| Spline | Samples by distance along a spline. Panel right follows the tangent. Center offsets each point in the spline frame and Rotation adjusts its panel locally. |
| Mesh Surface | Projects the grid along its +X axis. Panels face the incoming ray and follow the surface normal. |

**Columns** at zero chooses the ceiling of the square root of the zone count for grids, mesh
projection and spheres. Cylinders default to one row. Each curved row spreads its own entries across
the arc. Negative sweeps reverse the order. Open arcs include both endpoints and a single entry sits
at the midpoint. Full circles and closed splines omit the repeated endpoint. Use a latitude span
strictly between 0 and 180 degrees for a sphere with multiple rows.

## Attach to a spline or mesh

For a spline, set the interaction component's **Target Component** to the spline itself to keep
each anchor attached at its sampled distance. Reapply after changing the spline length to distribute
the zones evenly again. A spline needs at least two points and a positive length.

For a rigid surface, set **Target Component** to the static mesh component. Start with a grid
smaller than the visible face. Each ray travels from half **Projection Range** behind a cell to
half that distance in front. It takes the nearest triangle and moves **Surface Offset** centimetres
toward the incident side along the normal. The default clearance is 1 cm. Flipping a panel leaves
the clearance on the same side.

- With no **Surface Snapshot**, projection reads resident, CPU-accessible LOD 0 once per layout call.
  Enable **Allow CPU Access** on the mesh for cooked builds.
- For a procedural surface, construct a `Dream Spatial Surface Snapshot` and call **Build Triangles**
  with local vertices and zero-based index triples. Set **Surface Snapshot** to that object. You can
  also cache a static LOD with **Build Static Mesh**. Supply **Surface** when the snapshot is local
  to a separate mesh component. Otherwise its coordinates are local to the interaction target.
- A same-target hit stores the three triangle positions and barycentric weights. It follows rigid
  component motion. Rebuild the snapshot and reapply after changing the geometry.

An explicit spline or surface takes precedence. Without one, the layout uses a compatible target
or the first compatible component on the owner. With multiple candidates, set the source explicitly.
When a separate component supplies a spline or mesh, the result is baked relative to the interaction
target. Moving that separate source requires another apply.

## C++ and undo

Include `Extensions/DreamSpatialLayout.h` from the `DreamGUIExtensions` module. This example takes a
component with existing zones.

```cpp
bool ArrangeMenu(UDreamSpatialInteractionComponent* Menu, FString& Error)
{
    FDreamSpatialLayoutSettings Settings;
    Settings.Layout = EDreamSpatialLayout::Cylinder;
    Settings.Radius = 480.;
    Settings.StartAngle = -60.;
    Settings.SweepAngle = 120.;
    return UDreamSpatialLayoutLibrary::ApplySpatialLayout(Menu, Settings, Error);
}
```

Use the game thread and 1–4096 zones. Every previous anchor must resolve so its scale can be
preserved. Invalid settings, an unavailable source or any missed ray leave all anchors unchanged.
A failed C++ preview also leaves the previous output array intact. For an editor action, start
an `FScopedTransaction`, call `Modify()` on the transactional component before applying, cancel
on failure and notify the editor of the `Zones` change on success.
