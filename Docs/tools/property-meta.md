---
title: "Property meta tags"
description: "How DreamGUI_-prefixed meta tags decide a property's section, group, order, visibility, editor control and viewport handle in the Details panel: the tag table, sections and ordering, use with extension classes and custom Details layouts, and the actual boundaries in 1.1.0."
---

DreamGUI's Details panels lay out the properties they show according to meta tags on those properties. The tags all start with `DreamGUI_` (meta keys cannot contain dots, and other Dream plugins use their own prefixes), and **none of them is required**:

- A property without tags is shown under its own `Category`, the way the engine does it;
- Only properties tagged `DreamGUI_Hidden` are not shown; the panel never hides a whole `Category`, so adding a property to a class does not make it vanish from the editor because its category was named wrongly;
- It applies to extension module classes as well: a class with tags but no details customization automatically gets a customization that places them by tag; a customization of your own also places them if it calls `FDreamDetailsLayout::PlaceTagged()` at the end.

In 1.1.0 the Details panel uses these tags to merge the widget and visual layer-section controls and placement properties, and lets properties request viewport handles through `DreamGUI_Handle` or custom providers; for these capabilities see [What changed in 1.1.0](../changelog/release-1-1-0.md). For the relationship between the panel itself and the designer viewport see [The designer and text editing](../authoring/designer.md).

<a id="the-tags"></a>

## The tags

| Tag | Value | Purpose |
| --- | --- | --- |
| `DreamGUI_Section` | `Layer`, `Layout`, `Visual`, `Appearance`, `Effect`, `Behavior`, `Advanced` | Places the property in this top-level section of the widget Details panel. Case-insensitive; unrecognised values are treated as absent. |
| `DreamGUI_Group` | A path, for example `Glass/Refraction` | Places the property in this group of its section; with no section, in a group of the property's own `Category`; each `/` nests one level. |
| `DreamGUI_Order` | A number | Position within the section or group, smaller first; absent counts as 0 and keeps declaration order. Non-numeric values are ignored. |
| `DreamGUI_Advanced` | No value (switch) | Puts the property under the "Advanced" expander at its location. |
| `DreamGUI_Hidden` | No value (switch) | Does not show the property at all: for internal state, or a value edited by another row in the panel (say which row in the property comment). |
| `DreamGUI_Editor` | Control name, options after a colon (`AngleWheel:CW`) | When the property's type alone does not say how to edit it, specifies which of DreamGUI's controls to use. In 1.1.0 only `AngleWheel` is actually wired up; see below. |
| `DreamGUI_Handle` | Handle kind, arguments after a colon (`Kind:Args`) | Which handle the designer viewport shows for this property when the widget is selected; kinds are registered by the viewport handle framework (`FDreamDesignerHandles::RegisterKind`). |
| `DreamGUI_LayerToggle` | No value (switch) | Master switch for a whole effect: the "eye" in the hierarchy panel and the Layer section. A switch on a struct member also counts (for example `Style.bEnabled`). |

Switch tags (`DreamGUI_Advanced`, `DreamGUI_Hidden`, `DreamGUI_LayerToggle`) are on whenever they are present and their value is not `false` or `0`; writing `DreamGUI_Hidden="false"` is the same as not writing it.

"Show only while another property has a given value" still uses the engine's `EditCondition` and `EditConditionHides`: the row is always there and appears as soon as the condition holds.

```cpp
// 放到控件的 Layer 区，排在 RenderOpacity（Order 10）之后
UPROPERTY(EditAnywhere, Category = "DreamGUI", meta = (DreamGUI_Section = "Layer", DreamGUI_Order = 20))
EDreamUIBlendMode BlendMode = EDreamUIBlendMode::Alpha;

// 效果总开关：层级和图层区里的“眼睛”控制它
UPROPERTY(EditAnywhere, Category = "DreamGUI|Holo Foil", meta = (DreamGUI_LayerToggle))
bool bEnabled = true;

// 角度属性配一个圆盘，按顺时针约定
UPROPERTY(EditAnywhere, Category = "DreamGUI", meta = (UIMin = "-360", UIMax = "360", DreamGUI_Editor = "AngleWheel:CW"))
float Angle = 0.0f;

// 只在 DrawType 为 Filled 时出现
UPROPERTY(EditAnywhere, Category = "DreamGUI", meta = (EditCondition = "DrawType == EDreamUISpriteDrawType::Filled", EditConditionHides))
float FillAmount = 1.0f;
```

**`AdvancedDisplay` in a sub-category is a special case.** When the engine draws a sub-category (for example `Category = "DreamGUI|Pointer Light"`), it does not draw its advanced rows, whether or not "show all advanced items" is on; the DreamGUI panel therefore treats such properties as ordinary rows of the sub-category, placed after the other rows, instead of folding them away. To fold a property, use `DreamGUI_Advanced`, or put it in a category with no sub-category.

<a id="sections-groups-order"></a>

## Sections, groups and order

A section is a category in the panel with a fixed name, title and position — the blocks of the widget Details panel from top to bottom:

| Section (`ESection`) | Category name | Order | Notes |
| --- | --- | --- | --- |
| `Layer` | `DreamLayer` | −110 | The widget's layer section: opacity, clipping, masks, blending and so on. |
| `Layout` | `DreamLayout` | −90 | Layout. |
| `Visual` | `Visual` | −80 | The visual itself. |
| `Appearance` | `DreamAppearance` | −60 | Appearance. |
| `Effect` | `DreamEffect` | −55 | The display name is *Effects*. |
| `Behavior` | `DreamBehavior` | −50 | Behaviour. |
| `Advanced` | `DreamAdvanced` | 100 | Collapsed by default. |

**A visual's `Layer` properties are drawn by the widget's Layer section, not in the visual's own rows.** For example `UDreamVisualBatchMesh::BlendMode` is tagged `DreamGUI_Section = "Layer", DreamGUI_Order = 20`, so blend mode sits right next to the widget's `RenderOpacity` instead of being scattered under the visual's own category. A visual is shown inside its owning widget's Details panel, and its `Layer` section is drawn by the host widget; `FDreamDetailsLayout::IsDrawnByHost` and `PlaceSection` merge the same section of the host and the hosted widget.

`DreamGUI_Group` paths are layered by `/`; without `DreamGUI_Section`, the group is built inside the property's `Category`. `DreamGUI_Order` only compares within the same section or group; untagged properties count as 0 and keep declaration order. An unknown section name makes `ParseSection` return `None`, and the property falls back to its own category.

In 1.1.0 the widget `Layer` section is one example built from these tags: `DreamWidgetLayerSection` first calls `PlaceSection` to place widget and visual properties tagged `DreamGUI_Section="Layer"`, then adds its own switch and list rows (for the interface see [The designer and text editing](../authoring/designer.md)).

<a id="editors-and-handles"></a>

## Editor controls and viewport handles

<a id="editor-tag"></a>

### `DreamGUI_Editor`: which control the Details panel uses

`DreamGUI_Editor` options go after a colon. In 1.1.0 only `AngleWheel` actually dispatches a control from this tag:

- `AngleWheel` adds a dial beside the number for a float angle property. `AngleWheel:CW` follows clockwise, `AngleWheel:TopCW` follows the clock convention (0 at twelve o'clock), and omitted or `AngleWheel:CCW` follows the image-editor convention (0 at three o'clock, counter-clockwise). Hold Shift while dragging to snap to 15°.
- Example: `UDreamMaskTransition`'s `Angle` uses `AngleWheel:CW`, the glass highlight angle and the path text start angle use `AngleWheel:TopCW`, and the multiple angles in layer styles use the default convention.

The plugin docs' tag table also lists `Curve`, `Gradient`, `BlendMode`, `Color` and `Slider`, but no consumer in the 1.1.0 source reads `DreamGUI_Editor` for those names (gradients, blend modes, curves and easing are displayed by their own property type layouts or class customizations). Writing those values on a property does not change its editor today; if you really need another control, customize by property type, or add your own tag and read it with `DreamPropertyMeta::UsesEditor` in your own customization.

<a id="handle-tag"></a>

### `DreamGUI_Handle`: designer viewport handles

`DreamGUI_Handle` names a kind of designer viewport handle. The viewport creates a provider for each tagged property of the selected widget: the widget's own properties, its visual's and each behavior's properties, and members one level down in plain struct properties. The provider's name is `Kind.Property` (for example `Gradient.BodyGradient`); what follows the colon is passed untouched to that handle kind's factory as `Args`.

Kinds registered in 1.1.0:

| Kind | Tagged on which property | Handle |
| --- | --- | --- |
| `Gradient` | `UDreamRectBlock`'s `BodyGradient`, `BorderGradient` | The gradient's end points, centre and colour stops (see [Viewport handles for gradients](../features/rendering.md#gradient-handles)). |
| `MaskShape` | The widget's `ClipMask` | The clip rectangle's four sides, the rect mask's corners, the polygon's roundness, the star's or ring's inner radius, feather (see [Clip masks](../features/rendering.md#clip-masks)). |
| `GlassShape` | Glass's `CornerRadius` | Corner radius, edge width, which way the light comes from. |
| `Shadow` | Layer style's `Style`; `UDreamRectBlock`'s `OuterShadowAngle` | The style's shadows; the RectBlock's own two shadows, both drawn where they fall. |
| `Light` | Pointer light's `LightPosition`; layer style's `Style.GlobalLightAngle` | Where the light stands and how far it reaches; global light is drawn as a disc. |

Modules register their own kinds with `FDreamDesignerHandles::RegisterKind`, with a factory creating a provider for one tagged property:

```cpp
FDreamDesignerHandles::RegisterKind(TEXT("MyKind"),
    [](const FDreamDesignerHandleBinding& InBinding) -> TSharedPtr<IDreamDesignerHandleProvider>
    {
        // InBinding.Owner 是对象，InBinding.Property 是带标签的属性，InBinding.Args 是冒号后的内容。
        return Cast<UMyVisual>(InBinding.Owner.Get())
            ? MakeShared<FMyHandles>(InBinding.Property)
            : nullptr;
    });
```

Register in module startup and `UnregisterKind` at shutdown. When the viewport looks up a provider it checks the widget itself, its visual's and behaviors' tagged properties, and one level of members in plain struct properties; tags on deeper levels or in non-plain structs are not found. The provider implements the handle's interaction, drawing and write-back; see [The designer and text editing](../authoring/designer.md) and [Rendering](../features/rendering.md#gradient-handles).

<a id="layer-toggle-tag"></a>

### `DreamGUI_LayerToggle`: master switch for an effect

A boolean property tagged `DreamGUI_LayerToggle` means "the master switch for this effect". In 1.1.0 it does two things: in the designer hierarchy panel, clicking the marker beside each effect (layer style, layer group, shape blend group, mask transition, mesh modifier, holographic foil, pointer light, tilt card, etc.) turns it off; the eye in the widget `Layer` section controls the same switch. Turning it off only changes the boolean, keeps all the effect's settings, and turns it back on when re-enabled.

A switch on a struct member also counts: `FindLayerTogglePath` first looks at the struct's own direct properties, then one level into plain struct members, returning a path such as `Style.bEnabled`; only the first one found is used. When adding a master switch to a new effect, tag its own `bEnabled` (do not tag only some other related property), and make that boolean really control whether the whole effect takes effect. `UDreamMaskTransition`'s `bEnabled` is one example, see [Mask transitions](../features/mask-transitions.md).

<a id="extensions-and-customizations"></a>

## Extension classes and your own Details customizations

<a id="automatic"></a>

### Writing nothing

A class with `DreamGUI_` tags and no details customization automatically gets a placement-only customization: the editor module finally calls `FDreamDetailsLayout::RegisterForTaggedClasses()`, registering `PlaceTagged` for classes in the current and subsequently loaded modules that have tags and no customization of their own or in a parent class. Extension classes therefore get sections, grouping, ordering and hiding without writing C++ customization.

<a id="own-customization"></a>

### Writing your own customization

A customization first builds its own rows, and calls `PlaceTagged()` at the end:

```cpp
void FMyCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
    FDreamDetailsLayout Layout(DetailBuilder);

    // 自己画的行
    Layout.Section(DreamPropertyMeta::ESection::Behavior).AddCustomRow(...);

    // 是否显示不取决于另一个属性（例如“这个画布是不是根”），不能用 EditCondition：
    // 保留这一行，只在条件成立时显示
    Layout.ShowWhen(TEXT("ReferenceResolution"),
        TAttribute<bool>::CreateLambda([...]() { return IsRoot(); }));

    // 最后：所有还没被摆放、也没被藏起来的带标签属性各归其位，Hidden 的隐藏
    Layout.PlaceTagged();
}
```

Rules:

- **Tag placement and manual placement are either/or — do not do both.** `PlaceTagged` does not move a property again by tags if the customization has already added or hidden it.
- When a customization draws a row for a property itself (for example with a unit button beside the number), hide the default row with `HideProperty`; other properties edited alongside on that row (for example the unit) are tagged `DreamGUI_Hidden`, with a comment saying which row edits them.
- For a visibility condition `EditCondition` cannot express, use `ShowWhen(property name, TAttribute<bool>)`: it keeps the property in the panel and shows it only when the condition is true; it returns null when the property has already been placed or hidden.
- To model only one section and leave the rest to `PlaceTagged`, use `PlaceSection(ESection, InHosted)`: it merges and places the tagged properties of the current object and the hosted widget (for example the visual inside a widget) in that section in order, returning a map from property name to row for renaming or fine-tuning.
- When registering a customization, wrap it with `FDreamDetailsLayout::Wrap` (the engine's `RegisterCustomClassLayout`): it adds one `PlaceTagged` pass after the original customization; DreamGUI's own class customizations and the `Layer` section all go through this path.

Available reading and placement interfaces:

| Interface | Header | Purpose |
| --- | --- | --- |
| `DreamPropertyMeta::GetSection` / `GetGroup` / `GetOrder` / `IsAdvanced` / `IsHidden` / `IsLayerToggle` / `GetEditor` / `UsesEditor` / `GetHandle` / `HasPlacement` / `FindLayerTogglePath` | `DetailCustomization/DreamPropertyMeta.h` | Read tag values; `ParseSection` converts a string into `ESection`, and `GetSectionInfo` gives the category name, display name, sort order and whether it is collapsed by default. |
| `FDreamDetailsLayout`'s `Section`, `Group`, `PlaceSection`, `PlaceTagged`, `ShowWhen`, `IsDrawnByHost`, `PropertiesInOrder`, `Wrap`, `RegisterForTaggedClasses` | `DetailCustomization/DreamDetailsLayout.h` | Place properties by tag, build sections/groups, merge host sections, keep rows by visibility condition. |

<a id="guard-test"></a>

## The test that guards it

The automated test `DreamGUI.Editor.Details.EveryEditablePropertyHasARowUnlessTaggedHidden` shows every class of the plugin's modules the way the editor does: a widget in its own Details panel, its visual, layout and navigation in the widget's panel, a component in its own panel, panel slots under each kind of panel, and everything else as class defaults; every struct is also shown separately. The test fails if any editable property has no row and is not tagged `DreamGUI_Hidden`, or if the same property appears on two rows.

This means there are only two ways to add a property to a DreamGUI class or struct: tag it `DreamGUI_Hidden` (and say which row edits it), or give it a visible row (falling back to its own `Category` counts too). When adding a new tag, implement it with the `DreamGUI_` prefix and add the matching placement and tests; for steps see [Contributing](../contributing/index.md), and for how to run tests see [Running automated tests and pre-commit checks](automation-tests.md).

<a id="limits"></a>

## Boundaries and common pitfalls

- **Untagged properties are not dropped, but they are not placed in a custom position either.** A property without tags is shown under its own `Category` as the engine defaults; a `Category` is not a DreamGUI section, so it is not merged into `Layer` or other sections, nor sorted by `DreamGUI_Order`.
- **Only `DreamGUI_Hidden` makes a property disappear.** Naming a category not in the table is not a problem; conversely, `Hidden` is a global hide: once written, there is no default row, and some other row must really be responsible for editing it.
- **`AdvancedDisplay` in a sub-category does not collapse.** Use `DreamGUI_Advanced`, or put the property in a category that is not a sub-category; otherwise both the engine and DreamGUI draw it as an ordinary row.
- **`DreamGUI_Editor` implements only `AngleWheel` in 1.1.0.** Writing `Curve`, `Gradient`, `BlendMode`, `Color` or `Slider` currently has no effect; do not treat it as a list of available editors.
- **`DreamGUI_Handle` only recognises registered handle kinds, and only looks one level down into struct members.** An unregistered kind does not report an error; the viewport simply draws no handle; the provider factory must check the type of `Owner` and return null when the property is not on the expected object.
- **`DreamGUI_LayerToggle` only takes the first one.** When a class or struct has multiple master switches, the hierarchy panel and Layer section only recognise the first one found; the master switch must really control whether the whole effect is active, not just be a boolean in the UI.
- **Tags and manual placement cannot be mixed on the same property.** A property a customization has already `AddProperty`ed or `HideProperty`ed is skipped by `PlaceTagged`; if it also has `DreamGUI_Section`, that tag does not take effect, which easily leads to the confusion of "it looks tagged but is not placed in the section".
- **Meta keys cannot contain dots.** Use the `DreamGUI_` prefix consistently; other Dream plugins use their own prefixes, and new tags require matching reading, placement, documentation and tests.
