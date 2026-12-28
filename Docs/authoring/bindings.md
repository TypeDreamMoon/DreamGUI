---
title: "Event routes, bindings and viewmodels"
description: "This page explains how to connect controls to code: event routes and `EventBindings`, `<-` property bindings and FieldNotify subscriptions, `<->` write-back, `viewmodels` sources, and the visual states entry point."
---

`.dui` connects the widget tree to the class with three arrows: `<-` makes a property follow an expression or member; `<->` mirrors a property and a variable in both directions; `->`, `+=` and `=` route events to handlers. Controls also share viewmodels through `viewmodels` blocks and declare visual states through `states`. This page covers how these mechanisms resolve, update and fail; for where to write them in `.dui` and component declarations see [Writing interfaces in .dui text](dui.md#bindings-viewmodels-and-visual-states).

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
- `emit` an event this class declares, with arguments (`emit Picked(ValueIndex)`); for the `events` block and `emit` rules see [Components](dui.md#components).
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

A bare `Func()` binds that function directly; a more complex expression is compiled into a constructor function. A binding can only land on a **whole** property of the control, its visual or a behaviour (`DUI5008`): not a slot property, and not an individual field of a struct. The property needs a setter (`DUI5005`); the only exception is a component's `props` entry (a Blueprint variable with no setter, accepting only one-way `<-`, see [Components](dui.md#props)). A function not on the class is `DUI5004`; an expression that cannot be lowered to a generated function is `DUI5011`; a path segment that does not exist or is not visible to Blueprints is `DUI5023`; a path through a value that is not an object is `DUI5024`. When an object on the path is not set, the binding does not evaluate and the property keeps its value.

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

Before 1.1.0, a setter that did not broadcast might have "seemed to work" thanks to polling every frame; now it does not update. `DREAM_VM_SET(Member, Value)` assigns and broadcasts when the value changes; the Set node of a FieldNotify variable in a Blueprint viewmodel broadcasts automatically. `DreamUI.Binding.ForcePoll 1` switches all bindings back to polling every frame, to tell "a change nobody announced" from "a wrongly written binding"; `DreamUI.Binding.Dump` lists each live control's bindings: how many update on change, how many poll, and why. Both commands are diagnostic entry points, see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md).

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

In the **Window → Visual States** panel, use **+ Group** to create a group with transitions for all pairs; after clicking a state button, select controls in the hierarchy and click the **Capture selection** property to add the current values to the state; clicking states of different groups combines them, and clicking mid-transition reverses or redirects. **Apply** validates the group definitions and compiles the Blueprint; for a text-backed control, the same transaction writes the state declarations back to the `.dui`, after which the Blueprint asset still has to be saved separately. **Reload** discards staged edits in the panel; before Apply, panel edits are a separate copy, and if the same source file was changed outside the panel, compile the source file before Reload; you must Apply before closing the panel for edits to be kept. For the write-back entry point for text-based classes see [The designer and text editing](designer.md).

The runtime entry points are on `UDreamUserWidget`: `SetVisualState(Group, State, bAnimate)`, `GetVisualState`, `GetVisualStateGroups`, `GetVisualStates`, `IsVisualStateTransitioning`, `AdvanceVisualStates(DeltaTime)`. `SetVisualState` returns false when a name cannot be resolved; it also returns false when the target does not exist or is currently being applied. An uninterrupted transition reversed before it completes retreats along its already-sampled easing curve; switching to a third target starts from the current rendered value. In the game world the existing event bridge advances transitions without enabling the control's own Tick; a custom editor preview outside the game world can call `AdvanceVisualStates` once per frame.

For the full description of animation, tweens and motion see [Animation: tweens, timelines, motion and visual states](../features/animation.md).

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

For the full list of diagnostics see [Diagnostics](../diagnostics/index.md); for binding-related debugger entry points see [Using the editor debugging tools](../tools/editor-debugging.md).
