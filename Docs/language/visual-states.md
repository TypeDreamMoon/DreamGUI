---
title: "Visual states"
description: "Edit, preview and bind independent state groups on a widget Blueprint. Switch several nodes together with reversible transitions."
---

## Visual states

A state describes how a group of widgets looks together. One equipment card can be hovered, selected and locked at the same time. Give each decision its own group and each property a single owner. Put the groups at file scope in the card's source. Each instance starts with its own copy of the state cursors.

```
class /Game/UI/WBP_EquipmentCard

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
    on Equip.OnUnhovered -> Normal
    on Equip.OnPressed -> Pressed
    on Equip.OnReleased -> Hover
}

states Selection {
    state Off {}
    state On { Badge.RenderOpacity = 1 }
    transition Any -> Any = 0.15
    on Equip.OnClicked -> Next
}

VerticalBox Card {
    Native.Button Equip {
        Text Title { Text = "Silver bow" }
    }
    Text Badge {
        Text = "Equipped"
        RenderOpacity = 0
    }
}
```

The first state of each group is its default. An empty state restores the original values. Leaving one property out restores just that property. The card's scale and title colour can change while the badge fades independently.

### Edit and preview

Open the widget Blueprint in Designer and choose **Window → Visual States**. The panel docks with Animations.

1. Use **+ Group** for a Normal/Active pair with an all-pairs transition. Expand **Groups** in the details area to rename, reorder or remove groups, add states and edit rules. Group names must be unique. State names are unique inside their group. `Any`, `Next` and `None` are reserved state names.
2. Click a state button. Select one or more widgets in the hierarchy and click a property under **Capture selection**. This adds their current values to that state. Edit the resulting override rows in the panel. For a colour, select a widget with a visual. The target is the widget's node id, local to this component.
3. Click states in different groups to combine them. Click again mid-transition to reverse or redirect. Clear **Animate** to jump to endpoints. **Stop preview** restores the viewport. Changing the working copy ends its current preview.
4. **Apply** validates the group definitions and compiles the Blueprint. For a text-authored widget the same transaction writes the declarations into the source. Save the Blueprint as usual. **Reload** discards the panel's pending edits. Apply before closing the panel to keep them.

The panel keeps its edits separate until Apply. A second edit to the states outside the panel can make that copy stale. Compile the current source and Reload before applying again. Source writes use the document's normal undo/redo support. An edit to a single override preserves unrelated lines and comments. Renaming a state or changing a group header can regenerate the corresponding block.

### Values and ownership

| Property | Example | Meaning |
| --- | --- | --- |
| `RenderOpacity` | `0.4` | Local opacity from 0 to 1 |
| `RenderScale` | `(1, 1.1, 1.1)` | Depth, right and up scale |
| `RenderTranslation` | `(0, 8, -4)` | Depth, right and up displacement |
| `RenderRotation` | `(0, 0, 15)` | Pitch, yaw and roll in degrees |
| `Color` | `#FFAA44CC` | A visual's sRGB colour, interpolated in linear space |
| `Shown` | `false` | Discrete Visible/Collapsed switch at the endpoint. The base state retains the original visibility mode. |

Two states of one group can set the same property. Two groups writing the same property on one target are a compile error. A matching `<-` property binding is also a conflict. Keep unrelated timeline animation and gameplay tweens on separate properties or parent nodes. Assign each layer one transform when combining a layout move with a state scale.

### Transitions and events

A transition takes a duration in seconds and an optional [timeline ease](timelines.md). The default ease in source is Linear. Zero duration or no matching rule gives an immediate switch. The order of preference is

1. the directed pair, such as `Normal -> Hover`
2. the opposite pair played backwards
3. `Any -> Hover`
4. `Normal -> Any`
5. `Any -> Any`

Going back before an uninterrupted transition finishes retraces its curve over the elapsed time. Changing to a third state samples the current rendered values and starts the new transition there. The destination is the current state as soon as a transition starts.

An `on` line listens to a named widget's Blueprint-assignable multicast event with no parameters. `Next` cycles through the states in declaration order. Use separate groups for events and model-driven state when both need to remain active.

### Blueprint and C++

On a Dream User Widget, **Set Visual State** takes the group, destination and **Animate** flag. It returns false if the name cannot be resolved. **Get Visual State Groups** and **Get Visual States** enumerate choices. **Get Visual State** reports the destination and **Is Visual State Transitioning** reports whether that group's clock is running.

```cpp
Card->SetVisualState(TEXT("Interaction"), TEXT("Hover"));
Card->SetVisualState(TEXT("Selection"), TEXT("On"), false);
```

The runtime advances active transitions through the existing event bridge without enabling the widget's own Tick event. A custom editor preview outside a game world can call `AdvanceVisualStates(DeltaTime)` once per frame.

### View models

A group can read a Blueprint-visible property on the widget or a dotted object path through a [view model](viewmodels.md). For example, with an `EquipmentVM` class exposing a FieldNotify bool named `bLocked`, add these declarations to the card and add a `Text LockLabel` child.

```
viewmodels { EquipmentVM Equipment }

states Availability <- Equipment.bLocked {
    state Ready  { LockLabel.Shown = false }
    state Locked { Card.RenderOpacity = 0.5 }
    transition Any -> Any = 0.12 ease OutQuad
}
```

A bool selects the first state for false and the second for true. It requires exactly two states. A name, string or enum selects a state by name. A missing object or unmatched value falls back to the first state. FieldNotify on every hop gives immediate updates and follows replacement objects. A path with a non-notifying member is polled while the widget is active. The host supplies a declared view model with **Set View Model**.

**DUI2025** points to malformed state syntax. **DUI5026** identifies invalid state declarations, targets, ownership conflicts and incompatible model paths. **DUI5027** warns about a property shared with a timeline. Invalid values and unknown eases use the language's existing diagnostics.
