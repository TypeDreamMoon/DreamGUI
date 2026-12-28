---
title: "The designer and text editing"
description: "This page explains how the designer and the text edit each other once a `.dui` is pointed at a widget Blueprint: which lines are written back, when compilation is triggered, which edits are refused with DUI7004, and the verification steps."
---

Opening a DreamGUI widget Blueprint (`UDreamWidgetBlueprint`) enters the **DreamUI Designer**. It has two modes: *Designer* (canvas, palette, hierarchy, details panel, animation editor) and *Graph* (Blueprint event graph). The designer edits a preview instance of this class, and changes are written straight back to the **class**, so there is no "apply" step and no per-instance override list to reconcile.

Once the `SourceFile` in class defaults points at a `.dui`, the file is the single source of truth for this class's hierarchy, and the designer is its graphical front end: it reads the file, writes edits back to the file, and recompiles when the file changes. Edits that cannot be written back explain why before anything happens. For the file syntax and the meaning of each block see [Writing interfaces in .dui text](dui.md); converting a designer-built Blueprint to `.dui` is a separate matter, see [Converting a designer-built widget Blueprint to .dui](convert-to-dui.md).

<a id="opening-and-source-file"></a>

## Entry points: the designer and the source file menu

The hierarchy comes from `.dui` on the condition that the class derives from `UDreamTextUserWidget` (or a C++ subclass). The source file path is stored in the class default's `SourceFile`; it is editor-only data and is stripped when cooking. A relative path is rooted at the project's source folder, usually `DreamSource/UI/`. For source directories and path resolution see [Source directories and legacy DUI folders](../start/source-directory.md).

The **DreamUI Source** dropdown in the toolbar manages this:

| Menu item | Effect |
|---|---|
| `Create Source File...` | Writes a starter `.dui`, points the class at it and compiles; only offered when the class has no source file yet. |
| `Set Source File...` | Chooses an existing `.dui` as the source of this class's hierarchy, then recompiles. |
| `Open in Default Editor` | Opens it with whatever the system associates with `.dui`. |
| `Show in Explorer` | Selects the file in the file browser. |
| `Reveal in VS Code` | Opens it in VS Code and locates it (also in the hierarchy panel's context menu, locating the node's line). |

First-time steps:

1. Create a `DreamGUI Widget` from the Add menu or the Content Browser, choosing `DreamUI Text User Widget` (that is, `UDreamTextUserWidget`) as the parent class; you can also change an existing widget Blueprint's parent class to it. For how to create one see [Creating your first text widget Blueprint](../start/first-widget.md).
2. Open the Blueprint and choose `Create Source File...` or `Set Source File...` in **DreamUI Source**. For a class with no source file set, the toolbar shows *No Source File*.
3. Compile. Once it compiles, the designer's hierarchy is replaced by the tree built from the file, and every node with an id becomes a member variable of the class.
4. Edit the `.dui` in an external editor and save, or keep editing in the designer; both work on the same class.

`Create Source File...` writes a starter file containing a `class` line, a `Widget Root` with anchors, a `+ Overlay`, and a centred `Text` with `FontSize` 24 (with two centring `@slot` lines), ready to compile. `Set Source File...` first converts the path to its portable form (a relative path inside a source root, a `Plugin.X:` path, or an absolute path outside the source roots), then opens a transaction to write the path to the generated class CDO's `SourceFile`, marks the Blueprint structurally modified and compiles immediately. When the class has no generated class CDO, the call returns false at once without touching the parent class defaults. When the Blueprint on the `class` line differs from the class actually being compiled it only warns `DUI6003` and does not stop the compile.

<a id="edits-in-the-designer"></a>

## Editing in the designer

The designer picks by control **rectangle**, not by rendered triangles, so panels that only lay out and have no mesh can still be clicked and receive children. Operations available directly on the canvas include:

- Dragging to move a control; rotation handles; per-axis resize handles; an anchor badge showing and adjusting anchors.
- Marquee selection, dragging a selection out of empty space; dragging a control into another container (drag re-parenting); dragging assets from the Content Browser onto the canvas.
- Snapping and grid guides; aligning selected siblings and distributing spacing in the *Arrange* menu.
- Viewport handles carried by the selected content (deformation lattice points, path points, gradients, shadows, masks, glass and so on); **Tab** cycles between kinds or switches them off, one drag is one undo step, **Esc** reverts.
- The hierarchy panel's context menu: `Wrap With...` (wraps the selection in a new container), `Unwrap`, `Replace With...` (replaces only the layout container, leaving the control's name, position, slot, components and children untouched), `Show / Hide in Designer`, `Lock / Unlock`, `Find References`, `Focus Selection`, `Reveal in VS Code`.
- Renaming, deleting, copy/paste, reordering, adding and removing behaviours, replacing the visual or panel class, changing the class in the class picker.

Each of these gestures is one undo step in the designer; for a class whose source is a `.dui`, the change is written to the file when the mouse is released or the operation committed.

<a id="designer-surfaces"></a>

### Designer surfaces at a glance

| Surface | Highlights |
|---|---|
| Viewport toolbar | *Screen Size* (preview device resolution, orientation flip, resolution guides), *Size Rule* (Custom / Fill Screen / Desired), *Zoom*, rulers and guides, *Layout Debug*, *Safe Zone*, *Respect Locks*, *Designer Chrome*, *Preview DPI*, *Preview Language*, *Screen Space / Canvas Eye*. |
| Palette | Groups match the UMG palette (Basic, Panels, Common, Input, Lists, Scrolling, Containers, Primitive, Shapes, Effects, Components, Modifiers, Advanced, User Created, Legacy); *Legacy* holds the old behaviours and presets replaced by the control library and is collapsed by default; favourites and search are supported. Project-registered control category names come from `DreamUIPaletteCategory`. |
| Hierarchy and details panel | The details panel is arranged by what a control consists of (Layer, Slot, Canvas, Layout, Visual, Panel, Self Layout, Appearance, Behavior, Render Transform, plus Perspective, Navigation, Accessibility, Localization). *Add Component* lists only the components this control supports; the rules are in `FDreamUIComponentSupport`. |
| Layer style | A graphics-editor-style dialog: blend options and an effects list, where you change a stroke, a drop shadow or an outer glow; on `OK` the style is written to the control, one undo step is recorded and it is written to the `.dui`; `Cancel` restores the preview and leaves the file alone. Layer styles can be copied and pasted, and the clipboard contains a few lines of `.dui`. Project presets (gradients, styles, effect parameters) are applied here too. |
| Content Browser | **DreamGUI Widget** at the top of the Add menu and the **DreamGUI** submenu below it (Basic, Fonts, Graphics, Rich Text); widget Blueprint thumbnails are rebuilt from the interface in the asset and drawn, with old thumbnails kept until the next save. |

<a id="colors-presets-and-component-rules"></a>

### Colours, presets and component rules

- **Eyedropper and project swatches.** Next to every colour row in the details panel (`FLinearColor`, `FColor` and colours inside layer styles) are an eyedropper and the project swatches. The eyedropper reads the drawn pixels on the viewport (the control's own effects, layer styles and blending included) and screen pixels elsewhere; picking a colour keeps the row's original alpha and counts as one undo step. The swatches come from `ProjectSwatches` in Project Settings *Dream GUI ▸ Editor ▸ Palette* (stored in `DefaultDreamGUI.ini`) and are shared by the project's members. Every gradient stop has an eyedropper too.
- **Preset libraries.** The *Presets* tab (also in the Window menu) has Gradients, Styles and Effects columns listing the text presets and assets from project settings (`UDreamGradientAsset`, `UDreamLayerStylePreset`): gradients are written as CSS (`linear-gradient(90deg, #FF8A5B, #2B5FD9)`), styles are the lines used when pasting a layer style, and effect parameters are one line of an effect node or behaviour. Double-click, *Apply to Selection* or drag onto a control to apply one; each is one undo step and is written to the `.dui`. *Apply as a Copy* writes the values instead of continuing to follow the asset, and *Save Selection* stores the current selection as a new preset. A style preset can carry layer blend options (`bIncludeBlending`).
- **Rules for addable components.** `Add Component` lists only the components the current control supports: mesh modifiers need a visual that builds a mesh, `UISpriteSequencePlayer` needs Sprite, `UISpriteSheetTexturePlayer` needs Texture, `UITextHyperlink` and text animations need Text, `UDreamUMGWidgetInteraction` needs a UMG Widget visual, and `UDreamRetainerBox` / `UDreamInvalidationBox` need the control to have a canvas already; canvas, navigation, animation components, named slots, content widgets, Retainer Box and Invalidation Box are one per control, the selectable object family and the scroll view family one each as well, and a content widget is not offered to a control with several children. The rules are defined in `FDreamUIComponentSupport` (`DreamGUIEditor`), and projects can register their own with `RequireVisual`, `RequireComponent`, `OnePerWidget`, `AddRule` in their own editor module; pasted and dropped component assets are checked the same way, and a refused drop explains why.

<a id="what-the-designer-writes-back"></a>

## Write-back: which edits go back to text

The core write-back rule is to **compare values, not the spelling of the text**. A flush rebuilds a reference tree from the current text with the compiler's own `FDreamUITextBuilder` and compares it with the tree the designer currently holds; `(400,240)` and `(400, 240)` are the same value, so lines that did not change are not touched. Write-back only changes the line that holds the value, or adds a line after the node's other lines, leaving the rest byte-for-byte as it was.

| Action in the designer | Form written to the file |
|---|---|
| Changing a property value | Numbers, strings, tuples, colours, enums and asset references are written as literals the language can read. Lists or Sets are written `[a, b]`, Maps `{ key: value }`; a difference in return order alone is not a change. |
| Struct properties | Structs with a specified primary field (`DreamGUI_PrimaryField`) are written as field maps (for example ring menu entries); other structs are written in the quoted engine text form, because fields such as linear colours are quantised through hex. |
| Moving, rotating or scaling a control | Moving recomputes and writes `AnchorData.*`; rotation writes `RelativeRotationEuler = (Pitch, Yaw, Roll)`; scaling writes `RelativeScale`. |
| A value taken from a style component | The node writes its own `+ Component { … }` override line; the shared `style` is left alone. |
| Changing `Tags` | Written as the node's `@tag` lines (merging or removing names, dropping empty lines); a node that writes `Tags = [...]` keeps and rewrites that line; a node with both forms refuses write-back (`DUI7004`). |
| A slot's minimum and maximum desired sizes are equal | Rewritten as `@slot Size = (w, h)`; when not equal, rewritten as `@slot MinDesiredSize = …` and `@slot MaxDesiredSize = …`. |
| Changing a value supplied by a style | The node's `: A : B` clause is not changed; when a value supplied by a style changes, the node's own override line is written. |
| Creating, deleting, copying, pasting, moving, reordering, renaming | Uses the types the file would use (aliases when there is one, container types for plain controls that lay out children); deleting removes the whole block; moving lifts the text and places it before the new sibling; renaming writes the new id plus `(was: OldId)`, and the next compile carries variables, bindings, animation paths and localisation keys across. `rows` rows can be deleted, moved within the table and copied. |
| Behaviours and containers | Adds, removes and moves `+` lines; changing the panel or visual class rewrites the node type or `+` line and drops property lines the new class does not have. |
| Bindings and routes | Bind writes `Property <- Function()`, replacing the line if the property already has one; Remove Binding removes that line (for controls that report values through `OnValueChangedBP`, it also offers the two-way `Property <-> Variable` form, whose type must match exactly); routes from the Events panel are written `Event -> Handler` on the node's own line or in its own `+ Component` block. |
| `rows` tables | One row is one line of text: delete, move and copy all act on that row; a copy's key gets a number appended. |

The designer never overwrites a file that has changed on disk; that case reports `DUI7002` and writes nothing.

<a id="the-text-document"></a>

### Where the text lives

The text lives in `UDreamUIDocument` — a transient `UObject` in `DreamGUIEditor`, one document per file, registered by its normalised absolute path and held by `FDreamUIDocumentHandle`. `UObject` is used so that Unreal's transaction system can undo it: if the text lived outside transactions, `Ctrl+Z` might restore the control while leaving the new value in the file.

Callers must honour three contracts:

1. **The caller owns the transaction.** `SetContent` calls `Modify()` but never opens a transaction; with no transaction it reports rather than quietly making an irrevocable edit.
2. **Memory is authoritative, disk may lag.** When the file is read-only and not checked out, edits stay in memory and report failure, and a later flush retries.
3. **`FlushToDisk` never clears the read-only bit for the caller.** Check the file out through source control; do not bypass source control to make it writable.

A flush is one undo step; when nothing changed `SetContent` is not called and no empty transaction is created. Undo makes the tree regenerate on the next tick.

<a id="unwritable-edits"></a>

## Edits that cannot be written back, and refusals

Some property rows in the designer are greyed out, with the reason in the tooltip: the file writes it with a binding (writing a literal would delete the binding), it comes from loop expansion (copies have no per-instance value), it is not in the writable set for write-back, or its value has no spelling in `.dui` (for example a reference to an object inside another file's hierarchy). Even if these values appear in the preview they never reach the file, and the next compile loses the change; the designer greys them out so that an edit never looks saved when it is not.

Some edits are refused outright before anything happens:

**`DUI7004` (`PatchSyntaxNotWritable`)** — no line can express this edit:

- Visibility of a control shown or hidden by `if`: change the condition, or move the control out of the branch.
- A binding or route on a line that is generated by the front end rather than read.
- Deleting a `for` / `each` template or moving it out of the loop.
- `rows` tables: renaming a row, adding a `+` block to it, moving it out of the table, or placing a node next to the table.
- Changing tags on a node that writes both `@tag` lines and a `Tags = [...]` line; or adding to a node with tag lines a name a `@tag` line cannot hold (containing a space, starting with a digit); a node with no tag lines switches to `Tags = [...]`.
- Keyframes with custom tangents or stepped interpolation in the animation editor.

**Other write-back diagnostics**:

| Code | Meaning |
|---|---|
| `DUI7001` | A change with no home in the file: an unknown node, the property of a binding, or a slot with no block. |
| `DUI7002` | The file changed under a pending modification; nothing was written. |
| `DUI7003` | Its value has no spelling in the language (currently only non-finite floats); the line is left unchanged. |
| `DUI7004` | A change to something no line writes, see above. |
| `DUI7005` | The modified value comes from a style's `+` line and the caller does not write an override line; the designer instead writes a `+` line on the node, and scripts must add that line themselves or change the style. |
| `DUI6023` | The file cannot be written (for example read-only and not checked out) and the flush retried at compile time still fails; the current hierarchy and in-memory edits are kept. Check the file out or fix the write failure, then recompile. |

<a id="animation-and-visual-states"></a>

### Animation timeline and visual states panels

The visual states panel has a different rhythm: it stages edits in the panel and validates only on **Apply**; for text classes, writing the state declarations back and writing the tree happen in the same transaction, followed by a Blueprint compile (saving the Blueprint is still a separate step); `Reload` discards staged edits. For the concrete steps see [Visual states](bindings.md#visual-states).

**Discrepancy on the animation timeline.** The official documentation says two different things: the workflow page says a file-owned `timeline` is read-only in the animation editor and must be written `external` to hand it to Sequencer; the language timeline page and the designer page say the editor can edit it and write each item back (keyframes with custom tangents or stepped interpolation are refused). In the source, `FDreamUITimelineWriteBack::CanWriteBack` allows write-back for classes that are **text-backed and whose `.dui` the editor can write**, so treat it as writable; if your `.dui` is not writable by the editor (read-only, for example), or you want Sequencer's full capabilities, write `timeline Name external`. See [Animation](../features/animation.md).

<a id="compile-triggers"></a>

## When compilation happens

| Trigger | Behaviour |
|---|---|
| A change in the designer | The value or structure is first written back to the file (or the document in session memory), then compiled; on failure the current hierarchy is kept. |
| Saving a `.dui` in an external editor | **Loaded** classes built from that file recompile; changes are collected for 0.75 seconds first (one save in an external editor writes the file several times). |
| Failure notification | A notification with an **Open the file** link; diagnostics go to the MessageLog and the `diagnostics` table of `Intermediate/DreamSource/ui.db`. |
| One change touching more than 8 files | No automatic compile (switching branches or bulk rewriting does this); the notification offers **Rebuild them now**, and the files are kept. |
| A source file is deleted or renamed | A notification lists the classes that lost their source. |
| **Tools ▸ Rebuild DUI** | Asks first, then recompiles every text widget Blueprint in the project and loads those not yet loaded. |
| The `DreamUICompileWidgets` commandlet | Does the same without an editor; see below. |
| Loading a Blueprint | When the fingerprint of the source content it was built from (the `.dui`, every file it `use`s, the Source File path, and the builder, plugin and engine versions) still matches, the hierarchy saved with the asset is kept instead of rebuilding; only when the file changed is it built on load. An explicitly requested compile always builds. |

When compiling a class whose source is text, the path is read from the generated class CDO's `SourceFile` first (falling back to the parent CDO when there is no generated class CDO); if the path is empty the whole text flow returns without touching ordinary widget Blueprint compilation. Then:

- When the open document still has unflushed write-back (`HasUnflushedWrite`), retry `FlushToDisk` first; if it still fails, report `DUI6023` and keep the current hierarchy and edits.
- A missing or unreadable source file reports `DUI6001`, with the path as written, the resolved path and the source roots searched in the message.
- A failed parse returns immediately, keeping the previous hierarchy; the error is already in diagnostics.
- A mismatched `class` line only warns `DUI6003`.
- A successful parse that builds no valid tree or root, with no other errors, reports `DUI6002`.
- Event routes are resolved after the class is built; a handler that is not on the class or has the wrong signature is `DUI6004` / `DUI6005` (see [Event routes](bindings.md#event-routes)).

Diagnostics are written uniformly as `File.dui(line,col): error DUIxxxx: …` and go into the Blueprint compile result, the MessageLog, the `diagnostics` table of `Intermediate/DreamSource/ui.db` (read by VS Code's Problems and DreamMCP's `diagnostics` alike) and [`/docs/diagnostics`](../diagnostics/index.md).

Compiling without an editor:

```text
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -Manifest=Tools/widgets.json [-Only=WBP_A,WBP_B]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -All [-Path=/Game/UI]
```

```json
{ "widgets": [
    { "asset": "/Game/UI/WBP_Row",    "parent": "/Script/MyGame.MyRow", "source": "UI/Row.dui" },
    { "asset": "/Game/UI/WBP_Screen", "parent": "/Script/MyGame.MyScreen", "source": "UI/Screen.dui" } ] }
```

You must pass `-Manifest=<json>` or `-All`; otherwise it exits 1. The manifest is resolved against the project directory and needs a `widgets` array whose items each have a non-empty `asset`; `parent` defaults to `UDreamTextUserWidget`, and `source` specifies the `.dui`; `-Only` filters by asset name. Missing Blueprints are created with that parent class, existing Blueprints with a different parent are re-parented, then each is pointed at its file, compiled and saved; any failure exits non-zero. With a manifest, components compile before the screens that use them.

<a id="verification"></a>

## Verification steps

1. **Confirm the source.** Open the widget Blueprint and confirm the toolbar shows the source file rather than *No Source File*; change one property in the hierarchy (for example a `Text` value), save, then open the `.dui` in an external editor: only the line that holds that value should have changed.
2. **Confirm reverse editing.** Change another property's value in an external editor and save, then wait for the collection time (about 0.75 seconds); the loaded class should recompile and refresh the designer preview. When compilation fails, check **Open the file** in the notification and the line and column in the MessageLog.
3. **Confirm batch behaviour.** When one change touches more than 8 files (switching branches, for example), confirm that the **Rebuild them now** notification arrives; or rebuild everything with **Tools ▸ Rebuild DUI**.
4. **Confirm structural operations.** Rename a node in the hierarchy, wrap it with `Wrap With...` and `Unwrap` it again; check that `(was: OldId)`, the new container node and the restored original structure appear in the `.dui`, and that Blueprint graph references still resolve after compiling.
5. **Confirm the refusal surface.** Change the visibility of a control shown or hidden by `if`, or delete a `for` template or move it out of its loop; the designer should refuse before the change with `DUI7004` instead of changing it and having it quietly disappear on the next compile.
6. **Confirm read-only files.** Make the `.dui` read-only (or leave it not checked out) and change a value in the designer; the edit should stay in memory, the file should not update, and compiling should report `DUI6023`. Check the file out through source control and compile again to land it on disk.

Automation and CI verify the same way as `DreamUICompileWidgets`; `.skill/dui.ps1` can also run `check` / `compile` / `layout` through DreamMCP, but that is a toolchain convention, with entry points in [6.2](../tools/mcp-scripting.md). Regression of the designer itself is covered by the automation test suite's `Designer` preset; for presets and the runner see [Running automated tests and pre-commit checks](../tools/automation-tests.md).
