---
title: "Animation: tweens, timelines, motion and visual states"
description: "DreamGUI's motion system reference: DreamTween property tweens, UDreamWidgetAnimation and .dui timeline, the PlayAnimation entry points, UDreamMotion layout transitions, and visual states' state groups, transitions and bindings."
---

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

On classes whose hierarchy is provided by `.dui`, the animation editor can open file-owned animations like this and write edits back into the block: keyframe times, values, easings, event keys, `duration`, and adding or removing a track; tracks not touched keep their original text. Keys with custom tangents or stepped interpolation have no `.dui` spelling and are rejected; renaming an animation also requires editing the block directly. Classes without write-back capability open read-only. To hand ownership permanently to Sequencer (for example when custom tangents are needed), write the block as `timeline Name external`. For write-back details see [The designer and text editing](../authoring/designer.md).

<a id="material-tracks"></a>

### Animate material parameters

Assign a material, select the widget in Sequencer and choose **Add Track → Materials**. Choose the slot on the visual or behaviour, then add scalar, vector or colour parameters to the track. For a widget authored in `.dui`, use `timeline Name external` so Sequencer owns the material track.

| Component | Material to assign |
| --- | --- |
| Image | A material in the brush resource |
| Text, Texture, Sprite, PostProcessRenderElementText | `OverrideMaterial` |
| StaticMesh | `ReplaceMaterial` or the [mesh cache material](sprites-and-meshes.md#static-mesh-cache) |
| CanvasRenderTargetPreviewer, PostProcessRenderElement | `Material` |
| RetainerBox | `EffectMaterial` |

Playback creates a dynamic material instance or reuses the one the visual draws with. With **Restore State** enabled, stopping restores the previous material and parameter values. A mesh with no explicit override follows its cache again. For post-process visuals, leave the [capture texture and transform parameters](rendering.md#post-process-material) to the visual.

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

A `bool` value requires the group to have exactly two states: `false` selects the first, `true` the second. Names, strings or enums select by state name; when the object is missing or the value does not match, the first state is used. When every hop along the path can FieldNotify, changes update immediately and follow replaced objects; when it contains a member that does not broadcast changes, the control polls every frame while active. The host provides the declared viewmodel with `SetViewModel`; for declaration and binding rules see [Event routes, bindings and viewmodels](../authoring/bindings.md).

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

Next, see: for `.dui` timelines and other language structures see [Writing interfaces in .dui text](../authoring/dui.md); for State-related bindings and FieldNotify see [Event routes, bindings and viewmodels](../authoring/bindings.md); for project pause and time dilation settings see [Configuring Project Settings and default assets](../start/settings.md); for runtime diagnostic and log entry points see [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md).
