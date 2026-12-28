# A worked example

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/start/first-widget.md` by `.skill/build-reference.ps1`.
This page walks through the first-time path "from a `.dui` to the screen and then into the world": copy the sample, create a widget Blueprint with `UDreamTextUserWidget` as its parent, point the class's hierarchy source at the file, compile and display it. After reading, you also know what each kind of construct in the sample file does, and which page to look at next for events, bindings and animation.

<a id="before-you-start"></a>

## Before you start

Two things must be done first:

- **DreamGUI 1.1.0 is installed and enabled**, and you can see DreamGUI Widget in the editor's Add menu. For how, see [Installing the plugin and configuring your project](https://gui.toolchain.64hz.cn/en/docs/start/install/).
- **You know where the project's source directory is**, by default `<Project>/DreamSource/UI/`. `.dui` is source and cannot go in `Content/`; for directory rules and handling the old `DUI/` see [Source directories and legacy DUI folders](https://gui.toolchain.64hz.cn/en/docs/start/source-directory/).

Nothing else needs configuring: the screen root canvas, raycaster and event system are created on demand. If the interface takes text input, first handle non-US keyboards and input modes according to [Keyboard character input and input modes](https://gui.toolchain.64hz.cn/en/docs/start/keyboard-input/).

<a id="copy-the-sample"></a>

## Step 1: Copy the sample into the project

The plugin bundles a sample at `Content/Samples/HelloDreamGUI.dui`. Copy it into the project's source directory, for example `<Project>/DreamSource/UI/HelloDreamGUI.dui`, and then edit only this copy:

- the copy in the plugin directory is a reference file and is overwritten when the plugin updates;
- only files inside a source root get stored as relative paths (under the project root as `HelloDreamGUI.dui`, under a plugin root as `Plugin.X:...`). Files outside all source roots can only store absolute paths and only work on one machine.

`.dui` is source, not an asset: do not copy it into `Content/`, and do not add it to the Content Browser.

<a id="create-the-blueprint"></a>

## Step 2: Create the widget Blueprint

In the Content Browser's **Add** menu (or right-click in empty space), choose **DreamGUI Widget**; it is in the top group alongside Blueprint Class and Material, and it is also the first item in the **DreamGUI** submenu. Two choices then appear in turn:

1. **Parent class**: choose **DreamUI Text User Widget** (`UDreamTextUserWidget`). Only widget Blueprints with this class as parent build their hierarchy from `.dui`; with any other parent, no source file button appears in the designer.
2. **Root layout**: choose anything; **None** is fine. On compile, the tree in the file replaces the whole hierarchy.

Put the asset in `/Game/UI` and name it `WBP_HelloDreamGUI`. The first line of the sample file, `class /Game/UI/WBP_HelloDreamGUI`, names this location. If the two disagree, compilation only gives warning DUI6003 (it does not fail); see [Diagnostics, logs and troubleshooting entry points](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/diagnostics/) for details.

<a id="set-the-source-file"></a>

## Step 3: Point the Blueprint at the `.dui`

Open `WBP_HelloDreamGUI`; the source file button in the designer toolbar shows **No Source File**. Open its dropdown menu:

- **Set Source File...**: select the `HelloDreamGUI.dui` you just copied into the project. After selection the class recompiles immediately, the button shows the file name, and the hover tooltip is the resolved full path.
- **Create Source File...**: appears only when the class has no source file yet; writes a starter `.dui` with a root node and a centered label, points the class at it and compiles.
- **Open in Default Editor**, **Show in Explorer**, and **Reveal in VS Code** when the VS Code extension is installed.

When choosing a file, absolute paths are converted to portable forms by source root (relative under the project source root, `Plugin.X:...` under a plugin source root).

<a id="compile"></a>

## Step 4: Compile and get to know the hierarchy

Once the hierarchy built from the file has compiled, the hierarchy panel shows the tree described by the file: `Root`, `Card`, `Backdrop`, `Column`, `Heading`, `Subheading`. The designer edits the same class: properties changed on the canvas are written back to the file, and saving the file in an external editor triggers recompilation. The relationship between compile state and the file:

- **The source file cannot be read**: reports DUI6001, with the message giving the path as written, the path actually resolved and the source roots searched; the hierarchy keeps the previous version.
- **Parse succeeds but no tree can be built**: reports DUI6002 if there are no other errors; the hierarchy likewise keeps the previous version. An empty file with no root node is the parse-stage DUI2006, not DUI6002.
- **The `class` line and the Blueprint package path disagree**: only warns DUI6003; either move the asset or change the first line of the file.
- **Unsaved designer edits have not been written back to the file yet**: compile reports DUI6023 and keeps the current hierarchy and edits; recompile once write-back succeeds.

For the numbers, causes and handling of all diagnostics see [Diagnostics, logs and troubleshooting entry points](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/diagnostics/) and `/docs/diagnostics`.

<a id="show-on-screen"></a>

## Step 5: Show it on screen

In a level Blueprint (for example `BeginPlay`) or a character/controller Blueprint:

1. Add a **Create Dream Widget** node and choose `WBP_HelloDreamGUI` for **Class**.
2. Connect its return value to **Add to Viewport**. This is similar to UMG's Create Widget.

After choosing the class, the Create Dream Widget node exposes pins for every **Expose on Spawn** property on the class: one each for every `props` and `viewmodels` entry in the `.dui`, plus an **Owning Player** pin. These pins are assigned **before** widget initialization, so `On Initialized` and the first value read by bindings can all see them. Create Dream Widget only accepts local controllers; passing a non-local controller is rejected. Add to Viewport's **ZOrder** decides its order relative to other screen layers; remove it with **Remove from Parent**.

In C++ it takes only one call (module dependency `DreamGUI`):

```cpp
#include "DreamUIBPLibrary.h"

// HelloClass 是 TSubclassOf<UDreamUserWidget>，例如保存 WBP_HelloDreamGUI 的 UPROPERTY。
UDreamUIBPLibrary::AddWidgetOfClassToViewport(this, HelloClass);
```

It returns the root widget added to the screen (`UDreamWidget*`); the third parameter `SortOrder` controls ordering; to remove it call `UDreamUIBPLibrary::RemoveFromViewport(this, Root)`. Dedicated servers do not create a UI manager and widgets are not put on screen; in multiplayer, create it separately on each local player's side, see [Multiplayer and local UI](https://gui.toolchain.64hz.cn/en/docs/features/multiplayer/).

<a id="same-class-in-the-world"></a>

## Put the same class in the world

The same `WBP_HelloDreamGUI` can also become a surface in a level. Drag the widget Blueprint from the Content Browser straight into the level, or place **DreamUI World Widget Actor** from the **Place Actors** panel. Either way gives an `ADreamWorldWidgetActor` whose only root component is `UDreamWorldWidgetComponent`, which can be moved, rotated and attached like any other scene component.

| Property | Purpose |
| --- | --- |
| `WidgetClass` | The widget class to load; changing it is the only edit that rebuilds the entire tree |
| `Backend` | `DreamUIRenderer` (default): DreamGUI's own renderer, flat, unlit, unaffected by post-processing, with precise draw order; `UERenderer`: goes through the engine pipeline, affected by lighting, fog, occlusion and post-processing |
| `bUseDesignSize` / `DrawSize` | Layout size in the world. `bUseDesignSize` is on by default and uses the Blueprint design size; when off, `DrawSize` is used (default `1920 × 1080`, world units) |
| `Pivot` | Where the Actor origin falls inside this rect, default `(0.5, 0.5)` |
| `SortOrder` | Order among multiple world space canvases |
| `TraceChannel` | The collision channel this canvas answers on, default `Visibility`; the raycaster only considers canvases with matching channels |

Changes to these properties apply to the loaded tree in real time. **Interaction needs no setup**: in `BeginPlay` the component requests an event system and a `UDreamWorldSpaceRaycaster` for each local player, providing whichever is missing, so pressing Play lets you click buttons hanging in the world. `bOccludeByWorld` is on by default, so solid geometry blocks clicks the way it blocks line traces; to click through walls, turn it off on your own raycaster. In C++ construct with `UDreamUIBPLibrary::ConstructWidget`, then attach to a scene component with `AttachWidgetToSceneComponent` (the root needs `DreamCanvas`). `ADreamWorldWidgetActor` can also be possessed by a Level Sequence, with `WidgetOpacity`, `WidgetOffset` and `bWidgetVisible` on the component available for keyframing. For the complete explanation of world space and spatial interaction see [Spatial UI, world space and screen markers](https://gui.toolchain.64hz.cn/en/docs/spatial/world-space/).

<a id="read-the-file"></a>

## Reading this file section by section

Below the sample is split into sections. It is valid `.dui` that compiles directly:

```dui
class /Game/UI/WBP_HelloDreamGUI

style Title {
    Font     = /DreamGUI/DefaultFont_DistanceField
    FontSize = 28
    Color    = #E6E9F0
    HAlign   = Center
}

style Body {
    Font     = /DreamGUI/DefaultFont_DistanceField
    FontSize = 15
    Color    = #8C93A6
    HAlign   = Center
}

Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)

    + Overlay {}

    Widget Card {
        AnchorData.SizeDelta = (420, 220)
        @slot HorizontalAlignment = Center
        @slot VerticalAlignment   = Center

        + Overlay {}

        Image Backdrop {
            Brush.TintColor = #1B1E26FF
            @slot HorizontalAlignment = Fill
            @slot VerticalAlignment   = Fill
        }

        Widget Column {
            @slot HorizontalAlignment = Fill
            @slot VerticalAlignment   = Fill

            + VerticalBox {
                Spacing = 10
                Padding = (24, 28, 24, 28)
            }

            Text Heading : Title {
                AnchorData.SizeDelta = (0, 34)
                Text = "Hello, DreamGUI"
                WrapTextAt = 372
                @slot HorizontalAlignment = Fill
                @slot SizeRule = Auto
            }

            Text Subheading : Body {
                AnchorData.SizeDelta = (0, 46)
                Text = "This screen is a text file. Edit it, compile, and the class changes with it."
                WrapTextAt = 360
                @slot HorizontalAlignment = Fill
                @slot SizeRule = Auto
            }
        }
    }
}
```

<a id="class-and-style"></a>

### `class` and `style`

- The `class` line says which widget Blueprint this file is the source of; at most one per file. It is also the namespace for all localized strings in the file, so renaming the file does not change localization keys. Without `class`, the file name is used as the namespace.
- `style` is a named group of property lines applied to nodes with syntax such as `Text Heading : Title`. Property lines written on the node itself take precedence over style lines, in any order (a style may be declared after the node that uses it). Here the two texts share the font path, alignment and so on, and only the font size and color are separated.

<a id="widget-root-and-components"></a>

### `Widget Root`, components and children

- Nodes are written `Type Id { … }`. `Widget` is a node with no visual part, used only to hold things; `Text` and `Image` are nodes with a visual. The id is the widget's name, the member variable name in the Blueprint, the key used for binding resolution and also the localization key; it must be a valid C++ identifier and be unique within the file case-insensitively (otherwise DUI3001).
- `Root`'s `AnchorData.AnchorMin = (0, 0)`, `AnchorMax = (1, 1)`, `SizeDelta = (0, 0)` means it hugs all four edges of its parent and fills the screen it is added to.
- `+ Overlay {}` is a **component** attached to the node: layout lives in the component, not in the node type, so the same node can be laid out one way and drawn another. A node has only one layout container. Overlay stacks children in declaration order, so `Backdrop` written before the text is drawn behind the text. `+ VerticalBox` on `Column` stacks the heading and subheading vertically, with `Spacing` and `Padding` as its properties.
- Property names can be dotted paths reaching into struct properties, such as `Brush.TintColor`; colors are sRGB hex (3, 4, 6 or 8 digits all work); a tuple like `(24, 28, 24, 28)` maps to whichever struct the property decides.

<a id="anchordata-versus-slot"></a>

### `AnchorData.*` and `@slot`

This is the pair most worth keeping distinct in the whole file:

- `AnchorData.*` is the **node's own rect**. `Card`'s `AnchorData.SizeDelta = (420, 220)` is its size.
- `@slot …` is the **request this node makes to its parent panel**. The `@slot HorizontalAlignment = Center` and `VerticalAlignment = Center` on `Card` center it in the parent Overlay; `Column` fills the card with `Fill`.

For how `AnchorData` and anchors/pivots are calculated, and the constraints of each panel slot, see [Layout containers, anchors and pivots](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/).

<a id="why-wrap-text-at"></a>

### Why `WrapTextAt` is 372

`Column` is a vertical layout: before distributing width to its children it asks each child how tall it wants to be. A text with no `WrapTextAt` wraps at its own width; a text in a `Fill` slot has no width yet at that point and gets measured as "one character per line". So here the heading is given a wrap width of `372` (card width `420` minus `24` padding on each side of the column), and the subheading is explicitly given `360`. For the text box model, wrapping and overflow rules see [Text layout, fonts and rich text](https://gui.toolchain.64hz.cn/en/docs/features/text/).

**Shorter forms.** Layout containers can be used directly as node types (`Overlay Card`, `VerticalBox Column`), slot lines can be folded into an `@slot { … }` block, and `@fill` replaces `@slot SizeRule = Fill`. The sample uses the long form to keep "components" and "slots" clearly separate. For the language as a whole start with [Writing interfaces in .dui text](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/); for two-way editing between the designer and text see [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/).

<a id="save-and-recompile"></a>

## Saving, recompiling and batch rebuild

`.dui` is the single source for this kind of Blueprint hierarchy. After an external editor saves, the editor handles this automatically:

- **Loaded** classes built from `.dui` recompile after an external save. Saving a file in the editor may write several times, so changes are collected for about `0.75` seconds before running.
- A compile failure pops a notification with an **Open the file** link; the hierarchy keeps the previous version.
- A change touching more than 8 files at once (branch switch, batch rewrite) does **not** compile automatically; the notification offers **Rebuild them now**, and the files are kept and not lost.
- When a source file is deleted or renamed, the notification lists the classes that lost their source because of it.
- **Tools ▸ Rebuild DUI** asks first, then recompiles all widget Blueprints in the project with text-based hierarchies (loading unloaded ones too).

Without the editor (build scripts, CI), use the `DreamUICompileWidgets` commandlet:

```text
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -Manifest=Tools/widgets.json [-Only=WBP_A,WBP_B]
UnrealEditor-Cmd.exe <project>.uproject -run=DreamUICompileWidgets -All [-Path=/Game/UI]
```

```json
{ "widgets": [
    { "asset": "/Game/UI/WBP_Row",    "parent": "/Script/MyGame.MyRow", "source": "UI/Row.dui" },
    { "asset": "/Game/UI/WBP_Screen", "parent": "/Script/MyGame.MyScreen", "source": "UI/Screen.dui" } ] }
```

The command must be given `-Manifest` or `-All`. Manifest entries create missing Blueprints (default parent `UDreamTextUserWidget`), reset the parent when it differs, point each class at the `.dui` specified by `source`, then compile and save; any failed operation makes the exit code non-zero. The diagnostic format is `File.dui(line,col): error DUI3001: …`, where the leading digit indicates the rejection stage (1 lexical, 2 parse, 3 semantic, 4 value, 5 tree build, 6 compile into Blueprint, 7 write-back; 8 is layout tools). For details see [Diagnostics, logs and troubleshooting entry points](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/diagnostics/).

<a id="next-steps"></a>

## Moving on

- **Change properties or build widgets.** Changes in the designer are written back to `.dui`; some edits have no writable line in the file (for example visibility controlled by `if`), and the designer refuses before making the change and reports DUI7004. See [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/).
- **Wire up interaction.** Event routes are written `OnClicked -> Handler`, where `Handler` is a function on the widget class; property bindings are written `Text <- GetTitle()` or `<->` for two-way mirroring. A missing handler or a mismatched signature reports DUI6004 and DUI6005 respectively. See [Event routes, bindings and viewmodels](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/).
- **Animate.** A `timeline` block in `.dui` compiles into `UDreamWidgetAnimation`, played with `PlayAnimation`; for entry points to add visual states, Tweens or Motion to widgets see [Animation: tweens, timelines, motion and visual states](https://gui.toolchain.64hz.cn/en/docs/features/animation/).
- **See what it drew.** `DreamUI.Capture` writes the viewport and each render target canvas to PNG; `DreamUI.Stats` prints per-stage timings; `DreamGUI.Memory` prints memory used by fonts, atlases and canvases; when drawing looks wrong, reproduce with `r.DreamUI.VerifyPartialPrepare 1`. See [Using the editor debugging tools](https://gui.toolchain.64hz.cn/en/docs/tools/editor-debugging/).

<a id="verification-and-troubleshooting"></a>

## Verification and common problems

Check the first on-screen result in order:

1. The Content Browser Add menu has **DreamGUI Widget**; the Blueprint parent is `UDreamTextUserWidget`.
2. The designer's source file button shows `HelloDreamGUI.dui` rather than **No Source File**; the hierarchy contains nodes such as `Root`/`Card`/`Column`.
3. The compile result has no errors; a `class` line that disagrees with the asset path gives a DUI6003 warning.
4. In PIE a card appears in the center of the screen, with heading and subheading not squeezed vertically one character per line; ZOrder on Add to Viewport can adjust ordering.
5. After dragging it into a level or using a World Widget Actor, the card displays in the world; once nodes that accept pointers (buttons, or widgets with `bRaycastTarget` explicitly enabled) have interaction wired up, pressing Play lets you click them with no extra raycaster setup (starting in 1.1.0 new text defaults to `bRaycastTarget = false`, so to have text handle presses itself enable it explicitly in `.dui`, see [Input, focus navigation, drag and drop and popups](https://gui.toolchain.64hz.cn/en/docs/features/input/)).

| Symptom | Common cause and fix |
| --- | --- |
| No source file button in the designer | The Blueprint parent is not `UDreamTextUserWidget` (or a subclass); only this kind of parent builds its hierarchy from `.dui` |
| Hierarchy unchanged after choosing a file, or compile errors | Check notifications and diagnostics: DUI6001 wrong file path, DUI2006 file missing a root node, DUI6002 tree build failed, DUI6023 write-back not saved to disk; resolve first, then recompile |
| There is a `class` line warning, but the interface is fine | It is only a DUI6003 warning; move the asset to the path written in `class`, or change the first line of the file |
| Added to the viewport in PIE but nothing shows | Confirm `Class` is `WBP_HelloDreamGUI` and the World Context is valid; dedicated servers do not create UI; in multiplayer be careful to create it only on the local player's side |
| Heading is one character per line | The `Fill` text inside the vertical container has no `WrapTextAt`; give it a wrap width |
| `Create Dream Widget` has no Expose on Spawn pins | Pins only appear after the class is selected; one each for the `.dui`'s `props` and `viewmodels` entries, plus `Owning Player` |
| A button in the world cannot be clicked | Check whether `TraceChannel` is a channel the raycaster reads, and whether `bOccludeByWorld` is blocked by solid geometry; rule out configuration issues with the defaults first |
