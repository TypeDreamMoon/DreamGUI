# The .dui cheat sheet

> This page stands on its own: what an author needs is here, and an agent that cannot open its links loses nothing it
> needs. The links lead to the online manual for depth. Look names up (DreamMCP's `lookup`, or the symbols in
> `Intermediate/DreamSource/ui.db`) instead of guessing them. Built from `Docs/authoring/cheatsheet.md` by `.skill/build-reference.ps1`.
This page is the reference appendix for `.dui` in version 1.1.0, for quick lookup while writing interfaces. It does not replace the rules: full semantics are in [Writing interfaces in `.dui` text](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/), layout in [Layout containers, anchors and pivots](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/), bindings in [Event routes, bindings and viewmodels](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/), animation in [Animation: tweens, timelines, motion and visual states](https://gui.toolchain.64hz.cn/en/docs/features/animation/), and diagnostics in [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/).

`.dui` is not QML, XAML, UMG or CSS. Type names, property names and style names must all resolve in the symbols; an unknown name is an error, not a no-op.

<a id="file-and-statements"></a>

## Files and statements

A `.dui` lives under the project's `DreamSource/UI/` or a plugin's `DreamSource/UI/` (the legacy `DUI/` is still read; when both folders exist, only the new one is read — see [Source directories and legacy DUI folders](https://gui.toolchain.64hz.cn/en/docs/start/source-directory/)). Statements end at the end of a line or at `;`, comments use `// …` and `/* … */`, and top-level order is free.

| Top-level statement | Purpose |
|---|---|
| `class /Game/UI/WBP_Settings` | The widget Blueprint this file belongs to; at most one line, and it also gives the localisation namespace. |
| `use …` | Imports another file or class; see [Styles, resources and use](#styles-resources-and-use). |
| `resources { … }` | Named constants, written `@Accent`. |
| `props { … }` | Values the class exposes to its host. |
| `events { … }` | Events the class emits. |
| `viewmodels { … }` | Viewmodels the class holds. |
| `style Name { … }` | A named set of property lines; several are allowed. |
| `states Group { … }` | A visual state group; several are allowed; see [Visual states](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/#visual-states). |
| `timeline Name { … }` | An animation owned by the file; several are allowed. |
| A node | The root of the tree. |

A file compiled into a Blueprint must have exactly one root node; a missing or invalid root is `DUI2006`. A file with no root node is a **library** and can only be `use`d.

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

<a id="nodes-ids-and-values"></a>

## Nodes, ids and values

A node is written `Type Id { … }`; a block can hold properties, `@slot`, `@tag`, `+ Component`, child nodes, `if` and `for`/`each`. A node with no content can be written as just `Type Id`.

```dui
Text Heading : ui.Title {
    Text  = "Settings"
    @fill
}
```

- **id** is the control's display name, the compiled variable name, and the key in bindings and animation paths. It must be a C++ identifier (non-ASCII letters are allowed, so Chinese is fine), unique within the file ignoring case, and not a keyword.
- Styles can be chained as `: A : B`; you can also declare a rename after the id with `(was: OldId)`, migrating old references and animation tracks to the new id.
- A node nothing references can omit its id as long as a block or style clause follows; the parser generates a stable but invisible `<outer>__<type><index>`, and such nodes cannot carry `(was: …)`.
- `@tag` writes purpose tags into `Tags` (such as `@tag Trim`, `@tag Glow, UI.Accent`); the `Bleed` tag exempts the node and its content from `DUI8008` and `DUI8009`. At runtime use `Tags`, `HasTag` and `GetWidgetsByTag` to look them up.

| Value | Example |
|---|---|
| Number | `24`, `0.95`, `-3` |
| String | `"Settings"`; written on `FText` it is localised, and can be followed by `@key("…")`, `@note("…")`, `@max(16)`, `@noloc` |
| Colour | `#FFF`, `#1E1E1E`, `#1E1E1ECC`; encoded as **sRGB** |
| Tuple | `(400, 240)`, `(0, 8, 0, 0)` |
| Word | `Left`, `Collapsed`, `true`, `None` |
| Asset path | `/Game/UI/T_Icon`, `/Script/MyGame.MyWidget` |
| Resource | `@Accent`, `@ui.Ink` |
| Node id | `CheckMark` (on a widget property it refers to a node in this file) |
| List / Map | `[1, 2]`, `{ Hover: #FFCC00 }` |
| Struct | `{ Distance: 12, Angle: 45 }` |

Colours are stored as sRGB; writing one to an `FLinearColor` property decodes it first, so `#808080` is about 0.22. A list written to a property that is not an array or Set is `DUI4009`; flag enums have no `|`, so combinations are written as added numbers.

<a id="anchors-and-transforms"></a>

## Anchors, size and render transforms

A node that is not in a panel is positioned by `AnchorData`; `(0, 0)` is the parent's bottom-left corner, and **Y points up**.

| Field | Default | Meaning |
|---|---|---|
| `AnchorMin` / `AnchorMax` | `(0.5, 0.5)` | Two points on the parent, 0 to 1 on each axis. |
| `Pivot` | `(0.5, 0.5)` | A point on the node itself; the anchors are matched to the pivot. |
| `AnchoredPosition` | `(0, 0)` | Offset from the anchor to the pivot, in pixels. |
| `SizeDelta` | `(100, 100)` | On an axis where the anchors coincide, the width or height; on a stretched axis, the delta. |

```dui
// 铺满父节点
AnchorData.AnchorMin = (0, 0)
AnchorData.AnchorMax = (1, 1)
AnchorData.SizeDelta = (0, 0)
```

When a node is in a panel such as a box, a grid or `Overlay`, its position and size come from the parent panel's slot instead; children of a `CanvasPanel` are still positioned by their own `AnchorData`. Formulas and the rules for each panel are in [Layout containers, anchors and pivots](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#anchors-pivots-and-size).

`RenderTranslation`, `RenderRotation` and `RenderScale` change only drawing, not layout:

- `RenderTranslation = (X, Y, Z)`: X is depth (negative nearer, positive farther), Y points right, Z points up.
- `RenderRotation = (Pitch, Yaw, Roll)`: in degrees; Yaw is positive when the right edge comes towards the viewer and negative when the left edge does.
- `RenderScale = (X, Y, Z)`: scales the drawn result.

<a id="slots-and-components"></a>

## Slots and components

```dui
Text Label {
    @slot HorizontalAlignment = Fill
    @slot Padding = (0, 4, 0, 4)
}
```

Several slot lines can be combined into one block: `@slot { SizeRule = Fill  Padding = (0, 8, 0, 0) }`.

| Shorthand | Equivalent |
|---|---|
| `@fill` | `@slot SizeRule = Fill` |
| `@fill 2` | `@slot SizeRule = Fill` plus `@slot FillWeight = 2` |
| `@slot Size = (120, 48)` | Sets both `MinDesiredSize` and `MaxDesiredSize` |

A slot defaults to `Fill`, `SizeRule = Auto` and `FillWeight = 1`. Writing slot lines when the parent does not lay out children is `DUI5003`; `@slot Size` can only be assigned with `=`, not bound.

`+ Class` attaches a behaviour, layout container or self-layout object to a node and sets its properties:

```dui
Widget Confirm {
    + UIButton { TransitionType = None }
    + VerticalBox { Spacing = 10  Padding = (24, 28, 24, 28) }
}
```

A node has only one layout container; writing `+ VerticalBox` on a plain `Widget` is the same as making the node type `VerticalBox`.

A component uses `slot` to leave places for the host's content; `default` is the entry used when the host does not name one, and a file can have only one:

```dui
slot Footer
slot Rows default
slot Detail : DetailPanel {
    + VerticalBox { Spacing = 15 }
    @slot SizeRule = Fill
}
```

When the host nests content, writing child nodes directly fills the default slot, and writing `slot Name { … }` fills a named slot:

```dui
ListPage Page_2 {
    Row Item_0 { Label = "Warped Wire" }
    slot Detail {
        Text Note { Text = "A length of wire bent out of shape." }
    }
}
```

A slot block holds only components, properties, slot lines and `@tag`, never child nodes; a fill can hold only controls. Filling a slot name the component does not declare is `DUI5020`.

<a id="styles-resources-and-use"></a>

## Styles, resources and use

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

Styles can inherit, and a node can chain several styles; the order of application is base styles, then derived styles, later ones overriding earlier ones, and finally the node's own lines. A style can also carry `+ Component` blocks and `@slot` lines. A local style shadows an imported style of the same name; an unknown style is `DUI3004` and cyclic inheritance is `DUI3015`.

```dui
resources {
    Color   Accent = #FF6600
    Number  Gap    = 8
    Vector2 Icon   = (24, 24)
    String  Brand  = "Dream"
    Asset   Row    = /Game/UI/WBP_Row
}
```

A resource is a complete value and cannot be split into tuple elements: `Padding = (@ui.Gap4, 0, @ui.Gap4, 0)` gives `DUI4003`.

| Form | Meaning |
|---|---|
| `use "UI/Library.dui"` | Merges a library's styles, resources and component aliases. |
| `use "UI/Components/Row.dui" as Row` | Takes a file with a root node as a component type, using only its class. |
| `use /Game/UI/WBP_Slider as Slider` | Gives a class with no `.dui` a short name; `as` is required. |
| `use "UI/Common.dui" as nier` | Puts the library in a namespace: `nier.Label`, `@nier.Ink`, `nier.Row`. |

A project usually picks its preset with a `Theme.dui` containing only `use` lines, and other files rely on that namespace alone:

```dui
// DreamSource/UI/Theme.dui
use "Plugin.DreamGUI:Presets/Default.dui"
```

```dui
use "Theme.dui" as ui

Widget Root : ui.FillParent {
    + Overlay {}
    Text Heading : ui.Title { Text = "Settings" }
    Native.Button Apply : ui.ButtonPrimary {
        Text Label { Text = "Apply" }
    }
}
```

For the full list of preset names and how to switch, see [Interface presets](https://gui.toolchain.64hz.cn/en/docs/authoring/presets/); `.dui` styles and control style sheets (`StyleSource`, `StyleVariant`) are two different things, covered in [Control styles and style sheets](https://gui.toolchain.64hz.cn/en/docs/authoring/styles/#style-source-and-variants).

<a id="props-and-events"></a>

## props and events

```dui
props {
    Text   Label
    Number ValueIndex = 0
    Enum   /Script/MyGame.ERowKind Kind = Cycle
}

events {
    Picked(Number Index)
    Closed
}
```

- Each `props` line is a type, a name and an optional default; types are `Text`, `String`, `Number`, `Integer`, `Bool`, `Color`, `Vector2`, `Asset`, `Class`, and `Enum` with an enum path. The host can assign a value or bind one one-way with `<-`; props have no setter and do not support `<->`.
- Each `events` entry becomes an event dispatcher on the class. A component writes `emit` on its own route, and the host handles it like any other routed event.

```dui
// 组件内部：把按钮点击变成自己的事件
+ UIButton { OnClick -> emit Picked(ValueIndex) }

// 宿主：接住并处理
Row Audio { Picked -> HandleAudioPicked }
```

An event handler must exist on the class with a matching signature (`DUI6004`, `DUI6005`); an `emit` for an event this file does not declare is `DUI6010`.

<a id="bindings-and-viewmodels"></a>

## Bindings and viewmodels

| Form | Effect |
|---|---|
| `Text <- GetTitle()` | The property re-evaluates with the expression or member. |
| `Value <-> Volume` | Mirrors both ways with a FieldNotify variable or object member. |
| `OnClicked -> HandleConfirm` | Routes an event to a handler; `+=` adds alongside other listeners, and `=` is the sole listener of a unicast event. |
| `Shown <- Count() > 0` | Visibility binding: `true` is `Visible`, `false` is `Collapsed`. |
| `RenderOpacity <- Fade() * 0.8` | Expressions allow `\|\|`, `&&`, `==`, `!=`, `<`, `<=`, `>`, `>=`, `+`, `-`, `*`, `%`, `!` and parentheses; there is no `/` and no `? :`. |

A binding can only target a widget, visual or behaviour's **entire** property, never a slot property or a field inside a struct; the property needs a setter (`DUI5005`), except for component `props`, which only accept `<-`. When every dependency is FieldNotify it updates on change; otherwise it polls every frame; a call with arguments (such as `Format(Gold)`) always polls.

```dui
viewmodels {
    PlayerVM    Player                   // 宿主传入
    SettingsVM  Settings = new           // 控件自己创建
    InventoryVM Inventory = global       // 按类从 UDreamViewModelSubsystem 共享
    InventoryVM Stash = global "Stash"   // 按类和名字共享
    PartyVM     Party = parent           // 外层用户控件的条目
}
```

A viewmodel entry is a FieldNotify, Expose on Spawn variable on the class, and bindings are written `Player.Name`, `Settings.MasterVolume`. When the viewmodel implements `INotifyFieldValueChanged` (`UDreamViewModel` or `UMVVMViewModelBase`), the binding updates only when the field broadcasts a change; otherwise it reads every frame. Writing a viewmodel broadcasts changes with `DREAM_VM_SET(Member, Value)`. Sources, failure codes and examples are in [Viewmodels](https://gui.toolchain.64hz.cn/en/docs/authoring/bindings/#view-models).

<a id="control-flow"></a>

## Control flow: if, for, each

```dui
if HasSave() {
    Row Continue { Label = "Continue" }
} else if IsLoading() {
    Native.Throbber Spinner { }
} else {
    Text NoSave { Text = "No save data" }
}
```

The widgets in each branch become children of the outer node in order, each with a `Shown` binding; switching changes only visibility, and the hidden branch is `Collapsed`, not destroyed, so its state is kept. A branch can contain only widgets, otherwise `DUI2018`.

```dui
for Item in Inventory.Items {
    HorizontalBox {
        Text { Text <- Item.Name }
        Native.Button { OnClicked += Item.Use() }
    }
}
```

| Form | Use for | Behaviour |
|---|---|---|
| `for Item in Items` | Short lists | Copies the template into the host once per item, with no virtualisation; the template stays in the tree collapsed. |
| `each Items` | Long lists | Fills the list view on the host widget (`+ UIListView`); cells are created and recycled as you scroll. |

Both require the loop body to be exactly one widget, and a loop cannot be the root or nested inside another loop; inside the loop body only single-hop `Item.Member` bindings and `Item.Func()` routes are allowed. Full restrictions are in [Control flow](https://gui.toolchain.64hz.cn/en/docs/authoring/dui/#control-flow).

<a id="rows"></a>

## rows: writing instances as a table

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

- The header is `rows`, the node type, an optional `: Style` and the column names in parentheses; each column is written once.
- Each row gives values in column order; the number of values must match the number of columns (`DUI2020`), and one line can hold several rows separated by `;`.
- Values are written in, not bound: a column is an `=`, never a `<-`. A `{ … }` at the end of a row can add properties, `@slot`, `@tag`, `+` components and child nodes, and a property of the same name overrides the cell.
- A row's id is generated from its first value (`<parent id>__<type>_<key>`); `rows` is a keyword only when followed by a type and a column list.

<a id="timeline"></a>

## timeline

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

- Each track is one line: `node path.property : time = value [ease name]`; paths are separated by `/`, and with no path the track drives the widget that owns the animation.
- `@time -> EventName` is a key on an event track; `loop` takes `Once`, `Loop` or `PingPong`; when `duration` is omitted, the last keyframe is used.
- Tracks can drive only properties marked `Interp`, such as `RenderOpacity`, `RenderScale`, `RenderTranslation`.
- File-owned animations are rebuilt on every compile; to edit one in the asset's Sequencer, write `timeline Name external`.

<a id="write-back-and-compile"></a>

## Write-back and compilation

- A class whose `SourceFile` points at a `.dui` treats the file as the single source of truth for its hierarchy: when the designer changes a value, moves, adds or removes nodes, or edits a binding, it writes the change back to the corresponding line; one gesture is one undo step, and the rest of the content is untouched. An edit that cannot be written back reports `DUI7004` first instead of quietly changing the file.
- After saving in an external editor, loaded classes recompile automatically after a 0.75 second collection delay; on failure the previous tree is kept. When one change touches more than 8 files, they do not recompile automatically and you are offered **Rebuild them now**.
- Rebuild manually with **Tools ▸ Rebuild DUI** or the `DreamUICompileWidgets` commandlet; other entry points are in [The designer and text editing](https://gui.toolchain.64hz.cn/en/docs/authoring/designer/).
- An unreadable source file is `DUI6001`, a successful parse with no tree is `DUI6002`, and a write-back that still fails after retrying is `DUI6023`.

<a id="common-diagnostics"></a>

## Common diagnostics

Diagnostics print as `File.dui(line,col): error DUIxxxx: …`; the first digit is the stage: 1 lexical, 2 syntax, 3 semantic, 4 values, 5 tree building, 6 compilation, 7 write-back, 8 layout. The complete index and fixes are in [Diagnostics](https://gui.toolchain.64hz.cn/en/docs/diagnostics/).

| What you see | Code | Check first |
|---|---|---|
| File has no root or an invalid root | `DUI2006` | A file compiled into a class has exactly one root; library files cannot be compiled. |
| Unknown type name | `DUI3003` | Use a built-in tag, a layout container, a `use … as` alias, `Native.*` or an asset path. |
| Unknown, duplicate or cyclically inherited style | `DUI3004`, `DUI3005`, `DUI3015` | The `style` names and the `: A : B` inheritance chain. |
| Unknown, duplicate or wrongly typed resource | `DUI4007`, `DUI3014`, `DUI4008` | Spelling of `resources` entries and `@name` references. |
| Property does not exist | `DUI4001` | The dotted path and property name; the message gives the closest match. |
| Property does not belong to this node type | `DUI5002` | Which object owns the property: control, visual, container or behaviour. |
| Slot lines written under a parent that does not lay out | `DUI5003` | Remove `@slot`, or use a panel container. |
| Property cannot be bound or has no setter | `DUI5005`, `DUI5008` | Bind the whole property with a setter, not a slot or a struct field. |
| Handler missing or signature mismatch | `DUI6004`, `DUI6005` | The handler on the class and the event signature. |
| Resource placed inside a tuple | `DUI4003` | Write concrete numbers, or set `Spacing` / `Padding` in a style. |
| The designer cannot write this edit back | `DUI7004` | The edit has no corresponding text line; edit the `.dui` directly. |
| Layout warnings: out of bounds, clipped, occluded, too small | `DUI8001`–`DUI8010` | Use `layout` to see the messages and fix them at three resolutions; see [Layout failures](https://gui.toolchain.64hz.cn/en/docs/authoring/layout/#layout-failures). |

<a id="common-pitfalls"></a>

## Common pitfalls

- When a project has a style sheet, `Style.X = v` has no effect; write `StyleSource = Inline` first. The control styles the presets set on `Native.Button`, `Native.ProgressBar` and the like already carry `StyleSource = Inline`, so apply them as they are.
- Colour literals are sRGB; `FLinearColor` properties decode them, so `#808080` is about 0.22.
- A screen root's 1920 × 1080 design canvas needs both `AnchorData.SizeDelta = (1920, 1080)` and `@slot Size = (1920, 1080)`, with the background outside the `ScaleBox`; without the slot size the whole screen scales out past the edges. You can copy the screen root from [Building blocks](https://gui.toolchain.64hz.cn/en/docs/authoring/building-blocks/) directly.
- Decorations that intentionally spill past a panel or overlay text must declare `@tag Bleed`, or they report `DUI8008` or `DUI8009`.
- Compiling is not the same as being done: run `layout` at `1280x720`, `1920x1080` and `2560x1440` and fix every `DUI8xxx`.
