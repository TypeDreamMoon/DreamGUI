# The .dui language

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/authoring/dui.md, authoring/bindings.md, authoring/layout.md and features/animation.md` by `.skill/build-reference.ps1`.

`.dui` is the source of a DreamGUI widget Blueprint. One file writes the contents of one class in text: the node tree, properties, `props`, `events`, `viewmodels`, `style`, `states` and `timeline`. Point the class default's `SourceFile` at it and compile, and the class gets that tree; the designer edits the same file. It is source, not an asset, and does not live under `Content/`.

This page is the entry point to the language. Larger topics are covered in their own pages: how files are written back and recompiled in [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/), anchors, panels and measurement in [Layout containers, anchors and pivots](#layout), `Native.*` controls and behaviours in [The DreamUI control library](https://gui.toolchain.64hz.cn/en/docs/authoring/controls/), control style structs in [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/), events, property bindings and viewmodels in [Event routes, bindings and viewmodels](#bindings), and animation in [Animation: tweens, timelines, motion and visual states](#animation).

<a id="file-and-structure"></a>

## File location and structure

A `.dui` lives in the project's source folder (by default `DreamSource/UI/`) or in the source folder of an enabled plugin (`<Plugin>/DreamSource/UI/`); a legacy project's `DUI/` is still read. When both folders exist, only the new one is read. Full rules for directories and path resolution are in [Source directories and legacy DUI folders](https://gui.toolchain.64hz.cn/en/docs/start/source-directory/).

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
- The `Bleed` tag is read by layout checks: the node carrying it and its content are exempt from `DUI8008` and `DUI8009` ([Layout failures](#layout-failures)).

At runtime use `Tags`, `HasTag(FName)`, `AddTag`, `RemoveTag`; user widgets use `GetWidgetsByTag` to find controls in their own content, and C++ uses `ForEachWidgetWithTag`. It searches parents before children and siblings in order, does not enter the content of nested components, and is empty before the control is initialised and on `None`. The library itself does not read `Tags`.

<a id="node-type-resolution"></a>

### How node types are resolved

1. **Built-in tags**: `Widget` (a rectangular container with no visuals), and the visual tags `Text`, `Image`, `RectBlock`, `Sprite`, `Texture`, `Ring`, `Polygon`, `PolygonLine`, `Shape`, `Line2DRaw`, `Line2DChildren`, `Empty`, `StaticMesh`, `BackgroundBlur`, `BackgroundPixelate`, `PixelSort`, `PostProcessRenderElement`, `PostProcessRenderElementText`, `CanvasRenderTargetPreviewer`, `UMGWidget`. Plugins can add visual tags with `DECLARE_DREAM_GUI_VISUAL`.
2. **Layout containers**: `VerticalBox`, `HorizontalBox`, `StackBox`, `Overlay`, `CanvasPanel`, `GridPanel`, `UniformGridPanel`, `WrapBox`, `SizeBox`, `ScaleBox`, `SafeZone`, `ScrollBox`, `WidgetSwitcher`, `Border`, `MenuAnchor`. Such a node is an ordinary control carrying that container; its own lines can set both container properties and control properties; a property of the same name belongs to the control. A node of container type cannot declare a second container (`DUI5022`).
3. **Component aliases**: names given by `use … as`.
4. **`@Name`**: the widget class an `Asset` entry in `resources` points at. This is the old form; `use … as` is recommended.
5. **Registered tags**: `Scope.Name`, registered with `DECLARE_DREAM_GUI_WIDGET`. The plugin's own controls are all under `Native`: `Native.Button`, `Native.Toggle`, `Native.Slider`, `Native.SpinBox`, `Native.ProgressBar`, `Native.Dropdown`, `Native.TextInput`, `Native.EditableText`, `Native.MultiLineEditableText`, `Native.RichText`, `Native.ScrollBox`, `Native.ScrollBar`, `Native.List`, `Native.TileView`, `Native.TreeView`, `Native.TabView`, `Native.ExpandableArea`, `Native.Border`, `Native.Dialog`, `Native.MenuAnchor`, `Native.RingMenu`, `Native.RadioButton`, `Native.InputKeySelector`, `Native.Throbber`, `Native.NativeWidgetHost`. What each control is see [The DreamUI control library](https://gui.toolchain.64hz.cn/en/docs/authoring/controls/).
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

A struct with a primary field (`DreamGUI_PrimaryField`) can write the primary field as the first entry without a key: `{ "Lamp", Tag: Lamp }` equals `{ Label: "Lamp", Tag: Lamp }`; currently the primary field of `FDreamRingMenuItem` is `Label`. Only the first entry may omit the key; doing so on a real `TMap` or a struct with no primary field is `DUI4009`. The old string form `["(Distance=12)"]` is still read; write-back prints a Map only for structs with a primary field specified and keeps the quoted string form for the rest, for the reasons in [What the designer writes back](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/#what-the-designer-writes-back).

<a id="positions-sizes-and-transforms"></a>

### Position, size and render transform

A node that is not in a layout container is placed by `AnchorData` (Y points up, and `(0, 0)` is the parent's bottom-left corner):

- `AnchorMin` / `AnchorMax`: two points on the parent, 0 to 1 on each axis. When equal, the node is pinned to that point; when different, the node stretches with the parent.
- `Pivot`: a point on the node itself, `(0.5, 0.5)` is the centre; `AnchoredPosition` puts the anchor at this point.
- `AnchoredPosition`: the offset from the anchor to the pivot, in pixels; positive Y is up.
- `SizeDelta`: on an axis where the anchors coincide, the width or height; on an axis where the anchors stretch, how much larger (or smaller) than the anchor span. `AnchorMin=(0,0)`, `AnchorMax=(1,1)`, `SizeDelta=(0,0)` fills the parent.

The full formula and defaults are in [Layout containers, anchors and pivots](#anchors-pivots-and-size). A node inside a panel (`VerticalBox`, `HorizontalBox`, grids and so on) is placed by the panel through slot lines instead, see the next section.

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

Writing a slot line on a child whose parent does not arrange is `DUI5003`. `@slot Size` can only be assigned with `=`; writing `@slot Size <- Function()` is `DUI4001`, and the message suggests binding `MinDesiredSize` and `MaxDesiredSize` separately. Full slot properties and defaults are in [Layout containers, anchors and pivots](#panel-slots).

`+ Class { … }` attaches a behaviour, layout container or self-layout object to a node and sets that object's properties:

```dui
Widget Confirm {
    + UIButton { TransitionType = None }
    + VerticalBox { Spacing = 10  Padding = (24, 28, 24, 28) }
}
```

The class is looked up by name, trying plugin prefixes (`VerticalBox` finds the layout container, `UIButton` finds the button behaviour, and writing `Button` works too), and a full `/Script/Module.Class` path is also accepted. A node has only one layout container; writing `+ VerticalBox` on a plain `Widget` is the same thing as writing the type as `VerticalBox`. Failing to resolve something a control can host is `DUI3006`. Available behaviours are in [The DreamUI control library](https://gui.toolchain.64hz.cn/en/docs/authoring/controls/#ui-behaviours).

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
- **A control's `Style` property is not this.** Every control has a struct property named `Style` whose fields vary per control (for example a toggle's `Style.TickChecked = #FF3355`), selected by `StyleSource`; it is a different thing from `.dui`'s `style` and `style Name`, see [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/).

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

Three arrows connect the tree to the class (full rules in [Event routes, bindings and viewmodels](#bindings)):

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

Each entry becomes an object reference variable on the class, with FieldNotify and Expose on Spawn, under the ViewModels category; members a binding reads must be visible to Blueprints. When a viewmodel implements `INotifyFieldValueChanged` (`UDreamViewModel` or `UMVVMViewModelBase`), bindings update only when a field broadcasts a change; otherwise they read every frame. Sources and the failures and periodicity of `new` / `global` / `parent` are in [Viewmodels](#view-models).

Visual states (new in 1.1.0) are written at file scope with `states`, grouping the appearance several controls present together into independent state groups that can be bound to FieldNotify properties or viewmodels; for the entry point and examples see [Visual states](#visual-states).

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

The compiled animation is a `UDreamWidgetAnimation` on the class, played at runtime with `UDreamUserWidget`'s `PlayAnimation`, `PlayAnimationByName` and so on; the write-back rules for the timeline editor and one documentation discrepancy are in [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/#animation-and-visual-states). Full usage of animations, tweens and motion is in [Animation: tweens, timelines, motion and visual states](#animation).

<a id="write-back-and-compile"></a>

## Write-back and compile entry points

Once a class points its `SourceFile` at a `.dui`, the file is the single source of truth for the hierarchy:

- When you change a value, move a control, add or remove nodes or change a binding in the designer, the designer writes the change back to the line that holds it; one gesture is one undo step and the rest of the content stays byte-for-byte unchanged. Edits that cannot be written back explain why before anything happens, with diagnostics such as `DUI7004`.
- After you save a `.dui` in an external editor, loaded classes recompile after changes are collected for 0.75 seconds; on failure they keep the previous tree. When one change touches more than 8 files it does not compile automatically and offers **Rebuild them now**; you can also use **Tools ▸ Rebuild DUI** or the `DreamUICompileWidgets` commandlet.
- At compile time, an unreadable source file is `DUI6001`, a successful parse with no tree is `DUI6002`, and a write-back that has not reached disk after retries is `DUI6023`.

Full rules, entry points and verification steps are in [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/).

<a id="language-additions-in-1-1-0"></a>

## Language additions in 1.1.0

1.1.0 added to `.dui`: `rows` tables, `@tag` tags, the `@slot Size` shorthand, chained style combinations, and the `+=` / `=` event route syntax. The same version added the `viewmodels` block, FieldNotify binding subscriptions and visual states (`states`); after recompilation, property bindings whose dependencies are purely FieldNotify switch from polling every frame to subscribing, see [Event routes, bindings and viewmodels](#bindings). For the release notes see [What changed from 1.0.0 to 1.1.0](https://gui.toolchain.64hz.cn/en/docs/changelog/release-1-1-0/).

<a id="diagnostics"></a>

## Failure surface and diagnostics

Diagnostics print as `File.dui(line,col): error DUIxxxx: …`; without a position it is `severity DUIxxxx: …`. The first digit is the rejection stage: 1 lexical, 2 syntax, 3 semantic, 4 values, 5 tree building, 6 compiling into the Blueprint, 7 write-back, 8 layout (reported only by DreamMCP's `layout` / `preview` and never failing a compile). All codes and fixes are in [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/).

| What you see | Code | Where to look |
|---|---|---|
| The file has no root node, or the root is invalid | `DUI2006` | Add a root node; library files cannot be compiled. |
| The `class` line is not the Blueprint being compiled | `DUI6003` (warning) | Fix the `class` line or point another class at it. |
| Unknown type name, or an alias clashes with a built-in tag | `DUI3003`, `DUI3018` | [Node type resolution](#node-type-resolution). |
| The property does not exist, or does not belong to this node type | `DUI4001`, `DUI5002` | Whether the property belongs to the control, visual, container or behaviour. |
| Unknown, duplicate or cyclic style names | `DUI3004`, `DUI3005`, `DUI3015` | [Styles](#styles). |
| A `use`d file cannot be read, an alias is invalid or duplicated, or a namespace is undeclared | `DUI2012`, `DUI2015`, `DUI3017`, `DUI3018`, `DUI3021` | [`use`](#use). |
| Handler not on the class, or signature mismatch | `DUI6004`, `DUI6005` | [Event routes](#event-routes). |
| Property cannot be bound, function does not exist, path is not visible | `DUI5005`, `DUI5008`, `DUI5004`, `DUI5023`, `DUI5024` | [Property bindings](#property-bindings). |
| The designer cannot reach a line, or a value cannot be written out | `DUI7004`, `DUI7003` | [Unwritable edits](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/#unwritable-edits). |
| Source file unreadable, empty tree, write-back not yet on disk | `DUI6001`, `DUI6002`, `DUI6023` | [Compile triggers](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/#compile-triggers). |
| Layout outside bounds, covers text, control too small | `DUI8001`–`DUI8010` (warning/info) | [Layout failures](#layout-failures). |

`DreamUI.ExportSymbols` writes the symbols in `Intermediate/DreamSource/ui.db`, containing every tag, container and registered control with its properties, for editor completion.

`.dui` connects the widget tree to the class with three arrows: `<-` makes a property follow an expression or member; `<->` mirrors a property and a variable in both directions; `->`, `+=` and `=` route events to handlers. Controls also share viewmodels through `viewmodels` blocks and declare visual states through `states`. This page covers how these mechanisms resolve, update and fail; for where to write them in `.dui` and component declarations see [Writing interfaces in .dui text](#bindings-viewmodels-and-visual-states).

<a id="event-routes"></a>

## Event routes

```dui
OnClicked -> HandleConfirm
OnClick -> emit Picked(ValueIndex)
OnClicked += Settings.Apply()
OnValueChanged += Settings.SetVolume(Value)
OnValueChanged += Settings.SetVolume
OnInit = HandleInit
```

The left side is an event on the control, its visual or one of its behaviours: a `BlueprintAssignable` multicast delegate, a `DreamUIEventDelegate` property, or a unicast delegate. The operator says what happens to other listeners of that event:

| Operator | Meaning | For |
|---|---|---|
| `+=` | Add this one beside the other listeners. | Multicast delegates or `DreamUIEventDelegate`. |
| `=` | This is the event's only listener. | Unicast delegates. |
| `->` | Equivalent to one of the two, according to the kind of event. | Any event. |

Writing `+=` on a unicast delegate, or `=` on a multicast event, is `DUI5025`. A left side that is not an event is `DUI5010`.

The right side is one of three things:

- A function on the class without parentheses (`HandleConfirm`): it receives the arguments the event emits.
- `emit` an event this class declares, with arguments (`emit Picked(ValueIndex)`); for the `events` block and `emit` rules see [Components](#components).
- A function on an object the class holds, through a member path (`Settings.Apply`). With parentheses, the parentheses hold an expression on the class and the event's own arguments are available by name (`Settings.SetVolume(Value)`); without parentheses, the function either takes nothing or takes exactly the arguments the event emits. When the object is not set, nothing is called. No such function on the object is `DUI6018`; mismatched arguments are `DUI6019`.

<a id="event-bindings"></a>

### Compiled into `EventBindings`, bound at runtime

The compiler resolves each route into `UDreamWidgetBlueprint::EventBindings` (the list the author wrote) and resolves handlers in `CompilePropertyBindings` after the class is built:

- The handler does not exist on the built class: `DUI6004` (`EventHandlerNotFound`), with the position in the `.dui`.
- The handler exists but its signature does not match the event: `DUI6005` (`EventHandlerSignatureMismatch`). Multicast and unicast delegates use signature compatibility checks, `DreamUIEventDelegate` uses `IsStillSupported`.
- Both are errors and fail the Blueprint compile; accepted routes are written to the generated class's `SetEventBindings`.

`UDreamUserWidget::BindEventBindings` collects `EventBindings` from the generated class chain at Initialize and attaches them to the live delegates: `FDreamUIEventDelegate` through `AddRuntimeRoute`, unicast delegates through `BindUFunction`, multicast delegates through `AddDelegate`; a target control or handler not found at runtime is skipped. Property bindings and event routes **accumulate** along the inheritance chain: a subclass that adds no bindings keeps the parent's, and ones it adds do not replace them.

Compilation only checks that the handler exists and the signature matches. **If the target control name or event property does not exist on the class, the compiler only writes one MessageLog line and does not produce `DUI6004`/`DUI6005`**; a target not found at runtime is skipped. When investigating, first check the MessageLog and whether the event name in the `.dui` is spelt right.

<a id="events-panel"></a>

### The Events panel in the designer

When a control is selected, the **Events** section of the details panel lists the events it can emit. `+` (*Add Event Handler*) creates a custom event with the right signature **and** adds a route to it in `EventBindings` — the same thing as writing `OnClick -> HandleConfirm` in `.dui`. When a handler already exists, the same button opens it. *Remove Event Route* removes the route; on a class backed by `.dui`, the route is that line (a behaviour from the node's own `+ Component` is written into that block), and removal and the handler share one transaction; the handler itself stays in the event graph.

`FDreamUIEventDelegate`'s own per-instance event list is legacy and read-only: bindings in it still fire and can be removed from the panel, but none can be created there — that kind of binding calls a function on an arbitrary object with literal arguments, which UMG has no counterpart for and `.dui` has no syntax for. Opening a panel with such bindings logs a warning naming them. Rewrite them as routes (calling a handler on the user widget).

<a id="property-bindings"></a>

## Property bindings: `<-`

```dui
Text <- GetTitle()
RenderOpacity <- Fade() * 0.8
Shown <- Count() > 0 && !IsLocked()
```

The right side is an expression:

- A call to a function on the class: `Func()` or `Func(a, b)`.
- A variable on the class: `Volume` (including `props` entries and `viewmodels` entries).
- A member path through an object variable: `Player.Name`, `Player.Stats.Title`, or a path with one call at the end: `Player.FormatGold(Player.Gold)`.
- A literal: a number, a string, `true`, `false`, or `@Resource`.
- Operators, from loosest to tightest: `||`; `&&`; `==` `!=`; `<` `<=` `>` `>=`; `+` `-`; `*` `%`; prefix `!` and `-`. Parentheses group. There is no `/` (it belongs to paths and comments) and no `?:`; write division and choosing between two values as a function.

A bare `Func()` binds that function directly; a more complex expression is compiled into a constructor function. A binding can only land on a **whole** property of the control, its visual or a behaviour (`DUI5008`): not a slot property, and not an individual field of a struct. The property needs a setter (`DUI5005`); the only exception is a component's `props` entry (a Blueprint variable with no setter, accepting only one-way `<-`, see [Components](#props)). A function not on the class is `DUI5004`; an expression that cannot be lowered to a generated function is `DUI5011`; a path segment that does not exist or is not visible to Blueprints is `DUI5023`; a path through a value that is not an object is `DUI5024`. When an object on the path is not set, the binding does not evaluate and the property keeps its value.

<a id="when-a-binding-updates"></a>

### When a binding updates

The compiler records every variable and member the expression reads. How it updates is decided by its dependencies:

- **Subscribed**: every dependency is FieldNotify — variables on this class are FieldNotify, every object on the path implements `INotifyFieldValueChanged` and every member is FieldNotify — and the binding updates only when one of them announces a change, with no cost between changes.
- **Polled every frame**: when any dependency fails the condition above, it reads once per frame. A call with arguments (`Format(Gold)`) can read anything, so bindings containing one always poll; making the viewmodel provide the formatted value as a member avoids polling.
- **Constant**: when the dependency record is complete but empty, it evaluates only once.

Since 1.1.0, bindings that read only FieldNotify members switch to Subscribed after a Blueprint recompile instead of polling every frame, **including members on C++ user widgets**. That means setters in C++ must broadcast changes:

```cpp
void SetHealth(float InHealth) { DREAM_VM_SET(Health, InHealth); }
// 由其他值算出来的成员，在来源变化时手动广播：
BroadcastFieldValueChanged(GoldText);
```

Before 1.1.0, a setter that did not broadcast might have "seemed to work" thanks to polling every frame; now it does not update. `DREAM_VM_SET(Member, Value)` assigns and broadcasts when the value changes; the Set node of a FieldNotify variable in a Blueprint viewmodel broadcasts automatically. `DreamUI.Binding.ForcePoll 1` switches all bindings back to polling every frame, to tell "a change nobody announced" from "a wrongly written binding"; `DreamUI.Binding.Dump` lists each live control's bindings: how many update on change, how many poll, and why. Both commands are diagnostic entry points, see [Diagnostics, logs and troubleshooting entry points](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/diagnostics/).

<a id="two-way-and-shown"></a>

## Two-way mirroring: `<->` and `Shown`

```dui
Value <-> Volume
Value <-> Settings.MasterVolume
```

The property follows the variable, and changes the control produces write back to the variable. The variable must be a FieldNotify variable of this class, or a member on an object the class holds. When writing back to a member, if the object's class has a `BlueprintCallable` `Set<Member>` it is called; otherwise the member is written directly and a change is broadcast on that object; a member that cannot be written either way is `DUI6020`. In the designer, controls that report values through `OnValueChangedBP` (sliders, spin boxes, toggles) gain a **Two-Way Bind to Variable** item: the candidates are the class's own variables and viewmodel members, and the type must match exactly what the event provides; it is written `Value <-> Variable`.

Compilation records `NotifyField` for a two-way binding. When pushing a value to the control, if the target control has `SetXWithoutNotify`, the binding uses that silent setter instead, so the control's event does not feed back again. A binding on `props` can only be `<-`, not `<->`.

`Shown` is the visibility binding every control has: `true` is `Visible`, `false` is `Collapsed`. It stores no value itself — reading it reads `Visibility`, writing it writes `Visibility`; `if` branches work through it. A control that is `Hidden` or does not take hit tests but still counts as shown keeps that state.

<a id="view-models"></a>

## Viewmodels

A viewmodel is an object holding interface state and commands, separate from the control that displays it; controls bind to it, it does not reference controls. One viewmodel can serve several screens and be tested away from the UI.

```dui
viewmodels {
    PlayerVM    Player                   // 宿主传入
    SettingsVM  Settings = new           // 控件自己创建
    InventoryVM Inventory = global       // 从游戏注册表按类共享
    InventoryVM Stash = global "Stash"   // 按类和名字共享
    PartyVM     Party = parent           // 最近外层用户控件的 PartyVM
}

VerticalBox Root {
    Text Name { Text <- Player.Name }
    Native.Slider Volume { Value <-> Settings.MasterVolume }
    Native.Button Apply { OnClicked += Settings.Apply() }
}
```

The type is a class: a reflection name (C++ `UPlayerVM` is written `PlayerVM`), a full path (`/Script/MyGame.PlayerVM`, `/Game/UI/BP_PlayerVM`), or a name given by `use /Script/MyGame.PlayerVM as PlayerVM`. A class not found or several found is `DUI6015`; a duplicate entry is `DUI3024`; a name already taken by another member of the class is `DUI6016`; `= new` on an abstract class is `DUI6017`.

Each entry becomes a variable on the class — an object reference of that class, FieldNotify, Expose on Spawn, under the *ViewModels* category. You can hand the viewmodel to the control wherever you can set a variable. The object is in place before `OnInitialized` runs and before any binding first reads it; an entry the host has already set keeps the object it was handed.

<a id="where-the-object-comes-from"></a>

### Where the object comes from

| Form | Meaning |
|---|---|
| `PlayerVM Player` | Handed to it by the host: a pin on the **Create Dream Widget** node, `SetViewModel(Name, Object)` in C++ or Blueprint, a Blueprint Set on the variable, or a value set in the host's `.dui`. **Create Dream Widget** generates a pin for every Expose on Spawn property (one each for the `.dui`'s `props` and `viewmodels` entries), and pins are assigned before the control initialises. |
| `= new` | When no instance is provided, the control creates one with itself as outer. It is also created in the designer preview, so the preview shows default values; such an instance has `IsDesignTimeInstance()` true. |
| `= global`, `= global "Name"` | `UDreamViewModelSubsystem` (one per game instance): `Register(Object, Name)` shares an object; entries fill by class, or by class and name when a name is written. An entry waits when no suitable object exists yet and fills when one is registered. Empty in the designer. |
| `= parent`, `= parent "Name"` | The entry on the nearest outer user widget with the right class (and the same name, when a name is written), and follows its changes. A component can share the host's viewmodel without being handed the object. |

<a id="writing-a-view-model"></a>

### Writing a viewmodel

Any `UObject` class will do. A class implementing `INotifyFieldValueChanged` — `UDreamViewModel` is the convenience base, and UE's `UMVVMViewModelBase` works the same way — notifies bindings when fields change, and bindings through it update only on notification; classes that do not implement it are read every frame.

```cpp
UCLASS()
class UPlayerVM : public UDreamViewModel
{
    GENERATED_BODY()
public:
    void SetHealth(float InHealth) { DREAM_VM_SET(Health, InHealth); }

    UFUNCTION(BlueprintCallable, Category = "Player")
    void Heal(float Amount) { SetHealth(Health + Amount); }

protected:
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Player")
    float Health = 100.f;
};
```

- Members a binding reads must be visible to Blueprints: `BlueprintReadOnly` / `BlueprintReadWrite` properties, `BlueprintCallable` / `BlueprintPure` functions (if not visible, `DUI5023`).
- Use `DREAM_VM_SET(Member, Value)` to assign and broadcast on change; a FieldNotify variable of a Blueprint viewmodel broadcasts automatically through its Set node. Members computed from other values (`Gold` producing `GoldText`) broadcast with `BroadcastFieldValueChanged` when the source changes.
- A viewmodel that wants to react when the UI writes a value through `<->` provides `Set<Member>` (`BlueprintCallable`, one parameter); `<->` calls it instead of writing the property directly.
- There are no converters: when a value needs formatting for display, have the viewmodel provide a ready-made member instead of calling `Format(Gold)` in a binding — a call with arguments polls.

Viewmodels were added in 1.1.0 along with FieldNotify subscriptions, so custom viewmodels that worked by polling before 1.1.0 may need broadcasts added.

<a id="visual-states"></a>

## Visual states

Visual states were added in 1.1.0: in a widget source file, write independent dimensions such as focus, selection and lock as state groups, each describing only the properties it owns; switching states runs reversible transitions.

```dui
states Interaction {
    state Normal {}
    state Hover {
        Card.RenderScale = (1, 1.05, 1.05)
        Title.Color = #FFD67A
    }
    state Pressed {
        Card.RenderScale = (1, 0.97, 0.97)
    }

    transition Normal -> Hover = 0.18 ease OutCubic
    transition Any -> Pressed = 0.07 ease OutQuad
    transition Any -> Any = 0.12 ease InOutQuad
    on Equip.OnHovered -> Hover
    on Equip.OnPressed -> Pressed
}
```

- `states` is written at file scope, level with `style` and `timeline`. The first state of each group is the default; an empty state restores original values, and omitting a property restores only that property. Every instance starts with its own state cursor.
- The only overridable properties are `RenderOpacity`, `RenderScale`, `RenderTranslation`, `RenderRotation`, `Color`, `Shown`. Two states in one group can set the same property; two groups writing the same property on the same target, or conflicting with a matching `<-` binding, is compile error `DUI5026`; sharing a property with a `timeline` is warning `DUI5027`.
- `transition A -> B = seconds [ease X]` takes ease names from the timeline easings; the source default is `Linear`. A duration of 0 or no matching rule switches immediately. Match priority: the specified direction → the reversed pair → `Any -> To` → `From -> Any` → `Any -> Any`.
- `on Widget.Event -> State` listens for a `BlueprintAssignable` **multicast event with no arguments** on the named control; `Next` cycles in declaration order. When event-driven and model-driven states should be active at the same time, use different groups.
- Model-driven: `states Availability <- Equipment.bLocked`. A bool picks the first state when false and the second when true, requiring exactly two states; a name, string or enum picks a state by name; a missing object or unmatched value returns to the first state. When every hop on the path is FieldNotify it follows immediately (including when the object is replaced), otherwise it polls while the control is active. A syntax error is `DUI2025`.

In the **Window → Visual States** panel, use **+ Group** to create a group with transitions for all pairs; after clicking a state button, select controls in the hierarchy and click the **Capture selection** property to add the current values to the state; clicking states of different groups combines them, and clicking mid-transition reverses or redirects. **Apply** validates the group definitions and compiles the Blueprint; for a text-backed control, the same transaction writes the state declarations back to the `.dui`, after which the Blueprint asset still has to be saved separately. **Reload** discards staged edits in the panel; before Apply, panel edits are a separate copy, and if the same source file was changed outside the panel, compile the source file before Reload; you must Apply before closing the panel for edits to be kept. For the write-back entry point for text-based classes see [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/).

The runtime entry points are on `UDreamUserWidget`: `SetVisualState(Group, State, bAnimate)`, `GetVisualState`, `GetVisualStateGroups`, `GetVisualStates`, `IsVisualStateTransitioning`, `AdvanceVisualStates(DeltaTime)`. `SetVisualState` returns false when a name cannot be resolved; it also returns false when the target does not exist or is currently being applied. An uninterrupted transition reversed before it completes retreats along its already-sampled easing curve; switching to a third target starts from the current rendered value. In the game world the existing event bridge advances transitions without enabling the control's own Tick; a custom editor preview outside the game world can call `AdvanceVisualStates` once per frame.

For the full description of animation, tweens and motion see [Animation: tweens, timelines, motion and visual states](#animation).

<a id="runtime-binding-and-responsive"></a>

## Runtime reflection binding and responsive appearance

The arrows in `.dui` are language constructs, with dependencies recorded by the compiler; there are also two runtime component paths:

**`UDreamDataBinding`** — a `UDreamUIBehaviour` in the `DreamGUI` module that connects compatible `UPROPERTY`s on two `UObject`s by property name. It does not require the `.dui` compiler to know the types. Fields: `SourceObject` / `SourceProperty` (which object and property to read, empty by default), `TargetObject` / `TargetProperty` (who to write to; when `TargetObject` is empty it is the control that owns the component, empty by default), `UpdateMode` (`EDreamBindingUpdateMode`: `OnAwake` default, `EveryFrame`, `Manual`). `ApplyBinding()` is BlueprintCallable, resolves the named properties through reflection and returns whether it applied successfully. This path pays the cost of string property names and reflected types; it is not the compiler's FieldNotify subscription.

**`UDreamResponsiveBehaviour`** — applies the **first matching breakpoint rule** using the parent's size (the control's own size when it is the root). Each `FDreamResponsiveRule` has `Name`, `MinWidth` / `MinHeight` (default 0), `MaxWidth` / `MaxHeight` (default 0, meaning no upper bound), `Visibility` (default `Visible`) and `RenderOpacity` (default 1); minimum and maximum are both inclusive. Rules override the appearance the control was authored with; when no rule matches, the appearance before the first override is restored, rather than leaving the last rule's visibility and opacity in place. `EvaluateResponsiveRules()` is BlueprintCallable, and `GetActiveRule()` reports the name of the active rule (`ActiveRule` is `Transient`).

Both live in `Source/DreamGUI/Public/Interaction/DreamResponsiveBinding.h`; the file name covers both runtime binding and responsive rules.

<a id="failures"></a>

## Failure surface and troubleshooting

| Symptom | Code | What to do |
|---|---|---|
| Handler not on the class | `DUI6004` | Implement it on the user widget (the class this tree compiles into); `+` in the designer's Events panel creates the signature and route. |
| Handler signature does not match the event | `DUI6005` | Correct it to the event's arguments; multicast, unicast and `DreamUIEventDelegate` each have their own check. |
| Target control or event property does not exist | MessageLog only | Check the event name and node id in the `.dui`; a target not found at runtime is skipped. |
| Operator does not match the kind of event | `DUI5025` | `=` for unicast, `+=` or `->` for multicast / `DreamUIEventDelegate`. |
| Left side is not an event | `DUI5010` | Check the property name; the event must be on the control, visual or behaviour. |
| Member path function missing, arguments mismatched | `DUI6018`, `DUI6019` | Check the function name and parameters on the object (without parentheses it takes no arguments or the event's arguments). |
| Property has no setter, is not a whole property, function missing | `DUI5005`, `DUI5008`, `DUI5004` | The property must be wholly writable on the control/visual/behaviour; slot properties and struct fields cannot be bound; `props` only takes one-way `<-`. |
| Expression cannot compile, path not visible, path goes through a non-object | `DUI5011`, `DUI5023`, `DUI5024` | Simplify the expression; make the member visible to Blueprints; check that every segment of the path is an object. |
| Two-way variable cannot be written back | `DUI6020` | The variable must be a FieldNotify member, or the object provides a `BlueprintCallable` `Set<Member>` (otherwise the member is written directly and a change broadcast). |
| Viewmodel type not found / duplicate name / `new` on abstract class | `DUI6015`, `DUI6016`, `DUI6017`, `DUI3024` | Use the full class path or `use … as`; avoid names that clash with class members or duplicate entries; do not `= new` an abstract class. |
| Visual state conflict or syntax error | `DUI5026`, `DUI5027`, `DUI2025` | Let only one group or one binding write a given property; when sharing a property with a timeline, use different targets or play them separately. |

Troubleshooting steps:

1. **Routes.** Write `OnClicked -> HandleConfirm` and make sure `HandleConfirm` exists on the user widget class this tree compiles into; compile. If `DUI6004`/`DUI6005` appears, fix at the reported line and column; if it compiles but clicking does nothing, check the MessageLog for a target control or event property not found, and whether a subclass has let routes accumulate along the inheritance chain somewhere unexpected.
2. **Property bindings.** Run after compiling, and use `DreamUI.Binding.Dump` to see whether each binding is Subscribed or polling; if you expected Subscribed and it polls, check `FieldNotify` and the `INotifyFieldValueChanged` implementation on the path's members, or first use `DreamUI.Binding.ForcePoll 1` to rule out "a change nobody announced". Remember to broadcast in C++ setters.
3. **Two-way bindings.** Confirm the variable's FieldNotify and `Set<Member>`; the designer's **Two-Way Bind to Variable** only lists variables whose types match exactly. When a control property changes but the variable does not move, check whether it goes through the `OnValueChangedBP` path that writes back from the control event.
4. **Viewmodels.** Compile after declaring: `DUI6015`/`DUI6016`/`DUI6017` show up at compile time. Hand the object over through the **Create Dream Widget** pins or `SetViewModel` before `OnInitialized`; `= global` only fills after `Register`; invisible members show up in the property binding's `DUI5023`.
5. **Visual states.** After editing in the Visual States panel, **Apply** and save the Blueprint; call `SetVisualState` at runtime — false means the group or state name failed to resolve, or that group is mid-transition. Write-back conflicts in `.dui` are reported at compile time by `DUI5026`/`DUI5027`.

For the full list of diagnostics see [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/); for binding-related debugger entry points see [Using the editor debugging tools](https://gui.toolchain.64hz.cn/en/docs/tools/editor-debugging/).

Every control carries its own `AnchorData`; when its parent has a layout container, the parent measures its children, decides their rectangles, and writes the result back to each child's position and size. A layout container is an instanced subobject attached to a control, not a separate widget class, so a control can be laid out one way and drawn another. `bIgnoreLayout` on a child (false by default) takes it out of its parent's layout.

This page gives the anchor and pivot formulas, the list of containers and slots, the measurement rules and the boundaries of text. For anchors, slot lines and container nodes in `.dui` see [Writing interfaces in .dui text](#dui); for the controls themselves see [The DreamUI control library](https://gui.toolchain.64hz.cn/en/docs/authoring/controls/).

<a id="anchors-pivots-and-size"></a>

## Anchors, pivots and size

The defaults of `AnchorData` decide where a node with nothing written is placed:

| Field | Default | Meaning |
|---|---|---|
| `AnchorMin` / `AnchorMax` | `(0.5, 0.5)` | Two points on the parent, 0 to 1 on each axis; `(0, 0)` is the parent's bottom-left corner and `(1, 1)` its top-right. |
| `Pivot` | `(0.5, 0.5)` | A point on the node itself, likewise 0 to 1; `AnchoredPosition` places the anchor at this point. |
| `AnchoredPosition` | `(0, 0)` | Offset from the anchor to the pivot, in pixels; positive Y points up. |
| `SizeDelta` | `(100, 100)` | On an axis where the anchors coincide, the width or height; on an axis where they stretch, the amount added to the anchor span. |

So a node with no `AnchorData` written at all is a 100 × 100 rectangle in the centre of its parent.

**Position.** The X position is given by the formula below (Y likewise, with the origin at the parent's bottom-left corner and Y pointing up):

```text
X = ParentLeft
  + ParentWidth * AnchorMin.X
  + ParentWidth * (AnchorMax.X - AnchorMin.X) * Pivot.X
  + AnchoredPosition.X
```

Here `ParentLeft` is the left edge of the parent rectangle. The anchor maps a point on the parent onto the node's own `Pivot`, then `AnchoredPosition` translates it.

**Size.** When `AnchorMin` and `AnchorMax` are equal on an axis, that axis does not stretch and its size is the corresponding component of `SizeDelta`. When they differ, the axis stretches and the size is:

```text
Width = SizeDelta.X + ParentWidth * (AnchorMax.X - AnchorMin.X)
```

Width and height are finally clamped to no less than 0. With `AnchorMin=(0, 0)`, `AnchorMax=(1, 1)` and `SizeDelta=(0, 0)`, the node exactly fills its parent whatever `Pivot` is; setting `SizeDelta` to `(20, 20)` makes it 20 larger than its parent on both axes.

**Common patterns**:

```dui
// 铺满父节点
AnchorData.AnchorMin = (0, 0)
AnchorData.AnchorMax = (1, 1)
AnchorData.SizeDelta = (0, 0)

// 固定在父节点左上角，宽 600、高 60，左上角对齐
AnchorData.AnchorMin = (0, 1)
AnchorData.AnchorMax = (0, 1)
AnchorData.Pivot     = (0, 1)
AnchorData.AnchoredPosition = (0, 0)
AnchorData.SizeDelta = (600, 60)
```

Children in panels such as boxes, grids and `Overlay` are no longer positioned by their own `AnchorData` but by the parent panel through slots; `CanvasPanel` is the exception, since its children are still positioned by their own `AnchorData`. A node that has opted out of layout (`bIgnoreLayout = true`) or is not in a panel is also positioned by its own `AnchorData`. `AnchorData` is what moves a node; `RenderTranslation`, `RenderRotation` and `RenderScale` only change drawing and do not enter layout.

<a id="measure-and-arrange"></a>

## Measurement and arrangement

Layout has two stages, keeping measurement free of side effects as far as possible:

1. **Measurement is `const` and separate from arrangement.** A panel's `MeasureLayout(WidthSpec, HeightSpec)` answers "how big do I want to be within these constraints" without writing anything. The constraints are `FDreamMeasureSpec`: `Undefined` (no constraint, report natural size), `AtMost` (natural size but no more than the given value), `Exactly` (the given value, regardless of content). Constraints flow down from the only place that knows real numbers — the panel's arrangement — and each panel uses `ForChild` to narrow the constraints passed to a child by its padding, spacing and the space other children already occupy.
2. **Arrangement produces an immutable fragment, committed at once.** A panel's `ArrangeChildren` writes the result into an `FDreamFragment`: its own size and one rectangle per child, without directly touching child geometry; the base class then writes it to the controls in one go through `CommitFragment`. That way arrangement cannot re-enter invalidation while the traversal that caused it is still running.
3. **Desired sizes are memoised within one traversal.** Measuring a panel asks its container, the container asks each child, and the complexity can reach O(children^depth). Desired sizes within one measure or arrange are remembered (`FDesiredSizeMemoScope`) and dropped when the outermost scope ends.
4. **Invalidation carries a reason.** `EDreamLayoutInvalidation::Measure` says this control's desired size may have changed and every ancestor that measures it must re-measure; `Arrange` says only its position in its parent changed, so the parent re-arranges and the traversal stops there without going further up. Moving a control does not need the whole ancestor chain re-measured.

One rule runs through all of it: **layout output is never fed back into measurement.** When a panel asks a child how big it wants to be, it looks in order at the adapter, the container's preferred size, the visual's intrinsic size, content children and the authored rectangle, not at the rectangle the layout traversal wrote back.

Driving layout from code:

| Call | Effect |
|---|---|
| `GetDesiredSize` | How big this control **wants** to be; reports its current size when no parent has measured it. |
| `ForceLayoutPrepass` | Lays out this tree immediately instead of waiting for the next traversal; use it when content changed and you need the size in the same frame. |
| `InvalidateLayoutAndVolatility` / `UDreamUIBPLibrary::InvalidateLayout` | Requests one layout traversal on the next frame. |
| `UDreamPanelSlot::NotifySlotChanged(Reason)` | The slot changed. Alignment, size rule, fill weight and Z order are handled as `Arrange`; padding, grid coordinates and `bAutoSize` as `Measure`. |
| `UDreamPanelLayoutBase::GetOnLayoutCommittedEvent()` | Respond after the panel commits its children's rectangles (including for an empty list); measuring alone does not fire this event. |

The native scroll box uses this commit event to refresh its extent when content changes, so it does not need to scan an unchanged layout every frame.

<a id="panels"></a>

## Panels

Every panel is a subclass of `UDreamPanelLayoutBase`, named and behaving after its UMG counterpart. In `.dui` the container name itself can be used as a node type. The table lists 15 containers:

| `.dui` type | Class | Main properties | Notes |
|---|---|---|---|
| `HorizontalBox` / `VerticalBox` / `StackBox` | [`UDreamLayoutContainerHorizontalBox`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainerhorizontalbox/) / `…VerticalBox` / `…StackBox` | `Padding`, `Spacing`, and `Orientation` for `StackBox` | Horizontal or vertical arrangement; both boxes are subclasses of `StackBox`. |
| `Overlay` | [`UDreamLayoutContainerOverlay`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontaineroverlay/) | `Padding` | Stacks children in declaration order, the first at the bottom. |
| `CanvasPanel` | [`UDreamLayoutContainerCanvasPanel`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainercanvaspanel/) | `bSortChildrenByZOrder` | Children position themselves by their own anchors; it does not mirror right-to-left. |
| `GridPanel` | [`UDreamLayoutContainerGridPanel`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainergridpanel/) | `Padding`, `Spacing`, `ColumnFill`, `RowFill` | Children are placed by the slot's `Row`, `Column`, `RowSpan`, `ColumnSpan`. |
| `UniformGridPanel` | [`UDreamLayoutContainerUniformGridPanel`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontaineruniformgridpanel/) | `SlotPadding`, `MinDesiredSlotWidth`, `MinDesiredSlotHeight` | Equal-sized cells. |
| `WrapBox` | [`UDreamLayoutContainerWrapBox`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainerwrapbox/) | `WrapSize`, `bExplicitWrapSize`, `Orientation`, `HorizontalAlignment` | Plus three WrapBox-only slot properties, see below. |
| `ScrollBox` | [`UDreamLayoutContainerScrollBox`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainerscrollbox/) | `ScrollOffset`, `WheelScrollMultiplier`, `bFrontPadScrolling`, `bBackPadScrolling`, `ScrollWhenFocusChanges` | Does not take part in measurement along the scroll axis; the content extent is not reported to the parent. |
| `SizeBox` | [`UDreamLayoutContainerSizeBox`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainersizebox/) | `WidthOverride` / `HeightOverride` (each with `bOverride*`), `MinDesiredSize`, `MaxDesiredSize`, `MinAspectRatio`, `MaxAspectRatio` | Fixes or constrains its own size. |
| `ScaleBox` | [`UDreamLayoutContainerScaleBox`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainerscalebox/) | `Stretch`, `UserSpecifiedScale`, `StretchDirection` (`Both`, `DownOnly`, `UpOnly`) | The only panel that scales the content it arranges. |
| `SafeZone` | [`UDreamLayoutContainerSafeZone`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainersafezone/) | `bUsePlatformSafeZone`, four `bPad*`, `SafePadding` | Avoids the platform safe zone. |
| `WidgetSwitcher` | [`UDreamLayoutContainerWidgetSwitcher`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainerwidgetswitcher/) | `ActiveWidgetIndex` | Shows one child at a time. |
| `Border` | [`UDreamLayoutContainerBorder`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainerborder/) | `Padding`, `HorizontalAlignment`, `VerticalAlignment`, `BrushColor`, `ContentColorAndOpacity` | As in UMG, alignment belongs to the border, not to the slot. |
| `MenuAnchor` | [`UDreamLayoutContainerMenuAnchor`](https://gui.toolchain.64hz.cn/en/docs/reference/dreamlayoutcontainermenuanchor/) | `Placement`, `MenuClass`, `bIsOpen`, `bFitInWindow` | An open menu goes through the popup layer; entry points are in [Input, focus navigation, drag and drop and popups](https://gui.toolchain.64hz.cn/en/docs/features/input/). |

A few cross-panel facts:

- The name `Border` is both a container and a control family `Native.Border` (`UDreamBorder`); for the difference see [The DreamUI control library](https://gui.toolchain.64hz.cn/en/docs/authoring/controls/).
- A control has only one layout container: writing `+ HorizontalBox` on a container-type node is `DUI5022`.
- Some containers need the matching behaviour on the control to line up with the UMG panel (for example `SizeBox` needs the content widget behaviour); missing behaviours are added automatically when the container is assigned.
- Containers can animate their own layout results: `bUseAnimation` with `AnimationHandler` makes children **tween** to new positions instead of jumping. The classes live in `Core/Components/DreamLayout.h`: `UDreamLayoutAnimation` (a `UObject` base with `GetLayoutContainer()` and the Blueprint event `OnApplyLayoutResults`), `UDreamLayoutAnimation_CommonTween` (a general tween, `Duration` defaults to 0.3, curve replaceable) and `UDreamLayoutAnimation_SlideIn` (slide in). They are `UObject`s, not components attached to a control, so they do not appear in the Add list for components.

<a id="panel-slots"></a>

## Slots

UMG has a slot class per panel; here all panels share `UDreamPanelSlot`, and it is owned by the **child**. `AddChild` returns it directly, and `UDreamUILayoutLibrary::SlotAsPanelSlot` corresponds to UMG's `SlotAs*` family.

| Property | Notes |
|---|---|
| `Padding` | Outer margin around the child. |
| `HorizontalAlignment` / `VerticalAlignment` | `Fill`, `Left` / `Top`, `Center`, `Right` / `Bottom`; the slot's own default is `Fill`. `Border`'s alignment lives on the border. |
| `SizeRule` / `FillWeight` | In boxes: `Auto` takes the desired size, `Fill` divides the remaining space by weight. `.dui`'s `@fill` and `@fill N` are shorthands. |
| `Row` / `Column` / `RowSpan` / `ColumnSpan` | Coordinates and spans in grids. |
| `ZOrder` | Draw order among siblings, as a stable reorder. `Overlay` and `GridPanel` always read it, `CanvasPanel` reads it when `bSortChildrenByZOrder` is on, and other panels strictly follow sibling order. UMG's grid slot `Layer` corresponds to it. |
| `bAutoSize` | Size from content. |
| `MinDesiredSize` / `MaxDesiredSize` | Lower and upper bounds per axis on the child's measured result; 0 means no opinion. `.dui`'s `@slot Size = (w, h)` sets both to one value. |
| `bFillEmptySpace` / `FillSpanWhenLessThan` / `bForceNewLine` | `WrapBox` only: the last child on a line takes the remaining space; wrap width below this value takes a whole line; a new line starts here. |
| `Nudge` | A fixed offset added to where the panel places the child, in the panel's content space (x right, y down, the same direction as `Padding`). |

By default slots are `Fill`, `SizeRule = Auto`, `FillWeight = 1`; `.dui` and controls that build their own trees write these defaults. Only when a child is **added by hand** in the designer are panel-specific defaults written into the slot (for example Overlay stacking content in a corner, boxes giving each child a band, ScaleBox centring), behaving like UMG's various slots. UMG's canvas slot functions — `SetPosition`, `SetSize`, `SetOffsets`, `SetAnchors`, `SetAlignment`, `SetLayout` — read and write the child's own `AnchorData`; `GetAlignment` is `Pivot` here.

For `@fill`, `@fill N`, `@slot Size` and the like see [Slot lines and `+ Class`](#slot-lines-and-components); writing a slot line when the parent is not a panel is `DUI5003`.

<a id="self-layout-rtl-and-animation"></a>

## Self layout, direction and panel animation

Panels handle children; how big a control itself wants to be is answered by its **self layout** (`LayoutSelf`), a subobject independent of panels:

| Class | Notes |
|---|---|
| `UDreamLayoutSelf` | The default self layout. |
| `UDreamLayoutSelfAspectRatio` | Constrains itself to an aspect ratio. |
| `UDreamLayoutSelfAuthoredSurface` | Uses the authored surface size. |
| `UDreamLayoutSelfSpacer` | A placeholder that takes the remaining space. |

**Right-to-left.** `FlowDirectionPreference` takes `Inherit`, `Culture`, `LeftToRight`, `RightToLeft`; the default `Inherit` follows the nearest ancestor that declared a direction, so setting `Culture` on the root mirrors the whole screen. Mirroring happens in one place only: the panel reflects finished rectangles around its own width. That reverses the order along x, swaps `Left` and `Right` alignment, and swaps the left and right halves of panel and slot padding; the vertical direction is untouched and measurement is unaffected. `CanvasPanel`'s children place themselves by anchors and do not go through this step, so the canvas does not mirror.

<a id="text-and-scroll-measurement"></a>

## Measurement boundaries for text and scroll boxes

**The height of wrapping text depends on the width it is given.** A panel always asks a child how big it wants to be before giving it a width, so the measurement depends on whether a width was supplied:

- With a width: a vertical box supplies its own width when measuring children, and a paragraph in a Fill slot is measured at the slot's width.
- Without a width: a horizontal box does not supply a width when measuring along its own axis, so text first answers with its single-line width and wraps only when arranged narrower.

So wrapping text in a horizontal arrangement must write `WrapTextAt` explicitly; it then breaks at that width and is measured at that width:

```dui
HorizontalBox Row {
    Image Icon { Brush.ImageSize = (32, 32) }
    Text Description {
        Text = "A description long enough to wrap."
        WrapTextAt = 320
        @fill
    }
}
```

`WrapTextAt` also sets the alignment reference: the box is still the reference for text alignment, so a wrap width narrower than the box gives a column of narrow text that is still centred in the whole control.

**A scroll box does not report its content size along the scroll axis.** When measuring, a `ScrollBox` never reports its content extent along the scroll axis to its parent — its preferred size on the scroll axis comes only from padding, and when the parent measures it the parent falls back to the rectangle the control wrote itself (`AnchorData` / size); the cross axis is constrained: a `Fill` child on the cross axis gets `Exactly`, otherwise `AtMost`, and the scroll axis gets `Undefined`. The practical effect:

- Wrapping text and nested `Fill` slots inside a scroll box are measured at the viewport's actual cross-axis size and unconstrained along the scroll axis, so the content can scroll.
- When a scroll box is put in a box, give it an explicit size along the scroll direction (`@slot Size`, `MinDesiredSize` or anchors/`SizeDelta`), otherwise the parent gets no usable natural size.
- Since 1.1.0, a change in viewport size or committed content layout re-measures and updates the extent; no manual `RefreshContentExtent` is needed, and authored content padding is still scrollable.

**Panels do not clip.** A panel only arranges content inside its box; it neither clips nor stops content from growing. Content taller than the box — an `ExpandableArea` opened in a fixed-height `VerticalBox`, or a list that keeps adding rows — draws outside the panel edge and covers things beyond it. Put growing lists in a `ScrollBox` (or a list view with its own scroll box), or in a control with `Clipping = ClipToBounds`.

**Scaling a fixed design size to the viewport.** A common screen skeleton: the root fills the viewport and contains a `ScaleBox` (`Stretch = ScaleToFit`) holding a 1920 × 1080 design canvas; the canvas writes both `AnchorData.SizeDelta = (1920, 1080)` and `@slot Size = (1920, 1080)`. `@slot Size` tells the `ScaleBox` the canvas size; without it, the `ScaleBox` measures the canvas's inner content and scales the whole screen past the edges. Put the background outside the `ScaleBox` so it fills viewports of any aspect ratio.

<a id="layout-failures"></a>

## Layout failures

Layout diagnostics are produced only when layout runs at a given viewport size, from DreamMCP's `layout` / `preview` (for example via `.skill/dui.ps1` or the tool entry points in the editor), **never by compilation**, and are only warnings and information; they never fail a compile. Entry points are in [Handing .dui screens to DreamMCP to check](https://gui.toolchain.64hz.cn/en/docs/tools/mcp-scripting/) and [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/).

| Code | Name | What it reports |
|---|---|---|
| `DUI8001` | `LayoutOffScreen` | The part of a node that can be seen crosses the viewport edge, or the node is entirely outside the viewport. |
| `DUI8002` | `LayoutTextOverflow` | Text is truncated by its overflow policy, or layout overflows its box. |
| `DUI8003` | `LayoutTooSmall` | A node to be drawn or pressed has size 0, or a pressable control is smaller than 24 × 24 px. |
| `DUI8004` | `LayoutOverlappingControls` | Two pressable controls on the same canvas overlap each other. |
| `DUI8005` | `LayoutNearlyAligned` | Sibling nodes' edges, centres or spacing differ by 1 to 3 px (information). |
| `DUI8006` | `LayoutBreaksAtSize` | A layout problem appears at one of the other requested viewport sizes and not at the first. |
| `DUI8007` | `LayoutLowContrast` | Contrast between text and what is behind it is below 3 : 1 (preview only). |
| `DUI8008` | `LayoutOutsideFrame` | A node draws outside its panel or card; nodes tagged `Bleed` and their content are exempt. |
| `DUI8009` | `LayoutCoversText` | A visual that takes no pointer is drawn over text and covers glyphs, or text crosses the edge of a small graphic beneath it; nodes tagged `Bleed` are exempt. |
| `DUI8010` | `LayoutUnbalanced` | A panel whose content leans to one side or leaves a large blank area (information). |

Layout-related errors that fail directly at edit time:

- `DUI5022`: a container-type node writes a second layout container.
- `DUI5003`: the parent does not arrange, yet the child writes `@slot` / `@fill`.
- `DUI4001`: assigning `@slot Size` with a binding; it is a single value, can only be written with `=`, and to bind, bind `MinDesiredSize` and `MaxDesiredSize` separately.
- `DUI5002`: writing a property that belongs only to a visual or container on a node that does not contain that object (for example `bRaycastTarget` on `Widget`).

The upstream Lex layout family (FlexBox, Grid and their self layouts) has been removed from the plugin with no redirect table; trees laid out with them need to be laid out again by hand. For migration notes see [Upgrading old versions and assets, and migrating source directories](https://gui.toolchain.64hz.cn/en/docs/upgrade/migration/).

DreamGUI splits "making things move" into several different things: property tweens started immediately in code, animation assets embedded in widget classes, timelines owned by `.dui`, Motion orchestrated by layout and page identity, and visual states driven by state groups. They differ in what they write to, who owns them, and how they fail, so first pick a path by purpose:

| What you want to do | Which path | Entry |
| --- | --- | --- |
| Hover, press, value changes, temporary entrance | Tween | The `DreamTween` module, `*To` functions on controls/visuals, `UDreamTweener` |
| Author a designed animation frame by frame in Sequencer | Widget animation | `UDreamWidgetAnimation`, `UDreamWidgetAnimationComponent`, `PlayAnimation` |
| Author and review animation together with the `.dui` version | `.dui timeline` | The file-scoped `timeline` block |
| Reordering after sorting, list item moves, shared elements, staggered entrance, mask or material parameters | Motion | `UDreamMotion` |
| Combining multiple independent states such as hover/selected/locked | Visual states | `states` groups, `SetVisualState`, the Visual States panel |

Tweens only change the property itself; use Motion when you need animated layout (FLIP, shared elements, spring offsets). Visual states are not a timeline either: they record a set of discrete states and transition between them at runtime, fitting scenarios such as "the same card is simultaneously hovered, selected and locked".

<a id="tween"></a>

## Tween: code-driven property tweens

`DreamTween` is a separate low-level module. Property verbs such as `RenderOpacityTo` and `RenderOffsetTo` all return `UDreamTweener` and can be chained further. Widget tween defaults are **duration `0.5` seconds, delay `0`, `OutCubic`**; each tween has `bAutoKill=true` by default, and its handle is retired after normal completion; to replay it, call `SetAutoKill(false)` before starting, or `Restart` in that tween's own `OnComplete`. `EDreamTweenEase` has 28 named easings plus one `CurveFloat` (needs `SetCurveFloat` / `SetRuntimeCurveFloat`); loop modes are `Once`, `Restart`, `Yoyo`, `Incremental`, and a loop count of `-1` means infinite.

Common chained entry points include `SetEase`, `SetDelay`, `SetLoop`, `SetTimeScale`, `SetAutoKill`, `SetCurveFloat`; callbacks include `OnStart`, `OnUpdate`, `OnCycleStart`, `OnCycleComplete`, `OnComplete`, `OnKill`; control entry points include `Pause`, `Resume`, `Restart`, `Goto`, `ForceComplete`, `Kill`. To play a tween again after it finishes, call `SetAutoKill(false)` before starting, or `Restart` in that tween's own `OnComplete`; calling `Kill`, `ForceComplete` or `Goto` on a retired tween has no effect, and `Restart` only warns.

<a id="render-transforms"></a>

### Move only the render transform, not layout

The panel writes anchored positions and sizes back to child controls in the next layout pass. Using `AnchoredPositionTo`, `LocalPositionTo`, `SizeDeltaTo` and the like on controls already placed by the panel will fight with layout. To make a control move inside a panel, change the **drawing content**:

| Tween | Effect |
| --- | --- |
| `RenderTranslationTo(FVector)` | Local-space translation: X is depth, Y is right, Z is up |
| `RenderOffsetTo(FVector2D)` | Canvas-plane translation: X is right, Y is up, depth unchanged |
| `RenderScaleTo(FVector)` | Scale around `RenderTransformPivot` |
| `RenderAngleTo(float)` | In-plane angle; positive values look clockwise on screen |
| `RenderRotationTo(FRotator)` | Full render rotation, including out-of-plane rotation; pitch, yaw and roll each move from the current value to the target |
| `RenderPoseTo(FVector, FRotator)` | Translation and rotation share the same clock and easing |

These tweens only change the render transform and do not alter the layout of neighboring controls; controls that keep changing are placed into a render layer by the canvas and moved on the GPU. `SetRenderOffset` / `GetRenderOffset` are the normal read/write entry points for the same movement. Text also has `PaintPhaseTo`, `PaintAngleTo`, `PlayShimmer` on `UDreamTextPaintLibrary`; they change the text paint table without reflowing or redrawing glyphs.

```cpp
// 卡片在 VerticalBox 里：移动被绘制的内容，而不是移动槽位
Card->SetRenderOpacity(0.0f);
Card->SetRenderOffset(FVector2D(0.0, -40.0));
Card->RenderOpacityTo(1.0f, 0.25f);
Card->RenderOffsetTo(FVector2D::ZeroVector, 0.35f, 0.0f, EDreamTweenEase::OutCubic);

// 同时并存的呼吸缩放和悬停缩放
Icon->RenderScaleTo(FVector(1.15, 1.15, 1.0), 0.6f, 0.0f, EDreamTweenEase::InOutSine)
    ->SetLoop(EDreamTweenLoop::Yoyo, -1)
    ->SetReplacesEarlierTweens(false);
```

Controls, visuals, text paint and the general Blueprint library can all start tweens: `UDreamVisual` has `ColorTo`, `AlphaTo`, `ColorFrom`, `AlphaFrom`; rectangle blocks, rings/polygons and line renderers have their own color, angle, line width and other property tweens; `UDreamTweenBPLibrary` provides `FloatTo`, `Vector3To`, `ColorTo`, `MaterialScalarParameterTo`, `DelayCall`, `SpringFloat` and a set of `UMG_*` tweens. Generic tweens created by `UDreamTweenManager` and `UDreamTweenBPLibrary` are not bound to a property channel and do not participate in property replacement.

<a id="tween-replacement"></a>

### 1.1.0: one tween per property

Since 1.1.0, `bReplacesEarlierTweens` defaults to `true`. A tween with a property channel (a property verb, or a custom tween that called `SetExclusive(Target, ChannelBits)`) stops, when started, earlier-created or already-started tweens on the **same object and same property channel**:

- The test is "the same property", not "the same verb". `RenderOffsetTo` and `RenderTranslationTo` both write render translation in the canvas plane and replace each other; `RenderOffsetTo` and `RenderScaleTo` do not conflict; `ColorTo` covers alpha and replaces `AlphaTo`; `BorderAlphaTo` and `BorderColorTo` are in the same class; `RenderAngleTo` and `RenderRotationTo` overlap on angle.
- A tween created later but not yet started is unaffected: if a fade-out delayed by 1.5 seconds is queued after a fade-in, it has not started when the fade-in begins, so it is not stopped; when its turn comes, it stops the earlier one.
- If the replaced older tween has `bAutoKill=true`, it ends with `Kill(false)`, triggering only `OnKill`, not `OnComplete`; if it called `SetAutoKill(false)`, it stays at its current position.
- Child tweens of `UDreamTweenerSequence` do not participate in replacement and are not replaced; the sequence schedules them itself.
- After calling `SetReplacesEarlierTweens(false)`, the tween neither stops others nor is stopped by others, and can run in parallel with tweens on the same property, for example a hover scale and a looping breathing scale running at the same time.

<a id="tween-clock"></a>

### Pause, time dilation and the maximum step

Widget tweens follow project settings: screen-space UI is by default unaffected by pause and time dilation (`bScreenSpaceUIAffectByGamePause=false`, `bScreenSpaceUIAffectByTimeDilation=false`); world-space UI is by default affected by both (the corresponding two settings are `true`). Layout animations and embedded UMG controls follow the same rules. Console variable `DreamTween.MaxStepSeconds` defaults to `0` (off); when set to a positive number, the step by which world-tick tweens advance each frame never exceeds it, so after a hitch an entrance animation continues from its original position instead of jumping to the end. Manual ticking is never subject to this cap. Tweens whose owner is destroyed are discarded without triggering callbacks.

<a id="springs-and-playtween"></a>

### Springs and reusable tweens

`UDreamTweenerSpring` has no duration or easing; it pulls toward the target using spring parameters and completes when at rest. `FDreamSpringParams` defaults to `Mass=1.0`, `Stiffness=100.0`, `Damping=10.0`, `RestDistance=0.01`, `RestVelocity=0.01`, and advances with a closed-form solution that is stable at any step size. `SetTarget` preserves velocity when retargeting mid-flight; `FDreamSpring::Step` and `UDreamSpringLibrary::StepSpring` / `IsSpringAtRest` can compute on their own without a control; springs default to `SetAutoKill(false)` (keeping the handle after rest for retargeting), and call `Kill` when no longer needed. Rest parameters, zero damping and similar edge cases cause long non-convergence or infinite running, so set reasonable stiffness and damping.

For tweens that must be saved in an asset and adjusted from the Details panel, use `UDreamUIPlayTween`: `Duration=0.5`, `LoopCount=1`, `EaseType=Linear`, `StartDelay=0`, and `bAffectByGamePause` and `bAffectByTimeDilation` both default to `false`; they always follow these two fields and do not read the project's screen-space/world-space pause settings at creation like widget property tweens do. It only creates a player; the actual tweener is established by `Start` when it starts. `LoopCount` changed from the old default `-1` to `1` to avoid never-ending loops when a loop is selected. Ten typed subclasses (`Float`, `Double`, `Color`, `Int`, `LinearColor`, `Quaternion`, `Rotator`, `Vector2`, `Vector3`, `Vector4`) each carry `From` / `To` and `OnUpdateValue`. `UDreamUIPlayTweenComponent` (`bPlayOnStart` defaults to `true`) and `UDreamUIPlayTweenSequenceComponent` handle attaching it to the widget tree.

`DreamTween` **is not ticked automatically by the engine**. Auto-play depends on `UDreamTweenManager`, driven by `UDreamTweenTickHelperComponent` (when there is a control to attach to) or `UDreamTweenTickHelperWorldSubsystem`; without an attached manager, tweens do not advance.

<a id="widget-animation"></a>

## Widget animations and PlayAnimation

`UDreamWidgetAnimation` inherits `UMovieSceneSequence`, is embedded in the widget class, and is attached to `UDreamWidgetAnimationComponent` in the hierarchy. Like other UMG animations it has a class member variable and is edited in the Sequencer animation editor. Tracks can drive properties marked with `Interp`: on controls, `RenderTranslation`, `RenderRotation`, `RenderScale`, `RelativeLocation`, `RelativeRotationEuler`, `RelativeScale`, `PerspectiveFieldOfView`, `PerspectiveOrigin`; on visuals, `Color`; on text, `FacePaintPhase` / `OutlinePaintPhase` / `OverlayPaintPhase` and `PaintAngleOffset`. Anchor structs have no property tracks; controls participate through mirrors such as `AnimatableWidth`, `AnimatableHeight`, `AnimatableAnchorLeft`. Keyframes on a `DreamUI Event` track broadcast through `OnAnimationEvent` as playback passes them.

To declare in code only that "the class should have an animation of this name", use `meta=(BindDreamWidgetAnim)`, which requires the animation to exist in the hierarchy at compile time; `BindDreamWidgetAnimOptional` allows it to be missing without a compile error. Animations containing only ordinary property tracks are evaluated directly from channels by DreamGUI's own player, not through the Sequencer entity system; the console variables `DreamUI.Animation.DirectEvaluation` and `DreamUI.Animation.LitePlayer` both default to `1`, and can be turned off to troubleshoot direct evaluation and the lightweight timer respectively.

<a id="play-animation"></a>

### Playback entry points

`UDreamUserWidget` carries the entries named after UMG:

| Entry | Default or behavior |
| --- | --- |
| `PlayAnimation(Animation, StartAtTime=0, NumLoopsToPlay=1, PlayMode=Forward, PlaybackSpeed=1, bRestoreState=false)` | Returns `FDreamUIAnimationHandle`. `NumLoopsToPlay=0` means infinite loop; `PlayMode` is `Forward` / `Reverse` |
| `PlayAnimationByName` | Same as above, looking up by the animation's display name; prefer the variable when an animation variable can be used |
| `PlayAnimationForward` / `PlayAnimationReverse` | If an active instance exists, turns it from its current position; otherwise creates a new instance from the start (from the end for reverse) |
| `PlayAnimationTimeRange(Animation, StartAtTime=0, EndAtTime=0, ...)` | `EndAtTime <= 0` means play to the animation's own end |
| `QueuePlayAnimation` / `QueuePlayAnimationTimeRange` | Delayed until the end of this frame's sequence evaluation, for playing again in the animation's own Started / Finished / event callbacks; also `QueueStopAnimation`, `QueueStopAllAnimations`, `QueuePauseAnimation` |
| `PauseAnimation(Handle)` / `ResumeAnimation` / `StopAnimation` / `ReverseAnimation` | `PauseAnimation` returns the pause time (seconds), which can be fed back to `StartAtTime` of `PlayAnimation`; `StopAnimation` ends the instance and triggers Finished |
| `IsAnimationPlaying`, `IsAnimationPaused`, `IsAnimationPlayingForward`, `GetAnimationCurrentTime`, `SetAnimationCurrentTime`, `SetNumLoopsToPlay`, `SetPlaybackSpeed`, `FindAnimationInstance`, `HasPlayingAnimation` | Query and control active instances |
| `BindToAnimationStarted` / `BindToAnimationFinished`, `OnAnimationEvent`, `FlushAnimations`, `GetAnimationByName`, `StopAnimationsOf`, `PauseAnimationsOf`, `StopAllAnimations` | Events, flushing and batch control |

A handle is valid only while its instance is alive; after the instance ends naturally or is ended by `StopAnimation`, the handle is invalid — do not store it for the next playback. `PlayAnimationByName` and `GetAnimationByName` look up embedded animations by display name and standalone sequence assets by asset name. All entries forward to the animation component that owns the sequence; there is no need to find the component manually.

<a id="dui-timeline"></a>

## .dui timeline

The `timeline` block in a file defines a widget animation owned by `.dui`:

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

Each track occupies one line: `NodePath.Property : time = value [ease easing-name]`; a path is a `/`-separated chain of node ids, and without a path it drives the control the animation is on. Keys are separated by commas, easing names come from `EDreamTweenEase`, and no tangents are written; `@time -> event-name` is a key on an event track. When `duration` is omitted, the last keyframe time is used; `loop` takes `Once`, `Loop`, `PingPong`. Tracks can drive only properties marked with `Interp`. `timeline Name external` does not generate content; it only declares an animation held by an asset and edited in Sequencer.

At compile time the block becomes a `UDreamWidgetAnimation` on the root hierarchy's animation component, with a class member variable, using the same `PlayAnimation` entries, and it also broadcasts `OnAnimationEvent` at event keys. Because the file is its owner, **it is rebuilt from text on every compile**; `external` animations belong to the asset and are not rebuilt from text.

On classes whose hierarchy is provided by `.dui`, the animation editor can open file-owned animations like this and write edits back into the block: keyframe times, values, easings, event keys, `duration`, and adding or removing a track; tracks not touched keep their original text. Keys with custom tangents or stepped interpolation have no `.dui` spelling and are rejected; renaming an animation also requires editing the block directly. Classes without write-back capability open read-only. To hand ownership permanently to Sequencer (for example when custom tangents are needed), write the block as `timeline Name external`. For write-back details see [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/).

<a id="material-tracks"></a>

### Animate material parameters

Assign a material, select the widget in Sequencer and choose **Add Track → Materials**. Choose the slot on the visual or behaviour, then add scalar, vector or colour parameters to the track. For a widget authored in `.dui`, use `timeline Name external` so Sequencer owns the material track.

| Component | Material to assign |
| --- | --- |
| Image | A material in the brush resource |
| Text, Texture, Sprite, PostProcessRenderElementText | `OverrideMaterial` |
| StaticMesh | `ReplaceMaterial` or the [mesh cache material](https://gui.toolchain.64hz.cn/en/docs/features/sprites-and-meshes/#static-mesh-cache) |
| CanvasRenderTargetPreviewer, PostProcessRenderElement | `Material` |
| RetainerBox | `EffectMaterial` |

Playback creates a dynamic material instance or reuses the one the visual draws with. With **Restore State** enabled, stopping restores the previous material and parameter values. A mesh with no explicit override follows its cache again. For post-process visuals, leave the [capture texture and transform parameters](https://gui.toolchain.64hz.cn/en/docs/features/rendering/#post-process-material) to the visual.

<a id="material-slot-registry"></a>

### Register material slots for your own components

`FDreamUIMaterialSlots` exposes material slots to Sequencer material tracks. It is C++-only, declared in `Animation/DreamUIMaterialSlots.h` in the `DreamGUI` module, and must be used on the game thread. Built-in slots register themselves on first use; an extension module registers a slot for its own class in `StartupModule` and removes it with `FDreamUIMaterialSlots::Unregister` in `ShutdownModule`.

A slot has a stable `FName` id, the display name shown in **Add Track → Materials**, a getter, a setter and an optional inherited-state predicate. `UMyVisual` in the example is a stand-in for your own visual or behaviour class. The getter returns the material currently used by the object, and the setter writes it through the component's own accessor so the component can dirty its geometry and refresh its sections.

```cpp
#include "Animation/DreamUIMaterialSlots.h"
#include "Materials/MaterialInterface.h"

FDreamUIMaterialSlots::Register(
    UMyVisual::StaticClass(), TEXT("MyMaterial"),
    FText::FromString(TEXT("My material")),
    [](UObject* Object) -> UMaterialInterface*
    {
        return CastChecked<UMyVisual>(Object)->GetMyMaterial();
    },
    [](UObject* Object, UMaterialInterface* Material)
    {
        CastChecked<UMyVisual>(Object)->SetMyMaterial(Material);
    },
    [](UObject* Object)
    {
        return CastChecked<UMyVisual>(Object)->UsesDefaultMaterial();
    });
```

- `Register` ignores a null class, an empty slot id, or a missing getter or setter. Registering the same class and slot id again replaces that registration, and a subclass registration with the same slot id wins for instances of the subclass.
- `Unregister(Class)` removes every slot registered on exactly that class; registrations on subclasses remain.
- `GetSlots(Object, OutSlots)` lists each slot available on the object's class once, with the most-derived registration winning.
- The optional inherited predicate tells Sequencer that the slot currently falls back to another material. When it returns `true`, stopping playback clears the slot instead of restoring a cached material; this is what a mesh with an empty `ReplaceMaterial` needs.
- `HasSlot`, `GetMaterial`, `SetMaterial` and `IsInherited` query or drive the registry directly from C++.
- A material track stores the slot id. Renaming a slot or unregistering its class leaves existing tracks bound to a missing slot; they warn when evaluated.

Keep the slot id stable, and register and unregister it symmetrically in the module that owns the component class.

<a id="motion"></a>

## Motion: layout transitions and page orchestration

`UDreamMotion` is a one-shot controller at the page or list level. In Blueprint call **Create Dream Motion** and keep the return value; in C++ store it in a `UPROPERTY(Transient)`. The clock control determines whether screen-space or world-space pause/time dilation settings are used. Active tracks share one DreamTween update, and the driver stops after the last one ends; `IsRunning()` queries whether any track is still active.

```cpp
Motion = UDreamMotion::Create(Menu);
Motion->StaggerIn(Menu, FVector2D(0, -24), 0.30f, 0.04f);
Motion->Reveal(Title, EDreamClipMaskPattern::Linear, 0.36f);
```

Main entry points and defaults:

| Entry | Defaults | Purpose |
| --- | --- | --- |
| `Create(ClockWidget, bAutoTick=true)` | Automatic tick | Pass `false` for manual preview, then call `Advance` every frame |
| `PlayChildren(Panel, Duration=0.28, Stagger=0)` | 0.28 seconds per child, no stagger | FLIP reordering; first `CaptureChildren`, change layout and `ForceLayoutPrepass`, then call it |
| `PlayItem(Key, Widget, Duration=0.28, Delay=0)` / `PlayModel(Item, Row, ...)` | 0.28 seconds, no delay | Virtual list position changes played by stable item key or object identity |
| `StaggerIn(Panel, Offset, Duration=0.3, Stagger=0.04)` | 0.3 seconds, 40 ms stagger | Fades direct children in from the offset and moves them back to their original positions |
| `SharedElement(From, To, Proxy, Duration=0.35, Player=nullptr)` | 0.35 seconds | Flies between the projected rectangles of two endpoints on a screen overlay proxy |
| `Reveal(Widget, Pattern, Duration=0.35, Softness=0.03, Delay=0)` | 0.35 seconds, softness 0.03 | Reveals the subtree with a temporary procedural mask, then restores the original clipping |
| `MaterialScalar` / `MaterialVector(..., Duration=0.3, Delay=0)` | 0.3 seconds | Tweens existing named parameters on a dynamic material instance; completion keeps the target value, cancellation restores the start value |
| `SpringOffset(Widget, Target, Spring)` | No duration | Absolute render offset spring; retargeting preserves velocity; `GetSpringVelocity` reads velocity |

`PlayChildren` is FLIP: the first-drawn rectangle is paired with the new rectangle through `WidgetGuid`; only render offset and scale change, while anchors, slots, render pivot and depth stay the same. Rebuilt children can keep their GUID to be taken over; runtime controls without a GUID are paired by object identity, and duplicate GUIDs are skipped. In `StaggerIn`, the offset uses the control's local plane with positive Y up; all durations are positive, while delay and stagger step may be `0`. For virtual lists or recycled cells, call `UDreamMotion::Recycle(Row)` before rebinding to clear the old row's overrides; explicit item captures are kept and can follow to the new row.

The `SharedElement` proxy must be placed on a flat screen-space overlay above both pages, avoiding scroll clipping, kept active, with a nonzero layout size and no rotation, initially hidden or with render opacity `0`; during the flight both endpoint controls must stay alive and finish layout. It returns `false` when endpoint projection fails, any corner is behind the camera, there is no screen overlay, or render-target endpoints are used; screen canvases use their scale and split-screen origin, and world canvases use the passed player controller or the control's owning player. During the flight endpoints are transparent and do not receive pointers; on completion, cancellation, projection loss or endpoint recycling, visibility, opacity and the proxy transform are restored.

Motion's failure conditions are explicit: durations must be finite and greater than `0`, delays must be finite and not less than `0`, otherwise it returns `0` or `false`; `Reveal` softness is clamped at runtime to `0..0.5`; `MaterialScalar` / `MaterialVector` return `false` when the assigned material instance or parameter cannot be found. On one controller, each property has only one writer: a new layout move, spring, entrance or shared-element flight replaces older movement on the same control; if a FLIP row also needs hover scaling, put the scale on an inner visual. `Cancel` cancels tracks involving that control, `CancelAll` releases temporary overrides and clears snapshots; destroying the clock control cancels the whole group. Manual preview must also call `CancelAll` when done; automatic control needs a game instance with a `DreamTween` manager, and startup failure returns `false` or `0`.

<a id="visual-states"></a>

## Visual states

Visual states split the appearance of the same group of controls into independent groups, each with several states, transitions and triggers; each instance holds its own state cursor at startup. An equipment card can be in `Hover` in the `Interaction` group, in `On` in the `Selection` group, and in `Locked` in the `Availability` group at the same time. Only six properties can be overridden: `RenderOpacity` (0–1), `RenderScale`, `RenderTranslation`, `RenderRotation`, `Color` (sRGB, interpolated in linear space) and `Shown` (discretely switches Visible/Collapsed at the endpoint; the base state keeps the original visibility mode).

```dui
states Interaction {
    state Normal {}
    state Hover {
        Card.RenderScale = (1, 1.05, 1.05)
        Title.Color = #FFD67A
    }
    state Pressed {
        Card.RenderScale = (1, 0.97, 0.97)
        Title.Color = #FFAA40
    }
    transition Normal -> Hover = 0.18 ease OutCubic
    transition Any -> Pressed = 0.07 ease OutQuad
    transition Any -> Any = 0.12 ease InOutQuad
    on Equip.OnHovered -> Hover
    on Equip.OnPressed -> Pressed
}
```

<a id="states-and-transitions"></a>

### Groups, states and transitions

The first state of each group is the default state; an empty state restores original values, and omitting a property in a state restores only that property. Two states in the same group may write the same property; **two groups writing the same property on the same target**, or the property also written by a `<-` property binding, is a compile error (`DUI5026`). `Any`, `Next`, `None` are reserved state names; `Next` cycles in declaration order. A timeline and visual states can run in parallel when they write different properties or different nodes; when they write the same property you get a `DUI5027` warning, and you should split it to different properties or different parent nodes.

The struct defaults of `FDreamVisualTransition` are `From=Any`, `To=Any`, `Duration=0.2` seconds, `Ease=OutCubic`; a `.dui` `transition` line that omits `ease` uses `Linear`. A duration of `0` or no matching rule switches immediately. Matching priority, highest to lowest:

1. An explicit direction pair, such as `Normal -> Hover`;
2. The opposite direction pair, played in reverse;
3. `Any -> Hover`;
4. `Normal -> Any`;
5. `Any -> Any`.

An uninterrupted transition that reverses before finishing retraces in the already-elapsed time along the sampled easing curve; switching to a third state samples from the current rendered value and starts a new transition. As soon as a transition starts, the target state becomes the current state. A zero duration or no matching rule switches immediately, leaving no running transition.

Triggers are written `on Widget.Event -> State` and listen to a Blueprint-assignable parameterless multicast event on the specified control; the default fields of `FDreamVisualTrigger` are `Event=OnClicked`, `To=Next`. When both event-driven and model-driven states must be in effect for the long term, put them in two separate groups; do not expect one group to carry both.

<a id="state-viewmodels"></a>

### Binding FieldNotify and viewmodels

A group can add `<-` after the group name to bind to a control property or a dotted viewmodel path:

```dui
viewmodels { EquipmentVM Equipment }

states Availability <- Equipment.bLocked {
    state Ready  { LockLabel.Shown = false }
    state Locked { Card.RenderOpacity = 0.5 }
    transition Any -> Any = 0.12 ease OutQuad
}
```

A `bool` value requires the group to have exactly two states: `false` selects the first, `true` the second. Names, strings or enums select by state name; when the object is missing or the value does not match, the first state is used. When every hop along the path can FieldNotify, changes update immediately and follow replaced objects; when it contains a member that does not broadcast changes, the control polls every frame while active. The host provides the declared viewmodel with `SetViewModel`; for declaration and binding rules see [Event routes, bindings and viewmodels](#bindings).

<a id="states-runtime-and-editor"></a>

### Runtime and editor

`UDreamUserWidget` exposes `SetVisualState(Group, State, bAnimate=true)`, `GetVisualState`, `IsVisualStateTransitioning`, `GetVisualStateGroups`, `GetVisualStates`; Blueprint has the corresponding nodes **Set Visual State**, **Get Visual State**, **Is Visual State Transitioning**, etc. When the group or state name cannot be resolved, `SetVisualState` returns `false`. Transitions are advanced by the existing event bridge, with no need to enable the control's own Tick; a custom preview outside the game world can call `AdvanceVisualStates(DeltaTime)` every frame.

In the editor, open the panel from **Window ▸ Visual States**; it docks together with Animations:

1. **+ Group** creates a pair of Normal/Active states and transitions for every pair. Group names are unique within the whole control, state names unique within the group; in the details area you can rename groups and add or remove states and rules.
2. With a state selected, select one or more controls in the hierarchy, capture the properties' current values as overrides with **Capture selection**, and edit values directly in the panel. Targets are node ids and are valid only within this component.
3. Clicking states in different groups previews them combined; clicking again can reverse or redirect, clearing **Animate** jumps straight to the endpoint, and **Stop preview** restores the viewport.
4. **Apply** validates first, then compiles the Blueprint; for text-authored controls, the same transaction writes the `states` declaration back into the `.dui` source file. **Reload** discards edits in the panel that have not been applied. If the source is modified again while the panel is open, compile the current source and Reload first, then Apply, or the panel's working copy may be stale; save the Blueprint as usual afterward.

Format errors report `DUI2025`; invalid declarations, targets, ownership conflicts or incompatible model paths report `DUI5026`; sharing a property with a timeline only warns `DUI5027`. Invalid values and unknown easings use the language's existing diagnostics.

<a id="combining-and-troubleshooting"></a>

## Combining them and troubleshooting

- **Multiple writers for the same property**: tweens use property channels, visual states use in-group properties, timelines use tracks — whoever writes last owns it. Give a property to only one mechanism; to stack translation and scale, split them between parent and child nodes or different render channels.
- **`SetVisualState` returns `false`**: the group name or state name does not exist, or the call happens on a reentrant path during state application; first verify declarations with `GetVisualStateGroups` / `GetVisualStates`, then check `DUI5026`.
- **Playing an animation again after it finishes does nothing**: `FDreamUIAnimationHandle` becomes invalid after the instance ends; call `PlayAnimation` again, do not reuse the old handle.
- **A tween is swallowed or only the fade-out remains**: 1.1.0 replaces older tweens on the same property by default; for parallel hover/breathing tweens call `SetReplacesEarlierTweens(false)` explicitly, and do not keep a retired handle after a tween ends.
- **Layout jitters during reordering or cards disappear after replacement**: Motion and visual states should write different property layers; FLIP changes only render offset/scale, put hover scale on an inner visual, and clear old rows before `Recycle`.
- **`.dui timeline` edits disappear after compiling**: the file owns it, and Sequencer edits are kept only if written back to `.dui`; to edit tangents freely or detach from the file, write `timeline Name external`.
- **An automatic controller does not move at all**: `DreamTween` needs `UDreamTweenManager` and does not advance without a tick helper or world subsystem; manual preview must keep `UDreamMotion` and call `Advance` every frame.

Next, see: for `.dui` timelines and other language structures see [Writing interfaces in .dui text](#dui); for State-related bindings and FieldNotify see [Event routes, bindings and viewmodels](#bindings); for project pause and time dilation settings see [Configuring Project Settings and default assets](https://gui.toolchain.64hz.cn/en/docs/start/settings/); for runtime diagnostic and log entry points see [Diagnostics, logs and troubleshooting entry points](https://gui.toolchain.64hz.cn/en/docs/troubleshooting/diagnostics/).
