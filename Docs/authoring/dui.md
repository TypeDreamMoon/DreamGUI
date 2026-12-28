---
title: "Writing interfaces in .dui text"
description: "This page explains how to write the source of a widget tree as `.dui`: file structure and node syntax, values and types, styles and `use`, components, control flow, `rows`, timelines, and the entry points for bindings and write-back."
---

`.dui` is the source of a DreamGUI widget Blueprint. One file writes the contents of one class in text: the node tree, properties, `props`, `events`, `viewmodels`, `style`, `states` and `timeline`. Point the class default's `SourceFile` at it and compile, and the class gets that tree; the designer edits the same file. It is source, not an asset, and does not live under `Content/`.

This page is the entry point to the language. Larger topics are covered in their own pages: how files are written back and recompiled in [The designer and text editing](designer.md), anchors, panels and measurement in [Layout containers, anchors and pivots](layout.md), `Native.*` controls and behaviours in [The DreamUI control library](controls.md), control style structs in [Control styles and style sheets](styles.md), events, property bindings and viewmodels in [Event routes, bindings and viewmodels](bindings.md), and animation in [Animation: tweens, timelines, motion and visual states](../features/animation.md).

<a id="file-and-structure"></a>

## File location and structure

A `.dui` lives in the project's source folder (by default `DreamSource/UI/`) or in the source folder of an enabled plugin (`<Plugin>/DreamSource/UI/`); a legacy project's `DUI/` is still read. When both folders exist, only the new one is read. Full rules for directories and path resolution are in [Source directories and legacy DUI folders](../start/source-directory.md).

There are three ways to write a path to another `.dui`:

| Form | Meaning |
|---|---|
| `UI/Settings.dui` | Relative to a source root: the project source root is searched first, then each enabled plugin's source root, and the first that exists is used. |
| `Plugin.MyPlugin:UI/Settings.dui` | That plugin's source folder. |
| `D:/Work/Proj/DreamSource/UI/Settings.dui` | An absolute path, used as given. |

A file is a sequence of statements; statements end at the end of a line or at `;`. Comments use `// …` and `/* … */`. The following can appear at top level:

| Statement | Purpose |
|---|---|
| `class /Game/UI/WBP_Settings` | The widget Blueprint this file belongs to. At most one line. |
| `use …` | Import another file or class; may span several lines, see below. |
| `resources { … }` | Named constants; several blocks accumulate. |
| `props { … }` | Values this class exposes to its host. |
| `events { … }` | Events this class emits. |
| `viewmodels { … }` | Viewmodels this class holds. |
| `style Name { … }` | A set of named property lines; several may be declared. |
| `states Group { … }` | A set of visual states; several may be declared. |
| `timeline Name { … }` | An animation owned by the file; several may be declared. |
| a node | The root of the tree. |

Statements may appear in any order: a style may be written below the node that uses it. A file compiled into a class must have exactly one root node; without a root node it reports `DUI2006`. A file with no root node is a **library**: it can only be `use`d, not compiled.

The `class` line does two things: it says which Blueprint the file is for, and it gives the namespace for all localised strings in the file; compiling it into another Blueprint only warns `DUI6003`. Without a `class` line, the namespace is the file's path under the source folder (`UI/Settings.dui`), so it stays the same on another machine.

A minimal file:

```dui
class /Game/UI/WBP_Settings

VerticalBox Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)
    Spacing = 12

    Text Title { Text = "Settings" }
}
```

`VerticalBox` is a layout container node and `Text` is a visual node; `Root` is anchored to the parent's four corners, so it fills the space it is placed in.

<a id="nodes-ids-and-types"></a>

## Nodes, ids and types

A node is written `Type Id { … }`. Inside the block, properties, `@slot` lines, `@tag` lines, `+ Component` blocks, child nodes, and `if` and `for` / `each` can appear in any order; a node with nothing left to express can be written as just `Type Id`.

**id** is the node's name: it is the control's display name, the compiled Blueprint variable, and the key used in bindings and animation paths.

- Must be a C++ identifier: letters, digits and `_`, not starting with a digit (`DUI3002`). Characters outside ASCII count as letters, so ids can be Chinese.
- Unique within a file, compared without regard to case (`DUI3001`); the variable it becomes is an `FName`, and `FName` ignores case.
- Cannot be a keyword: `class`, `style`, `resources`, `slot`, `for`, `each`, `in`, `was`, `use`, `timeline`, `external`, `ease`.
- An id may be followed by `: StyleName` (several allowed, `: A : B`) or `(was: OldId)`. `(was: OldId)` makes the next compile migrate Blueprint references, bindings and animation tracks that point at the old id to the new id; delete it only after at least one successful compile. When renaming again, keep the first old id; `DUI3010` to `DUI3013` are the cases where a rename may be refused.

A node that nothing references by name can omit its id, as long as the type is followed by a block or a style clause. The parser generates an id as `<outer id>__<type><index>`: for example `Root__Overlay0__Text1`. The same text always produces the same ids, but inserting an unnamed sibling of the same type before an unnamed node makes the nodes after it renumber. An unnamed node still has its own hidden variable, used at runtime to find the control a binding lives on, but the Blueprint graphs cannot see it; it also cannot carry `(was: …)` (`DUI2004`). A line with only a type and neither an id nor a block or style is likewise `DUI2004`.

<a id="tags"></a>

### `@tag`: naming controls by purpose

Tags let code find controls by "what it is" rather than by id. One `@tag` line can give one or more names:

```dui
Image TrimLeft {
    @tag Trim
    @tag Glow, UI.Accent
}
```

- Names are identifiers, case is preserved; `.` can join identifiers (`UI.Accent`), and characters outside ASCII count as letters. Names are separated by commas. `tag` is a keyword only when it directly follows `@` and is lowercase.
- Can be written on any control node, including `slot` declaration blocks, `rows` row blocks, and controls repeated by `for` / `each` (each copy carries the tags). It cannot be written bare in a `style` or loop body (`DUI2024`); an `if` branch may only contain controls, so tags go on the controls (`DUI2018`).
- Format errors such as an empty tag, a number or string as a tag, or a missing comma between names are `DUI2024`. The same name twice still counts as one tag.
- Tags land in every control's `Tags` (`TArray<FName>`); `Tags = [Trim, Glow]` on the same node adds to the `@tag` tags.
- The `Bleed` tag is read by layout checks: the node carrying it and its content are exempt from `DUI8008` and `DUI8009` ([Layout failures](layout.md#layout-failures)).

At runtime use `Tags`, `HasTag(FName)`, `AddTag`, `RemoveTag`; user widgets use `GetWidgetsByTag` to find controls in their own content, and C++ uses `ForEachWidgetWithTag`. It searches parents before children and siblings in order, does not enter the content of nested components, and is empty before the control is initialised and on `None`. The library itself does not read `Tags`.

<a id="node-type-resolution"></a>

### How node types are resolved

1. **Built-in tags**: `Widget` (a rectangular container with no visuals), and the visual tags `Text`, `Image`, `RectBlock`, `Sprite`, `Texture`, `Ring`, `Polygon`, `PolygonLine`, `Shape`, `Line2DRaw`, `Line2DChildren`, `Empty`, `StaticMesh`, `BackgroundBlur`, `BackgroundPixelate`, `PixelSort`, `PostProcessRenderElement`, `PostProcessRenderElementText`, `CanvasRenderTargetPreviewer`, `UMGWidget`. Plugins can add visual tags with `DECLARE_DREAM_GUI_VISUAL`.
2. **Layout containers**: `VerticalBox`, `HorizontalBox`, `StackBox`, `Overlay`, `CanvasPanel`, `GridPanel`, `UniformGridPanel`, `WrapBox`, `SizeBox`, `ScaleBox`, `SafeZone`, `ScrollBox`, `WidgetSwitcher`, `Border`, `MenuAnchor`. Such a node is an ordinary control carrying that container; its own lines can set both container properties and control properties; a property of the same name belongs to the control. A node of container type cannot declare a second container (`DUI5022`).
3. **Component aliases**: names given by `use … as`.
4. **`@Name`**: the widget class an `Asset` entry in `resources` points at. This is the old form; `use … as` is recommended.
5. **Registered tags**: `Scope.Name`, registered with `DECLARE_DREAM_GUI_WIDGET`. The plugin's own controls are all under `Native`: `Native.Button`, `Native.Toggle`, `Native.Slider`, `Native.SpinBox`, `Native.ProgressBar`, `Native.Dropdown`, `Native.TextInput`, `Native.EditableText`, `Native.MultiLineEditableText`, `Native.RichText`, `Native.ScrollBox`, `Native.ScrollBar`, `Native.List`, `Native.TileView`, `Native.TreeView`, `Native.TabView`, `Native.ExpandableArea`, `Native.Border`, `Native.Dialog`, `Native.MenuAnchor`, `Native.RingMenu`, `Native.RadioButton`, `Native.InputKeySelector`, `Native.Throbber`, `Native.NativeWidgetHost`. What each control is see [The DreamUI control library](controls.md).
6. **Asset paths**: `/Game/UI/WBP_Row`; native classes are written `/Script/MyGame.MyWidget`.

A node that uses one of 3 to 6 as its type is a component instance of that class; the class must be a concrete DreamUI user widget (`DUI5006`). Because tags and containers are resolved first, an alias cannot change the meaning of `Text` or `VerticalBox`; trying to do so is `DUI3018`. An unknown type is `DUI3003`, and `+ Name` that does not resolve to something a control can host is `DUI3006`.

<a id="properties-values-and-placement"></a>

## Properties, values and placement

Properties are written `Name = Value`, and the name can be a dotted path:

```dui
AnchorData.SizeDelta = (400, 240)
Style.TickChecked     = #FF3355
```

A name is resolved on the control first, then on its visuals, its layout container, and finally each of its behaviours; the first object that owns the property receives the value. When no object has the name it is `DUI4001`, with the closest match. Writing the same property twice in one block: the later one wins; a node's own line wins over a line in a style. Properties are looked up on the object that owns them: `bRaycastTarget` belongs to visuals (`Image`, `RectBlock`, `Empty`), so writing it on a `Widget` node that has only a control is `DUI5002`; the control itself owns `Raycastable` (`Inherit`, `Enabled`, `Disabled`), and setting it to `Disabled` takes the control and everything inheriting from it out of hit testing.

<a id="values"></a>

### Values

| Kind | Examples | Notes |
|---|---|---|
| Number | `24`, `0.95`, `-3`, `1e-45` | Read according to the property's numeric type. |
| String | `"Settings"`, `"a \"quote\""` | Supports `\"`, `\\`, `\n`, `\t`, `\r`; written on an `FText` it is localised. |
| Colour | `#FFF`, `#FFFF`, `#1E1E1E`, `#1E1E1EFF` | 3, 4, 6 or 8 hex digits, encoded as sRGB. |
| Tuple | `(400, 240)`, `(0, 8, 0, 0)` | Vectors, margins, rotations and so on; may span lines. |
| Word | `Left`, `Collapsed`, `true`, `None` | An enum, a boolean, or the null reference `None`. |
| Asset path | `/Game/UI/T_Icon`, `"/Game/UI/T_Icon.T_Icon"` | Object or class reference; quotes are optional. |
| Resource | `@Accent` | The value of a `resources` entry. |
| Node id | `CheckMark` | On a control, visual or behaviour property it refers to the node with that id in this file. |
| List | `[1, 2, 3]`, `["A", "B"]`, `[]` | Array or Set; a Set does not preserve order; a trailing comma is allowed. |
| Map | `{ Hover: #FFCC00, Pressed: #AA8800 }`, `{}` | Keys and values are read according to their own types. |
| Struct | `{ Distance: 12, Angle: 45 }` | A struct with no short form is written as a field map; unlisted fields take their defaults. |
| Contour | `Gaussian`, `"custom(0 0, 0.5 1 corner, 1 0)"` | Contours for layer styles: a named shape or custom points. |

Colour literals are encoded as sRGB; written on an `FColor` property they are stored as given, written on an `FLinearColor` property they are first decoded to linear values. Flag enums have no `|`; combine them by writing the sum of the flags as a number. A list on a property that is not an array or Set, or a Map on a property that is not a Map, is `DUI4009`; an unclosed parenthesis, or a Map entry missing `:` (except for the primary field), is `DUI2023`.

Strings can carry localisation annotations, placed after the string in any order:

```dui
Text = "OK" @key("Dialog.Confirm")
Text = "应用 {Count} 项更改" @note("Footer button; applies at once") @max(16)
Text = "v1.0.3" @noloc
```

Without `@key`, the key is `<node id>.<property>` (lines in a `+` block also carry the component class and position), in the namespace given by the `class` line. `@note` is passed with the text to localisation tools; `@max(n)` is the maximum display width of the translation (a full-width character counts as 2); `@noloc` means never translate and cannot be combined with the other three. Each annotation is written once; after a non-string value or in a malformed form it is `DUI2022`.

<a id="structs-as-fields"></a>

### Structs as field maps

A struct with no short form is written as a Map of `field: value`, including inside array, Set or Map elements:

```dui
Style.DropShadows = [{ Distance: 12, Angle: 45 }, { Distance: 4 }]
```

A struct with a primary field (`DreamGUI_PrimaryField`) can write the primary field as the first entry without a key: `{ "Lamp", Tag: Lamp }` equals `{ Label: "Lamp", Tag: Lamp }`; currently the primary field of `FDreamRingMenuItem` is `Label`. Only the first entry may omit the key; doing so on a real `TMap` or a struct with no primary field is `DUI4009`. The old string form `["(Distance=12)"]` is still read; write-back prints a Map only for structs with a primary field specified and keeps the quoted string form for the rest, for the reasons in [What the designer writes back](designer.md#what-the-designer-writes-back).

<a id="positions-sizes-and-transforms"></a>

### Position, size and render transform

A node that is not in a layout container is placed by `AnchorData` (Y points up, and `(0, 0)` is the parent's bottom-left corner):

- `AnchorMin` / `AnchorMax`: two points on the parent, 0 to 1 on each axis. When equal, the node is pinned to that point; when different, the node stretches with the parent.
- `Pivot`: a point on the node itself, `(0.5, 0.5)` is the centre; `AnchoredPosition` puts the anchor at this point.
- `AnchoredPosition`: the offset from the anchor to the pivot, in pixels; positive Y is up.
- `SizeDelta`: on an axis where the anchors coincide, the width or height; on an axis where the anchors stretch, how much larger (or smaller) than the anchor span. `AnchorMin=(0,0)`, `AnchorMax=(1,1)`, `SizeDelta=(0,0)` fills the parent.

The full formula and defaults are in [Layout containers, anchors and pivots](layout.md#anchors-pivots-and-size). A node inside a panel (`VerticalBox`, `HorizontalBox`, grids and so on) is placed by the panel through slot lines instead, see the next section.

`RenderTranslation`, `RenderRotation` and `RenderScale` only move or scale the drawing and do not change layout:

- `RenderTranslation = (X, Y, Z)` where X is depth (negative pulls closer, positive pushes away), Y is right, Z is up.
- `RenderRotation = (Pitch, Yaw, Roll)` in degrees around `RenderTransformPivot`; Yaw is around the vertical axis, Pitch around the horizontal axis, and Roll is positive clockwise in the screen plane.
- `RenderScale = (X, Y, Z)` scales the drawn result.

<a id="slot-lines-and-components"></a>

## Slot lines and `+ Class`

When a control is in a panel, how the panel places it is decided by the **slot** (a `UDreamPanelSlot` the parent panel keeps for its child). A `@slot` line sets the slot:

```dui
Text Label {
    @slot HorizontalAlignment = Fill
    @slot Padding = (0, 4, 0, 4)
}
```

Several slot lines can be combined into a block: `@slot { SizeRule = Fill  Padding = (0, 8, 0, 0) }`. Box layout has common shorthands:

| Shorthand | Equivalent |
|---|---|
| `@fill` | `@slot SizeRule = Fill` |
| `@fill 2` | `@slot SizeRule = Fill` plus `@slot FillWeight = 2` |
| `@slot Size = (120, 48)` | Sets both `MinDesiredSize` and `MaxDesiredSize` to that value, keeping that size on both axes |

Writing a slot line on a child whose parent does not arrange is `DUI5003`. `@slot Size` can only be assigned with `=`; writing `@slot Size <- Function()` is `DUI4001`, and the message suggests binding `MinDesiredSize` and `MaxDesiredSize` separately. Full slot properties and defaults are in [Layout containers, anchors and pivots](layout.md#panel-slots).

`+ Class { … }` attaches a behaviour, layout container or self-layout object to a node and sets that object's properties:

```dui
Widget Confirm {
    + UIButton { TransitionType = None }
    + VerticalBox { Spacing = 10  Padding = (24, 28, 24, 28) }
}
```

The class is looked up by name, trying plugin prefixes (`VerticalBox` finds the layout container, `UIButton` finds the button behaviour, and writing `Button` works too), and a full `/Script/Module.Class` path is also accepted. A node has only one layout container; writing `+ VerticalBox` on a plain `Widget` is the same thing as writing the type as `VerticalBox`. Failing to resolve something a control can host is `DUI3006`. Available behaviours are in [The DreamUI control library](controls.md#ui-behaviours).

<a id="styles-resources-and-use"></a>

## Styles, resources and `use`

<a id="styles"></a>

### Styles

`style Name { … }` is a set of named property lines, applied to nodes with `: Name`:

```dui
style Caption {
    FontSize = 14
    Color    = #8C93A6
}

style Warning : Caption {
    Color = #E05A47
}

Text Note : Warning { Text = "Unsaved changes" }
```

- A style can inherit from another style: the base style applies first, then the derived one, and finally the node's own. A style can also carry `+ Component` blocks and `@slot` lines, so a column can be written with just a style name:

  ```dui
  style RowColumn {
      + VerticalBox { Spacing = 15 }
      @fill
  }

  Widget Left : RowColumn { … }
  ```

  Components in a style attach first; if the node itself also writes a component of the same class they are the same object, style values apply first and the node's values after. The node's own `@slot` lines win over the style's.
- Styles, nodes and `rows` headers can chain several styles (`: A : B`). They apply from left to right: each name first recursively applies its base styles; a style applies only once, at its first appearance; later ones override earlier ones; the node's own lines apply last. An unknown name is `DUI3004`, a cyclic inheritance is `DUI3015`, and naming a style that has already applied warns `DUI3025` (for example `: A : A`, or writing `: A : Base` when `A` inherits from `Base`).
- A local style hides an imported style of the same name; two local styles with the same name are `DUI3005`.
- **A control's `Style` property is not this.** Every control has a struct property named `Style` whose fields vary per control (for example a toggle's `Style.TickChecked = #FF3355`), selected by `StyleSource`; it is a different thing from `.dui`'s `style` and `style Name`, see [Control styles and style sheets](styles.md).

<a id="resources"></a>

### Resources

```dui
resources {
    Color   Accent = #FF6600
    Number  Gap    = 8
    Vector2 Icon   = (24, 24)
    String  Brand  = "Dream"
    Asset   Row    = /Game/UI/WBP_Row
}
```

Afterwards, wherever a value can be written, `@Accent` means `#FF6600`, including in binding expressions. A type must match the entry's own value (`DUI4008`); referencing a missing entry is `DUI4007`; declaring the same name twice is `DUI3014`. Each entry also becomes a variable on the compiled class that Blueprint graphs can read. A resource is a complete value and cannot be split into a tuple; for example `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` gives `DUI4003`. An `Asset` entry pointing at a widget class can be used as a node type, `@Row Audio { … }`, but `use … as` is the preferred form.

<a id="use"></a>

### `use`

```dui
use "UI/Library.dui"                  // 合并一个库
use "UI/Components/Row.dui" as Row    // 给一个有根节点的组件起短名
use /Game/UI/WBP_Slider as Slider     // 给没有 .dui 的类起短名
use "UI/NieR_Common.dui" as nier      // 把库放进命名空间
```

- **Merge**: a plain `use` on a file brings in its styles, resources and the component aliases it declares; its own `use` lines cascade with it. Local declarations hide imported ones of the same name.
- **Component**: for a file **with a root node**, `use "…" as Row` takes only the class its `class` line points at as a node type, and does not borrow its styles. Without a `class` line, the editor looks up the Blueprint whose Source File points at it; in a commandlet with no editor that is `DUI5018`, and adding a `class` line fixes it.
- **Class**: `use /Game/UI/WBP_Slider as Slider` gives a class that has no `.dui` a short name; `as` is required.
- **Namespace**: for a library with no root node, `use "…" as nier` gives the prefix `nier.`: styles are written `: nier.Label`, resources `@nier.Ink`, component aliases `nier.Row`. The library can still resolve its own short names internally.
- **Forwarding**: a library's own `use … as Row` lines travel with it — called `Row` after a plain `use`, and `nier.Row` after `use … as nier`.

The name after `as` is a word, not a keyword (`DUI2015`), not a tag or container name (`DUI3018`), and is given only once per file (`DUI3017`). Using an undeclared namespace is `DUI3021`; an unreadable file, a failed parse or a cyclic import is `DUI2012`.

The plugin ships four preset libraries (`Default`, `Ember`, `Signal`, `Paper`) in `DreamSource/UI/Presets/`. They have only `resources` and `style`, no root node and no `class`, and are not compiled into assets. Projects usually put a `Theme.dui` containing only `use` lines at the root of the source folder and have each screen use it through `use "Theme.dui" as ui`:

```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

```dui
use "Theme.dui" as ui

Widget Root : ui.FillParent {
    + Overlay {}
    Text Heading : ui.Heading { Text = "Settings" }
    Native.Button Apply : ui.ButtonPrimary {
        Text Label { Text = "Apply" }
    }
}
```

Changing one line in `Theme.dui` changes the look of every screen that uses it on the next compile.

<a id="components"></a>

## Components: `props`, `events` and `slot`

A component is a widget Blueprint used inside another tree. Besides its own tree, it can declare what the host can set, what it can hear, and what it can put inside.

<a id="props"></a>

### `props`

```dui
props {
    Text   Label
    Number ValueIndex = 0
    Enum   /Script/MyGame.ERowKind Kind = Cycle
}
```

One type, one name and an optional `= default` per line. The types are `Text`, `String`, `Number`, `Integer`, `Bool`, `Color`, `Vector2`, `Asset`, `Class`, and `Enum` followed by an enum path. Each item becomes a Blueprint variable on the class, editable on instances; when a C++ parent class already has a property of the same name and type it is reused. The host can assign it or bind it: a prop has no setter, but accepts one-way `<-` (not `<->`), and the binding writes directly into the instance and broadcasts when the value changes, so bindings inside the component that depend on the prop update too.

Malformed syntax is `DUI2016`, duplicate names are `DUI3019`; at compile time, no Blueprint pin type is `DUI6008`, a name already taken by the class is `DUI6009`, and a default value that does not fit the type is `DUI6013`.

<a id="events"></a>

### `events` and `emit`

```dui
events {
    Picked(Number Index)
    Closed
}
```

Entries end at a newline or `;`. Each item becomes an event dispatcher on the class. A component fires them on routes with `emit`, with arguments written as binding expressions; the host routes it like any other event:

```dui
+ UIButton { OnClick -> emit Picked(ValueIndex) }
```

```dui
Row Audio { Picked -> HandleAudioPicked }
```

Malformed syntax is `DUI2017`, duplicate names are `DUI3020`; `emit`ting an event this file does not declare is `DUI6010`, arguments that do not match the event parameters are `DUI6011`, an `emit` in a place that cannot compile (inside a loop body, or event arguments Blueprints cannot accept) is `DUI6012`, and an event name that clashes with a class member is `DUI6014`.

<a id="slots"></a>

### `slot`

A component opens a hole with `slot`:

```dui
slot Footer
slot Rows default
slot Detail : DetailPanel {
    + VerticalBox { Spacing = 15 }
    @slot SizeRule = Fill
}
```

- `default` marks the slot content goes into when the host does not name one; only one per file (`DUI3022`).
- A slot's block or style holds only components, properties, slot lines and `@tag` lines, not child nodes (`DUI2019`). A slot with a layout container can receive several controls; a slot without one receives only one.
- A slot can also be renamed with `(was: OldName)`, like a node.

Nesting content in the instance fills the default slot; writing your own `slot Name { … }` block fills a named slot:

```dui
ListPage Page_2 {
    Row Item_0 { Label = "Warped Wire" }      // 进默认槽
    slot Detail {
        Text Note { Text = "A length of wire bent out of shape." }
    }
}
```

Only controls may go in a fill; an `@tag` line beside them is `DUI2019`. A slot declaration block can write a layout container to receive several controls; a slot without a layout container receives only one. Filling a slot outside a component instance is `DUI5019`; filling a slot name the component does not declare is `DUI5020`.

<a id="control-flow"></a>

## Control flow: `if`, `for` and `each`

<a id="if-and-else"></a>

### `if` / `else if` / `else`

```dui
if HasSave() {
    Row Continue { Label = "Continue" }
} else if IsLoading() {
    Native.Throbber Spinner { }
} else {
    Text NoSave { Text = "No save data" }
}
```

The condition is a binding expression. Every control in each branch becomes a child of the outer node in order and gets a `Shown` binding whose condition is "this is the branch being taken": the first branch is `HasSave()`, the second `!HasSave() && IsLoading()`, the last `!HasSave() && !IsLoading()`. Switching only changes visibility: a hidden branch is Collapsed rather than destroyed and keeps its state.

- Only controls may go in a branch; properties, slot lines, `@tag` lines, `+` blocks, slots or loops report `DUI2018`.
- A control in a branch can write its own `Shown`; it shows when its branch is selected and its own condition holds.
- `if` can only be written inside a node; a top-level `if`, or an `else` with no matching `if`, is `DUI2018`. `else` may follow `}` on the same line or on the next line.

<a id="for-and-each"></a>

### `for` and `each`

Both copy one template control per item of the source. The source can be a function `GetOptions()`, a variable `Options` (refreshes when the FieldNotify array changes), or a member path `Inventory.Items`, `Inventory.Filtered()` (refreshes when anything on the path changes). Inside the loop body, `Prop <- Item.Member` binds each copy's property to a member of its item, and `Event -> Item.Func()` routes the copy's event to a function on the item. When the item implements `INotifyFieldValueChanged` and the member is FieldNotify, only that copy updates; otherwise it re-reads when the list refreshes.

```dui
for Item in Inventory.Items {
    HorizontalBox {
        Text { Text <- Item.Name }
        Native.Button { OnClicked += Item.Use() }
    }
}
```

`for` inserts copies among the host's children in item order (the template stays in the tree, collapsed) and does not virtualise at all, so it suits short lists. `each` fills the list view of the control it is in (`+ UIListView` or a recyclable scroll view): cells are created and recycled as you scroll, so it suits long lists.

Rules common to both:

- The loop body is exactly one control (`DUI5021`, `DUI5012`); to repeat several, wrap them in a container. A loop cannot be the root or nest inside another loop; for nesting, write a component and put the inner loop in the component's own file.
- `for` requires a host that can take any number of children; `each` requires a host with `+ UIListView`.
- The only binding a loop body can write is a single-hop `Item.Member`, and the only object route is `Item.Func` / `Item.Func()`; expressions, `<->` and routes to other objects are `DUI5014`.
- The source must exist on the class (`DUI6006`) and be an array of objects (`DUI6007`). When the element class is known (`TArray<UItemVM*>`), members and functions must match (`DUI6021`, `DUI6022`); when the element is `UObject`, matching happens at runtime and lines that do not match are skipped.

<a id="rows"></a>

## `rows`: writing instances as a table

When the same component is written several times differing only in a few values, it can be written as a table. The type, style and column names are written once, and each row is one instance:

```dui
ListPage Page_0 : PageSize {
    Icon = @IconMap
    rows Row : ListRow (Label, Description) {
        "City Ruins",  "The overgrown remains of a city."
        "Desert Zone", "Sand and wind as far as the eye can see."
        "Factory",     "An abandoned factory." { Kind = Count }
    }
}
```

This is equivalent to writing three unnamed `Row : ListRow { Label = "…"  Description = "…" }` nodes at the spot of the table. Nothing runs at runtime: the table is read as those controls.

- The header is `rows`, the node type, optional `: Style` (several allowed), and the column names in parentheses (which can be dotted paths). Write each column name only once (`DUI2020`).
- Each row gives values in column order, separated by commas; a row can hold one entry, or several on one line separated by `;`. The number of values must exactly match the number of columns (`DUI2020`); a row that cannot be read produces no control. Values are **written**, not bound: a column means `=`, never `<-`.
- A block at the end of a row (`{ Kind = Count }`) can add properties, `@slot`, `@tag`, `+` components and child nodes; a property in the block with the same name as a column overrides the cell.
- The row's id is generated from the first value: `<parent node id>__<type>_<key>`, with characters the id cannot hold replaced by `_` and truncated to 32 characters, for example `Page_0__Row_City_Ruins`. Inserting or moving a row does not change the ids or localisation keys of other rows. When two rows generate the same id, it warns `DUI3023` and the second gets a `_1` suffix, which changes with row order. When no character of the key is one an id can hold, it is numbered like an ordinary unnamed node.
- `rows` is only a keyword when followed by a type and a column list; a property or type named `rows` is read as usual. For code to reach a row by name, write that row as a separate node.

<a id="bindings-viewmodels-and-visual-states"></a>

## Bindings, viewmodels and visual states

Three arrows connect the tree to the class (full rules in [Event routes, bindings and viewmodels](bindings.md)):

| Form | Effect |
|---|---|
| `Text <- GetTitle()` | The property re-evaluates with the expression or member. |
| `Value <-> Volume` | The property and the variable mirror each other; changes made by the control write back to the variable. |
| `OnClicked -> HandleConfirm` | The event routes to a function on the user widget; `+=` adds beside other listeners, `=` makes it the only listener of a unicast event. |
| `Shown <- Count() > 0` | The visibility binding every control has: `true` is Visible, `false` is Collapsed. |

A `viewmodels` block declares objects the class holds, each line a type, a name and an optional source:

```dui
viewmodels {
    PlayerVM    Player                      // 宿主传入
    SettingsVM  Settings = new              // 控件自己创建
    InventoryVM Inventory = global          // 从 UDreamViewModelSubsystem 按类共享
    InventoryVM Stash = global "Stash"      // 按类和名字共享
    PartyVM     Party = parent              // 最近外层用户控件的同类型同名字段
}
```

Each entry becomes an object reference variable on the class, with FieldNotify and Expose on Spawn, under the ViewModels category; members a binding reads must be visible to Blueprints. When a viewmodel implements `INotifyFieldValueChanged` (`UDreamViewModel` or `UMVVMViewModelBase`), bindings update only when a field broadcasts a change; otherwise they read every frame. Sources and the failures and periodicity of `new` / `global` / `parent` are in [Viewmodels](bindings.md#view-models).

Visual states (new in 1.1.0) are written at file scope with `states`, grouping the appearance several controls present together into independent state groups that can be bound to FieldNotify properties or viewmodels; for the entry point and examples see [Visual states](bindings.md#visual-states).

<a id="timeline"></a>

## Timelines

A `timeline` block is an animation owned by the file:

```dui
timeline Pulse {
    duration = 0.6
    loop     = PingPong

    Icon.RenderScale            : 0.0 = (1, 1, 1), 0.3 = (1.25, 1.25, 1) ease InOutQuad, 0.6 = (1, 1, 1)
    Row/Title.RenderTranslation : 0.0 = (0, -40, 0), 0.2 = (0, 0, 0) ease OutCubic
    @0.3 -> Landed
}

timeline Celebrate external
```

- One line per track: a node path (`Row/Title`; with no path it drives the control the animation is on), the property it drives and the keyframes `time = value`; keyframes may carry an `ease` (names from the tween library's easings).
- `@time -> Name` is a keyframe on the event track; `loop` is `Once`, `Loop` or `PingPong`; `duration` defaults to the last keyframe.
- Tracks can only drive properties marked `Interp`, such as `RenderScale`, `RenderTranslation`, `RenderOpacity`.
- A file-owned animation is rebuilt from the `.dui` on every compile; to hand it to Sequencer in the asset for editing, write `timeline Name external`: it generates no content and only leaves a list entry in the file.

The compiled animation is a `UDreamWidgetAnimation` on the class, played at runtime with `UDreamUserWidget`'s `PlayAnimation`, `PlayAnimationByName` and so on; the write-back rules for the timeline editor and one documentation discrepancy are in [The designer and text editing](designer.md#animation-and-visual-states). Full usage of animations, tweens and motion is in [Animation: tweens, timelines, motion and visual states](../features/animation.md).

<a id="write-back-and-compile"></a>

## Write-back and compile entry points

Once a class points its `SourceFile` at a `.dui`, the file is the single source of truth for the hierarchy:

- When you change a value, move a control, add or remove nodes or change a binding in the designer, the designer writes the change back to the line that holds it; one gesture is one undo step and the rest of the content stays byte-for-byte unchanged. Edits that cannot be written back explain why before anything happens, with diagnostics such as `DUI7004`.
- After you save a `.dui` in an external editor, loaded classes recompile after changes are collected for 0.75 seconds; on failure they keep the previous tree. When one change touches more than 8 files it does not compile automatically and offers **Rebuild them now**; you can also use **Tools ▸ Rebuild DUI** or the `DreamUICompileWidgets` commandlet.
- At compile time, an unreadable source file is `DUI6001`, a successful parse with no tree is `DUI6002`, and a write-back that has not reached disk after retries is `DUI6023`.

Full rules, entry points and verification steps are in [The designer and text editing](designer.md).

<a id="language-additions-in-1-1-0"></a>

## Language additions in 1.1.0

1.1.0 added to `.dui`: `rows` tables, `@tag` tags, the `@slot Size` shorthand, chained style combinations, and the `+=` / `=` event route syntax. The same version added the `viewmodels` block, FieldNotify binding subscriptions and visual states (`states`); after recompilation, property bindings whose dependencies are purely FieldNotify switch from polling every frame to subscribing, see [Event routes, bindings and viewmodels](bindings.md). For the release notes see [What changed from 1.0.0 to 1.1.0](../changelog/release-1-1-0.md).

<a id="diagnostics"></a>

## Failure surface and diagnostics

Diagnostics print as `File.dui(line,col): error DUIxxxx: …`; without a position it is `severity DUIxxxx: …`. The first digit is the rejection stage: 1 lexical, 2 syntax, 3 semantic, 4 values, 5 tree building, 6 compiling into the Blueprint, 7 write-back, 8 layout (reported only by DreamMCP's `layout` / `preview` and never failing a compile). All codes and fixes are in [Diagnostics](../diagnostics/index.md).

| What you see | Code | Where to look |
|---|---|---|
| The file has no root node, or the root is invalid | `DUI2006` | Add a root node; library files cannot be compiled. |
| The `class` line is not the Blueprint being compiled | `DUI6003` (warning) | Fix the `class` line or point another class at it. |
| Unknown type name, or an alias clashes with a built-in tag | `DUI3003`, `DUI3018` | [Node type resolution](#node-type-resolution). |
| The property does not exist, or does not belong to this node type | `DUI4001`, `DUI5002` | Whether the property belongs to the control, visual, container or behaviour. |
| Unknown, duplicate or cyclic style names | `DUI3004`, `DUI3005`, `DUI3015` | [Styles](#styles). |
| A `use`d file cannot be read, an alias is invalid or duplicated, or a namespace is undeclared | `DUI2012`, `DUI2015`, `DUI3017`, `DUI3018`, `DUI3021` | [`use`](#use). |
| Handler not on the class, or signature mismatch | `DUI6004`, `DUI6005` | [Event routes](bindings.md#event-routes). |
| Property cannot be bound, function does not exist, path is not visible | `DUI5005`, `DUI5008`, `DUI5004`, `DUI5023`, `DUI5024` | [Property bindings](bindings.md#property-bindings). |
| The designer cannot reach a line, or a value cannot be written out | `DUI7004`, `DUI7003` | [Unwritable edits](designer.md#unwritable-edits). |
| Source file unreadable, empty tree, write-back not yet on disk | `DUI6001`, `DUI6002`, `DUI6023` | [Compile triggers](designer.md#compile-triggers). |
| Layout outside bounds, covers text, control too small | `DUI8001`–`DUI8010` (warning/info) | [Layout failures](layout.md#layout-failures). |

`DreamUI.ExportSymbols` writes the symbols in `Intermediate/DreamSource/ui.db`, containing every tag, container and registered control with its properties, for editor completion.
