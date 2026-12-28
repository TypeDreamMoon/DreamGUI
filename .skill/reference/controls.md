# Controls

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/authoring/controls.md` by `.skill/build-reference.ps1`.
The `DreamGUIControls` module sits on top of the input system (L3) and provides two layers:

- **`Dream*` controls**: buttons, toggles, sliders, lists, dialogs… each is a subclass of `UDreamUserWidget`, and its **hierarchy is built by code**, not instantiated from an asset.
- **`UI*` behaviours**: components such as `UUIButton`, `UUIToggle`, `UUISlider`. Attach a behaviour to an ordinary control and it gains the matching interaction; `Dream*` controls are assembled from these behaviours.

To use these types from C++, add `DreamGUIControls` to the module dependencies in `Build.cs`; using the assets needs no extra step. The controls' appearance structs are defined together in `DreamControlStyles.h`, see [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/).

<a id="control-families"></a>

## Control families

The `.dui` tag column is the node type; class names link to the reflection-generated reference pages. Every control's base class is the abstract [`UDreamUIControl`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamuicontrol/), which has no tag of its own.

<a id="buttons-and-choices"></a>

### Buttons and choices

| Control | `.dui` tag | What it is |
|---|---|---|
| [`UDreamButton`](https://gui.toolchain.64hz.cn/en/docs/reference/dreambutton/) | `Native.Button` | A face with a hole in it. **It does not draw text itself**: what shows depends on the content the host nests in the hole. |
| [`UDreamToggle`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamtoggle/) | `Native.Toggle` | A checkbox: a box and a tick. `CheckedState` has UMG's third value, and `bIsOn` is its boolean form. |
| [`UDreamRadioButton`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamradiobutton/) | `Native.RadioButton` | A toggle's structure with radio behaviour. |
| [`UDreamInputKeySelector`](https://gui.toolchain.64hz.cn/en/docs/reference/dreaminputkeyselector/) | `Native.InputKeySelector` | A button labelled with the bound key; click it and it listens for the next key. |

<a id="values-and-progress"></a>

### Values and progress

| Control | `.dui` tag | What it is |
|---|---|---|
| [`UDreamSlider`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamslider/) | `Native.Slider` | A track, a fill and a handle; horizontal or vertical is the property `Direction`, not two assets. |
| [`UDreamSpinBox`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamspinbox/) | `Native.SpinBox` | `[-] value [+]`, three parts in one line: a value, a range and a step. |
| [`UDreamProgressBar`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamprogressbar/) | `Native.ProgressBar` | A track and a fill, with no behaviour. |
| [`UDreamThrobber`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamthrobber/) | `Native.Throbber` | N segments that pulse, expressing only that "something is happening". UMG's `Throbber` and `CircularThrobber` are one class here and two rows in the palette. |

<a id="text"></a>

### Text

| Control | `.dui` tag | What it is |
|---|---|---|
| [`UDreamTextInput`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamtextinput/) | `Native.TextInput` | A boxed text field; `bMultiLine = true` makes it multiline (false by default). Corresponds to UMG's `EditableTextBox` / `MultiLineEditableTextBox`. |
| [`UDreamEditableText`](https://gui.toolchain.64hz.cn/en/docs/reference/dreameditabletext/) | `Native.EditableText` | A text input without a box, corresponding to UMG's `EditableText`. |
| [`UDreamMultiLineEditableText`](https://gui.toolchain.64hz.cn/en/docs/reference/dreammultilineeditabletext/) | `Native.MultiLineEditableText` | A boxless input spanning several lines. |
| [`UDreamRichTextBlock`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamrichtextblock/) | `Native.RichText` | A paragraph of text that reads markup, built on `UDreamText::bRichText`. |

The cursor, selection, IME and virtual keyboard of text input are handled by the `UUITextInput` behaviour; for characters to reach text boxes correctly, the project must also hook up keyboard character routing, see [Configuring keyboard character input and input modes](https://gui.toolchain.64hz.cn/en/docs/start/keyboard-input/).

<a id="lists-and-scrolling"></a>

### Lists and scrolling

| Control | `.dui` tag | What it is |
|---|---|---|
| [`UDreamListView`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlistview/) | `Native.List` | Rows built from a data source in a scroll viewport; smaller than UMG's `ListView`, with no need to implement the entry widget contract. |
| [`UDreamTileView`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamtileview/) | `Native.TileView` | A list whose rows run both horizontally and vertically. |
| [`UDreamTreeView`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamtreeview/) | `Native.TreeView` | A list whose rows have indentation and expand arrows. |
| [`UDreamScrollBox`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamscrollbox/) | `Native.ScrollBox` | A face, a clipping viewport, a sliding content stack inside it and a scroll bar. |
| [`UDreamScrollBar`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamscrollbar/) | `Native.ScrollBar` | A track and a handle; horizontal and vertical are the same control. |

All three lists derive from [`UDreamListViewBase`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlistviewbase/), which holds the viewport, scroll bar, row template, row pool and selection logic. For list details see [Lists, scrolling and multi-selection](#lists-scrolling-and-selection).

<a id="containers-popups-and-navigation"></a>

### Containers, popups and navigation

| Control | `.dui` tag | What it is |
|---|---|---|
| [`UDreamBorder`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamborder/) | `Native.Border` | A face, a ring of padding and a hole to put things in. Note it is not the same class as the layout container `Border`. |
| [`UDreamExpandableArea`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamexpandablearea/) | `Native.ExpandableArea` | A clickable header and the content it collapses. |
| [`UDreamTabView`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamtabview/) | `Native.TabView` | A row of tabs plus a page switcher. |
| [`UDreamDialog`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamdialog/) | `Native.Dialog` | A scrim, a centred panel, a title, a message and a row of buttons. Opened through `UDreamUIModalSubsystem::ShowModal`; the subsystem handles the scrim, input blocking and focus. |
| [`UDreamMenuAnchor`](https://gui.toolchain.64hz.cn/en/docs/reference/dreammenuanchor/) | `Native.MenuAnchor` | Where a menu pops up from and who is responsible for dismissing it. Menus are popups on a per-player popup layer. |
| [`UDreamDropdown`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamdropdown/) | `Native.Dropdown` | A face with a title plus a popup list. |
| [`UDreamRingMenu`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamringmenu/) | `Native.RingMenu` | Sectors around a centre, chosen by direction. |

<a id="interop"></a>

### Interop

| Control | `.dui` tag | What it is |
|---|---|---|
| [`UDreamNativeWidgetHost`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamnativewidgethost/) | `Native.NativeWidgetHost` | A hole in the DreamGUI hierarchy filled by a UMG widget; details in [Embedding UMG in DreamGUI](https://gui.toolchain.64hz.cn/en/docs/features/umg-interop/). |

<a id="using-controls"></a>

## Using controls in `.dui`

A control node uses its **registry tag** as its type: `Scope.Name`, with the plugin's own controls all under `Native`. Tags are not built into the language: a class registers itself in the registry with one line in its `.cpp`:

```cpp
DECLARE_DREAM_GUI_WIDGET("Native", "Toggle", UDreamToggle)
```

Project plugins can declare their own scope with the same macro (for example `Game.HealthBar`); the compiler, symbol export, "unknown tag" diagnostics and write-back all read the same table. An unrecognised node type is `DUI3003`. For a class with no registered tag you can write the full class path (`/Script/DreamGUIControls.DreamDialog`), but designer write-back always writes the tag: class paths carry the module name, and if the class moves module that file can no longer be read.

A short example:

```dui
class /Game/UI/WBP_AudioSettings

events {
    MuteToggled()
    VolumeMoved()
}

VerticalBox Root {
    Spacing = 12
    Padding = (48, 32, 48, 32)

    HorizontalBox {
        Spacing = 8
        Native.Toggle Mute {
            @slot MinDesiredSize = (28, 28)
            OnToggleChanged -> emit MuteToggled()
        }
        Text { Text = "Mute" }
    }
    Native.Slider Volume {
        MinValue = 0
        MaxValue = 1
        Value = 0.8
        OnValueChanged -> emit VolumeMoved()
    }
    Native.Button Apply {
        Text { Text = "Apply" }
        OnClicked -> HandleApply
    }
}
```

Key points:

- A node's lines set the **control**'s properties (for example `MinValue` and `Value` belong to `UDreamSlider`); style structs use dotted paths: `Style.TickChecked = #FF3355`.
- **Nested content goes into the control's default hole.** `Text { }` inside `Native.Button` is the button's label, because the button does not draw text itself. A toggle has no hole; the text beside it is your own layout, which is why the example puts it and the `Text` in the same `HorizontalBox`.
- Events are connected by routes. `OnClicked -> HandleApply` requires a function of that name on the user widget class (without it, `DUI6004`); `OnClicked -> emit Name()` fires an event the class declares itself. Arguments are binding expressions evaluated on that class, without the arguments the control event carries.
- A button cannot hold text styles: `FDreamButtonStyle` has no `LabelColor` or `FontSize`. Where a control is responsible for text itself, its own style supplies it, for example `FDreamDialogStyle::ButtonLabelColor`.

<a id="how-a-control-assembles"></a>

## How a control is assembled

`UDreamUIControl` runs four steps in a fixed order in `NativeOnInitialized`, and subclasses only describe through hooks what they are:

1. **Tree**: if there is a `Template`, instantiate its tree (`RealizeTemplate`), otherwise build it in code (`RealizeBuiltIn`).
2. **Parts**: find parts in the tree by name (`BindParts`), with the list declared in one place, `CollectParts`.
3. **Behaviours**: attach behaviours to the found parts (`WireParts`); components are obtained in an "add if missing" way, so a `UUIButton` the author did not attach on a template tree is still added.
4. **Appearance**: resolve the style and push it onto the parts (`ApplyStyle`); any later property change pushes it again.

Keeping tree and parts separate is what makes `Template` work. It is like WPF's ControlTemplate: the control keeps behaviours, state machine and style conventions, and the template decides what it looks like and which nodes it has. Parts match by display name, so a template is a widget Blueprint "with parts named `Face` and `Label` inside", with nothing to inherit or implement. A missing required part is reported once by name; `GetUnboundRequiredParts` returns all required parts not found, and an empty array is healthy. Blueprint subclasses that want to touch parts must wait for **On Control Ready** (`OnControlReady`), not On Initialized: the latter fires before the four steps, when the parts do not exist yet. `FindPart` finds a part by display name in the control's own content.

`Template` is instantiated only once at initialisation, and a control that already holds parts cannot switch to another tree (unless every behaviour and binding attached to the old tree is dropped), so it is a knob that only takes effect at construction.

<a id="ui-behaviours"></a>

## `UI*` behaviours

Behaviours are `UDreamUIBehaviour` components attached to a control, written in `.dui` as `+ ClassName { }` blocks. Controls are assembled from them, and you can use them directly to give a control you drew yourself interaction, for example `+ UIButton { TransitionType = None }`.

| Behaviour | Module | What it does |
|---|---|---|
| `UUISelectable` | `DreamGUIInput` | The base of all interactive behaviours: the five states normal, hovered, pressed, disabled and focused with their transitions, navigation and sound. |
| `UUIButton` | `DreamGUIControls` | Clicking. |
| `UUIToggle`, `UUIToggleGroup` | `DreamGUIControls` | Toggles; a group of toggles is mutually exclusive. |
| `UUISlider`, `UUIScrollbar` | `DreamGUIControls` | Dragging to change a value. |
| `UUIScrollView`, `UUIScrollViewWithScrollbar`, `UUIRecyclableScrollView` | `DreamGUIControls` | A scroll view; one with a scroll bar; one that recycles cells. |
| `UUIListView`, `UUITileView`, `UUITreeView`, `UUIListEntry` | `DreamGUIControls` | Recycled lists, and the entry behaviour on each row. |
| `UUIDropdown` | `DreamGUIControls` | Dropdown. |
| `UUITextInput` | `DreamGUIControls` | Text editing: cursor, selection, IME, virtual keyboard. |
| `UUITextHyperlink` | `DreamGUIControls` | Hyperlinks in text. |
| `UUIProgressBar` | `DreamGUIControls` | Progress bar. |

`UUISelectable` lives in the input layer rather than the control layer because navigation and focus need it; all control-layer behaviours derive from it or from `UDreamUIBehaviour`. The designer's palette puts these behaviours in the **Legacy** category; normally you should use the matching control.

<a id="umg-naming-parity"></a>

## UMG naming parity and differences

DreamGUI and UMG are structured differently (anchors plus pivot, controls are `UObject`s, boxes first), but the vocabulary is deliberately kept the same: `ScrollWidgetIntoView` takes a target position and margin, scroll boxes have `bFrontPadScrolling` and `WheelScrollMultiplier`, spin boxes have `MinSliderValue` and `ClearMaxValue`, slots have `Nudge` and `bForceNewLine`, and every control has `SetIsEnabled`, `SetRenderShear` and `FlowDirectionPreference`. Knobs you can turn in the details panel can be turned by Blueprints at runtime too.

Where names cannot be kept, that is recorded in `Resources/UMGParity/`, one JSON table per UMG class: 58 tables covering 960 Blueprint-facing members — `adopt` 605 (same name, same meaning), `map` 301 (renamed, or on another type), `reject` 54 (deliberately absent, with a reason). The `reject` reasons are all structural: there is no immediate-mode draw context here to draw into, and procedural rectangles have no material instance of their own. The test suite `DreamGUI.UMGParity.*` checks against UMG reflection in both directions and checks the exceptions recorded in `_BlueprintWritableExceptions.json`.

Common correspondences:

| UMG | DreamGUI |
|---|---|
| `UCheckBox` | `UDreamToggle` |
| `UComboBoxString` | `UDreamDropdown` |
| `UEditableTextBox`, `UMultiLineEditableTextBox` | `UDreamTextInput` |
| `UCircularThrobber`, `UThrobber` | `UDreamThrobber` |
| `UListView`, `UListViewBase` | `UDreamListView` |
| every `…Slot` | `UDreamPanelSlot` |
| `UPanelWidget` | `UDreamPanelLayoutBase` |
| `UWidget` | `UDreamWidget` |
| `UWidgetBlueprintLibrary` | `UDreamUIWidgetLibrary` |
| `UWidgetLayoutLibrary` | `UDreamUILayoutLibrary` |
| `USlateBlueprintLibrary` | `UDreamUIWidgetGeometryLibrary` |
| `UCanvasPanel`, `UVerticalBox` and other panels | `UDreamLayoutContainer…` of the same name |

Two differences worth knowing in advance:

- **Defaults for new knobs keep the control's original behaviour rather than following UMG's defaults.** For example the scroll box's `ScrollWhenFocusChanges` defaults to `AnimatedScroll` here and to `NoScroll` in UMG: navigation here always scrolls the target into view, and switching to `NoScroll` would stop gamepad-driven lists from following focus. The parity table records such differences one by one.
- **Appearance in the style struct, behaviour on the control.** Some UMG properties therefore move down a layer: a list's `EntrySpacing` is `FDreamListStyle::RowSpacing`, and a button's `WidgetStyle` is `Style` (resolved through `StyleSource`). See [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/).

The plugin's `Docs/Reference/` is printed from reflection by the `DreamGUIReferenceDocs` commandlet, one page per class with UMG correspondences at the end; this site's [Reference](https://gui.toolchain.64hz.cn/en/docs/reference/) is those pages.

<a id="lists-scrolling-and-selection"></a>

## Lists, scrolling and multi-selection

A virtualised list reuses an item while its bound item stays in the same display slot. After scrolling, subscribe to `OnItemScrolledIntoView` to get the items that come into view next; to check a row already on screen, call `GetRowWidget` with the item's index in the data source. A refresh of the source data may change the object at an existing index.

For fixed-size cells, when a single scroll step crosses more than a whole row pool, `UUIRecyclableScrollView` and its list and tile subclasses skip the intermediate binding assignments by default (`DreamGUI.Scroll.SkipUnseenLines` defaults to 1): bind in `SetCell` the data the target cell needs to display. If the data source needs a callback for every intermediate item, set `DreamGUI.Scroll.SkipUnseenLines 0`; the looping view still walks rows one by one. When jumping to a grid index, use the column for horizontal scrolling and the row for vertical scrolling.

Row **dragging** and row **selection** are two sets of switches:

- `bAllowDragging` (false by default) and `bAllowDragDrop` (false by default) are deliberately separate; to pick up a list row you also have to change `FingerDrag` from its default `ScrollList` to `PickUpRow`, otherwise dragging a finger on a row only scrolls the list.
- In multi-select lists, tile and tree views, since 1.1.0: a normal mouse click selects a single row, Ctrl/Cmd toggles a single row, Shift selects a range; a finger in Multi mode only adds to the selection (a finger has no Ctrl or Shift meaning, and does not clear other selected items).
- For scroll box measurement and content extent updates see [Measurement boundaries for text and scroll boxes](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#text-and-scroll-measurement).

`UDreamScrollBox` comes with a viewport, scroll bar and content stack; list views come with their own scroll viewport, so you usually do not need to wrap them in another one.

<a id="action-bar"></a>

## Action prompt bar

`UDreamUIActionBar` is the row of "A: Confirm  B: Back" at the bottom of the screen. It **reads the action router** rather than being told what to show, so it does not drift from what the keys actually do.

| Property | Meaning |
|---|---|
| `EntryClass` | The widget class instantiated once per prompt as a child of the bar; when empty no entries are shown. |
| `UserIndex` | Whose prompts; `-1` (default) means the player who owns this control. |
| `MaxEntries` | The maximum number of entries (default 8). |

It rebuilds only when the answer changes: bindings added or removed, the player switching device, or a different kind of gamepad (icons differ by gamepad model). After a screen's own actions, if the player has a tab view that shoulder buttons can switch, two more prompts, "previous page / next page", are appended, with keys taken from the project settings' `PreviousTabKeys` and `NextTabKeys`. `GetPrompts` returns the prompt list placed by the last rebuild, readable without an entry widget.

Each prompt's root carries `UDreamUIActionBarEntry`, pointing at `LabelText`, `IconImage` (hidden when the current device has no icon) and `KeyText` (shows the key name when there is no icon). For more elaborate drawing override the Blueprint event `OnBindingChanged`; hold progress is pushed through `OnHoldProgressChanged`.

<a id="umg-interop"></a>

## UMG interop

`Native.NativeWidgetHost` (`UDreamNativeWidgetHost`) is a hole in the DreamGUI hierarchy filled by a UMG widget. It is built on two components: `UDreamUMGWidget` (the `.dui` visual tag `UMGWidget`) renders a `UUserWidget` to a render target and draws it as DreamGUI geometry; `UDreamUMGWidgetInteraction` forwards pointer events into it.

| Property | Meaning |
|---|---|
| `WidgetClass` | The UMG widget class to instantiate and draw; when empty it is an empty hole. |
| `ResolutionScale` | How many render target pixels one local unit maps to, default 1 (pixel to pixel). |
| `BackgroundColor` | What shows through where the hosted widget draws nothing, transparent by default. |

This is **not** a way to mix the two layout systems: the hosted UMG widget is drawn into a texture at this control's size, knows nothing about its surroundings, cannot drive DreamGUI layout, and DreamGUI cannot reach inside it. It also needs a world: in headless tests or the designer, where no world is created, the node exists, has a size and a position, and simply draws nothing. For interaction, each DreamGUI pointer on the surface is forwarded separately: the mouse as a Slate cursor, each finger as a touch; several `UDreamUMGWidgetInteraction`s can share one `VirtualUserIndex`, and only one can occupy that virtual cursor at a time, arbitrated by a per-world manager. Full details are in [Embedding UMG in DreamGUI](https://gui.toolchain.64hz.cn/en/docs/features/umg-interop/).

<a id="behaviour-changes-in-1-1-0"></a>

## Behaviour changes of controls in 1.1.0

1.1.0 adjusted several default behaviours; new projects work with the new behaviour directly, and places old projects need to check are described in [Upgrading old versions and assets, and migrating source directories](https://gui.toolchain.64hz.cn/en/docs/upgrade/migration/):

- **Text no longer takes pointer hits by default.** A new `UDreamText` sets `bRaycastTarget` to false (old assets keep true when deserialised). To make a label handle presses itself in `.dui`, write `bRaycastTarget = true` explicitly.
- **Outside clicks on menus and dropdowns pass through to the controls beneath.** The project setting `bMenusConsumeOutsideClick` defaults to false: the press that closes the menu continues to take effect; set to true it only closes the menu and swallows that press. `UUIDropdown` has its own `bUseInteractionBlock`.
- **Multi-selection and dragging.** See the previous section: mouse clicks select a single row, Ctrl/Cmd toggles, Shift extends; finger dragging scrolls the list by default; dragging a slider track with touch changes the value only after dragging some distance.
- **Disabled controls pass presses to their parent.** A disabled control no longer swallows press events.
- **Spin box arrows step; links can be focus stops.**
- **Touch does not show tooltips.** Pressing with a finger dismisses a shown bubble, but tapping, holding and dragging onto a control do not trigger a new one.
- **Lists skip callbacks for invisible rows.** `DreamGUI.Scroll.SkipUnseenLines` defaults to 1; set it to 0 when every row needs a callback.

These changes, along with performance and editor adjustments, are recorded in [What changed from 1.0.0 to 1.1.0](https://gui.toolchain.64hz.cn/en/docs/changelog/release-1-1-0/).

<a id="limitations"></a>

## Limits and failure surface

- **A control's tree cannot be expanded and edited in the editor.** The hierarchy is decided by `UDreamUIControl`'s code or by `Template`; what you can change is the control's properties, behaviours, `Style` and `Template`. To change appearance, use the style struct or switch to a `Template` with correctly named parts.
- **Buttons do not draw text.** Nest content for a label; `FDreamButtonStyle` has no text style. Controls that manage their own text, such as dialogs, supply the label colour from their own style.
- **The toggle's size figures differ between docs and source.** The docs say `Native.Toggle` is only 14 × 19 px by default, while the source default of `FDreamToggleStyle` is `BoxSize = (26, 26)` and `TickSize = (14, 14)`; this was not measured in the editor, so trust what the project actually displays. Either way it is smaller than a good touch target, and giving it `@slot MinDesiredSize` (for example `(28, 28)`) is safer; layout checks report pressable controls smaller than 24 × 24 px as `DUI8003`.
- **Not 100% UMG.** 54 UMG members are explicitly `reject`ed (such as `Border`'s `SetBrushFromMaterial`), for structural reasons rather than by omission; `Dream*` controls do not inherit UMG's slot, animation or style types.
- **The old presets in `Content/Controls` are still there.** Old assets such as `BP_Button`, `BP_Toggle` and `BP_Dropdown` are kept so interfaces built on them still read; `BP_Button` long lacked `UIButton` and did not respond to clicks, so use `Dream*` controls or attach `UI*` behaviours directly for new interfaces. Code-built controls have no such half-finished state.
- **Panels do not clip content.** An `ExpandableArea` or a growing list in a fixed-height `VerticalBox` draws past the edge; for scrolling or clipping use `ScrollBox` / `Clipping`.
- **List touch and multi-selection semantics are limited.** A finger in Multi mode can only add to the selection, cannot clear other items, and there is no range selection; to pick up a row you must set `FingerDrag` to `PickUpRow` and turn on the drag-drop switches.
- **The UMG host only draws a texture.** With no world it draws nothing; the hosted widget does not take part in DreamGUI layout; only one interaction component can occupy a `VirtualUserIndex` at a time.
- **Dashed lines, materials and similar appearance details** (image brushes, nine-slicing, state faces) belong to styles, see [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/).

<a id="samples"></a>

## Samples

The plugin ships one minimal runnable screen, `Content/Samples/HelloDreamGUI.dui`; copy it into your project's source folder and edit it, with usage in [Creating your first text widget Blueprint](https://gui.toolchain.64hz.cn/en/docs/start/first-widget/).

The `DreamGUISamples` module (L4, above the controls) provides the native base classes behind two showcase screens:

| Class | Purpose |
|---|---|
| `UDreamUIShowcasePanel` | Base of the showcase screens: the `.dui`-bound `bMuted`, `IsMuted()`, `GetFade()`, and `Tracks`, `GetHistory()` used by `each`. |
| `UDreamUIControlsGalleryPanel` | Base of the controls gallery: one handler per kind of input control, appending a line to the event log per interaction. |
| `UDreamUIShowcaseDialog` | The `Native.Dialog` subclass opened by the showcase screen's dialog button. |
| `UDreamUIShowcaseTrack` | The data row iterated by `each`. |

The sample screens' `.dui` files and widget Blueprints belong to projects that use the plugin and do not ship with it; `DreamGUISamples` only provides the C++ behind them.
