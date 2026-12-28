---
title: "Embedding UMG in DreamGUI"
description: "How to use NativeWidgetHost to render a UMG widget into DreamGUI geometry, forward pointer input and place it correctly in the layout, including steps, verification, world and resolution limits, and its relationship to the UMGParity tables."
---

A DreamGUI widget tree cannot host a UMG widget directly: the two sides have separate object models, layout and input. If a project already has a piece of UMG interface to keep — an engine widget, a plugin panel, or a pure Slate editor surface — you can connect its picture into DreamGUI geometry through a render target. This bridge is a one-way picture embedding, not layout mixing: the UMG widget is drawn into a texture and then displayed as a DreamGUI visual element; DreamGUI's layout cannot push into it, and its interior does not push DreamGUI's layout either.

This page goes from the roles of the three classes to the steps and verification; for adding nodes in `.dui` see [Writing interfaces in `.dui` text](../authoring/dui.md), and for layout constraints see [Layout containers, anchors and pivots](../authoring/layout.md).

<a id="three-classes"></a>

## The roles of the three classes

| Class | Role | Notes |
| --- | --- | --- |
| `UDreamUMGWidget` | Visual component | Renders a `UUserWidget` (or a bare `SWidget`) into a render target, then draws it as DreamGUI's own geometry; the visual tag in `.dui` is `UMGWidget` |
| `UDreamUMGWidgetInteraction` | Behavior component | Forwards pointer events received by the DreamGUI surface to the hosted UMG widget |
| `UDreamNativeWidgetHost` | Widget (`.dui` tag `Native.NativeWidgetHost`) | Inherits `UDreamUIControl`, wrapping instantiation, rendering, input forwarding and size setting into one node; for everyday use you only need this |

`UDreamNativeWidgetHost` is a "hole" in the DreamGUI hierarchy filled by a UMG widget. Its direction is the opposite of UMG's own `NativeWidgetHost`: there a UMG widget wraps a raw Slate widget, while here the DreamGUI tree is the outer layer and keeps the project's existing UMG or Slate content. The Host exposes the read-only `HostNode` and `HostVisual` so code that needs to reach the underlying bridge can get the node and visual component underneath.

If you only need the lowest-level capabilities, you can also attach `UDreamUMGWidget` as a visual on a widget yourself, pair it with `UDreamUMGWidgetInteraction`, and decide the size yourself; these three were originally components that authors added, connected and sized by hand, and the Host just combines them into one widget. A bare `SWidget` can only take this low-level path; the Host's `WidgetClass` only accepts subclasses of `UUserWidget`.

<a id="using-the-host"></a>

## Using NativeWidgetHost

<a id="steps"></a>

### Steps

1. **Prepare the UMG widget class.** Create a `UUserWidget` subclass (Blueprint or C++), and design it as a fixed-size piece of interface: the canvas size it gets is the Host widget's rectangle; inside it do not assume it fills the whole viewport or that the outer layer is some UMG panel. When it needs references to game data, assign them after it is actually created on the client.
2. **Add the host to the DreamGUI tree.** Write a `Native.NativeWidgetHost` node in the widget Blueprint's `.dui`, or add the same widget from the designer's widget panel. Set the node's size, anchors, margins and slot like an ordinary DreamGUI widget; how its parent panel places it is decided by the parent panel.
3. **Specify the UMG class.** Set `WidgetClass` in the details panel to the class from step 1, or call `SetWidgetClass` from Blueprint or C++. With an empty `WidgetClass` the Host is an empty hole drawing nothing; replacing `WidgetClass` at runtime re-instantiates the hosted widget, and setting it to empty clears the hole.
4. **Decide resolution and background color.** `ResolutionScale` defaults to 1, meaning one local unit corresponds to one render target pixel; `BackgroundColor` defaults to transparent and determines what color shows where the hosted widget draws nothing. Both properties are pushed to the host visual immediately.
5. **Adjust the layout as needed.** First give the host its area in DreamGUI, then check whether the UMG content looks reasonable in that area at that resolution. If the UMG content looks blurry, raise `ResolutionScale` first; if you only want a more memory-efficient preview, you can lower it. The Host has no style items, and `ResolutionScale` is not in the style sheet.
6. **Verify interaction.** Enter PIE and use the mouse to click, hover, drag and scroll the UMG content on the Host; on a touch-capable device or with input simulation, drag with a touch contact and check whether UMG widgets that work through contacts, such as `ScrollBox`, pan. Confirm the Host is not blocked by a parent clip mask, disabled state or transparent hit layer.

A minimal `.dui` node looks like this; `WidgetClass` is a `TSubclassOf<UUserWidget>` property that can be picked in the details panel or set from Blueprint or C++:

```dui
Native.NativeWidgetHost MapHost {
    AnchorData.SizeDelta = (800, 450)
    ResolutionScale = 1
}
```

<a id="properties-and-functions"></a>

### Common properties and functions

| Member | Type / return value | Notes |
| --- | --- | --- |
| `WidgetClass` | `TSubclassOf<UUserWidget>` | The UMG class to instantiate and draw; empty by default, empty means an empty hole |
| `ResolutionScale` | `float` | Render target pixels per local unit, default 1; the tradeoff between fidelity and memory |
| `BackgroundColor` | `FLinearColor` | The color the render target is cleared to behind the hosted widget, transparent by default |
| `HostNode`, `HostVisual` | `UDreamWidget` / `UDreamUMGWidget` | Read-only; the node and the underlying bridge visual, for reaching capabilities not wrapped |
| `GetHostedWidget()` | `UUserWidget*` | The instance created by the bridge; null when there is no world or no class |
| `SetWidgetClass`, `SetResolutionScale`, `SetBackgroundColor` | — | Runtime setters; a class change re-instantiates |

<a id="rendering-layout-input"></a>

## Rendering, layout and input boundaries

<a id="rendering-and-layout"></a>

### Rendering and layout

The hosted UMG widget is drawn into a render target at the Host widget's size, then drawn as DreamGUI geometry. This means:

- **One-way layout.** UMG content is arranged by its own layout rules and only knows the area the Host gives it; it cannot make outer DreamGUI widgets larger or rearrange them, and DreamGUI's layout system cannot read its inner widget tree or take part in arranging it. If you want the two sizes to follow each other, synchronize sizes on the outer side with DreamGUI properties or bindings.
- **Needs a world.** Instantiating a `UUserWidget` needs a world. Without a world (headless tests, or the parts of the designer that do not build a world), the Host node still exists, has a size and position, but draws nothing, and `GetHostedWidget()` also returns null; with a world but an empty `WidgetClass` there is likewise no widget. This is the same tradeoff as UMG's own world-space `WidgetComponent`.
- **One target per host.** Each Host has its own UMG instance and render target, which need creating, clearing and compositing. With many hosts, evaluate memory and drawing cost before raising `ResolutionScale`.
- **Sorting and post-processing.** The Host draws as a DreamGUI visual in its canvas; it does not enter the engine's UMG hierarchy or take part in UMG's ZOrder. For rendering paths of screen space and render-target canvases see [Rendering, blending, masks, gradients and effects](rendering.md); for how it is mounted in world space, the outer widget decides, see [Spatial UI, world space and screen markers](../spatial/world-space.md).

<a id="input-forwarding"></a>

### Input forwarding

The Host handles input forwarding automatically. Each DreamGUI pointer on the surface is forwarded to the hosted UMG widget as an independent pointer: the mouse as Slate's cursor, each finger as a touch contact, so UMG widgets that pan by touch, such as `ScrollBox`, work. Multiple `UDreamUMGWidgetInteraction` components can share one `VirtualUserIndex`, but only one at a time can occupy that simulated cursor, arbitrated by the one-per-world `UDreamUMGWidgetInteractionManager`; expect this mutual exclusion when configuring several hosts with the same virtual user index.

Input reaches UMG only when the DreamGUI side hits the Host first: if the Host is disabled, clipped, zero-sized, blocked by another visual, or its area is outside the interactive viewport, forwarding does not happen. With split screen each local player has its own viewport and pointers; when placing a Host and assigning it to a player, treat it as a local player's; for related concepts see [Input, focus navigation, drag and drop and popups](input.md).

<a id="umg-over-dreamgui"></a>

## The other direction: UMG layered over DreamGUI

If you do not embed UMG in DreamGUI but let the two interfaces share the same viewport (for example, a UMG layer drawn above the DreamGUI canvas), the issue is input ownership, not render-target bridging:

- With Slate input source enabled (the project setting `bUseSlateInputSource`, off by default), pointer input landing on a UMG widget drawn above the viewport, and key input while a UMG widget holds keyboard focus, are no longer handled by DreamGUI.
- When the player has DreamGUI focus or a Tab stop, `UDreamGameViewportClient` takes over Slate's own navigation (Tab, arrow keys) from the raw viewport, so Slate does not move focus into the UMG layer above.
- For the full configuration of input modes and keyboard character input see [Configuring keyboard character input and input modes](../start/keyboard-input.md); when combining the input settings of two UIs, use these boundaries as the reference.

This path does not put UMG into the DreamGUI tree and is not constrained by the Host's resolution or host size; it solves "who receives input when two interfaces are displayed at the same time".

<a id="limits"></a>

## Limits and failure modes

- **No mixed layout.** This is the bridge's core limitation, not a configuration option. Having UMG take part in DreamGUI layout containers, having DreamGUI widgets appear inside UMG, or having the two trees bind to each other are all beyond the Host's capability.
- **UMG assets cannot be converted.** `DreamUIConvertBlueprints` converts `UDreamWidgetBlueprint` built in the designer, not the engine's `UWidgetBlueprint`; UMG widgets, styles and bindings cannot become `.dui` directly. To use a UMG interface in DreamGUI, embedding through rendering is the only path; for conversion steps and applicable targets see [Converting a designer-built widget Blueprint to `.dui`](../authoring/convert-to-dui.md).
- **No world, no drawing.** In headless tests and designer previews that do not build a world, the Host exists but is an empty hole; do not take that as the UMG class failing to load. Check whether `GetHostedWidget()` is null and whether a world is available.
- **Pointer forwarding has ownership arbitration.** When multiple `UDreamUMGWidgetInteraction` components share a `VirtualUserIndex`, only one can occupy the virtual cursor at a time. For multiple independent pointers or split-screen players, configure different virtual user indices for them.
- **Performance and sharpness trade off through `ResolutionScale`.** Each Host is a render target; too high a resolution increases both GPU memory and compositing cost, too low turns blurry when the UI is scaled up or at high DPI. This property is not in the DreamGUI style sheet and has to be set per Host; recheck sharpness after changing screen DPI or display scale.
- **UMG's own behavior is not taken over by DreamGUI.** Animations, focus, input and layout inside the hosted widget follow UMG's rules; DreamGUI's Tab navigation, modality, popups and input modes do not automatically apply inside it. If widgets inside the Host need keyboard or text input, first confirm the input path per the Slate input source and input mode documentation.
- **Platform verification scope.** DreamGUI 1.1.0's release and verification target is Win64; UMG interop behavior is defined in the widget headers and the official manual, but has no separate cross-platform verification record; for platform boundaries see [Packaging, platforms and known limits](../troubleshooting/platforms.md).

<a id="umg-parity"></a>

## Relationship to UMGParity

Under `Resources/UMGParity/` there is one JSON comparison table per UMG class, recording how the same-named members of DreamGUI's own widget set relate to UMG's. Each row has exactly one conclusion:

- `adopt`: same name, same meaning;
- `map`: renamed or moved to another type on the DreamGUI side, with the target named;
- `reject`: deliberately absent on the DreamGUI side, with a structural reason given — for example, procedural rectangles have no material instance of their own, so `Border`'s `SetBrushFromMaterial` and similar functions are rejected.

Automated tests (`DreamGUI.UMGParity.*`) check these tables against UMG's own reflection in both directions, and this site's [API reference](../Reference/index.md) appends this comparison at the end of each class. It describes, **when rewriting a UMG-style interface with DreamGUI's own widgets**, which vocabulary maps and which APIs are intentionally left out; it is neither a converter nor does it change the behavior of the real UMG widget embedded by the Host. To keep a real UMG widget or its behavior, use `UDreamNativeWidgetHost`; to rewrite an interface with DreamGUI widgets, consult the comparison table and accept the differences marked `reject`. For the overall entry points to the widget library and styles see [The DreamUI control library](../authoring/controls.md) and [Control styles and style sheets](../authoring/styles.md).

<a id="verification"></a>

## Verification checklist

1. **The picture appears.** Enter PIE and confirm UMG content appears inside the Host's rectangle; if it is empty, check in order whether a world exists, whether `WidgetClass` is set, whether the Host's size is greater than 0, and whether it is clipped or covered by a parent.
2. **Size changes.** Adjust the outer DreamGUI layout or viewport aspect ratio, and confirm the UMG content rearranges at the new size after the host rectangle changes; it will not, and should not, enlarge the outer widget in return.
3. **Mouse interaction.** Click UMG buttons inside the Host, hover, drag and scroll lists, and confirm pointer input is forwarded to the UMG widget rather than only consumed by DreamGUI itself.
4. **Touch interaction.** On a device or input simulation with touch input, drag UMG's `ScrollBox` with a contact and confirm contacts are forwarded as independent pointers.
5. **Resolution.** Temporarily raise `ResolutionScale` from 1 to 2 and confirm the content gets sharper and cost rises; then restore it. Blurriness usually comes from insufficient resolution, not from DreamGUI's sampling mode.
6. **Multiple players and multiple hosts.** With split screen or multiplayer, verify Host ownership in each local player's own interface; when several Hosts share a `VirtualUserIndex`, confirm only one gets the virtual cursor.

When troubleshooting, turn on the `DreamGUI` and `DreamGUIEditor` log categories; for `.dui` compile diagnostics and general troubleshooting entry points see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md) and [Diagnostics](../diagnostics/index.md); for widget class properties and function signatures use the [API reference](../Reference/index.md).
