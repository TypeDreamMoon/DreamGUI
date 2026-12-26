---
title: DreamGUI Profiler panel
description: Record one editor or PIE world, freeze on a hitch, inspect widget costs and canvas batches, and export frames as JSON.
---

Open **Window → DreamGUI Profiler** in the Unreal Editor. The panel shares the runtime recorder with
[`DreamGUI.Profile`](profiler.md). Opening it displays any retained history. Recording starts only on request.

To pick a widget directly, choose **Inspect → Enable Ctrl+Shift+I**, focus the PIE viewport and press
**Ctrl+Shift+I** over a widget. The [Runtime Inspector](runtime-inspector.md) opens on the live instance.
The shortcut works with recording stopped. The same menu disables it.

## Catch a hitch

1. Start Play In Editor (PIE) and open the screen you want to measure. Choose the PIE instance in the world picker.
   **Automatic** prefers a running game over the editor world. Choose **Editor** to inspect a level's editor UI.
2. For a 60 Hz game, try **Freeze ≥ 33.3 ms** to catch a frame around twice the usual interval.
   Leave it at **0** for continuous recording. Click **Record** and reproduce the hitch.
3. The trigger pauses after saving the first qualifying frame. **Pause** also works manually.
   Both controls affect the recorder only. Gameplay continues.
4. Drag across the timeline or use **‹** and **›** to compare neighboring frames. Selecting a row or a bar
   pauses a live capture. **Latest** returns to the newest retained sample. **Resume** continues recording.
5. **Stop** detaches the world and keeps the frames. You can inspect them after PIE ends.
   Export before starting another recording, which replaces the previous history. Closing the tab stops a
   session started by that tab. A separately started console session keeps running.

If the console or another tool starts a new recording while you are inspecting one, the panel refreshes and
cancels actions tied to the old session. This includes pending timeline gestures, row selections, recording
controls and export menus. Open a new menu to export from the new recording.

If the timeline stays empty, check the world, resume PIE if paused and make sure the world is running DreamGUI.
The recorder publishes a sample after a manager update and canvas submission. The tab requests a rolling history
of up to 120 samples. Large scenes can shorten it as the recorder enforces row and memory budgets. **TRUNCATED** marks
a sample that reached a capture limit. Missing rows and links in that sample can affect totals.

## Read the timeline

The newest sample is on the right. Each bar covers one sample. Height scales to the largest of the visible
frame deltas, UI ticks and a 16.67 ms reference. Hover a bar for values. The white cursor marks the selection.

- **Blue** shows the manager's frame delta. When multiple manager updates precede a single submission, the largest
  delta determines the bar and the freeze trigger. **Orange** marks deltas meeting the current threshold.
  Delta includes the effect of time spent elsewhere in the game or editor. A long delta alone does not identify a UI bottleneck.
- **Teal** shows DreamGUI manager tick time. Check layout time and pass count, canvas updates and submission
  separately. These are game-thread elapsed times. Some scopes nest, so adding every column double-counts work.
- **Recorder** shows the game-thread time used to collect and retain this snapshot after submission. The cost of
  instrumentation hooks and editor updates is outside this interval. The adjacent KiB value estimates this snapshot's
  storage, including its arrays, strings and spare capacity. Hover a timeline bar to compare recording overhead.

The **Process** line provides context across all worlds. It reports DreamGUI stream bytes and section uploads,
data texture regions and bytes, rectangle instances, draws and upload bytes, and recorded render batches and vertices.
These counters cover the interval since the previous submission for the selected world or since recording resumed.
The render thread can lag. Texture and stream counts can include some of the same bytes. A reset marks the interval
unavailable. **App GPU** is the latest GPU frame time reported for the entire application. An unavailable GPU sample
is shown explicitly, independently of the counters.

The timeline and tables refresh at a lower rate than collection. Scrubbing pins the samples that were actually
on screen. **Latest** reconciles them with the recorder if a few frames rolled over during the click.

## Find the expensive work

Click numeric headers to sort. Search is case-insensitive and matches fields such as widget paths, reasons,
canvas paths, render targets and material or texture names. Use **All canvases** to release a canvas filter.
A filter follows the canvas object path across samples, even if several canvases share a display name.

| Page | What to inspect |
| --- | --- |
| **Views** | One row per canvas, including its render mode, CPU update time, widget count, batch count and vertices. Select it for target size and whether an update was requested. Double-click to see its widgets. |
| **Widgets** | The most expensive widget comes first. CPU time combines the measured layout and visual updates. The timings are inclusive. Select a row for visibility, bounds, geometry, invalidation reasons and linked batches. |
| **Invalidations** | Only widgets marked dirty in this sample. Compare counts and reasons such as Measure, Arrange and Rebatch. A count records notifications. Several notifications may lead to a single update. |
| **Batches** | The original draw-list order, including structural markers. Select an entry to see its material, textures, font atlas, blend, masks and widget links. A row may have no mesh section. |
| **Hits** | Accepted UI ray intersections, with distance and world-space location, before input routing. A hit can exist without a captured widget row. |
| **Events** | Final targets, handlers, focus and capture changes in dispatch order. Search by user and pointer, for example `U0 P0`. |
| **Bindings** | Widgets visited by the property poll loop, sorted by time. Select one for getter, destination and poll reason. |

For live picking, event stages, setter attribution, batch search decisions and font counters, see
[Runtime Inspector and input routing](runtime-inspector.md).

**Split vs previous** compares the entry to its original predecessor on that canvas, even after filtering or sorting.
It reports observable differences such as texture changes and conflicting mask slots. The batcher may have searched
farther back in the list. When adjacent keys agree, the exact reason can remain undetermined.

The **heatmap** shows one canvas at a time. Pick a row or use the canvas filter to change it. With no selection,
the first matching canvas takes priority. **CPU**, **Dirty** and **Verts** color individual widgets.
Colors scale from blue to red relative to the displayed canvas's peak for that metric. The diagram uses
axis-aligned widget bounds clipped to the canvas and can include hidden widgets. It does not measure pixel
overdraw. Hotter rectangles take precedence when they overlap. Clicking one clears the search and opens its
widget details. Use the table for obscured widgets and widgets without bounds.

**Overlap** and **Hits** instead sample a 64 × 36 grid. Overlap counts the visible widget bounds containing
each cell center. Hits sums the hit counts of widgets whose bounds contain that center. This indicates which
regions hold frequently hit widgets. Exact pointer positions cannot be inferred from this display. Small controls
between sample centers may be missed. Hover to see a cell's count and click to inspect a covering widget.

## Save evidence

**Copy** copies the selected row's details. **Export → Selected frame** pins the frame when the menu opens and writes that sample,
including rows hidden by filters. **Export → Recorder history** writes every sample still retained by the recorder
at export time. Both commands write unique UTF-8 JSON files under `Saved/DreamGUI/Profiler`. The footer shows the
result and **Copy path** copies the full filename.

Each file contains `schemaVersion` and `frames`. Resolve `canvasIndex`, `widgetIndex` and `widgetIndices`
within the same frame. A value of `-1` means the link is unavailable. Paths can contain project-specific names,
so review the file before sharing it. For CPU traces or a screenshot of the rendered result, see
[Debugging and measuring](debugging.md).

## Check the panel off screen

The editor automation test `DreamGUI.Profiler.Panel.RenderOffscreen` requires a rendering RHI. It runs an isolated
game world with real widgets and scripted frame intervals, freezes the recorder, then renders the Widgets and Batches
pages through Slate. It checks each chart and the table body separately and writes `DreamGUIProfiler-Widgets.png`
and `DreamGUIProfiler-Batches.png` to `Saved/DreamGUITests/Captures`. Start with an empty recorder so the test
can run without replacing an existing capture. For a headless check without pixels, run
`DreamGUI.Profiler.Panel.ScrubFilterInspectAndPaint`. The companion test
`DreamGUI.Profiler.Panel.RejectsReplacedRecording` exercises stale actions across repeated recorder restarts in one game world.
