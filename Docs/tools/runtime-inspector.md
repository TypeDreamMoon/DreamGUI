---
title: Runtime Inspector and input routing
description: Pick a live DreamGUI widget, locate its source, and trace a pointer from raycast through handlers, focus and capture.
---

## Pick a live widget

In the Unreal Editor, choose **Window → DreamGUI Profiler → Inspect → Enable Ctrl+Shift+I**. Start PIE,
click inside the game viewport and move the pointer over the control. Press **Ctrl+Shift+I** to open
**DreamUI Inspector**. No recording is needed. The **Inspect** menu also has a **Pointer ID** field for
a tracked ray. Choose **Disable Ctrl+Shift+I** when finished. The shortcut setting applies to all PIE
windows in the current process.

To inspect a recorded row while PIE is still running, select the row and choose **Inspect → Open live
widget in Inspector**. The command is disabled when the widget has gone away or the row has no widget link.

The console in PIE or a Development game can also enable the shortcut with `DreamGUI.Inspect.Hotkey 1`. Focus the game viewport,
point at the UI and press **Ctrl+Shift+I**. The shortcut follows the local player associated with the Slate
user and defaults to that player's mouse. A five-second screen message shows the widget path, size and
nearest user widget class. Disable the shortcut with `DreamGUI.Inspect.Hotkey 0`. It starts off.

For a specific player or a tracked controller, use the console in the world that owns the UI.
`DreamGUI.Inspect 2 1023` inspects user 2, pointer 1023. Both arguments default to zero.
`DreamGUI.Inspect.Pointer 1023` changes the pointer used by the shortcut. Use the ID assigned to your own
ray pointer. Restore `0` to pick with the mouse. A lifted finger or a retired ray has no live hit.

The picker reads the last hit processed by that pointer, including a disabled widget covering an enabled
parent. It does not send a click, create a pointer, or redo a trace at a guessed screen position.
When the game is paused the last processed hit can be older than the visible cursor. A missed ray clears it.
The inspector works independently of recording. Shipping builds omit the command, shortcut and JSON writer. Calls to export a capture return false.

## Follow a gamepad action

On **Events**, look for `Action.<row name>` and pointer `-1`. The target is the winning scope's widget,
or empty for a global binding. The handler is the callback receiver. An action can begin a hold and then
be canceled on release without executing. The focused control receives a key before named actions.
A consumed focus route explains why the action never ran. Key entries record only down or up.
The trace does not store physical key names, typed characters or action display text.

## Find the source in PIE

A pick opens **DreamUI Inspector** on the picked world and selects the widget in its hierarchy and details.
You can also double-click a linked widget on **Widgets**, **Invalidations**, **Bindings**, **Hits** or **Events**
in the [Profiler panel](profiler-panel.md) while the widget is still registered. A retained recording alone
cannot reopen a destroyed instance.

The source bar uses the instance's owning tree first, so a named slot can display a child from another
Blueprint. For text-authored widgets, the inspector parses the current file and looks up the case-sensitive
widget ID. **Reveal .dui** sends its line and column to the DreamGUI VS Code extension using the editor bridge.
Open the project workspace with the extension running to receive it. If the ID is absent, the bar identifies
the file and the request points at the beginning. **Open Blueprint** opens the asset in Unreal. Native
widgets without an owning Blueprint show their class path. Cooked builds have no authoring file paths.

## Follow a click

1. Start recording on the player’s world in **Window → DreamGUI Profiler**, click once and pause recording.
2. Choose a frame and open **Events**. Search for `U2 P1023` to follow one ray or `U0 P0` for the first mouse.
   Clear the canvas filter to include misses, detached targets and world actors.
3. Read the rows in recorded order. Select a row for its target, handler and raycaster paths.
   If the press and release landed in different frames, use the timeline arrows to follow the second edge.

| Stage | Meaning |
| --- | --- |
| Disabled | The top widget differed from the target permitted to receive the event. |
| Hit or Miss | The pointer pipeline settled on a target or empty space. Press, Hold, Release and Hover describe the trigger. A cached result can produce a Hit without a fresh ray intersection. |
| Route | A widget or actor on the actual dispatch path. A parent appears only if dispatch reached it. |
| Handler | A behaviour, actor or component was called and allowed propagation. |
| Consumed | The handler returned false, blocking propagation to the parent. Other handlers on the same object can still run. Popup interception appears as a separate Popup event. |
| Focus | The player's selected widget changed. A lost or received row records the assignment before callbacks run. |
| Capture | A press target was acquired, released or cancelled. This describes DreamGUI press ownership. |

**Hits** still shows the individual UI ray intersections before routing. **Events** includes navigation through
the same pointer pipeline and the first pointer ID for a gesture. It does not capture key values, characters,
text field contents, binding values or clipboard data. Object names, display paths and asset paths can contain
project-specific information. Review them before sharing an export.

Recording keeps up to 1,024 event rows per sample. The **TRUNCATED** flag also covers this cap.
JSON preserves chronological order in `frames[].events`. Each row contains `userIndex`, `pointerId`, `stage`,
`event`, `target`, `handler`, `raycaster`, `widgetIndex` and `canvasIndex`. An absent index is −1.

## Diagnose work caused by the interaction

- On **Invalidations**, inspect `dirtySources` for the innermost observed setter when a notification was emitted.
  These scopes cover common size, anchor, transform, visibility and opacity setters and polled property writes.
  A notification outside those scopes still has a reason and count. The same setter can dirty several descendants.
- On **Bindings**, compare `pollCount`, `pollMs` and `pollSources` on the target widget. These count attempts by the
  property poll loop, including attempts skipped for incomplete dependencies. Durations include synchronous work
  in the getter and setter. The source identifies the getter, destination and why polling was chosen. Field
  notifications and one-time evaluations do not contribute. At most eight distinct sources per category are
  retained on each widget. For a deeper audit use `DreamUI.Binding.Dump`.
- On **Batches**, select a draw. **Batch search** reports the terminal decision captured when the worker created
  that batch, such as an overlapping incompatible draw, a 3D barrier or an exhausted search. Retained draws can
  carry a decision from an earlier frame. An empty `searchStop` means unavailable, including structural markers
  and draws built before recording. **Split vs previous** separately compares the final adjacent binding keys.
- Font batches show `fontAsset`, cumulative `fieldHits`, `fieldMisses` and `bakedGlyphs`, and current `pendingGlyphs`.
  Compare the same font across frames. Several draws and worlds can share the same asset, so summing the rows
  would double-count it.
