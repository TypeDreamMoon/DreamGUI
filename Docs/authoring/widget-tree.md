---
title: "The widget tree, parking and hosts"
description: "How the widget tree holds the hierarchy through flat outers, how the parent-child verbs and parked state work together, what hosts and presenter components each own, and the fixed steps and common misreads of the widget lifecycle."
---

A DreamGUI widget is not an isolated object: it belongs to a `UDreamWidgetTree`, is owned by a host, is linked into a hierarchy through `Parent` / `Children`, and has a frequently misread intermediate state — parked. This page covers the tree, the parent-child verbs, parking, the host contract, the lifecycle and the presenter base class together. For writing the node tree in `.dui`, see [Writing interfaces in `.dui` text](dui.md); for controls themselves, see [The DreamUI control library](controls.md); for placement on screen and in world space, see [Layout containers, anchors and pivots](layout.md) and [Spatial UI, world space and screen markers](../spatial/world-space.md).

<a id="what-the-tree-is"></a>

## What the widget tree is

`UDreamWidgetTree` is a `UObject` with a single responsibility: it owns a widget hierarchy, and it is the `Outer` of every widget in that hierarchy. The hierarchy itself is expressed by `RootWidget` and by each widget's own `Children` (both `Instanced`).

All widgets are outered **flat** to the tree rather than nested layer by layer under their parents. This matches UMG's `UWidgetTree`: `FObjectInstancingGraph` enters through `Instanced` properties, not through the outer chain, so flat outers have no instancing cost; reparenting does not have to move an outer either, and `UObject::Rename` (unsafe once an object has begun to be destroyed) never appears on the attach path.

Early DreamUI outered widgets directly to `UWorld`, with the hierarchy living only in a prefab's binary block and rebuilt on load. That left no object graph for the engine to serialize, duplicate or instance, so the tree could not live on a class template either; the tree supplies exactly this anchor.

There are two deliberate boundaries:

- **A tree held as a class template does not reach a level.** `GetWorld()` returns null, it does not register through `PostInitProperties` and does not tick; registration happens only through an explicit `OnRegister` call. This is also why prototype trees and preview trees do not start running on their own.
- **`Parent` pointers do not take part in serialization.** Serialization saves only `Children`, and `PostLoad` calls `RebuildParentLinks` to restore the parent pointers. Any path that produces a tree without going through the attach functions (class template instantiation, subtree copies and so on) must also call `RebuildParentLinks` before registration. Both the `.dui` builder and the generated class's instantiation path do so.

<a id="parent-and-child-verbs"></a>

## Parent and child: the four verbs

All parent-child operations live on `UDreamWidget`, and every panel shares the same `UDreamPanelSlot`, so `AddChild` returns the slot directly:

| Call | What it does | Boundaries |
|---|---|---|
| `AddChild(Child, InSiblingIndex = -1)` | Attaches a child and returns its `UDreamPanelSlot*`. | A null return does not necessarily mean rejection: a parent without a layout container can still accept a child, it just has no slot; on a genuine rejection (full panel, cycle, null argument) the child stays where it was. Passing a widget that is already a child of this parent means reordering it, and the slot and its settings are kept. |
| `RemoveChild(Child)` / `RemoveChildAt(Index)` | Detaches a child; the widget is still alive, still registered, with its subtree intact. | Returns to the "created but not yet added" state (parked): not drawn, behaviours disabled; ownership goes back to the caller, and the widget must later be attached elsewhere or destroyed. The slot is not kept, so slot properties such as `Padding` must be set again after re-adding. |
| `DestroyChild(Child)` | Detaches and destroys the child and its entire subtree. | Afterwards `IsValid` is false. |
| `DestroyAllChildren()` | Destroys all children and their subtrees. | Different from UMG's `ClearChildren`, which only detaches. |
| `RemoveFromParent()` | Detaches the widget from the child side. | Returns false when it has no parent; the state change is the same as with `RemoveChild`. Widgets managed as screen pages should go through the screen subsystem's removal entry point so the page name is released as well. |

Lookups and structural queries: `FindChildByDisplayName(Name, IncludeChildren = false)`, `FindChildArrayByDisplayName`, `GetChildIndex`, `HasChild`, `HasAnyChildren`, `HasPanelSlots`, `GetChildren`, `GetChildrenCount`. By default `FindChildByDisplayName` searches direct children only; pass `true` to search recursively.

`AddChild` returns false / null when lookup fails or the call is rejected, and `RemoveChild` does the same when given the wrong object. A widget detached while registered is also taken over by the manager's `FreeRoots` pool (see "The two tables" below).

<a id="hosts"></a>

## Hosts: who owns a tree

What really owns a tree is a **host**. A host implements `IDreamWidgetTreeHost` (the corresponding `UInterface` is `UDreamWidgetTreeHost`, which cannot be implemented in Blueprint). Existing hosts include the world-space widget component, the screen and popup layers, the input service holding its own widgets, and the designer preview.

Being a host decides two things:

- **It is the `Outer` of each of its trees.** The tree's outer chain must reach the `UWorld` the host is in, so a widget can find its world through the outer chain (`UDreamWidget::GetWorld`).
- **It holds the tree in a `Transient`, `DuplicateTransient`, `TextExportTransient` property.** Saving, duplicating or copying the host does not carry the tree along; all a level keeps is the information about which class to build the tree from.

The manager only **observes** registered trees; it does not hold them for the host. A tree that is registered but has lost its host is a bug to be reported, not an object to wait for GC to quietly clean up: on world teardown or level removal the manager first asks the host to `ReleaseHostTrees`; if any tree is still held by the host afterwards, an ensure fires reporting `the tree ... outlived its host ...`, and then the registered trees are destroyed one by one.

The host interface has only three methods:

| Method | What it does |
|---|---|
| `GetTreeOuter()` | Returns the `Outer` of each of its trees; its outer chain must reach the `UWorld` the host is in. |
| `ReleaseTree(Reason)` | Tears down the current tree **immediately**; idempotent, and does nothing when there is no tree. |
| `RebuildTree()` | Rebuilds the tree from its class after a release that was not a destruction. |

`Reason` has type `EDreamTreeReleaseReason`:

| Reason | Meaning | Afterwards |
|---|---|---|
| `Recompile` | The class the tree belongs to is being recompiled. | The host rebuilds from the new class. |
| `Undo` | Undo or redo changed what the host displays. | The host rebuilds. |
| `LevelRemoved` | The level leaves the world: streamed out, or hidden in the editor. | No rebuild. |
| `HostDestroyed` | The host itself is being destroyed. | No rebuild. |

A custom host needs to register itself with the manager (`RegisterTreeHost` / `UnregisterTreeHost`, weakly referenced and idempotent); world teardown and level removal use this registration to find and notify hosts.

<a id="queries-and-names"></a>

## Queries and naming on the tree

| Member | What it does |
|---|---|
| `RootWidget` (`Instanced`) | The root of the hierarchy; `FObjectInstancingGraph` enters the tree here. |
| `GetRootWidget()` | The root widget readable from Blueprint; returns null for an empty tree. |
| `ForEachWidget(Predicate)` | Visits every widget in the tree, root first and parents before children, skipping no widget. |
| `GetAllWidgets()` | The Blueprint face of the same walk, returning an array; the counterpart of UMG's `UWidgetTree::GetAllWidgets`. |
| `CountWidgets()` | Total widget count, root included. **Walks on every call, with no cache.** |
| `FindWidgetByVariableName(Name)` | Finds the first widget matching a variable name; the counterpart of UMG's `GetWidgetFromName`, compared case-insensitively. |
| `BuildVariableNameIndex(Out)` | Builds a snapshot of the first match per variable name (weak references); rebuild it when the hierarchy or names change. |
| `MakeWidgetVariableName(Widget)` | The member variable name a widget binds to: its display name sanitized into an identifier. |
| `MakeAnimationVariableName(Animation)` | The same rules, applied to animation variable names; shared by the compiler and the runtime. |
| `SanitizeIdentifier(Raw)` | Keeps letters, digits, underscores and characters outside ASCII (non-ASCII is kept as is, so Chinese display names work); other ASCII characters become `_`; a leading digit gets a `_` prepended; an empty name becomes `Element`. |

**The naming contract is one set of runtime rules.** Widgets are named by **display name**, not by object name (object names are generated). `MakeWidgetVariableName` sanitizes the display name into a member variable name: the compiler uses it to declare variables and the runtime uses it to resolve bindings, both call the same function, and agreeing on the result is the whole contract. If a second, "slightly different" sanitizing copy is kept on the editor side, you get "the binding reports success but the runtime gets null". A `.dui` node id is its display name: it must itself be a C++ identifier (non-ASCII is allowed, it cannot start with a digit, `DUI3002`) and be unique within the file ignoring case (`DUI3001`). The `.dui` builder also derives a stable `FGuid` from the node id and passes it to `ConstructWidget`, so the same node keeps the same identity after the same file is recompiled.

<a id="parked"></a>

## Parking: created, but not yet parented

Parking describes not a lifecycle stage but an **attachment position**: the widget has been created and is waiting for a parent. It consists of three things:

| Part | Where | Role |
|---|---|---|
| `bParked` | A bit field on `UDreamWidget`, false by default, not serialized; alongside `Lifecycle` | The widget's own "waiting for a parent" bit. |
| `FDreamParkedWidgetEntry` | `DreamUIManager.h` | One registration: a widget pointer plus `ParkedAtSeconds` (world time, in seconds). |
| `ParkedWidgets` | `UDreamUIManagerWorldSubsystem` | The table of registrations held by the manager; it is the strong reference and GC anchor for parked widgets. |

**Why it is a separate bit.** If it borrowed `bWidgetActive`, a caller calling `SetWidgetActive` in the window while configuring a widget "after creation, before attachment" would silently have no effect. With the two separate, `bWidgetActive` still belongs to the caller and takes effect as usual after attachment. A parked widget is **already registered**; once the world is running it has also had `BeginPlay` (the Create path registers, calls BeginPlay as needed, then parks). "Not attached yet" does not mean "not alive yet".

**Where a widget enters parking in 1.1.0:**

- UMG-style creation entry points: `UDreamUIBPLibrary::ConstructWidget`, `CreateDreamWidgetOfClass` (the `Create Dream Widget` node), and the two-part `BeginDeferredCreateDreamWidget` / `FinishDeferredCreateDreamWidget`. They register the widget, call `BeginPlay` when the world is running, and then hand the widget to the manager to park.
- `RemoveChild` / `RemoveFromParent` when detaching a child. This is **deliberately not in the general detach path**: moving between two parents also detaches midway, and parking there would switch behaviours off for an instant during an operation that is not a removal.
- `UDreamWidgetTree::ConstructWidget` only calls `NewObject` and writes the passed-in GUID when present; it does not register or park. Registration is completed by the host or screen attachment afterwards.

**Leaving parking** is triggered by attachment: `OnAttachedToParent` calls `UnparkWidget` every time, which returns false for a widget that was never parked — that is the normal case (a subtree built from `.dui` goes through the attach path and was never parked in the first place). Attach paths such as `AddChild`, `TrySetParent`, the screen subsystem and `AttachWidgetToSceneComponent` all clear the parked flag. In Blueprint you can query it with `IsWidgetParked`; in C++ it is `IsParked()` or the manager's `IsWidgetParked`.

**The effect while parked** comes down to the activity test: `CalculateWidgetActive` treats `!bWidgetActive || bParked` as inactive, and the whole subtree counts as inactive, so it is not drawn, does not take part in layout, its behaviours receive `OnDisable`, and `GetWidgetActiveInHierarchy()` is false.

<a id="parked-vs-free-roots"></a>

### `ParkedWidgets` and `FreeRoots` are not the same thing

The manager has two related tables that answer different questions:

| Table | Holds | Cleared by |
|---|---|---|
| `ParkedWidgets` | Widgets created but not yet attached, and widgets detached by `RemoveChild` / `RemoveFromParent`; they are in the parked "waiting for a parent" state. | `UnparkWidget` on attach; on unregister or destroy; on world teardown; or by the timeout sweep when enabled. |
| `FreeRoots` | Registered **hierarchy roots** that no host holds apart from the manager: roots made by a creation path with no parent, or widgets detached while registered. | On attach; on destroy; on world teardown. Entries in the pool **do not count as leaks**. |

A root widget that was just created and not yet attached is usually in **both** tables at once: it is parked, and it is also a registered root with no host. When investigating "why is this widget still alive", first work out which table you are looking at: `ParkedWidgets` answers "is it not attached yet", `FreeRoots` answers "it has no host, so who is keeping it from GC".

<a id="parked-lifetime-probe"></a>

### The leak probe

`UDreamUISettings::ParkedWidgetLifetimeSeconds` defaults to `0.0f`, and `0` turns the check off. It is in Project Settings ▸ Plugins ▸ DreamUI, and the setting is written to `Config/DefaultEngine.ini`. When enabled, `SweepExpiredParkedWidgets` runs at the very start of `TickDreamUI` every frame: when it finds a widget whose parked time reaches the threshold, it first logs a Warning (stating how long after creation it has been and where it has not been added), then calls `DestroyWidget()` to destroy it actively.

This is a **development-time leak detector, not a lifetime policy**. A legitimate slow path (waiting for an async load before attaching, for example) looks exactly like a leak; leaving it on in a release will wrongly kill such widgets. The sweep must use `DestroyWidget()` rather than simply dropping references: the widget is still registered, and handing it to GC prints "not destroyed by its owner" on an unrelated call stack; only unregistering and ending play in the right order avoids leaving an object in the registered state.

<a id="lifecycle"></a>

## Lifecycle: four stations and five steps

`UDreamWidget` records how far it has got with an `EDreamWidgetLifecycle`, readable through `GetLifecycle()`:

```text
Constructed → Registered → BegunPlay → Destroyed
```

| Step | Transition | Entry point |
|---|---|---|
| Register | `Constructed` → `Registered` | `OnRegister` |
| BeginPlay | `Registered` → `BegunPlay` | `BeginPlay` |
| EndPlay | `BegunPlay` → `Registered` | `EndPlay` |
| Unregister | `Registered` → `Constructed` | `OnUnregister` |
| Destroy | Any state → `Destroyed`, first catching up on any owed EndPlay, then Unregister | `DestroyWidget` |

Every step is idempotent; requesting Register on `Destroyed` is a misuse that gets reported. A parent registers before its children and unregisters before its children too; EndPlay walks the whole tree before unregistration begins. Moving a widget to another parent during EndPlay or unregistration does not change which state it goes to next — the requested step decides the state, not where it is attached at the time. `HasRegistered()`, `HasBegunPlay()` and `GetLifecycle()` are the query entry points.

Putting these actions together:

| Action | Register | BeginPlay | Parking |
|---|---|---|---|
| Created through the Create path (`ConstructWidget`, `CreateDreamWidgetOfClass`, etc.) | Registers | Immediately if the world is running | Enters |
| `AddChild` / other attachments (including `AttachWidgetToSceneComponent`) | Unchanged | Unchanged | Leaves |
| `RemoveChild` / `RemoveFromParent` | Stays registered | Does not end | Enters |
| `DestroyChild` / `DestroyWidget` | Unregisters | Ends | Cleared |

<a id="presenter-base"></a>

## The presenter base class

`UDreamWidgetPresenterComponentBase` inherits from `USceneComponent` and implements `IDreamWidgetTreeHost`, declared as `UCLASS(Abstract, ClassGroup=DreamGUI, Blueprintable, BlueprintSpawnableComponent)`. It is not meant to be added directly: `LoadWidget()` is `PURE_VIRTUAL`, so an instance of this class asserts as soon as it registers; `Abstract` keeps it out of the Add Component list. What you add is the concrete subclass `UDreamWorldWidgetComponent` (display name "DreamUI World Widget"), covered in [Spatial UI, world space and screen markers](../spatial/world-space.md).

It realizes the host contract as `OwnedTree`:

- The property is marked `Transient, NonTransactional, DuplicateTransient, TextExportTransient`.
- `NonTransactional` has its reason too: transactions record even transient properties, and an undo/redo that brings the component back would write back the tree it held at edit time, which may be a destroyed tree, or may overwrite a live tree with null. Which tree the component holds is the component's business, not undo's.
- `GetTreeOuter()` returns the component itself; `RootCanvas` and `LoadedWidget` are weak references, read with `GetLoadedCanvas()` and `GetLoadedWidget()` respectively. In the editor, `ReloadWidget()` triggers a rebuild.

Two tests decide whether it builds a tree and whether it rebuilds:

| Test | Answers | Why it exists |
|---|---|---|
| `IsLoadedWidgetCurrent()` | Whether the tree already loaded is the one a rebuild would make right now. Returns false by default, meaning "cannot compare, rebuild". | In the editor, changing any property of the host Actor triggers a re-registration, and a re-registration is not a teardown; only a host that can compare should avoid throwing away a tree in use for nothing. |
| `IsInAWorldThatRunsTrees()` | Whether a tree built now would land in a world that actually runs trees. | An `Inactive` or untyped world is a package being made or preloaded (a level the editor is creating, one a script has populated and left pending save, a map loaded ahead of time). A tree built there has no manager to take it over, and on teardown the collector finds it still registered. |

<a id="presenter-animation"></a>

### Presenter-level animation forwarding

`WidgetOpacity`, `WidgetOffset` and `bWidgetVisible` are whole-tree parameters exposed to level sequences, all three marked `Interp`, so they can be keyed directly in a Level Sequence without binding to any widget:

| Property | Default | Written to |
|---|---|---|
| `WidgetOpacity` | `1.0` (UI range 0 to 1) | The root widget's `RenderOpacity`; children inherit it multiplicatively. |
| `WidgetOffset` | `(0, 0, 0)` | A render-only translation that does not enter layout. |
| `bWidgetVisible` | `true` | The root widget's visibility. |

The setters write through to the root widget; when a tree is reloaded, non-default forwarded values are replayed onto the new tree. Because opacity and offset both go through render state only, these two do not touch layout. After the tree finishes loading, `NotifyWidgetLoaded` tells every level sequence player in the world to re-resolve its bindings — a custom widget binding evaluated before the tree existed would otherwise keep failing, because resolution only reruns on explicit invalidation.

<a id="common-misreads"></a>

## Common misreads

| Claim | Reality |
|---|---|
| Parking is the third state of the lifecycle. | Parking is a separate bit alongside `Lifecycle`, meaning only that the widget is still waiting for a parent; a parked widget is already registered and has had `BeginPlay` once the world is running. |
| A parked widget is unregistered and uses no resources. | It is registered and has a strong reference in `ParkedWidgets`; a root created but not yet attached is also in `FreeRoots`. |
| `RemoveChild` unregisters or destroys the widget. | It does not. The widget stays registered with its subtree intact and simply enters parking; ownership returns to the caller, which must attach it elsewhere or destroy it, and the slot is not kept. |
| Parent pointers are saved with the asset. | `Parent` is transient; `PostLoad` and the build paths restore it from `Children` with `RebuildParentLinks`. |
| `UDreamWidgetTree::ConstructWidget` gives a widget that can be displayed right away. | It only creates the object, without registering or parking it; the widget registers and leaves parking only once it is attached to a host, added to a viewport or attached to a scene component. |
| The exported Blueprint variable name is the object name. | The variable name is the display name sanitized by `SanitizeIdentifier`; the object name is generated and unrelated to bindings. |
| `CountWidgets` is cached. | It walks on every call; cache the result yourself on hot paths. |
| The presenter base class can be added directly to an Actor. | `LoadWidget` is `PURE_VIRTUAL` and an instance asserts as soon as it registers; use `UDreamWorldWidgetComponent` or another concrete subclass. |
| `ParkedWidgetLifetimeSeconds` is a widget lifetime limit. | It is a development-time leak probe, off by default; slow paths get wrongly killed, so do not enable it in a release. |
| A tree that lost its host is cleaned up by GC. | The manager only observes; if the host has not let go by world teardown, an ensure reports it and the trees are then destroyed one by one. |
