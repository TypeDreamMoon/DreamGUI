---
title: "Component Studio"
description: "Preview a Widget Blueprint in two isolated worlds, try sample data and states, step a timeline and compare rendered PNGs."
---

## Open a component

Choose **Window → DreamGUI Component Studio** in the level editor. Press **Demo** for a self-contained relay card.
In column B, select **Error**, **Light** and **Gamepad**. The card now shows a lost connection and a controller prompt.
Column A still shows the original keyboard version. **Copy across** replaces the other column's settings with this
column's, useful for comparing the effect of one change.

| Source | What happens |
| --- | --- |
| Widget Blueprint picker | Loads an existing DreamGUI Widget Blueprint. The preview uses the Designer's instancing path, including its hidden-widget set. |
| **Compile .dui...** with a `class` line | Runs the normal [source compiler](dreammcp.md) in memory, including dependencies. It may create or modify the named Widget Blueprint. Check the class path first. Studio does not save these packages. |
| **Compile .dui...** without a `class` line | Creates a temporary Blueprint under `/Temp` with the default text widget parent. Compile any referenced components first. A styles-only library has no screen to show. |
| **Reload** | Re-reads and recompiles the selected file, or reinstantiates the selected Blueprint. |

Each side owns its own preview world, canvas, screen instance and render target. Selecting a sample, state or
device acts on that instance. Recompiling a Blueprint releases affected trees before reinstancing and builds
them again after the compile. The [demo source](../../DreamSource/UI/Examples/ComponentStudio.dui) is a classless
draft that works without creating a project asset.

## What each control changes

- **Width, height and DPI** set physical pixels and pixels per canvas unit. A 1080 × 1920 target at 2.0 uses a
  540 × 960 layout. The panel scales the resulting picture to fit. PNG files retain the target resolution.
  Each dimension accepts 64 through 4096 pixels and the scale accepts 0.25 through 4.
- **Language** accepts a culture such as `ja` or `fr-CA`. It sets the language used for text shaping, fallback and
  line breaking. For keyed text Studio checks the project's compiled game localization resources for that
  culture and its fallbacks, including the source hash. Unmatched text keeps the original string.
  Use a text override for translations still in review. The editor's culture stays unchanged.
- **Original, Dark and Light** select a backdrop and, when present, the matching `Theme` state. Dark and Light
  request the corresponding named variant on controls using the project style sheet. Enter another
  [style variant](../controls/styles.md) to override that name. Inline styles retain their authored colors.
- **Keyboard, Gamepad and Touch** report the device to input user 0 in that world and select the corresponding
  `Input` state when declared. The demo changes the actual prompt text by showing the matching widget.
  The buttons simulate device selection only. They do not drive gameplay or send physical input.
- **State buttons** come from the widget's declared groups. Each button starts the authored transition.
  A group driven by a binding can switch again when its source changes. Use the data controls to test that path.

## Try different data

**Authored** keeps the initial values. **Sample**, **Empty**, **Loading** and **Error** select a state of the same
name in a `Data` group, if present. For each declared concrete `UDreamViewModel` slot they also create a fresh
transient instance, mark it as design time and call `SetViewModel`. This replaces the slot on the preview
without editing a shared object. Abstract types and unrelated UObject types are skipped. The column reports
the number of sample view models installed.

Sample seeds writable Blueprint fields with example text, 42 for integers and 0.75 for floating-point values.
Empty clears text, numbers and arrays. Loading and Error supply status text and clear arrays. State and Status
names receive the selected case. Boolean names containing Loading, Error, Empty, Ready or HasData follow
the matching case. These generic values are starting points. For game-specific values, commit a flat JSON
object in the sample field, for example

```json
{"Player.Name":"Jin","Player.Gold":17,"Player.bIsDead":false,"Text.Title":"Relay station"}
```

Each key names a declared slot and a writable Blueprint-visible member, or `Text.` followed by a text widget's
display name. Text overrides target the first matching visual. Supported sample fields are text, string, name,
boolean, int32, float and double. A missing field or an incompatible value displays an error. A live binding
can write a text override back on its next evaluation. Override its source field to keep it stable.

## Inspect motion and compare pictures

Select a timeline in either column. **Play**, **0.25x**, **Pause** and **Step 1/60 s** share one playback rate.
Each column has its own elapsed time. Changing a profile rebuilds just that column. **Rewind** rebuilds both
and pauses at time zero with the selected states applied. To inspect a transition, pause, select another
state and step. To compare an animation frame, rewind and step the same number of frames on each run.

1. Wait for materials and fonts to finish compiling. **Capture PNG** writes a timestamped picture. The
   screenshot controls pause both previews.
2. **Set baseline** writes or replaces `baseline.png` for this configuration.
3. **Compare** writes `actual.png` and, for a readable baseline of matching dimensions, `diff.png`.
   A pixel turns red if any of its four 8-bit channels differs by more than 2. The result reports the
   changed pixel count and largest channel error. Any changed pixel fails the comparison.
4. **Show files** opens the configuration folder under `Saved/DreamGUI/ComponentStudio/`. The key includes
   the source, resolution, DPI, data case, JSON text, theme, variant, device, language, selected states and
   timeline. It excludes playback time so the same baseline can reveal a change in timing.

A Null RHI session supports layout, samples, state controls and the panel tests. Reading a render target and
playing a world-driven movie scene require a rendering RHI. Run `DreamGUI.ComponentStudio.` with the
[automation suite](tests.md) under Quick and Rhi for both paths.

The Rhi test `DreamGUI.ComponentStudio.DrawsTheComponentAndItsDisabledState` also writes a 1560 × 1040
picture of the complete Slate page to `Saved/DreamGUITests/Captures/ComponentStudio.png`. It checks the
card's visible and hidden pixels separately and looks for the demo's blue action in both preview panes.
