---
title: World UI performance
description: Decide when to update world panels, group repeated bars and icons, measure pointer queries and compare workloads in the same project.
---

## Choose a representation

| UI | Starting point | Costs to check |
| --- | --- | --- |
| A small number of interactive page trees | [World Widget](../concepts/world-space.md) | Layout, input, text and the draw calls inside each tree |
| Many panels where detail matters only at close range | World Widget with `WorldLODSettings.bEnabled` | Per-panel classification, binding polls and empty space around overflowing geometry |
| A dense collection of bars or atlas icons | `UDreamWorldBatch` visual on one shared widget | Number of updated blocks, shared clip and draw order |
| Labels with a fixed size in a local player's viewport | [Managed markers](../concepts/screen-space-markers.md#managed-markers) | Visible instances, cluster density, allocation budget |
| A curved dashboard which changes rarely | [XR surface](xr-panels.md) using WhenRequest | Texture memory, refresh cost and hit accuracy |

## Control the cost of a whole panel

Set **World LOD Settings** on a DreamUI World Widget. It is off on existing panels. The panel checks all local
views, including both eyes, before the manager polls bindings. A view without usable perspective data keeps
panels at full detail. A current focus, hover, press or drag also requests full detail.
`SetWorldInteractionPriority(true)` can pin a panel before a scripted interaction. Release that pin after use.

| State | Drawing and input | Scheduled work |
| --- | --- | --- |
| Full | Authored settings | Normal polling and one content callback per UI tick |
| Reduced | Authored settings | On entry and after ReducedRefreshInterval, default 0.1 seconds |
| Sleeping | Layout visibility suppressed, no hit | No scheduled content callback or polled binding evaluation |

Movement follows the parent at full speed. A scheduled refresh controls polling and `OnWorldContentRefresh`.
FieldNotify events, custom gameplay ticks, tweens and outside code can still do work. Move expensive summary
logic into the callback. `RequestWorldContentRefresh()` requests one full update, including on a sleeping panel.

- Distance is measured to the near edge of the root bounding sphere. The angular threshold uses its diameter in degrees.
  Either threshold can cause a reduction. Zero disables that threshold.
- The nearest relevant view determines the tier. The default reduced thresholds are 1500 units or 3 degrees.
  Sleep by distance and angular size are off by default. Outside every view, a 0.2 second delay precedes sleep.
  A 10 percent hysteresis band helps prevent repeated transitions near an edge.
- Increase BoundsPadding for overhanging children, effects and tracking motion. For scene captures or geometry
  that extends arbitrarily far, disable off-view sleep or keep the panel unmanaged.
- For a .dui screen use `UDreamWorldWidgetUserWidget` as the page parent. Bind the detail group with
  `Shown <- ShowWorldDetails` and a compact group with `Shown <- ShowWorldSummary`. Both are notified fields.
  Existing classes can listen to `OnWorldLODChanged` instead.

## Submit repeated geometry

Create a `UDreamWorldBatch` visual under one canvas. Send `FDreamWorldBatchItem` records with unique integer
IDs to `SetItems`. Put the centre in LocalTransform, width on local Y and height on Z. For bars specify
TrackColor, Color and a normalised Progress. For icons set Shape to Icon and supply UVMin and UVMax.
With `SetAtlas`, point WhiteUV to the centre of a white patch for the solid bars. Without an atlas the colours
are solid. Use `SetProgress`, `SetItemTransform` and `RemoveItem` on the stable ID.

The visual preserves insertion order. It packs at most 2048 items per mesh segment and groups consecutive
static records in blocks of 128, changing records in blocks of 8. A change can patch only the affected blocks.
`GetBatchStats` reports submissions and section patches. Use distinct visuals for different clips, textures,
or content that must interleave. These passive items have no individual focus or pointer hit.
Ordinary widget trees keep their existing draw order and materials.

## Use hardware instances instead

Add **Dream World Instances Component** to a scene actor. Its `SetItems`, `SetItemTransform`, `SetProgress` and
`RemoveItem` calls use the same IDs and item data as the batch visual. It needs no canvas. Three UE instanced
static mesh streams hold the bar tracks, non-empty fills and icons. Use `GetInstanceStats` to check those
counts. The default engine cube and basic materials show progress without custom art.

For custom art, call `SetAppearance` with a centred mesh, 100 units wide along Y and high along Z, facing
−X. The default depth of 100 units becomes 0.1 local units. Use an opaque or masked material with instanced
static mesh support. The engine owns instance ordering. Unlike the canvas visual, these meshes have no
DreamGUI clip, individual input or stable translucent order.

| PerInstanceCustomData | Value |
| --- | --- |
| 0–3 | Linear red, green, blue, alpha |
| 4–7 | UV minimum and maximum for the material's atlas |
| 8 | Progress on a fill, otherwise 1. The fill is already scaled from its left edge. |
| 9 | 0 track, 1 fill, 2 icon |

## Pointer cost

`r.DreamUI.WorldRayIndex` selects a conservative spatial index shared by world pointers. Set it to 0 to compare
against the full scan. A small number of moving roots can refit bounds. Large changes rebuild the index.
The query always includes roots with unknown hit extents. It restores registration order before narrow-phase
tests, reads the channel live and retains world occlusion. On frequently changing content measure the cost of
maintenance as well as the saved candidate tests.

Inside a large canvas, `r.DreamUI.CanvasRayIndexMinVisuals` enables a separate local index at 512 visuals.
Zero keeps the scan. Centred in-plane rotation and shrink can reuse conservative bounds. The index refits a
small edit and falls back to a scan during bulk layout changes. Custom geometry with unknown extents remains
eligible. Exact hit testing, the original registration order and world occlusion still decide the result.

For one measurement interval subtract two `UDreamBaseRaycaster::GetCanvasRaycastStats()` snapshots.
Compare `VisualsTested` with `Visuals` and check `IndexBuilds`, `IndexReuses` and `IndexRefits`.
`GatherCycles` includes index maintenance and candidate gathering. Parallel roots contribute their own
elapsed cycles, so use wall-clock frame time to judge the overall gain. Test both stationary and moving
pointers, including a miss that becomes a hit while the pointer stays still.

## Inspect in play

Run these console commands in a Development build or PIE. They are absent in Shipping.

| Command | Result |
| --- | --- |
| `DreamUI.WorldStats` | Current world counts, LOD polls, marker pool, sparse uploads, and the last query per raycaster. Process counters are labelled separately. |
| `DreamUI.WorldStats csv` | Header and one sample in the log. Does not clear render counters. |
| `DreamUI.WorldDebug 1` | Bounds of up to 256 world panels and 256 surfaces. Full is green, reduced yellow, sleeping red, surface cyan. |
| `DreamUI.WorldDebug 2` | Also shows cached rays and candidate counts, plus XR hit points and normals. |
| `DreamUI.WorldDebug 0` | Stop drawing the overlay. |
| `DreamUI.Stats` | Stage timings and rendering counters. |
| `DreamUI.Binding.Dump` | Which bindings are polled and why. |

Adjacent material, blend, texture and mask differences are clues for inspecting a batch boundary.
MeshRectCoveragePct adds clipped local rectangles. Use GPU capture for actual overdraw, shading cost and stereo
transfer bandwidth. See the [repeatable CPU workloads](../tools/bench.md#generated-world-workloads) for comparisons.
