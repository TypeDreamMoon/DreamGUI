---
title: "Converting a designer-built widget Blueprint to .dui"
description: "This page explains how to export a widget Blueprint whose hierarchy was built by hand in the DreamGUI designer into .dui, including entry points, pre-checks, backup, lossy boundaries and verification after conversion."
---

**Convert to Text** and `DreamUIConvertBlueprints` turn a widget Blueprint whose hierarchy was built by hand in the DreamGUI designer into a class described by `.dui` text. It handles DreamGUI's own `UDreamWidgetBlueprint` — not UMG's `UWidgetBlueprint`. Conversion cannot be undone, so content the file cannot hold is listed first and conversion proceeds only after confirmation; a backup is also left beside the asset before starting.

<a id="scope"></a>

## What it converts and what it does not

| Object | Convertible | Notes |
| --- | --- | --- |
| A `UDreamWidgetBlueprint` whose hierarchy was built in the DreamGUI designer and that does not point at a `.dui` yet | Yes | Parent-class requirements are below; after conversion the class uses `.dui` as its hierarchy source |
| A `UDreamWidgetBlueprint` already pointing at a `.dui` | No | Reports "authored in … already"; edit the existing source file or change source file directly |
| Engine UMG's `UWidgetBlueprint` | No | It is outside the converter's filter and implementation; passing one is skipped as "not a DreamUI widget Blueprint or failed to load" |
| Putting UMG widgets into a DreamGUI screen | Not applicable | Use `UDreamNativeWidgetHost` to render UMG as a hole in the DreamGUI screen, see [Embedding UMG in DreamGUI](../features/umg-interop.md) |

What stays in the Blueprint after conversion: event graphs, functions and variables. What is written into the `.dui`: the hierarchy, non-default values, behaviours and panels, `<-` property bindings, `->` event routes, `viewmodels` declarations, and the animations owned by the asset (listed as `timeline Name external`). Node ids use the variable names the compiler gave the controls directly, so controls, variables, binding keys and animations referenced in the event graph match by name. See [What gets written](#what-gets-written) below.

<a id="preconditions"></a>

## Preconditions for conversion

Pre-checks test each condition; failing any of the following refuses conversion (neither assets nor files are changed):

- The Blueprint has a convertible hierarchy: `WidgetTree` is valid and has a root control. With no hierarchy it reports "the Blueprint has no hierarchy to convert".
- The Blueprint currently has **no** `.dui` source. With a source file already it reports `it is authored in '<file>' already`.
- The parent class must be `UDreamUserWidget` or derive from `UDreamTextUserWidget`:
  - When the parent class is exactly `UDreamUserWidget`, conversion automatically changes it to **`UDreamTextUserWidget`** (its subclass; the event graph is unaffected).
  - When the parent class already derives from `UDreamTextUserWidget`, it passes directly.
  - Any other parent class is refused. First make that C++ base class inherit `UDreamTextUserWidget`, then come back and convert.
- The target file **does not exist**. The converter never overwrites an existing file.

The target path algorithm is `<project source root>/<path under the mount point>/<asset name>.dui`. For example `/Game/UI/WBP_Login` becomes `DreamSource/UI/UI/WBP_Login.dui` (note that the `UI` subdirectory after `/Game/` is kept). When the project has changed its source directory settings, the target lands in the currently configured source root; for source directories and path resolution see [Source directories and legacy DUI folders](../start/source-directory.md).

Put the Blueprint under version control before converting, or at least make sure the backup location is writable. Conversion itself cannot be undone; the backup is the only way back.

<a id="entry-points"></a>

## Three entry points

| Entry point | Use | Notes |
| --- | --- | --- |
| **Convert to Text** in the designer toolbar | Single Blueprint | Only shown for Blueprints with no `.dui` |
| **Convert to Text (.dui)** in the Content Browser context menu | Multi-select, several at once | Pre-checks and confirms one by one |
| The `DreamUIConvertBlueprints` commandlet | Batch, scripts, CI | No editor UI; parameters decide whether lossy conversion is allowed |

<a id="in-the-editor"></a>

### Converting in the editor

1. Select one or more widget Blueprints and run the menu above.
2. Each Blueprint is pre-checked. If the file cannot hold some content, a confirmation dialog pops up for each, listing the `not in the file` items and explaining what will be lost; choose to continue and that Blueprint converts, cancel and it is skipped.
3. When conversion finishes a summary pops up: how many converted, how many skipped, and a report per Blueprint (target file, items that could not be written, backup path, differences after compiling).
4. Converted Blueprints are marked modified, may have had their parent class changed and are recompiled; remember to save the assets. The backup asset is created in the same operation and needs saving too.

<a id="commandlet"></a>

### Batch conversion from the command line

```text
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Path=/Game/UI -DryRun
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Path=/Game/UI -AllowLoss
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUIConvertBlueprints -Assets=/Game/UI/WBP_A,/Game/UI/WBP_B
```

Parameters and behaviour:

- **Exactly one of `-Assets=<comma list>` or `-Path=<directory>` is required**; with neither it prints `Nothing to convert: pass -Assets=... or -Path=...` and returns 1. `-Path` recursively collects every `UDreamWidgetBlueprint` asset under that directory; `-Assets` is a comma-separated list of asset paths.
- **`-DryRun`**: pre-checks only, prints the report, changes nothing. When the pre-check finds residue it counts as "can continue" only together with `-AllowLoss`; otherwise that Blueprint counts as skipped.
- **`-AllowLoss`**: allows conversion to continue and drop the residue listed in the report.
- A real conversion saves each converted Blueprint **and** its backup; if any Blueprint is skipped or fails the command returns 1, and 0 when all succeed.
- A path that is not a `UDreamWidgetBlueprint` or fails to load is skipped and counted as failed.
- Each Blueprint's report is written to the log in the form "Blueprint path -> target file, `cannot convert:`, `not in the file:`, `differs after compiling:`, `backup:`"; the last line is `DreamUIConvertBlueprints: <converted> converted, <skipped or failed> skipped or failed, of <total>` (`-DryRun` adds `(dry run)`).

For batch conversion it is recommended to always run `-DryRun` first to read the report, then decide whether to add `-AllowLoss`.

<a id="what-gets-written"></a>

## What gets written to the file

The converter does not write a separate printer; it reuses the same code the designer uses to write back `.dui`: it first creates a file with only a root node, then hands the Blueprint's current tree to write-back as "the tree the designer has just edited", then writes bindings and routes as statements and lists animations as `timeline Name external`. So the converted file follows the same rules as files written by the designer later; there is no "converter writes one thing, designer another".

| Content | Form written to the file |
| --- | --- |
| Hierarchy | The node tree, with every control's position and size, panel and `+` behaviour components |
| Values | Every property value that differs from the default, written on the line that holds it |
| Bindings | Every property binding written as a `Property <- Function()` statement |
| Routes | Every event route written as an `Event -> Handler` statement |
| Viewmodels | When there are `ViewModelSlots`, a `viewmodels { … }` block listing them by class and name |
| Animations | The asset's animations listed by name as `timeline Name external`; the animation itself stays in the asset and is still edited in Sequencer |
| Node ids | The compiler's variable names for the controls; before write-back the controls are renamed to those names so that animations and the like carry over by name at compile time |

Event graphs, functions and variables are not copied into the `.dui`; they stay in the Blueprint. The `class` line points at this Blueprint, and compiling builds the text into the same class tree. For the syntax and semantics of bindings and routes see [Event routes, bindings and viewmodels](bindings.md).

<a id="backup-and-rollback"></a>

## Backup and rollback

Before anything is actually changed, the original Blueprint is copied to a backup asset, named `<AssetName>_PreDui` by default, in the same directory (if that name is taken, a unique asset name is used; trust the `backup:` path in the report).

The order is: pre-check → check errors and residue → create the backup asset → create the target directory and write the `.dui` (without overwriting existing files) → rename controls to their node ids → change the parent class and recompile if needed → point the class at the `.dui` and compile → compare the rebuilt tree with the pre-conversion tree and report `differs after compiling`. Failure at any step is explained in the report.

- **Conversion cannot be undone** (it is not in a transaction); the backup is the way back. Once you have confirmed the result, delete the `_PreDui` backup yourself.
- The backup is made before any modification; if creating it fails, conversion stops and writes no file.
- An existing target file is refused in the pre-check, so your existing `.dui` is never overwritten.
- The command saves the converted Blueprint and backup for you; in the editor, save the assets yourself after converting.

<a id="lossy-boundaries"></a>

## Lossy boundaries and confirmation

`.dui` is text, and some asset state has no line or literal to express it. The pre-check collects these one by one as **residue**, and conversion refuses when there is residue by default; in the editor you decide in the per-Blueprint confirmation dialog, and on the command line you must pass `-AllowLoss` explicitly. Dropped content cannot be recovered (except by rolling back to the backup).

Typical sources of `not in the file:` in the pre-check report:

- **Values with no spelling**. A value that is a non-finite float, or an object reference with a subobject path or pointing at an object inside another file's hierarchy, and so on, has no literal spelling in `.dui`.
- **Nodes or bindings with no line to go on**. Some property, behaviour or node has no writable line in the generated text; some binding or route cannot be placed on a corresponding statement in the file.
- **An `each` binding authored on the asset**. The report says `an 'each' binding authored on the asset: write it as an 'each' block by hand`; such bindings do not automatically become `each` blocks and must be rewritten by hand after conversion.
- **Missing viewmodel classes**. A declared viewmodel slot with no class to write is reported item by item.
- **Differences between the tree before and after conversion**. The pre-check rebuilds a tree from the generated text and compares it with the original tree; differences in shape, values or unwritable properties enter the residue list. If the generated text cannot build a tree at all, that is an error, not residue.

Another class is **errors**, meaning this Blueprint cannot be converted at all: no hierarchy, already described by `.dui`, disallowed parent class, target file already exists, hierarchy cannot be copied, generated text cannot build, and so on. Errors are not let through by `-AllowLoss`.

At compile time after conversion there is one more comparison between the rebuilt tree and the pre-conversion tree; mismatches are written into the report as `differs after compiling:` (for example a different shape, a property written with another value in the file, or a value with no spelling in `.dui`). These do not stop the conversion, but they mean the original tree was not fully preserved, and each should be checked or the backup rolled back to.

Suggested handling: fix what you can before converting (make the C++ base class inherit `UDreamTextUserWidget`, fill in viewmodel classes, remove references that cannot be spelt, rewrite `each` bindings as `each` blocks in the language); when you really want to accept the loss, confirm or add `-AllowLoss`. For the write-back's own refusal rules (`DUI7003`, `DUI7004`) and writable scope see [The designer and text editing](designer.md).

<a id="after-conversion"></a>

## After conversion

The converted class now has `.dui` as the single source of its hierarchy:

- The `SourceFile` in class defaults points at the new file and the hierarchy is built from it; **Convert to Text** no longer appears in the toolbar.
- The designer becomes the file's graphical front end: property, structure, binding and route edits are written back to the file; edits the file cannot hold are refused before anything happens. See [The designer and text editing](designer.md).
- Saving the `.dui` in an external editor recompiles loaded classes; for batch rebuilding use **Tools ▸ Rebuild DUI** or `DreamUICompileWidgets`.
- Animations in the asset are now listed in the file as `timeline ... external`, while the animations themselves are still held by the asset and Sequencer; this differs from a file-owned timeline written by hand.

Verifying a conversion:

1. Read the report: `cannot convert:` and `not in the file:` are empty, or you have confirmed you accept the loss; `differs after compiling:` is empty.
2. Open the Blueprint and confirm the hierarchy matches what it was before conversion (node names are the compiler variable names, not the old display names); compile with no errors.
3. Trigger each event route and binding once and confirm handlers and variables are still connected; if there are animations, use `PlayAnimation` or Sequencer to verify the `timeline ... external` items are still there.
4. Check that the target `.dui` is accepted by the language compiler, and continue editing through the entry points in [Writing interfaces in .dui text](dui.md); commit the `.dui` and the Blueprint asset to version control together.
5. When everything is confirmed, delete the `_PreDui` backup; if you find something unacceptable, restore the asset from the backup and delete the generated `.dui`.

<a id="troubleshooting"></a>

## Common problems

| Symptom | Cause and handling |
| --- | --- |
| The command line reports `not a DreamUI Widget Blueprint, or it did not load` | A UMG `UWidgetBlueprint` was passed, the path is wrong, or the asset failed to load; this command only handles `UDreamWidgetBlueprint`. For UMG interop see [Embedding UMG in DreamGUI](../features/umg-interop.md) |
| It reports `it is authored in '…' already` | The Blueprint already has a `.dui` source file; no conversion is needed, edit the source file or change source file directly |
| It reports the parent class is neither `UDreamUserWidget` nor `UDreamTextUserWidget` | Make that C++ base class inherit `UDreamTextUserWidget` and retry; a plain `UDreamUserWidget` gets its parent class changed automatically |
| It reports `'…' exists already, and a conversion never writes over a file` | A file already exists at the default target path; move or rename the existing file, or check whether `SourceDirectory` points where you expected |
| An `each` binding appears in the residue | The converter does not generate `each` blocks automatically; accept the loss first, then write an `each` block by hand following [Writing interfaces in .dui text](dui.md), or adjust the original Blueprint before converting |
| `-Path` finds nothing and returns 1 | No `UDreamWidgetBlueprint` under the path, or another asset type was given; run `-DryRun` first to confirm the report |
| The commandlet converted some Blueprints but still returns 1 | It returns 1 whenever any Blueprint is skipped or fails; check the final summary and each Blueprint's `cannot convert` / `not in the file` |
| The report after conversion says `differs after compiling` | Some value or structure was not fully preserved; check each item against the report, and roll back from the `_PreDui` backup if needed |
| It reports `converted, but the packages could not be saved` | The asset packages are read-only or in use; fix the save problem and rerun (the target file may already exist, so check the state first) |
| It reports `the class could not be pointed at the file; set it with Set Source File...` | The file was written but setting `SourceFile` failed; in the Blueprint designer run Set Source File... manually to point at the generated `.dui` and compile |
