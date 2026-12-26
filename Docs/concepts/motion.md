---
title: Motion
description: Spring offsets, FLIP reordering, pooled rows, screen and world shared elements, staggered entries, masks and material parameters in Blueprint and C++.
---

Use **Create Dream Motion** once per page or list. Save its return value in a Blueprint variable. The clock widget
selects the screen or world [pause and time dilation settings](animation.md). Active tracks share one DreamTween
update. When the last track ends the driver stops. Use **Is Running** to tell whether any track remains.

In C++, add `DreamGUI` to the module dependencies, include `Animation/DreamMotion.h` and
`Core/Components/DreamWidget.h`, and keep `UPROPERTY(Transient) TObjectPtr<UDreamMotion> Motion;` on the page.

```cpp
Motion = UDreamMotion::Create(Menu);
Motion->StaggerIn(Menu, FVector2D(0, -24), 0.30f, 0.04f);
Motion->Reveal(Title, EDreamClipMaskPattern::Linear, 0.36f);
```

Each direct active child of `Menu` starts 24 units down and transparent. Each starts 40 ms after its predecessor.
At 300 ms into its own entry the child has its original opacity and render offset. Offsets use the widget's local
plane with positive Y up. Durations are positive seconds. Delays and stagger steps accept zero.

## Steer a spring

```cpp
const FDreamSpringParams Feel(1.f, 220.f, 24.f);
Motion->SpringOffset(Cursor, FVector2D(96, 0), Feel);
// A new selection, even while the cursor is still moving.
Motion->SpringOffset(Cursor, FVector2D(48, -40), Feel);
```

**Spring Offset** takes an absolute render offset. On the same controller a second call keeps the current position
and velocity on both axes. Inspect **Get Spring Velocity** in units per second. Depth is preserved. The
[DreamTween spring](animation.md#springs-no-duration-and-a-retarget-keeps-the-velocity) uses mass, stiffness,
damping and the two rest thresholds. Positive mass and stiffness are required. Zero damping can keep a spring
running indefinitely. At rest the offset stays at the requested goal.

## Animate a rearrangement

1. Call **Capture Children** while the old layout is still visible.
2. Edit the model, move children or resize the panel, then call **Force Layout Prepass** on the common parent.
3. Call **Play Children** before the next draw.

```cpp
Motion->CaptureChildren(Grid);
SortInventory();
Grid->ForceLayoutPrepass();
const int32 Moving = Motion->PlayChildren(Grid, 0.28f, 0.025f);
```

This is FLIP (First, Last, Invert, Play). Each direct child's first drawn rectangle is paired with the new one
by `WidgetGuid`. A rebuilt child can take over by retaining its GUID. A runtime widget without a GUID uses
its own object identity. Duplicate GUIDs are skipped. Newly inserted or removed children have no pair.
The return value counts moving children. Stagger follows their new sibling order.

Only render offset and scale move. Anchors, layout scale, slots, render pivot and depth retain their values.
Capturing again during playback starts from the current drawing. If the available space changes during
playback, the last drawn rectangle becomes the new start for the remaining time. Use a common parent and
planar rows for this effect. For a move between unrelated parents use a shared element.

### Virtual lists and recycled cells

A pool slot can show a different item after sorting. Capture the realized rows by a unique stable inventory key
(**Capture Item**, **Play Item**) or by object identity (**Capture Model**, **Play Model**). For example, in a
fixed-size equipment window using `UDreamListView` from `DreamGUIControls`:

```cpp
Motion->ClearCaptures();
for (int32 Index : VisibleIndicesBefore)
{
    Motion->CaptureModel(List->GetItemAt(Index), List->GetRowWidget(Index));
}
List->SetItemObjects(SortedItems);
List->ForceLayoutPrepass();
for (int32 Index : VisibleIndicesAfter)
{
    Motion->PlayModel(List->GetItemAt(Index), List->GetRowWidget(Index), 0.25f);
}
Motion->ClearCaptures();
```

Each successful lookup consumes a snapshot. Clear unused captures at a batch boundary. The keys hold weak
references. A replacement object representing the same item needs a persistent name key. Never use the
display index or the row pointer as the item ID.

The native list and its tile and tree variants, and `UUIListEntry`, call **Recycle** when a slot changes
items. A custom pool should call `UDreamMotion::Recycle(Row)` before rebinding too. It cancels motion throughout
the old row's subtree, releases its overrides and removes automatic child captures for that slot. Explicit
item captures survive so the same item can move to another row.

## Share an element between pages

Prepare a separate proxy with the same image as the icon. Place it above both pages under a flat screen
overlay outside any scrolling clip. Keep it active with a nonzero arranged size, unrotated, initially
**Hidden** or at zero render opacity. Keep both page widgets alive and arranged during the flight.
The page owner decides which page to show after landing.

```cpp
if (!Motion->SharedElement(InventoryIcon, DetailIcon, OverlayIcon, 0.35f, Player))
{
    // Neither end can be left hidden by an invalid initial projection.
    ShowDetailImmediately();
}
```

**Project Bounds** projects all four corners to viewport pixels. Screen canvases supply their scale and
split-screen origin. World canvases use the supplied player controller or the widget's owning player.
Pass the local player explicitly for a shared world panel. Any corner behind the camera, a missing view,
a render-target endpoint or a missing screen overlay prevents the flight. The proxy follows the projected
axis-aligned bounds. It does not reproduce perspective distortion or capture a texture of either endpoint.

**Shared Element** makes the endpoints transparent and suppresses pointer hits during travel. The proxy
travels from the first projected rectangle to the live destination, so a moving camera or a resized target
is followed. Starting again on the same proxy takes over from its current position. Finishing, cancelling,
losing projection, recycling or unregistering an endpoint restores the surviving widgets' visibility,
opacity and the proxy's render transform.

## Material and mask tracks

- **Material Scalar** and **Material Vector** update an existing named parameter on a dynamic material instance.
  Pass the widget that owns the effect and an instance already assigned to its visual. Use a separate instance
  per independently animated visual. Missing parameters return false. Completion keeps the goal and cancellation
  restores the starting value.
- **Reveal** drives a procedural clip mask, including the mask hit test, then releases it to the authored clip.
  Choose Linear, Radial, Angular, Diamond, Blinds, Checker or Noise. A clip already driven by another behaviour
  is left alone. Softness is clamped to zero through one half.

```cpp
Motion->MaterialScalar(Card, CardMaterial, TEXT("Glow"), 1.f, 0.2f);
Motion->MaterialVector(Card, CardMaterial, TEXT("Tint"), FLinearColor(0.3f, 0.8f, 1.f), 0.3f);
Motion->Reveal(Card, EDreamClipMaskPattern::Radial, 0.35f, 0.02f);
```

## Ownership and previews

**Cancel** stops tracks that use the named widget. **Cancel All** restores temporary overrides and clears
snapshots. Unregistering the clock widget cancels the group. Keep one writer per animated property. A layout
move, spring, entry or flight on the same controller replaces the previous movement on that widget. Put a hover
scale on an inner visual when the outer row is doing FLIP.

For a manual preview, call `UDreamMotion::Create(Panel, false)`, retain the returned object, and call
`Motion->Advance(DeltaSeconds)` on the game thread. Call **Cancel All** before releasing a manual preview.
An automatic controller needs a game instance with a DreamTween manager. A failed start returns false or a
count of zero. Run `DreamGUI.Motion.` for the headless tests and
`DreamGUI.Pie.MotionProjectsAWorldElementThroughTheLocalPlayerIntoAScreenOverlay` in the Pie preset for
the player-camera path.
