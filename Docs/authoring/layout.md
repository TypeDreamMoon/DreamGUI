---
title: "Layout containers, anchors and pivots"
description: "This page explains how a control's anchors and pivot determine its rectangle, how the 15 panel containers and the shared slot measure and arrange, which measurement uses make text wrapping fail, and the layout diagnostics."
---

Every control carries its own `AnchorData`; when its parent has a layout container, the parent measures its children, decides their rectangles, and writes the result back to each child's position and size. A layout container is an instanced subobject attached to a control, not a separate widget class, so a control can be laid out one way and drawn another. `bIgnoreLayout` on a child (false by default) takes it out of its parent's layout.

This page gives the anchor and pivot formulas, the list of containers and slots, the measurement rules and the boundaries of text. For anchors, slot lines and container nodes in `.dui` see [Writing interfaces in .dui text](dui.md); for the controls themselves see [The DreamUI control library](controls.md).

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
| `HorizontalBox` / `VerticalBox` / `StackBox` | [`UDreamLayoutContainerHorizontalBox`](../Reference/DreamLayoutContainerHorizontalBox.md) / `…VerticalBox` / `…StackBox` | `Padding`, `Spacing`, and `Orientation` for `StackBox` | Horizontal or vertical arrangement; both boxes are subclasses of `StackBox`. |
| `Overlay` | [`UDreamLayoutContainerOverlay`](../Reference/DreamLayoutContainerOverlay.md) | `Padding` | Stacks children in declaration order, the first at the bottom. |
| `CanvasPanel` | [`UDreamLayoutContainerCanvasPanel`](../Reference/DreamLayoutContainerCanvasPanel.md) | `bSortChildrenByZOrder` | Children position themselves by their own anchors; it does not mirror right-to-left. |
| `GridPanel` | [`UDreamLayoutContainerGridPanel`](../Reference/DreamLayoutContainerGridPanel.md) | `Padding`, `Spacing`, `ColumnFill`, `RowFill` | Children are placed by the slot's `Row`, `Column`, `RowSpan`, `ColumnSpan`. |
| `UniformGridPanel` | [`UDreamLayoutContainerUniformGridPanel`](../Reference/DreamLayoutContainerUniformGridPanel.md) | `SlotPadding`, `MinDesiredSlotWidth`, `MinDesiredSlotHeight` | Equal-sized cells. |
| `WrapBox` | [`UDreamLayoutContainerWrapBox`](../Reference/DreamLayoutContainerWrapBox.md) | `WrapSize`, `bExplicitWrapSize`, `Orientation`, `HorizontalAlignment` | Plus three WrapBox-only slot properties, see below. |
| `ScrollBox` | [`UDreamLayoutContainerScrollBox`](../Reference/DreamLayoutContainerScrollBox.md) | `ScrollOffset`, `WheelScrollMultiplier`, `bFrontPadScrolling`, `bBackPadScrolling`, `ScrollWhenFocusChanges` | Does not take part in measurement along the scroll axis; the content extent is not reported to the parent. |
| `SizeBox` | [`UDreamLayoutContainerSizeBox`](../Reference/DreamLayoutContainerSizeBox.md) | `WidthOverride` / `HeightOverride` (each with `bOverride*`), `MinDesiredSize`, `MaxDesiredSize`, `MinAspectRatio`, `MaxAspectRatio` | Fixes or constrains its own size. |
| `ScaleBox` | [`UDreamLayoutContainerScaleBox`](../Reference/DreamLayoutContainerScaleBox.md) | `Stretch`, `UserSpecifiedScale`, `StretchDirection` (`Both`, `DownOnly`, `UpOnly`) | The only panel that scales the content it arranges. |
| `SafeZone` | [`UDreamLayoutContainerSafeZone`](../Reference/DreamLayoutContainerSafeZone.md) | `bUsePlatformSafeZone`, four `bPad*`, `SafePadding` | Avoids the platform safe zone. |
| `WidgetSwitcher` | [`UDreamLayoutContainerWidgetSwitcher`](../Reference/DreamLayoutContainerWidgetSwitcher.md) | `ActiveWidgetIndex` | Shows one child at a time. |
| `Border` | [`UDreamLayoutContainerBorder`](../Reference/DreamLayoutContainerBorder.md) | `Padding`, `HorizontalAlignment`, `VerticalAlignment`, `BrushColor`, `ContentColorAndOpacity` | As in UMG, alignment belongs to the border, not to the slot. |
| `MenuAnchor` | [`UDreamLayoutContainerMenuAnchor`](../Reference/DreamLayoutContainerMenuAnchor.md) | `Placement`, `MenuClass`, `bIsOpen`, `bFitInWindow` | An open menu goes through the popup layer; entry points are in [Input, focus navigation, drag and drop and popups](../features/input.md). |

A few cross-panel facts:

- The name `Border` is both a container and a control family `Native.Border` (`UDreamBorder`); for the difference see [The DreamUI control library](controls.md).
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

For `@fill`, `@fill N`, `@slot Size` and the like see [Slot lines and `+ Class`](dui.md#slot-lines-and-components); writing a slot line when the parent is not a panel is `DUI5003`.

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

Layout diagnostics are produced only when layout runs at a given viewport size, from DreamMCP's `layout` / `preview` (for example via `.skill/dui.ps1` or the tool entry points in the editor), **never by compilation**, and are only warnings and information; they never fail a compile. Entry points are in [Handing .dui screens to DreamMCP to check](../tools/mcp-scripting.md) and [Diagnostics](../diagnostics/index.md).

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

The upstream Lex layout family (FlexBox, Grid and their self layouts) has been removed from the plugin with no redirect table; trees laid out with them need to be laid out again by hand. For migration notes see [Upgrading old versions and assets, and migrating source directories](../upgrade/migration.md).
