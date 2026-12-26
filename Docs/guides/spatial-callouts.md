---
title: Spatial callouts
description: Keep labels clear of other panels, group nearby targets and draw solid or dashed leaders on a shared canvas.
---

Use `UDreamSpatialCalloutSolver` for a set of projected points in the same view, such as parts on an
exploded model. Your application supplies visible targets, measured label sizes and any occlusion
results. The solver returns label rectangles and leader geometry. You own the widgets, their text
and their interaction. For passive markers with automatic projection and page pooling, see
[managed markers](../concepts/screen-space-markers.md#managed-markers).

## Set up a view in Blueprint

1. Use **Construct Object from Class** to create a **Dream Spatial Callout Solver**. Keep it in a
   variable on the view. Use a different solver for each local player.
2. On the player's screen root canvas, call **Project World to Anchored Position** for each target.
   Skip failed projections, including points behind the camera. Successful positions are in canvas
   units from the centre, with positive Y up. Assign each point a stable integer `Id` and a `Size`
   large enough for the final label, including any cluster count.
3. Build `SafeRect` with **Make Box 2D**. For a centred 1,920 × 1,080 canvas with a 24-unit margin,
   use minimum (−936, −516) and maximum (936, 516). Add existing panels to `Reserved` in these
   same coordinates. Update both when the view changes.
4. Pass the array, settings and frame time in seconds to **Solve** once per view. For each returned
   `Id`, set its centre-anchored widget's anchored position to `Center`, apply `Size` and `Opacity`,
   and display `Count` if greater than one. Hide widgets for IDs missing from the result.
5. Give a centred widget behind the labels its own untextured [World Batch](world-performance.md).
   Call **Make Leader Items** on the solver with a positive thickness, a visible tint, a zero origin
   and **Flip Y** off. Call **Clear Items** if the item count shrinks, then **Set Items**.
   The batch updates matching IDs and retains missing IDs until you remove them.

If the source uses top-left coordinates with Y down, keep every solver input in that space.
To draw on a centred batch, pass half the canvas size as `Origin` and enable `bFlipY`. Apply the
same conversion to label centres when writing them to centre-anchored widgets.

## Placement rules

- Larger `Priority` wins, then smaller `Id`. For duplicate IDs the first eligible entry in this order
  wins, with ties resolved in input order. Give a selected item higher priority to protect its space.
- The first choice is `Anchor + PreferredOffset`. The solver tries reflected offsets and nearby
  positions, keeping each rectangle inside `SafeRect` and clear of its own anchor. `Padding` separates
  labels from one another and from reserved areas. Shrink `SafeRect` for an outer margin.
- A retained label tries its previous position relative to the current anchor first. `Response`
  controls exponential smoothing of centre and opacity. Set it to zero for immediate motion.
  A damped position that collides snaps to its clear destination. Call **Reset** on a camera cut.
- The solver checks at most 16 positions per label and drops a label when none fits. A spatial grid
  limits rectangle checks to nearby occupants, with large reserved panels tested separately.
  Leaders run from `Anchor` through `Elbow` to `Port` on the label boundary. They can cross other
  leaders or reserved areas. Draw them behind labels and panels.

## Distance, visibility and groups

| Setting | Effect |
| --- | --- |
| `bClampOffscreen` | Intersects the ray from the safe centre to the projected point with the safe edge and sets `bOffscreen`. Disable to discard these targets. |
| `CompactDistance` | At or beyond this distance use `CompactSize`. Use `bCompact` to switch the widget to an icon or short text. Zero keeps full detail. |
| `MaxDistance`, `FadeDistance` | Fade over the last `FadeDistance` units, then drop the label at `MaxDistance`. Zero maximum disables both. Use the same units as the input `Distance`. |
| `OccludedOpacity`, `bDashOccluded` | If a supplied `bOccluded` is true, multiply opacity and optionally dash the leader. Zero opacity removes the target before packing. |
| `ClusterRadius` | With a positive radius in design units, merge into the first placed representative of the same non-empty `Group` within range of its displayed anchor. The representative keeps its own data. |

A cluster counts its representative. Members do not extend the radius. A cluster can therefore
split as the view moves. To show one member separately, clear its `Group` before solving.

## C++ integration

Add `DreamGUIExtensions` to your module dependencies. Retain a
`UPROPERTY(Transient) TObjectPtr<UDreamSpatialCalloutSolver> Solver;` on the view owner and assign
`Solver = NewObject<UDreamSpatialCalloutSolver>(this);` when creating the view. This helper shares
one guide across all the labels and returns their placements to the caller.

```cpp
#include "Extensions/DreamSpatialCallouts.h"

TArray<FDreamSpatialPlacement> UpdateCallouts(UDreamSpatialCalloutSolver& Solver,
    UDreamWorldBatch& Lines, const TArray<FDreamSpatialCallout>& Inputs,
    const FDreamSpatialCalloutSettings& Settings, float DeltaSeconds)
{
    auto Placed = Solver.Solve(Inputs, Settings, DeltaSeconds);
    FDreamWorldGuide Guide;
    for (const auto& Label : Placed)
    {
        Label.AppendLeader(Guide, 1.5, FColor::White);
    }
    if (Lines.GetBatchStats().ItemCount > Guide.GetItems().Num())
    {
        Lines.ClearItems();
    }
    Lines.SetItems(Guide.GetItems());
    return Placed;
}
```

`AppendLeader` applies the placement opacity to the tint. Apply opacity to the label separately.
For a dense view, inspect `GetLastOverlapTests()` for the number of exact rectangle comparisons in
the latest solve. The automation filter `DreamGUI.Spatial.Callouts` covers packing, clustering,
motion, edge projection, leader geometry and sparse layouts.
