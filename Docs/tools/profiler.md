---
title: DreamGUI Profiler
description: Record a DreamGUI world, inspect a long frame, trace a widget's invalidations or a batch boundary, and export frame history as JSON.
---

For a tour of the timeline, selections and heatmaps, see the [Profiler panel](profiler-panel.md).

## Catch a slow interaction

1. Start Play In Editor, open **Window → DreamGUI Profiler**, and select the world that owns the UI. In a multiplayer session, choose the client that shows the problem.
2. Set **Freeze ≥** to a frame delta in milliseconds. Try 33.3 for an interaction that usually runs at 60 frames per second. Zero disables automatic freezing.
3. Click **Record**, then repeat the interaction. The recorder keeps the frame that meets the threshold and pauses. You can also pause manually or drag on the timeline to inspect a particular frame.
4. Open **Views** and select a canvas. Compare the frames before and during the spike. In **Widgets**, sort by CPU time or inspect the heatmap. Check **Invalidations** for the work that was requested and **Batches** for changes to the retained draw list.
5. Choose **Export → Selected frame** to save the complete frame, including rows hidden by filters. **Recorder history** saves all frames still in the recorder. **Resume** keeps collecting. **Stop** detaches from the world and retains the recording. Starting a new recording clears the old history.

The recorder collects one world at a time. Recording starts disabled. Shipping builds do not record frames or register the console command. The profiler keeps names and values in a snapshot, so the recording can still be inspected after PIE ends. A live widget reference can expire when its tree goes away.

## Read the measurements

| Field | What it measures |
| --- | --- |
| Delta | The largest delta passed to the DreamGUI manager since the preceding submission, in milliseconds. Time dilation, pausing and the engine's delta limits can affect it. This value triggers automatic freezing. |
| Tick | Game-thread elapsed time in the manager update. Layout and canvas times are included in tick. |
| Layout | The layout passes and callbacks between them. The pass count includes any extra pass needed after a callback. |
| Canvas | The manager's root canvas update, including clip updates. A row in Views times that canvas's own draw-list update, excluding child canvas updates. |
| Submit | Game-thread elapsed time in canvas submission, including waits for worker work. The profiler builds the snapshot after timing submission. |
| Capture | Game-thread time spent collecting and retaining this snapshot after submission. This excludes earlier event hooks and the editor panel. The JSON field is `captureMs`. |
| Widget CPU | The sum of the widget's layout update and its canvas clip and visual update. This includes callbacks inside those scopes. Nested updates can overlap. |
| Vertices and triangles | Geometry in the retained batch data, including direct mesh section counts when present. Geometry can stay unchanged across many frames. |

These world timings are CPU observations. They cannot establish GPU cost or why the entire game frame was slow. Recording adds timing, bookkeeping and snapshot work. Use a separate run with recording off when measuring an absolute budget. If delta rises while tick and submit remain small, inspect the rest of the frame in Unreal Insights.

### Process context

Each snapshot also preserves process-wide DreamGUI counter changes since the previous captured submission, or since starting, clearing or resuming recording. These include work from other worlds. Render and RHI threads can report earlier frames. Reading these totals leaves other tools' counters intact. If a reset is detected, the interval is unavailable. JSON sets `process.countersReset` and writes null counter values for that interval.

`uploadedBytes` includes mesh vertices, indices and data rows sent on the game thread. Data texture regions and their bytes describe actual region updates and may overlap that upload count. Keep them separate. Instance stream bytes, hardware rectangle draws and submitted rectangle instances describe the instanced path. Recorded batches and vertices count work recorded by the renderer, distinct from a canvas's retained entries.

`process.appGpuMs` is the latest whole-application GPU frame reported by the RHI. It can lag the selected frame, covers all rendering, and cannot isolate DreamGUI execution. Missing samples and NullRHI export as JSON null.

### Views and heatmap

Each canvas has a render mode, local size and geometry totals. A render-target canvas also shows the target object and texture dimensions when available. The target request flag means the root asked the renderer to draw that target during submission. Child canvases sharing a target inherit the same flag, so count requests by target and root. A retained draw list may be present even if the target was not redrawn.

Heatmap rectangles enclose the four transformed widget corners in the owning canvas. Coordinates start at the top left and increase right and down. The bounds describe the widget rect before clipping. They do not measure pixel coverage, overdraw or the final perspective projection onto the display.

### Invalidations and hits

**Measure** requests a size calculation. **Arrange** requests placement. **Refresh** and **Rebatch** are requests to update the widget or rebuild the draw list. **Transform** and **Hierarchy** identify a move or tree change. One move can cause several requests, and the layout system can coalesce requests or stop propagation. The count reports notifications observed between submissions, including requests made before the tick.

**Hits** lists accepted UI ray intersections after the clip test, with world-space positions and distances. Several widgets can intersect one ray. The list precedes final sorting and input routing, so a hit alone does not establish which widget handled a click.

See [Runtime Inspector and input routing](runtime-inspector.md) for the final pointer target, handlers that
stopped propagation, focus and press changes, property setter names and binding poll costs.

### Batch boundaries

Each row comes from the canvas's current draw list after submission. It includes the draw index within that canvas, mesh geometry, associated widgets and binding keys. Structural entries such as child canvases, post processes and group markers are included. The row count can differ from the renderer's draw count.

The reason compares adjacent entries. Material and blend changes, incompatible texture or font atlas bindings, conflicting mask slots, the vertex limit, rect instancing or animation groups, 3D order barriers and backdrop overlap can prevent merging. An unused mask or texture slot remains compatible with a populated slot. The batcher can search backwards and append later elements to earlier batches. The profiler reports differences that can be seen in the resulting entries and marks unexplained boundaries as undetermined.

## Use a development console

Run each command in the same world's console. Starting while another recording is attached is refused. Stop first to switch worlds.

| Command | Effect |
| --- | --- |
| `DreamGUI.Profile Start 120 33.3` | Begin a new history. The optional arguments default to 120 frames and a disabled threshold. |
| `DreamGUI.Profile Freeze 50` | Change the threshold in milliseconds. Use 0 to disable it. |
| `DreamGUI.Profile Status` | Print the recording state, retained frame count and threshold. |
| `DreamGUI.Profile Pause` | Discard the unfinished sample and keep the history. |
| `DreamGUI.Profile Resume` | Continue after a manual pause or automatic freeze. |
| `DreamGUI.Profile Stop` | Detach without clearing history. |
| `DreamGUI.Profile Export` | Save history from this world and print the output path. Also works after Stop while the world exists. |

## Read snapshots from C++

Include `Core/DreamUIProfiler.h` from the `DreamGUI` module. All calls run on the game thread. A successful `FDreamUIProfiler::Start(World, 120, 33.3)` replaces the previous session. Keep its `GetSessionId()` if another tool might start a recording before yours finishes. Check that ID before stopping the capture you own.

After the manager ticks and submits its canvases, read the latest snapshot with the following code.

```cpp
const auto& History = FDreamUIProfiler::GetHistory();
if (!History.IsEmpty())
{
    const TSharedPtr<const FDreamUIProfileFrame> Latest = History.Last();
    FString SavedPath;
    FDreamUIProfiler::ExportFrameJson(*Latest, SavedPath);
}
```

The example writes one file each time it runs. Invoke it on demand. Copy a frame pointer to keep it beyond eviction. Repeated submissions without another manager tick do not produce extra frames. Multiple updates before one submission contribute to the same CPU measurements. A long update can still freeze the recorder even when a shorter update immediately follows it before submission.

The recorder retains up to the requested 1–600 frames, 131,072 combined widget, canvas, batch, hit and event rows, or 48 MiB of snapshot payload, whichever limit is reached first. It evicts the oldest frames first. The `storageBytes` value counts the frame and its allocated strings and arrays, including unused capacity. The budget excludes temporary capture data, shared pointer bookkeeping, editor views and evicted frames held by callers.

Each frame holds at most 8,192 widgets, 512 canvases, 4,096 draw entries, 16,384 batch-to-widget links, 512 hits and 1,024 event steps. Paths are limited to 384 character units and display names to 128, keeping the end of long values. **TRUNCATED** flags shortened values or partial data. If one frame alone exceeds the byte budget, the recorder keeps its timing and process data and omits its detail rows.

Exports are UTF-8 JSON under `Saved/DreamGUI/Profiler/`. Both export options produce a versioned object with `schemaVersion` and a `frames` array in chronological order. Each frame includes `events`, `canvases`, `widgets`, `batches`, `hits` and a `truncated` flag. Indices are zero-based and local to a frame. A missing link uses −1. Review project object paths and display names before sharing an archive.
