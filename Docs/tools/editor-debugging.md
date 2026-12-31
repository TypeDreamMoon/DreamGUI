---
title: "Using the editor debugging tools"
description: "Use DreamGUI's Component Studio, 3D Designer, Profiler, Runtime Inspector and widget designer diagnostics in the Unreal editor, and learn how each opens, its defaults and its limits."
---

DreamGUI 1.1.0's editor tools answer three questions: does the interface **look right**, **why is it laid out this way**, and **how much did a frame cost**. They are all implemented in the `DreamGUIEditor` module and open from the level editor's Window menu; they are not registered in commandlet mode and are not available in Shipping builds.

<a id="where-the-tools-open"></a>

## Where the tools open and common prerequisites

The table below puts entry point, purpose and limits together: the first two columns are the tool and how to open it, the last two are its purpose and start conditions/known limits.

| Tool | How to open | Purpose | Start conditions and limits |
| --- | --- | --- | --- |
| Component Studio | **Window → DreamGUI Component Studio** | Previews two instances of the same component Blueprint or `.dui` side by side in isolated worlds, compares viewport, DPI, language, input device, sample data, state and animation, and compares captured PNGs | Win64 editor only; registered only when not in a commandlet and Slate is initialized; reading render targets and playing scene motion requires a rendering RHI |
| 3D Designer | **Window → DreamGUI 3D Designer** | Places, snaps and arranges spatial interaction zones in the level, previews zone buttons, and opens the underlying widget Blueprint | Works only in the level editor, outside PIE, with the selected Actor editable and unlocked and the level unlocked; inherited components also need *Editable When Inherited* enabled |
| DreamGUI Profiler | **Window → DreamGUI Profiler** | Records a world's UI timeline, canvases, widgets, invalidations, batches, hits, events and binding polls for several frames, and exports JSON | Records one world at a time; recording is off initially and starts only on request; Shipping builds neither record nor register console commands |
| Runtime Inspector | **Inspect → Enable Ctrl+Shift+I** in the Profiler panel, then press `Ctrl+Shift+I` in the PIE viewport; or the console command `DreamGUI.Inspect` | On a live instance, traces from the pointer's last hit to the widget, event stage, focus, capture and source file | The hotkey is off by default; exists only in non-Shipping builds; sends no clicks and does not redo raycasts |
| Widget designer | Open a Dream Widget Blueprint; **Layout Debug** in the viewport toolbar | Shows measure, arrange, slot and clip diagnostics for the selected widget; property changes write back to `.dui` | Classes backed by `.dui` are subject to write-back rules; layout diagnostics are not compile errors |

These tools are only available in the editor; commandlets and packaged games do not have them. For platform and build scope see [Packaging, platforms and known limits](../troubleshooting/platforms.md).

<a id="component-studio"></a>

## Component Studio: compare the same component side by side

Each side of Component Studio has its own preview world, canvas, screen instance and render target. It is suited to pinning down how a component looks different in two states before changing a style, language, device or window size.

<a id="preview-sources"></a>

### Choosing the preview source

| Source | Behaviour |
| --- | --- |
| Widget Blueprint picker | Loads an existing DreamGUI widget Blueprint, previewing through the designer's instantiation path, including hidden widgets |
| **Compile .dui...** with a `class` line | Runs the source compiler in memory (including `use` dependencies); it may create or modify the specified widget Blueprint, and Studio does not save those packages. Check the path the `class` line points to before running |
| **Compile .dui...** without a `class` line | Creates a temporary Blueprint under `/Temp` with the default Dream text widget as parent; compiles the components it references first. A style-only library has no displayable interface |
| **Reload** | Re-reads and compiles the selected file, or re-instantiates the selected Blueprint |

Clicking **Demo** loads the sample cards shipped with the plugin for a quick two-column comparison. When recompiling a Blueprint, Studio first releases the affected trees, then re-instantiates and rebuilds the previews after compiling.

<a id="what-the-controls-change"></a>

### What each setting changes

- **Width, height and DPI**: control physical pixels and how many pixels make up each canvas unit. A 1080 × 1920 target lays out as 540 × 960 at DPI 2.0; the panel scales the image to the display area, but the PNG keeps the target resolution. Width and height accept 64–4096 px, DPI accepts 0.25–4; the style variant name must be shorter than `NAME_SIZE`; the language must be an existing culture; **Sample**'s override JSON must be an object. If any of these is invalid, Studio writes an error and refuses to open the preview.
- **Language**: accepts locales such as `ja` and `fr-CA`, and determines text shaping, fallback and line breaking. Keyed text looks up the localization resources compiled by the project for that culture and its fallbacks (including source hashes); unmatched text keeps its original string, and translations under review use text overrides. The editor's culture is not changed.
- **Background and theme**: **Original**, **Dark** and **Light** choose the background and, when present, a `Theme` state of the same name; Dark and Light request the corresponding named variant from widgets that use the project style sheet. You can also enter another style variant name to override it; inline styles keep their authored colours.
- **Input device**: **Keyboard**, **Gamepad** and **Touch** report the device to the world's input user 0 and select the corresponding `Input` state when the widget declares it. These buttons only simulate device selection and send no real input to the game.
- **State buttons**: come from the visual state groups declared by the widget. Each click starts the authored transition; groups driven by bindings switch again when their source changes.
- **Data condition**: **Authored** keeps initial values; **Sample**, **Empty**, **Loading** and **Error** select the same-named state in the `Data` group. For each declared concrete `UDreamViewModel` slot, they also create a new transient instance marked design-time and call `SetViewModel`, replacing the preview on that side without changing shared objects. Abstract types and unrelated `UObject`s are skipped.

Default Sample values are just a starting point: text gets a sample string, integers 42, floats 0.75; Empty clears text, numbers and arrays; Loading and Error provide matching state text and clear arrays. `State` and `Status` names follow the selected condition, and boolean names containing `Loading`, `Error`, `Empty`, `Ready` or `HasData` follow the matching condition. To supply concrete values, submit a flat JSON object in the sample field:

```json
{"Player.Name":"Jin","Player.Gold":17,"Player.bIsDead":false,"Text.Title":"Relay station"}
```

Each key is either a "declared slot + Blueprint-visible writable member", or `Text.` plus a text widget's display name. Supported member types are text, string, name, boolean, int32, float and double; missing fields or incompatible values report an error. Live bindings may write text overrides back on the next evaluation, so to keep values stable, change the fields of the source they read.

<a id="motion-and-snapshot-compare"></a>

### Animation and snapshot comparison

After selecting a timeline in either column, **Play**, **0.25x**, **Pause** and **Step 1/60 s** share one playback rate; each column has its own elapsed time, and changing the configuration only rebuilds that column. **Rewind** rebuilds both columns and pauses at time zero with the selected states applied. To inspect state transitions, pause, switch states and step; to compare animation frames, rewind and step the same number of frames before each run.

1. Wait for materials and fonts to finish compiling. **Capture PNG** writes a timestamped image, pausing both previews during the capture.
2. **Set baseline** writes or replaces `baseline.png` for the current configuration.
3. **Compare** writes `actual.png`, and `diff.png` when a readable baseline of matching size exists. It compares each of the four 8-bit channels pixel by pixel; any channel differing by more than 2 marks the pixel red. The result reports the number of changed pixels and the maximum channel error, and any changed pixel makes the comparison fail.
4. **Show files** opens the configuration folder under `Saved/DreamGUI/ComponentStudio/`.

Configuration keys include the source file, resolution, DPI, data condition, JSON text, theme, style variant, device, language, selected states and timeline, but **not playback time**, so the same baseline can expose timing changes. The preview's switch logic also works in headless (Null RHI) sessions, but reading render targets and the world-driven film scene in the preview requires a rendering RHI; while shaders or glyphs are still compiling, captures are refused with a message to try again later. Related automation runs under the **Quick** and **Rhi** presets with names starting `DreamGUI.ComponentStudio.`; the Rhi tests write the full 1560 × 1040 page render to `Saved/DreamGUITests/Captures/ComponentStudio.png`. See [Running automated tests and pre-commit checks](automation-tests.md).

<a id="designer-3d"></a>

## 3D Designer: placing spatial interaction zones in the level

**Window → DreamGUI 3D Designer** in the level editor opens a nomad tab. It edits instances in the current level: select an unlocked Actor with a root component in non-play mode, and save the level to keep the changes. Before play, the spatial interaction component stores zones on the component; a zone combines a spatial anchor with the widget displayed there.

<a id="place-the-first-button"></a>

### Placing the first button

1. Select a mesh Actor and click **+ Interaction** to attach a spatial interaction component with one zone; the new zone starts at the target origin. When the mesh occludes it, turn on **X-ray**.
2. Click a zone in the viewport, or select by ID from the tab's component menu. Press **F** to frame the selection; the selection outline turns gold, and a short centre line points towards the front (local −X).
3. **Ctrl-click** a visible surface to place the zone 1 cm above the hit point, with its orientation aligned to the hit normal. Use W, E, R to translate, rotate and scale: local Y is width and Z is height. The gizmo moves the anchor, so the zone still follows when the Actor moves.
4. In Details, give the zone a unique **Id**, **Label** and **Action**. When Action is empty, the ID is used; set **Size** in centimetres before scaling; add **Context Actions** if you need a runtime context menu. Built-in buttons need no widget asset.
5. Turning on **Zone preview** previews the selected button or a specified Widget Class in the editor (creates a temporary host in the editor); pointer routing, actions and occlusion are still checked in Play.

**+ Zone** adds a button, **Duplicate** copies the selected zone with a new ID, **Remove** deletes the selected array entry; undo/redo uses the level editor's transaction history, and one complete gizmo drag counts as one edit.

<a id="attachment-and-read-only"></a>

### Attachment and read-only cases

The target is resolved in this order: the component's **Target Component**, its attachment parent, the Actor's root component, or the component itself; all zones on a component share this target. When you need a second target, use another interaction component.

| Setting or gesture | Result |
| --- | --- |
| Ctrl-click | Traces complex collision on the Visibility channel, aligns the front to the hit normal, and updates the current anchor's offset; clicking another Actor does not reparent |
| Ctrl-Shift-click | Selects a triangle on the target static mesh's CPU-readable LOD 0, saving three local vertices and barycentric coordinates; no collision required |
| Component | Follows the target, or a specified socket/bone |
| Spline | Resolves a distance along the target spline |
| Triangle | Uses three saved local positions relative to the target |
| Static mesh or skinned triangle | Follows the specified render LOD, triangle and barycentric coordinates; recheck after topology changes |

A placed component inherited from a parent Blueprint without **Editable When Inherited** enabled stays read-only and should be modified in the parent Blueprint. If the construction script creates the component or assigns **Zones**, modify the script too, otherwise edits are lost on the next reconstruction.

<a id="arrange-and-existing-widgets"></a>

### Arranging zones and editing existing world widgets

Expand **Arrange all zones**, pick a layout and adjust the parameters; **Preview** draws green guides for the whole array in order and fits the candidate frames to the oblique view; the selected frame is gold. **Grid**, **Mesh Surface**, **Radial**, **Cylinder**, **Sphere**, **Helix** and **Spline** are supported. **Clear preview** removes the guides; **Apply to all** replaces the anchors at once while keeping zone data and world scale; if any projection fails, the existing anchors stay unchanged.

To edit an existing world widget, select its Actor and choose **Edit component** under the DreamGUI world widget in the component menu. The normal level gizmo controls the component, and Details has Widget Class, Use Design Size, Draw Size, Pivot, Backend and sort settings; **Open Widget** opens the specified widget Blueprint in [the widget designer](../authoring/designer.md). Native classes and built-in zone buttons have no Blueprint to open; classes whose hierarchy is owned by a `.dui` still follow source-file editing rules. For background on world-space canvases and spatial interaction see [Spatial UI, world space and screen markers](../spatial/world-space.md).

<a id="dreamgui-profiler"></a>

## DreamGUI Profiler: recording frame history

The Profiler panel and the `DreamGUI.Profile` console command share one runtime recorder. Opening the panel only shows history still retained and does not start recording automatically; recording starts only when you press **Record** or run the command.

<a id="catch-a-hitch"></a>

### Recording a hitch

1. Start PIE and open the UI to measure, then select that world in the **Window → DreamGUI Profiler** world picker. **Automatic** prefers the running game over the editor world; choose **Editor** to inspect a level's editor UI.
2. Set **Freeze ≥** to a frame interval threshold in milliseconds (33.3 is a good try for a 60 Hz game), or **0** to disable automatic freezing and record continuously.
3. Click **Record** and reproduce the hitch. The trigger pauses after saving the first frame that meets the threshold; **Pause** can also pause manually. Both only affect the recorder; the game keeps running.
4. Drag on the timeline or use **‹** and **›** to compare adjacent frames. **Latest** returns to the latest retained sample, **Resume** continues capturing, and **Stop** detaches the recorder from the world but keeps recorded frames. Starting a new recording replaces the old history, so export before starting the next recording.
5. In **Views** pick a canvas, in **Widgets** sort by CPU time or view the heatmap, in **Invalidations** see requested work, and in **Batches** see changes in the retained draw list; **Export → Selected frame** saves a whole frame (including rows hidden by filters), and **Export → Recorder history** saves all frames currently retained.

You can also run the commands in the table below from the console of the world that owns the UI. When already attached to another world, a new `Start` is refused; stop first before switching worlds.

| Command | Effect |
| --- | --- |
| `DreamGUI.Profile Start [frames 1-600] [freeze threshold in ms, zero disables]` | Starts a new frame history; the two optional arguments default to 120 frames and 0 (no automatic freeze); values over 600 or invalid arguments print usage |
| `DreamGUI.Profile Freeze 50` | Changes the freeze threshold (ms); 0 turns it off |
| `DreamGUI.Profile Status` | Prints recording state, retained frame count and threshold |
| `DreamGUI.Profile Pause` / `Resume` | Discard the unfinished sample and keep history / continue after a manual pause or automatic freeze |
| `DreamGUI.Profile Stop` | Detaches the recorder without clearing history |
| `DreamGUI.Profile Export` | Saves this world's frame history and prints the output path |

<a id="read-the-timeline-and-measurements"></a>

### Reading the timeline and measurement fields

The newest sample is at the far right of the timeline, and each bar is one sample; bar height scales by the maximum of the visible frame interval, UI tick and the 16.67 ms reference. Blue is the manager's frame interval (taking the maximum when there are several manager updates before one submit), orange marks an interval that meets the threshold, cyan is manager tick time, and **Recorder** is the game-thread time spent capturing and retaining that snapshot after submit. Hover a bar to see values.

| Field | What it measures |
| --- | --- |
| Delta | The largest delta passed to the DreamGUI manager since the last submit (ms), affected by time dilation, pause and engine delta clamping; it triggers automatic freezing |
| Tick | Game-thread time spent in manager updates, including layout and canvas time |
| Layout | The layout pass and its callbacks; the pass count includes extra passes needed after callbacks |
| Canvas | The manager's root canvas update (including clipping); rows in Views time only that canvas's own display-list update |
| Submit | Game-thread time when the canvas submits, including time waiting for worker threads |
| Capture | Game-thread time spent capturing and retaining that snapshot after submit (JSON field `captureMs`) |
| Widget CPU | The sum of a widget's layout updates, canvas clipping and visual updates; scopes may nest and overlap |
| Vertices and triangles | Geometry in the retained batch data, including direct mesh segment counts; geometry may be unchanged across frames |

These world timings are **CPU observations**: they cannot determine GPU cost or explain why the whole game frame is slow. Recording itself adds timing, bookkeeping and snapshot costs; when measuring absolute budgets, run a separate session without recording. If Delta rises while Tick and Submit stay small, look at the rest of the frame in Unreal Insights.

The process context (**Process** row) records process-wide DreamGUI counter changes since the last submit (or start, clear or resume of recording), including other worlds; `uploadedBytes` counts mesh vertices, indices and data rows sent on the game thread, while data texture regions and byte descriptions cover actual region updates and may overlap upload counts; rectangle instances, hardware rectangles and submitted instance descriptions describe the instancing paths; `process.appGpuMs` is the latest whole-application GPU frame time reported by RHI, may lag behind the selected frame and covers all rendering, so it cannot isolate DreamGUI; when the sample is missing or under NullRHI it is JSON null; when a counter reset is detected the interval is unavailable, `process.countersReset` in JSON is true and the counters are null.

<a id="pages-and-heatmap"></a>

### Panel pages, filters and the heatmap

| Page | What it inspects |
| --- | --- |
| **Views** | One row per canvas: render mode, CPU update time, widget count, batch count, vertex count; select to see target size and whether a target update was requested, double-click to see its widgets |
| **Widgets** | Most expensive widgets first; CPU time is the measured sum of layout and visual updates, timed inclusively; select to see visibility, bounds, geometry, invalidation reasons and associated batches |
| **Invalidations** | Widgets marked dirty in that sample; compare `Measure`, `Arrange`, `Refresh`, `Rebatch` and other reasons and counts (counts are notification counts; several notifications may cause only one update) |
| **Batches** | The raw display-list order and structural markers; select to see material, texture, font atlas, blend, mask and widget links |
| **Hits** | UI ray hits accepted before input routing, distance and world-space position; there may be no corresponding captured widget row |
| **Events** | Final targets, handlers, focus and capture changes in dispatch order; search by user and pointer (for example `U0 P0`) |
| **Bindings** | Widgets visited by the property polling loop; select to see the getter, target location and polling reason |

Search is case-insensitive and matches widget paths, reasons, canvas paths, render targets and material/texture names; **All canvases** clears the canvas filter. The **heatmap** shows one canvas at a time and can colour widgets by CPU, Dirty or Verts; colours scale from blue to red by the peak of the displayed canvas on that metric. It uses axis-aligned widget bounds clipped to the canvas, may include hidden widgets, and does not measure pixel-level overdraw; when hotter rectangles overlap, the hotter one wins. **Overlap** and **Hits** instead sample a 64 × 36 grid (Overlap counts visible widget bounds containing each cell's centre; Hits accumulates hit counts for widgets containing that centre); small widgets may fall between sample centres; hover to see counts, and click to inspect the widgets covering that cell.

Each **Batches** row comes from the current display list after canvas submit, including the draw index within that canvas, mesh geometry, associated widgets and binding keys; structural entries such as sub-canvases, post-processing and grouping markers are also included, so row counts may differ from the renderer's draw count. Common reasons adjacent entries cannot merge include material or blend changes, incompatible texture or font atlas bindings, conflicting mask slots, vertex limits, rect instancing or animation groups, 3D order barriers and backdrop overlap; unused mask or texture slots remain compatible with filled slots. The batcher can search forward and append later elements to an earlier batch; result entries report visible differences, and unexplained boundaries are marked undetermined.

**Compare with previous** compares an entry with its original predecessor on that canvas (even when filtered or sorted) and reports observable differences (such as texture changes or conflicting mask slots); the batcher may search forward in the list, and when adjacent keys match the exact cause may still be marked undetermined. Export writes UTF-8 JSON under `Saved/DreamGUI/Profiler/`: it contains `schemaVersion` and chronologically ordered `frames`, each frame with `events`, `canvases`, `widgets`, `batches`, `hits` and `truncated`; indices within a frame start at 0, and missing links are −1. Object paths and display names may contain project information; check before sharing.

<a id="profiler-limits-and-c"></a>

### Limits and reading from C++

The recorder captures one world at a time and is initially disabled. Shipping builds do not record frames or register console commands; names and values in recorded snapshots can still be inspected after PIE ends, but live widget references may expire once the widget tree disappears. The recorder retains at most the requested 1–600 frames, 131,072 widget/canvas/batch/hit/event rows in total, or 48 MiB of snapshot payload, whichever comes first, evicting the oldest frames first; `storageBytes` counts the frame plus its allocated strings and arrays (including unused capacity), excluding temporary capture data, shared pointer bookkeeping, editor views and evicted frames held by callers. Each frame holds at most 8,192 widgets, 512 canvases, 4,096 draw entries, 16,384 batch-to-widget links, 512 hits and 1,024 event steps; paths are limited to 384 character units, display names to 128, long values keep their ends, and over-limit values or incomplete data are marked **TRUNCATED**. If a single frame itself exceeds the byte budget, the recorder keeps its timing and process data and omits detail rows.

In C++, include `Core/DreamUIProfiler.h` (module `DreamGUI`); all calls are on the game thread. `FDreamUIProfiler::Start(World, 120, 33.3)` replaces the previous session; if other tools may have started recording first, keep their `GetSessionId()` and check that ID before stopping a capture you own. After the manager ticks and submits the canvas:

```cpp
const auto& History = FDreamUIProfiler::GetHistory();
if (!History.IsEmpty())
{
    const TSharedPtr<const FDreamUIProfileFrame> Latest = History.Last();
    FString SavedPath;
    FDreamUIProfiler::ExportFrameJson(*Latest, SavedPath);
}
```

Call this sample on demand; each run writes one file; copy the frame pointer to keep the frame after eviction. Repeated submits without another manager tick produce no extra frame; multiple updates before one submit count as one CPU measurement; even if a shorter update immediately follows before submit, a longer update may still trigger freezing. Shipping builds cannot start captures. Panel-related automation includes `DreamGUI.Profiler.Panel.RenderOffscreen` (needs a rendering RHI), `DreamGUI.Profiler.Panel.ScrubFilterInspectAndPaint` (no pixel checks), and the restart-session test `DreamGUI.Profiler.Panel.RejectsReplacedRecording`.

<a id="runtime-inspector"></a>

## Runtime Inspector: tracing from a hit to the widget

Runtime Inspector (the **DreamUI Inspector** window in the menu) works on live widget instances and does not depend on recording. It reads the last hit processed by the pointer, shows the widget path, size and nearest user widget class, and traces a click to the final target, handler and source-file line.

<a id="enable-and-pick"></a>

### Enabling and picking

In the Profiler panel, turn on **Inspect → Enable Ctrl+Shift+I**, put focus into the PIE viewport, point at a widget and press `Ctrl+Shift+I`; you can also specify the tracked pointer in the **Pointer ID** field of the same menu. When done, choose **Disable Ctrl+Shift+I**. This hotkey setting applies to all PIE windows in the current process. In a PIE or Development game console you can also enable it with `DreamGUI.Inspect.Hotkey 1`; pressing the hotkey follows the local player associated with the Slate user, using its mouse by default; once enabled, the screen shows a 5-second hint containing the widget path, size and nearest user widget class; `DreamGUI.Inspect.Hotkey 0` turns it off. It is off by default.

To specify a player or pointer in the world that owns the UI, use the console command `DreamGUI.Inspect <UserIndex> <PointerID>` (both arguments default to 0), for example `DreamGUI.Inspect 2 1023`; `DreamGUI.Inspect.Pointer 1023` changes only the pointer used by the hotkey, and restoring `0` means picking with the mouse. Use the ray pointer ID assigned to you; a lifted finger or invalidated ray has no live hit.

The picker reads that pointer's last hit, including disabled widgets layered over an enabled parent widget. It sends no clicks, creates no pointers and does not rerun raycasts at a guessed screen position; while the game is paused the last hit may predate the visible cursor, and a ray that misses clears the hit record. The inspector works independently of recording; Shipping builds omit the commands, hotkey and JSON writer, and calls that export a capture return false.

<a id="event-stages-and-source"></a>

### Event stages and source location

Start recording in the Profiler, click once and pause, then read the rows in **Events** in dispatch order: search `U2 P1023` for one ray, or `U0 P0` for the first mouse; clear the canvas filter to include misses, detached targets and world Actors. Gamepad input shows as `Action.<row name>` with pointer `-1`, where the target is the widget of the winning scope (empty for global bindings) and the handler is the callback receiver; key entries record only press or release, not the physical key name, input character or action display text.

| Stage | Meaning |
| --- | --- |
| Disabled | The top-level widget differs from the target allowed to receive this event |
| Hit or miss | The pointer pipeline determined a target or empty space; `Press`, `Hold`, `Release`, `Hover` describe how it was triggered; cached results may produce a hit without a new ray intersection |
| Route | Widgets or Actors on the actual dispatch path; a parent only appears when dispatch reaches it |
| Handler | A behaviour, Actor or component was called and propagation was allowed to continue |
| Consumed | A handler returned false, blocking propagation to parents; other handlers on the same object may still run; popup interception shows as a separate Popup event |
| Focus | The player's selected widget changed; focus lost/gained rows record the assignment before the callback runs |
| Capture | The pressed target was captured, released or cancelled, describing DreamGUI's press ownership |

A pick opens **DreamUI Inspector** in the picked world and selects the widget in the hierarchy and details; while the widget is still registered, you can also double-click linked widgets in the Profiler panel's **Widgets**, **Invalidations**, **Bindings**, **Hits** or **Events**. A retained recording alone cannot reopen a destroyed instance. The source bar first uses the instance's owning tree, so a named slot can show a child from another Blueprint; for text-authored widgets it resolves the current file and looks up the widget ID case-sensitively. **Reveal .dui** sends the line and column to the DreamGUI VS Code extension through the editor bridge, and requires the extension to be running with the project workspace open to receive it; when the ID does not exist it marks the file and points to the start. **Open Blueprint** opens the asset in Unreal; native widgets with no owning Blueprint show a class path, and cooked builds have no authoring file path. For the extension and bridge see [DreamMCP, scripting and the VS Code workflow](mcp-scripting.md).

<a id="invalidation-and-binding-work"></a>

### Invalidation and binding polling caused by interaction

- **Invalidations**: the innermost observed setter is given in `dirtySources` when a notification is issued. These scopes cover common size, anchor, transform, visibility and opacity setters and polled property writes; notifications outside a scope still have a reason and count. The same setter can dirty several descendants.
- **Bindings**: compare `pollCount`, `pollMs` and `pollSources` on the target widget. The count is the number of attempts by the property polling loop, including attempts skipped because dependencies are incomplete; the duration includes synchronous work in getters/setters; sources identify the getter, target and reason for polling. Field notifications and one-off evaluations are not counted, and each widget keeps at most 8 distinct sources per category. For a deeper audit use `DreamUI.Binding.Dump`.
- **Batches**: after selecting a draw item, **Batch search** reports the final decision captured by the worker thread when creating that batch (such as overlapping incompatible items, 3D barriers, search exhaustion); retained draw items may carry decisions from earlier frames, and an empty `searchStop` means unavailable. **Split vs previous** compares only the final adjacent binding keys. Font batches show `fontAsset`, cumulative `fieldHits`/`fieldMisses`/`bakedGlyphs` and current `pendingGlyphs`; multiple draw items and worlds may share one font asset, so sums double-count.

**Hits** in a retained recording show only individual UI ray intersections before routing. **Events** includes the first pointer ID of navigation and gestures on the same pointer pipeline, but does not capture key values, characters, text-field contents, binding values or clipboard data; at most 1,024 event rows per sample, and `TRUNCATED` covers this limit too. Each row of `frames[].events` in JSON has `userIndex`, `pointerId`, `stage`, `event`, `target`, `handler`, `raycaster`, `widgetIndex`, `canvasIndex`, with missing indices as −1. Object names, display paths and asset paths may carry project information; check before sharing an export.

<a id="debugging-in-the-designer"></a>

## Debugging entry points in the designer

Opening a Dream Widget Blueprint enters the **DreamUI Designer**. It is not a standalone debugger, but the entry points below are good for locating layout and write-back problems first:

- **Layout Debug** in the viewport toolbar shows the selected widget's measure, arrange, slot and clip diagnostics; the same toolbar also has size rules (Custom / Fill Screen / Desired), zoom, rulers, snap guides, safe zone, Respect Locks, Designer Chrome, Preview DPI, Preview Language and Screen Space / Canvas Eye.
- The **DreamUI Source** dropdown manages `.dui` sources: Create Source File... (only when there is no source file), Set Source File..., Open in Default Editor, Show in Explorer, Reveal in VS Code. After saving `.dui` externally, loaded classes recompile automatically after a short change-collection delay; for a single change of more than 8 files, or to rebuild in bulk, use **Rebuild DUI** in the toolbar or Tools menu (`DreamUI.RebuildAll`; asks first, then recompiles all text Blueprints in the project).
- **Open DreamUI Workspace (VSCode)** in the toolbar and Tools menu (`DreamUI.OpenWorkspace`) refreshes the symbol export, rewrites `DreamUI.code-workspace` in the source folder, and opens it with VS Code; these are not console commands, and their names cannot be typed directly into the console.
- Designer write-back failures give DUI7xxx: the file being changed under the edit is DUI7002, a value that cannot be written as a literal is DUI7003, and no line to write — visibility decided by `if`, a loop template, or a row nobody wrote — is DUI7004. When compilation fails, the previous tree is kept and not cleared.

Classes backed by `.dui` treat the file as the single source of truth for the hierarchy, and designer value/structure edits write back to the text; classes not backed by it have no such restriction. Designer gestures and component behaviour are covered by Automation's **Designer** preset, but the official docs explicitly say it is "verified by tests, not verified by eyes", so rough edges may remain. For write-back rules see [The designer and text editing](../authoring/designer.md).

<a id="measurement-commands-and-verification"></a>

## Measurement commands and verification switches

| Command or variable | Effect |
| --- | --- |
| `DreamUI.Capture [Directory]` | Writes the current world's UI as PNG: one for the viewport and one for each root canvas rendered to a render target. Without a directory it writes to a new timestamped directory under `Saved/DreamUI/Captures`. Each call reads images back from the GPU and waits for the render thread to finish its work, so it is not something to do every frame; under `-nullrhi` there is nothing readable, so it logs and returns false |
| `DreamUI.Stats` | Prints per-frame milliseconds and run counts for each phase **since the previous `DreamUI.Stats`**, then resets the counts; phases are `ManagerTick`, `CanvasUpdate`, `Batching`, `DrawCallSubmit`, `RenderRecord`, followed by counters such as batch count, vertex count, uploaded bytes, `DrawCallRebuilds` and `InPlaceRefreshes` |
| `stat DreamGUI` | The plugin's stat group: canvas batching, draw call updates, geometry updates, vertex transforms, layout, property binding polling, root canvas update timing, and animation player counts |
| `DreamGUI.Memory` / `DreamGUI.Memory Json` / `DreamGUI.Memory File=<path>` | For each font's glyph atlas (slice count, GPU/CPU bytes, cells, glyphs, font file bytes), sprite atlas pages, and canvas mesh segments and draw-parameter rows in each world with a UI manager; `Json` changes the printout to JSON, and `File=` writes the JSON to a path relative to `Saved` |
| `UDreamUICaptureLibrary` | `CaptureAll` (same as the command), `SaveViewportToPng` (scene plus screen panels; in game the viewport draws directly into the window with no inter-frame texture, so it returns false and tells you to use the engine screenshot request), `SaveCanvasToPng`, `SaveRenderTargetToPng` (keeps alpha), `GetCaptureDirectory` |
| `r.DreamUI.VerifyPartialPrepare 1` | Compares every incremental prepare against a full prepare; a difference is an ensure naming the canvas; off by default, and it has a cost when on |
| `r.DreamUI.VerifyKeptPointers 1` | Re-checks retained objects every frame (widget canvases, canvas render layers, manager canvases, animated property binding objects) when they are used, ensuring on mismatch; off by default |
| `DreamGUI.Text.VerifyIncremental 1` | Lays out every incremental layout based on retained state again from scratch and compares; logs the first difference and adopts the new result; off by default |
| `dreamgui.ListPendingWidgets` | Lists widgets created with `ConstructWidget` but not yet added anywhere (parked state) and how long they have been waiting |
| `DreamGUI.Diag.FindTreeBridges` | Lists references held by the current world's level (Actors, components or subobjects) to a DreamGUI widget tree, and which tree they belong to |
| `DreamGUI.Text.ShapeCacheFlush` | Clears the text shaping cache, keeping counters |
| `DreamUI.Binding.Dump` | Lists each live user widget with property bindings: how many bindings subscribe, how many read every frame, how many are constant, how many are legacy format, and for each per-frame binding which member keeps it polling |
| `DreamUI.Binding.ForcePoll 1` | For widgets initialised afterwards, switches all dependency-subscribing bindings back to per-frame reads; use it to distinguish "nobody announced a change" from "it never changed"; default 0 |
| `DreamUI.ExportSymbols` | Rewrites symbols in `Intermediate/DreamSource/ui.db` for the VS Code extension to read |
| `dreamgui.LayoutTrace 1` / `dreamgui.ScrollBoxTrace 1` / `dreamgui.DumpMaterialDraws 1` | Log the rectangles of each panel arrange and submit, scroll box drag deltas and physics ticks, and the branches taken by screen-space material draw attempts |

For a buffered designer viewport, `UDreamUICaptureLibrary::ReadViewportPixels` reads the whole image and `ReadViewportPixel` samples one pixel at a zero-based position from the top left. Both return opaque colors and leave the viewport ready for Slate to repaint, even if the scene has not drawn another frame. Use the engine screenshot request for a window drawn directly to its back buffer.

`DreamUI.OpenWorkspace` and `DreamUI.RebuildAll` are not console commands but command IDs on the toolbar and Tools menu; each has a tools variant (`DreamUI.OpenWorkspaceTools`, `DreamUI.RebuildAllTools`). In Unreal Insights, each phase is also a named scope starting with `DreamUI_` (`DreamUI_LayoutPass`, `DreamUI_UpdateRootCanvases`, `DreamUI_TextLayout`, `DreamUI_RecordScreenSpace`, `DreamUI_WorldSpaceRaycast`, etc.); fine-grained per-canvas/per-widget scopes are on a separate `DreamUIDetail` channel, off by default, enabled with `-trace=default,DreamUIDetail` or `Trace.Enable DreamUIDetail` when needed. The test host enables two verification switches in `[ConsoleVariables]` of `Config/DefaultEngine.ini`, so the whole test suite runs under them; benchmarks turn them off in measurement sessions.

<a id="recording-off-screen"></a>

### Recording off screen

To capture screenshots and video without opening a window, use `-RenderOffScreen` together with the engine's movie capture. There are two traps:

- **Pass both `-ForceRes` and a resolution** (`-ResX=1920 -ResY=1080 -ForceRes`). Otherwise the window uses desktop scaling and the viewport is smaller than requested (it may be 888 × 500 on a scaled desktop), and UI laid out for that smaller viewport is drawn twice as large as its design size.
- **Record one at a time.** Captures write to the same shared output folder, so two recordings at once overwrite each other's frames; wait for the first to finish, or move the first one's files away before starting the second.

<a id="switches-for-a-b-runs"></a>

### Switches suited to A/B runs

These variables exist for measurement: measure A, switch, measure B. The default is the shipping behaviour; the table lists common ones, and the full list can be found where ConsoleVariables are defined in the source.

| Variable | Default | Meaning |
| --- | --- | --- |
| `r.DreamUI.RenderLayers` | 1 | Widgets whose render transform keeps changing become render layers, and the canvas moves the geometry under them on the GPU |
| `r.DreamUI.RenderLayerPromoteFrames` / `DemoteFrames` / `MaxPerCanvas` | 2 / 60 / 8192 | How many consecutive frames a `RenderLayer=Auto` widget changes before promotion, how many still frames before demotion, and how many layers at most are built per canvas |
| `r.DreamUI.ParallelLayerRowsMin` / `ParallelVertexRefreshMinCanvases` / `ParallelLayerPlacementMinCanvases` / `ParallelRaycastMinCanvases` / `ParallelRaycastMinVisuals` | 2048 / 32 / 32 / 32 / 2048 | Thresholds for multithreaded render-layer table row writes, vertex refresh, render-layer placement and parallel raycasts |
| `r.DreamUI.QuietRenderLayers` / `RefreshMovesInPlace` / `DeferTransformNotifications` | 1 / 1 / 1 | No traversal under a moving render layer when nobody needs it; move-only widgets keep their draw call and refresh only vertices and bounds; moves are announced together at the manager's next flush |
| `r.DreamUI.AsyncVertexTransformMinVertices` / `EditorWorldTickIntervalDuringPlay` | 256 / 0.5 | Geometry with at least this many vertices transforms on a worker; update interval (seconds) for editing level UI during a play session |
| `DreamUI.Animation.Ticker` / `DirectEvaluation` / `LitePlayer` / `ReusePlayers` / `MaxSparePlayers` | 1 / 1 / 1 / 1 / 2 | Animation players are driven by DreamGUI's ticker, evaluated directly from channels, time themselves between bounds, reuse finished players, and keep spare players per animation component |
| `DreamTween.MaxStepSeconds` | 0 | Maximum tween steps per frame; 0 turns it off; avoids entry animations jumping straight to the end after a loading hitch |
| `DreamGUI.Text.SmallTextCoverage` / `SmallTextMaxPixelSize` / `SmallTextOnMove` | -1 / 0 / 0 | Whether small text uses hinted coverage glyphs (−1 follows project settings), the project's small-text pixel cut-off, and the strategy when small text moves off the pixel grid: repaint, keep, or draw the distance field first |
| `DreamGUI.Text.IncrementalLayout` / `IncrementalParse` / `IncrementalMeasure` / `InPlaceDisplayList` | 1 / 1 / 1 / 1 | Text boxes and long text that changes continuously re-lay out only near the edit; incremental layout, local re-parse, local shaping/measure, and in-place display-list rewrite |
| `DreamGUI.Text.ShapeCache` / `ShapeCacheKB` | 1 / 4096 | Reuse shaped words; the shaping cache budget is about 15000 words, and changing it clears the cache |
| `DreamGUI.Scroll.SnapToDevicePixels` | 0 | A 2D canvas scroll view moves content in whole device pixels, preserving small-text pixels |

For log categories, diagnostic codes and troubleshooting paths for common failures see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md); for more complete properties, classes and function signatures see the [API reference](../Reference/index.md).

<a id="known-limits"></a>

## Known limits

- These tools are available only in the Win64 editor; commandlets do not register them, and Shipping builds omit Profiler recording and Runtime Inspector's commands and hotkey.
- Component Studio captures depend on a rendering RHI; snapshots are refused while shaders or glyphs are still compiling. Profiler records CPU world timings and cannot by itself determine GPU cost; one world at a time, and there are limits on both a single frame and the whole history. Runtime Inspector only reads the last hit and does not redo raycasts.
- The designer is "verified by tests, not verified by eyes": automation covers the main gestures, but nobody has walked through every corner; report rough edges.
- Entry points and options of the editor tools are subject to the source registration and the official tool docs.
