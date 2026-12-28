---
title: "Spatial UI, world space and screen markers"
description: "Putting the same DreamGUI widget tree into a level, onto an Actor or onto the screen: world widgets and two render backends, world raycast input, spatial anchors, interaction zones, layouts, callouts, Smart World, panel LOD and verification scope."
---

A DreamGUI world-space interface is not an off-screen image pasted onto a plane: a world widget still hosts the same widget tree, the root canvas selects the world-space render mode, and hit testing follows real geometry. Screen-space markers, by contrast, project a world point onto the owning player's screen every frame, keeping screen size. This page starts by dragging a widget Blueprint into a level and covers render backends, input, anchors, interaction zones, layouts, callouts, Smart World and LOD in turn, ending with screen markers and verification scope.

Runtime modules this page involves: world widgets and screen markers are in `DreamGUI`; spatial interaction, anchors, layouts, callouts, Smart World, `UDreamWorldBatch` and `UDreamWorldInstancesComponent` are in `DreamGUIExtensions`; the world raycaster is in `DreamGUIInput`. When C++ uses the corresponding types, add the module to the project's `Build.cs`; for the module reference see [Installing the plugin and configuring your project](../start/install.md).

<a id="place-in-a-level"></a>

## Putting the interface in a level

Two approaches give the same result: drag a widget Blueprint from the Content Browser into a level, or place a **DreamUI World Widget Actor** from Place Actors. Both give you an `ADreamWorldWidgetActor` whose only root component is `UDreamWorldWidgetComponent` (called **DreamUI World Widget** in the component list). This component can also be added to any Actor and moved, rotated and attached like an ordinary scene component.

The component hosts the tree but does not rewrite it: the tree is instantiated from `WidgetClass`, the settings on the widget Blueprint's own root canvas are kept as they are, and a canvas is added if there is none; the component only writes the render mode, sort order and trace channel onto the root canvas. Except that changing `WidgetClass` rebuilds the tree, the other properties are live: changing size, pivot, backend or sort order re-applies to the already loaded tree.

| Property | Default | Purpose |
| --- | --- | --- |
| `WidgetClass` | empty | Widget Blueprint to instantiate; only changing it rebuilds the tree |
| `Backend` | `DreamUIRenderer` | Which backend draws it, see the next section |
| `bUseDesignSize` | on | Use the canvas size the widget Blueprint was designed at |
| `DrawSize` | `(1920, 1080)` | Root component size in world units when design size is off |
| `Pivot` | `(0.5, 0.5)` | Where the component origin sits on the rectangle; `(0.5, 0.5)` centers the panel on the Actor |
| `SortOrder` | `0` | Draw order among world-space canvases, written onto the root canvas |
| `TraceChannel` | `TraceTypeQuery1` (Visibility) | The channel the world raycaster must match, and the channel used for occlusion traces |

Runtime entry points are `SetWidgetClass`, `SetBackend`, `SetUseDesignSize`, `SetDrawSize` (gives an explicit size and turns design size off), `SetPivot`, `SetSortOrder`, `SetTraceChannel`; `GetDrawSize` returns the size the root component actually gets.

**The root node must fill the user widget.** `Pivot` and the size apply to the user widget of that class, not to the `.dui` root node itself. If the root node also has a fixed `SizeDelta` and `Pivot`, it is placed a second time inside the user widget, and the whole panel ends up offset from the Actor. A page for a world widget should write its root with anchors `(0, 0)` to `(1, 1)` and `SizeDelta = (0, 0)`:

```dui
Widget Root {
    AnchorData.AnchorMin = (0, 0)
    AnchorData.AnchorMax = (1, 1)
    AnchorData.SizeDelta = (0, 0)
    // ...
}
```

Design size is on by default because a screen canvas stretches to the viewport, while a world panel has no viewport to stretch to; the size selected at design time is the only justified size, and only by using it does the panel land in the level as it looked in the designer. That design size is saved in the generated widget class and is kept in the baked version too.

You can also do it entirely in code: first create a root node with a `UDreamCanvas` using `UDreamUIBPLibrary::ConstructWidget`, set the canvas render mode, then attach it to a scene component with `AttachWidgetToSceneComponent`. The root node must have a canvas and no parent; otherwise the call returns `false` without making any changes. An unattached root is neither drawn nor hit-tested.

`ADreamWorldWidgetActor` can be possessed by a Level Sequence, and `WidgetOpacity`, `WidgetOffset` and `bWidgetVisible` on the component can all be keyframed; animations inside the tree go through the widget's own animation entry points, see [Animation: tweens, timelines, motion and visual states](../features/animation.md).

<a id="render-backends"></a>

## The two render backends

`Backend` (`EDreamWorldWidgetBackend`) corresponds to the two render modes of the root canvas:

| Backend | Canvas render mode | Characteristics |
| --- | --- | --- |
| `DreamUIRenderer` | `WorldSpace_DreamUI` | DreamGUI's own renderer: drawn by the view extension after the scene, sorted in DreamUI's order. Sharper text, precise draw order; does not take part in scene lighting or post-processing |
| `UERenderer` | `WorldSpace` | The canvas as an ordinary scene primitive: takes part in lighting, shadows, fog, depth and occlusion, sorted by translucency rules, post-processing applies |

With `DreamUIRenderer`, `BlendDepth` on the root canvas decides how much scene depth occludes it: `0` occluded by scene depth, `1` fully visible, `0.5` translucent; `DepthFade` adds a depth fade on top. World-space canvases are drawn in the pass of the shared render graph, with drawing work dispatched to worker threads.

With `UERenderer`, effects degrade by the engine renderer's rules: background effects and post-process elements are not drawn; of the 27 blend modes, only the six hardware modes that do not read what is behind them work as-is, while the rest draw as `Normal` and log a warning naming the canvas; layer groups draw as pass-through; custom materials keep DreamGUI's clipping, masks and fading only through `MF_DreamUI_Shade`. Designer and level editor previews use DreamGUI's own renderer. The complete list is authoritative in [Rendering, blending, masks, gradients and effects](../features/rendering.md).

<a id="world-space-input"></a>

## World-space input

Pressing Play lets you click buttons in world panels without adding an interaction component to each panel. The component's `BeginPlay` ensures one event system and one `UDreamWorldSpaceRaycaster` per local player: the event system is spawned from `UDreamGUISettings::EventSystemActorClass`, and the raycaster lives on a temporary Actor `DreamInteractionHost_P%d` (`UDreamUIInputSubsystem::EnsureInteractionForPlayer`).

There is **one raycaster per player**, not one per panel: the ray aims from that player's view, and it queries the manager for world-space roots whose `TraceChannel` matches its own. Adding, moving or destroying panels does not require notifying it.

| Raycaster property | Default | Purpose |
| --- | --- | --- |
| `PointerSource` | `Mouse` | `Mouse` fires from the pointer's screen position (mouse, touch, virtual cursor); `ScreenCenter` fires from the exact center of that player's viewport, suited to a first-person crosshair |
| `bOccludeByWorld` | on | Solid geometry blocks clicks just as it blocks line traces |
| `TraceChannel` | Visibility | Hits only world-space roots on the same channel; when occlusion is on, also the channel for the occlusion trace |
| `RayLength` | `100000` | Ray length |
| `DragThreshold` | `5` | Drag threshold, computed in the target's local space |
| `bHoldToDrag` / `HoldToDragTime` | off / `0.5` | Whether dragging requires holding first, and for how long |

Place a custom raycaster with the same `UserIndex` on any Actor and the system will not stack another one — it checks "does one already exist", regardless of whether the plugin created it. That is how you can substitute your own pointer source, ray length, occlusion or drag behavior.

**Occlusion by the world.** With `bOccludeByWorld` on, each pointer does one single line trace per frame along the ray used to hit-test panels, on `TraceChannel`. If an object in front has no widget but is closer, panels behind it receive no pointer; the hit Actor receives pointer events such as enter, leave, press, release, click, double-click, long-press and scroll, and its components can also implement the pointer interface to receive events. `UDreamUIRenderTargetInteraction` on a render-target surface relies on this trace to get the pointer. A wall that implements no interface is just an occluder.

What blocks: a static mesh component's default `BlockAllDynamic` and a placed static mesh Actor's default `BlockAll` both block. What does not: Pawn capsules and character meshes (the engine's Pawn, CharacterMesh and Spectator profiles ignore Visibility), triggers, and bare box, sphere and capsule components (default `OverlapAllDynamic`, and this is a single line trace, so overlap does not count as occlusion). The raycaster's own Actor is skipped; if another primitive around the camera blocks this channel, it is hit at distance zero, making all world panels unclickable — then either attach the raycaster to that Pawn or make the Pawn ignore this channel. Turning occlusion off lets the pointer click through walls onto panels the player cannot see, and also misses render-target surfaces; if you do not need it, uncheck it on the raycaster or call `SetOccludeByWorld(false)` for the player, at the cost of one fewer trace per pointer per frame.

The pointed-at Actor and its components implementing the pointer interface receive events (`FDreamUIPointerWorldTarget`). For moving objects such as doors and handles, it suits better to bind interaction to the Actor or component than to leave a panel in place.

<a id="spatial-anchors"></a>

## Spatial anchors and surface picking

`FDreamSpatialAnchor` describes what a panel is attached to, where, and which way it faces. It is saved with the panel, and each time the target moves it is resolved again with **Resolve Anchor** (using the Actor root component) or **Resolve Actor Anchor**; from C++, include `Extensions/DreamSpatialAnchor.h` from `DreamGUIExtensions` and call `Anchor.Resolve(Target, World)`, using the result only when it returns `true`.

| Attachment | Target and input | What it follows |
| --- | --- | --- |
| Component | Any scene component; an empty `SocketName` means a local point, or a socket or bone name can be given | The component or socket transform, including scale |
| Spline | A spline component and `SplineDistance` in centimeters | A tangent frame clamped to both ends of the spline; the point's scale is ignored |
| Triangle | A component and three local positions `LocalA`, `LocalB`, `LocalC` | A rigid copy of the selected face |
| Static mesh triangle | A static mesh component, `LODIndex`, `TriangleIndex` | Three positions read from the requested render LOD |
| Skinned triangle | A skinned mesh component and the same two indices | Three vertices skinned on the CPU at the current bone pose |

Triangle mode uses barycentric coordinates `Barycentric` in A, B, C order, weights non-negative and summing to 1, for example `(0.5, 0.5, 0)` is the midpoint of AB. Triangle 7 of a render LOD uses entries 21, 22 and 23 of the index buffer; changing the asset, topology or LOD changes the meaning of the same index, so pin the LOD.

The panel front is local −X; on a triangle it faces the winding normal, reversed with `bFlipNormal` on. Local +Y runs along AB; the frame is built from the transformed edges, and the normal stays perpendicular even when the component is non-uniformly scaled. Triangle offsets are in world centimeters and unaffected by mesh scale; setting `LocalPosition.X` to `-1` gives a 1 cm gap. `LocalRotation` and `Scale3D` take effect in the attachment frame. `Anchor.SetFromWorld(Target, World)` keeps the attachment and only updates the three offset fields.

**Picking a surface with a pointer or aim ray.** In Blueprint, create a **Dream Spatial Surface Snapshot** (`UDreamSpatialSurfaceSnapshot`) with **Construct Object from Class** and keep it. For a rigid mesh call **Build Static Mesh** once; for a procedural mesh pass the component's local positions and zero-based index triples to **Build Triangles**, with an optional integer label per triple. Then unproject the player pointer, or use the controller's aim position and direction, and call **Trace** (component, world origin, world direction, maximum distance). On success, keep the returned anchor; the nearest face wins from either side, the panel faces the ray origin, and the result includes the label, original triangle index, weights, local point, world point, normal and distance. Occlusion has to be tested separately against other objects. Resolve the anchor again after the target moves; only rebuild the snapshot and pick again when the geometry changes, and when a rebuild fails keep the last usable snapshot. For an occasional pick, **Trace Static Mesh** does it in one step. Both traces return a rigid **Triangle** anchor; to resample the static render buffer on every resolve, change the return mode to **Static Mesh Triangle**. The caller maintains the mapping from procedural snapshot source indices to render triangles.

If gameplay logic already holds a blocking `FHitResult`, use **Anchor From Hit** and resolve against the hit component; it keeps the impact point and surface normal relative to the hit bone or component; a start point inside geometry or a missing normal fails. The collision face number may differ from the render triangle index; this path does not store it.

A custom panel can use the result directly:

```cpp
FDreamSpatialAnchor Pick;
FDreamSpatialHit Hit;
if (Snapshot->Trace(Target, Origin, Direction, 1500., Pick, Hit))
{
    Pick.LocalPosition.X = -1.; // 1 cm 间隙
    FTransform World;
    if (Pick.Resolve(Target, World))
    {
        Panel->SetWorldTransform(World);
    }
}
```

**Data and timing.** These APIs run on the game thread; skeletal targets must be resolved after the pose updates, and for moving characters a socket or bone is easiest. Skinned triangles are computed from bone weights only and do not include cloth, morph targets, material displacement or GPU deformers. Static snapshots and live mesh triangles require **Allow CPU Access** enabled on the mesh or the requested LOD, and the requested LOD must be resident with readable positions, indices and any needed skin weights; while compiling, streaming or missing buffers the functions return `false` and do not force a GPU readback or change CPU access settings. Static mesh picking reads the render index buffer available on the CPU, which under Nanite may be the fallback mesh; instanced mesh components and spline mesh components require the caller to supply transformed triangles itself. Invalid targets, missing sockets, singular transforms, empty splines or degenerate triangles all make resolving fail; on C++ resolve failure the previous output is kept, and the caller decides whether to hide the panel or retry next time.

<a id="spatial-interaction-zones"></a>

## Spatial interaction zones: a set of clickable panels on one Actor

A power button on a machine, a monitor made in `.dui`, and a painted menu on the casing are each separately clickable panels. **Dream Spatial Interaction** (`UDreamSpatialInteractionComponent`) puts these zones on one Actor and creates a world widget for each zone at runtime; zone settings and widget classes are saved in the level.

1. Add **Dream Spatial Interaction** to the Actor. To follow a particular mesh, attach it under that mesh or explicitly set **Target Component**; with neither, the Actor's root component is used, falling back to the component itself.
2. Add a **Zones** entry. Set **Id** to `Power`, **Label** to `Start`, **Action** to `StartMotor`. Each zone's ID must be unique and non-empty; for the same ID only the first valid entry owns the panel.
3. Set **Size** to `(200, 64)` and **Anchor → Scale 3D** to `(0.1, 0.1, 0.1)`; with parent scale 1, this is a 20 × 6.4 cm button. The zone's center is the anchor: local +Y is right, +Z is up, −X faces the viewer. Place it slightly outside the surface; for a switch on a handle, fill its socket or bone name in the anchor.
4. With **Widget Class** empty the built-in button is used, **Color** is its background color, and **Label Font** is used for the built-in label and menu rows; the font must cover every language you ship. Keep labels short; long titles get an ellipsis. For a full widget, pick a compiled DreamGUI widget Blueprint in **Widget Class** (including one with a `.dui` source); make its content root fill, get the instance with **Get Zone Widget**, cast to that class and update its text, color and child events.
5. Bind **On Zone Activated**, branch on the action name to start the motor, then update the zone with **Set Zone Appearance** using the new label and color. When Action is empty, the zone ID is used by default.

The zone root receives events, including events bubbling up from child widgets; a child widget that consumes the click can handle its own command without triggering the zone. To offer options, set **Context Actions** (each with an ID, localized label and color). Right-click, hold, or call **Show Zone Context** to open the menu; **Context on Left** makes it open on the left (local −Y), **Context Close Label** changes the final Close row. The menu closes before `On Context Action`, so the handler can open the next menu.

| Event | Payload |
| --- | --- |
| `On Zone Hover Changed` | Zone ID, enter/exit flag, pointer data |
| `On Zone Activated` | Zone ID, primary action name, pointer data |
| `On Zone Held` | Zone ID, primary action name, pointer data when the input user's long-press threshold is reached |
| `On Context Action` | Zone ID, chosen action (ID, label, linear color), pointer data |

A drag that has already started prevents a long press; releasing after a long press does not trigger the primary action again. To open the same menu on bare geometry, do a gameplay trace and pass the blocking hit and options to **Show Context at Hit**; this menu reports an empty zone ID, follows the hit component or bone, faces along the impact normal, and starts 0.5 cm outside the surface. **Surface Menu Scale** sets centimeters per design unit. A missing target, a start point inside geometry, an invalid normal or no usable ID among the options fails without replacing the existing menu. Each component has only one menu; close it explicitly with **Dismiss Context**.

Runtime entry points (from C++, include `Extensions/DreamSpatialInteractionComponent.h`): **Upsert Zone** adds or replaces by ID; **Remove Zone** releases the panel; **Set Zone Enabled** keeps the panel visible but disables its input; **Set Zones Visible** hides or shows the whole set, closing any open menu when hiding. The component resolves anchors after the physics update; a missing socket or unavailable surface hides the panel until resolving succeeds again. Changing an anchor directly takes effect on the next tick; **Set Zone World Transform** converts a world pose back into the existing attachment and updates the active panel. After changing the Zones array, widget class, label or font directly, call **Refresh Zones**: it keeps existing instances whose ID and class both match, closes zone menus, and merges nested refresh requests into the next tick. Deactivation and destruction release the spawned panels; a dedicated server creates no panels.

**Hit Test Zones** returns the nearest enabled, visible rectangle within the given centimeter range along a world ray; it ignores scene occlusion and child visual shapes. Pointer dispatch still goes through the regular DreamGUI world raycaster, and mesh triangle picking uses the surface snapshot above. Each zone owns one world canvas; for large amounts of passive markers see Smart World below, and for layouts see Spatial layouts.

<a id="spatial-designer"></a>

## 3D Designer: placing interaction zones in a level

Open **Window → DreamGUI 3D Designer** and, in a non-play mode, select an unlocked, editable Actor with a root component; this tab edits level instances, and changes are kept only when you save the level. It is only available in the level editor; it does not enter editing in PIE, when the selected Actor is not editable, or when the level is locked; components inherited from a parent Blueprint with *Editable When Inherited* off stay read-only and have to be changed in the parent Blueprint.

| Operation | Result |
| --- | --- |
| **+ Interaction** | Attaches a spatial interaction component with one zone to the selected mesh Actor; the new zone starts at the target origin; open **X-ray** when the mesh hides it |
| **+ Zone** / **Duplicate** / **Remove** | Adds a zone; duplicates settings with a new ID, offset along the right edge; removes an array entry |
| Click a zone in the viewport, or pick by ID from the component menu; press **F** | Selects the zone, its outline turns gold, and a short center line points outside the front (local −X) |
| **Ctrl-click** a visible surface | Traces the Visibility channel with complex collision, places the zone 1 cm above the surface, and updates the anchor offset; clicking another Actor does not change the parent |
| **Ctrl-Shift-click** | Picks a triangle on the target static mesh's CPU-readable render LOD 0 and saves the three local vertices and barycentric position; this rigid anchor follows the mesh and needs no collision |
| **W** / **E** / **R**, **Duplicate** | Translate, rotate, scale; local Y is width, Z is height. The gizmo edits the anchor, so zones follow when the Actor moves |
| **Zone preview** | Views a temporary preview of the selected button or specified widget class in the level; pointer routing, actions and occlusion still have to be verified in Play |
| **Arrange all zones** | Choose a layout and adjust settings; **Preview** draws guide lines, **Clear preview** removes them, **Apply to all** replaces all anchors in one undo transaction |
| **Edit component** / **Open Widget** | Edits the world widget component's properties; opens the specified widget Blueprint in the widget designer. Native widgets and the built-in zone button have no Blueprint to open |

A zone's target is determined in the order **Target Component** → the component's attached parent → the Actor's root component → the component itself, and all zones share this target; for a second target use another interaction component. Empty IDs, duplicate IDs and unresolvable anchors should be fixed before Play. **Labels** shows the name, scaled size and camera distance, and **X-ray** lets you see and pick outlines through geometry; both only affect the editor display and do not change game rendering or input. When the component is created or assigned by a construction script, change the script, or the editor changes will be overwritten on the next rebuild.

<a id="spatial-layouts"></a>

## Spatial layouts

Arrange a set of zones along a grid, an arc, a sphere, a helix, a spline or a mesh surface. Blueprint nodes are under **DreamGUI → Spatial → Layout**; from C++, include `Extensions/DreamSpatialLayout.h` from `DreamGUIExtensions`; the core is `UDreamSpatialLayoutLibrary::ComputeSpatialLayout` (positions only) and `ApplySpatialLayout` (writes anchors and refreshes components). Layouts process zones in the order of the component's existing `Zones` array, including disabled zones; every zone needs a unique non-empty ID. A successful apply replaces all anchors while keeping each zone's world scale, size, ID, widget, label, color, action and enabled state; old socket, bone and surface bindings are replaced.

The panel front is −X, right is +Y, up is +Z. **Flip Facing** flips around the panel's own up axis. Except for Spline, **Center** is a centimeter offset along the resolved target's unscaled axes, and **Rotation** rotates the layout around that center. Radii and spacing are in world centimeters even when the target is scaled; spacing is center-to-center distance, so leave room for the scaled zone width and height.

| Layout | Placement and facing |
| --- | --- |
| Grid | Rows go down −Z, columns along +Y; Spacing X / Y are the two pitches; a shorter last row is centered |
| Radial | A vertical menu in the YZ plane; 0° is +Y, 90° is +Z; all panels face −X |
| Cylinder | Each row wraps around the Z axis from +X toward +Y; panels face the axis; Spacing Y is the row pitch |
| Sphere | Each row unwraps around the equator within the given Latitude Span, and horizontally across the arc inside a row; panels face the center |
| Helix | Panels face the Z axis and rise by Spacing Y per step; a 720° sweep forms two turns, with ends at different heights |
| Spline | Sampled along the spline by distance; panel right follows the tangent; Center offsets each point in the spline's coordinate frame, Rotation adjusts the panel locally |
| Mesh Surface | Projects along the mesh body's +X; panels face the incoming ray and follow the surface normal |

When **Columns** is 0, Grid, Mesh Surface and Sphere use the ceiling of the square root of the zone count, and Cylinder defaults to one row. Each curved row spreads its entries evenly over the arc; a negative sweep reverses the order. An open arc includes both endpoints, and with a single entry it is placed at the midpoint; full circles and closed splines omit the duplicate endpoint. For a Sphere with multiple rows, the latitude span should be strictly between 0° and 180°.

To attach to a spline, set the interaction component's **Target Component** to the spline, and the anchors stay at their sample distances; the spline needs at least two points and a positive length, and re-apply after changing its length. To attach to a rigid surface, set **Target Component** to the static mesh component; projection runs along the mesh body's +X, adjust **Projection Range** and **Surface Offset** (default 1 cm gap) as needed. Without a **Surface Snapshot** set, each layout reads the resident, CPU-accessible LOD 0, and cooked builds need **Allow CPU Access** enabled on the mesh. Provide procedural surfaces with **Build Triangles** or **Build Static Mesh** of `UDreamSpatialSurfaceSnapshot`, then set **Surface Snapshot** to it; when the snapshot is relative to another mesh component, provide **Surface** as well. Rebuild the snapshot and re-apply after changing geometry. An explicitly specified spline or surface takes precedence; otherwise the first compatible component on the target or owner is used, and with multiple candidates the source should be set explicitly. A surface hit stores three local triangle positions and barycentric weights and follows the component's rigid motion.

Both `ComputeSpatialLayout` and `ApplySpatialLayout` must be called on the game thread and support 1–4096 zones. Every old anchor must resolve in order to keep its scale; invalid settings, an unavailable source or any single missed projection leaves all anchors unchanged; a failed C++ preview also keeps the previous output. Editor operations start an `FScopedTransaction`, call `Modify()` on the transactional component before applying, cancel the transaction on failure and notify the editor that `Zones` changed on success.

```cpp
FDreamSpatialLayoutSettings Settings;
Settings.Layout = EDreamSpatialLayout::Cylinder;
Settings.Radius = 480.;
Settings.StartAngle = -60.;
Settings.SweepAngle = 120.;
FString Error;
if (!UDreamSpatialLayoutLibrary::ApplySpatialLayout(Menu, Settings, Error))
{
    // 所有锚点保持不变；Error 形如 "Zone [3] ..."
}
```

In 3D Designer this flow corresponds to **Arrange all zones**: choose a layout, look at the green guide lines, then apply them all. The seven shapes correspond to `EDreamSpatialLayout` in the source, and parameter names match the Blueprint nodes.

<a id="object-inspection"></a>

## Object inspection: surface picking and ring menus

A pointer can start on a rigid mesh, open a ring menu there, and then interact with the menu through the regular world raycaster. These helpers need no physics body or render target; from C++, add `DreamGUIExtensions` as a dependency:

- **Surface picking**: `FDreamSurfacePicker` (`Extensions/DreamSurfacePicker.h`) is built from local positions, triangle indices and an optional integer label, and can include occluders such as windows. Trace with the current component transform, find the nearest face across components, then choose an action. Rebuild the snapshot when the local geometry changes; rigid motion only updates the transform.
- **Pose facing a view**: `FDreamWorldGuide::FacePoint` (`Extensions/DreamWorldGuide.h`) leaves spacing along the view direction and gives a view-aligned pose; focal length is in design units, keeping a constant apparent size. In stereo mode both eyes share one head pose; it returns `false` when the point is behind the view, and visibility, closing and occlusion are up to the caller.
- **Dimension guides**: append line segments, arcs and ticks to `FDreamWorldGuide`, then hand `GetItems()` to `UDreamWorldBatch`. These are non-interactive quads in the local Y/Z plane; new guides start at ID 0 by default unless a different start ID is given. When replacing contents with fewer items, clear the existing batch first.
- **Staggered ring menu**: `DreamGUIControls`' `FDreamRingReveal` (`Controls/DreamRingReveal.h`) drives `Phase` from 0 to 1 with `Apply(Menu, Phase, FirstIndex)`; when closing, reverse the phase using the selected index so that sector disappears last. It animates the render scale and opacity of the built-in sectors. Keep the parent panel non-raycastable until showing completes, and disable it during closing; the menu's own Open/Close still handles focus and the whole ring animation.

```cpp
FDreamSurfaceHit Hit;
if (Picker.Trace(RayOrigin, RayDirection, ComponentTransform, 5000., Hit))
{
    // Hit.Distance 是世界单位，即使组件有非均匀缩放
    const FVector Anchor = ComponentTransform.TransformPosition(Hit.LocalPoint);
    FTransform Facing;
    if (FDreamWorldGuide::FacePoint(Eye, CameraRotation, Anchor, FocalUnits, 8., Facing))
    {
        MenuMount->SetWorldTransform(Facing);
    }
}
```

<a id="spatial-callouts"></a>

## Spatial callouts: label avoidance and leader lines

`UDreamSpatialCalloutSolver` handles a batch of projected points in the same view, such as parts of an exploded-view model. The caller supplies which targets are visible, measured label sizes, occlusion results and target groups; the solver returns label rectangles and leader line geometry, while the label widgets, text and interaction remain your responsibility. Its job is to keep labels out of each other's way and off reserved screen areas, and to place them around the main panel. When you only need passive markers with automatic projection and page pooling, use the screen-space markers below.

Setup order in Blueprint:

1. Create a **Dream Spatial Callout Solver** with **Construct Object from Class** and keep it with the view; one per local player.
2. On the player's screen root canvas, call **Project World to Anchored Position** (`UDreamCanvas::ProjectWorldToAnchoredPosition`) for each target, skipping failed projections (including points behind the camera). A successful position is in canvas units, measured from the center with Y up; give each point a stable integer `Id` and a `Size` large enough for the final label (including the cluster count).
3. Build `SafeRect` with **Make Box 2D**. For example, for a centered 1920 × 1080 canvas with a 24-unit margin, use minimum `(-936, -516)` and maximum `(936, 516)`; add existing panels to `Reserved` with the same coordinates. Update both when the view changes.
4. Each view passes the arrays, settings and frame time in seconds to **Solve** once; for each returned `Id`, set the center-anchored widget's anchored position to `Center`, apply `Size` and `Opacity`, and show it when `Count > 1`; hide widgets whose IDs are not in the result.
5. Draw leader lines behind the labels with `UDreamWorldBatch`: call **Make Leader Items** with a positive thickness, visible shading, zero origin and **Flip Y** off; when items decrease, call **Clear Items** before **Set Items**. The batch updates matching IDs and keeps missing IDs until you remove them. If the source coordinates are top-left, Y down, keep the solver input in that space and use half the canvas size as `Origin` with `bFlipY` on when drawing the batch.

Placement rules:

- Larger `Priority` wins, then smaller `Id`; for duplicate IDs, the first entry meeting the conditions in that order wins, and ties follow input order. Raise the priority of a selected item to protect its space.
- The preferred position is `Anchor + PreferredOffset`; the solver tries mirrored offsets and nearby positions to keep each rectangle inside `SafeRect` and away from its own anchor. `Padding` separates labels from reserved areas. Shrinking `SafeRect` gives the outer margin.
- A label already placed first tries its previous position relative to the current anchor. `Response` controls exponential smoothing of center and opacity; 0 is immediate motion; on collision the damped position jumps straight to the unoccluded target position. Call **Reset** on a camera cut.
- Each label tests at most 16 positions; if none fits, it is dropped. The solver uses a spatial grid to restrict rectangle checks to nearby occupants, and tests larger reserved panels separately. Leader lines run from `Anchor` through `Elbow` to `Port` on the label boundary and may cross other leader lines or reserved areas; draw them behind labels and panels.

| Setting | Effect |
| --- | --- |
| `bClampOffscreen` | Intersects the ray from the safe center to the projected point with the safe edge and sets `bOffscreen`; when off, off-screen targets are dropped |
| `CompactDistance` / `CompactSize` / `bCompact` | At or beyond that distance uses `CompactSize`; `bCompact` switches the widget to an icon or short text; 0 keeps full detail |
| `MaxDistance` / `FadeDistance` | Fades out over the last `FadeDistance` units and drops the label at `MaxDistance`; when the maximum is 0 both are off |
| `OccludedOpacity` / `bDashOccluded` | Multiplies opacity when `bOccluded` is true in the input, and can make the leader line dashed; targets with opacity 0 are removed before packing |
| `ClusterRadius` | A positive radius in design units that merges targets in the same non-empty `Group` whose display anchors fall within it into the first placed representative; the representative keeps its own data and members do not extend the radius, so clusters may split when the view moves; to show a member separately, clear its `Group` before solving |

In C++, add `DreamGUIExtensions` as a dependency, include `Extensions/DreamSpatialCallouts.h`, and keep `UPROPERTY(Transient) TObjectPtr<UDreamSpatialCalloutSolver> Solver` on the view owner, created with `NewObject` when creating the view. `FDreamSpatialCallout::AppendLeader(Guide, Thickness, Color)` applies the placement opacity to the lines; apply label opacity separately. For dense views, read `GetLastOverlapTests()` to see the number of exact rectangle comparisons in the last solve. The automation filter `DreamGUI.Spatial.Callouts` covers packing, clustering, motion, edge projection, leader line geometry and sparse layouts.

<a id="smart-world"></a>

## Smart World: switching many markers between widgets, batches and instances

A patrol might have thousands of health bars, with only a few nearby targets needing names and buttons. **Dream Smart World Component** (`UDreamSmartWorldComponent`) evaluates these markers together every tick and switches between three representations by distance while keeping the identity of each marker. LOD for a single panel is handled by the world widget's World LOD, see the next section.

1. Give each target a stable integer `Marker.Id` and key gameplay state by it; renderer indices and active widgets may change after any evaluation.
2. Submit with **Set Item** or **Set Items** using **Dream Smart World Item**, in the component's local space. The marker center is the transform origin, width runs along Y, height along Z, and the front points −X; rotation and scale (including any billboarding behavior) are supplied by the caller.
3. Set **Allow Instances** only when the built-in opaque look is acceptable; otherwise distant markers stay in the shared canvas. For a custom **Widget Class**, enable **Allow Widget Summary** only when a simple bar or icon conveys the information well enough.
4. Modify an existing marker with **Set Progress**, **Set Item Transform** or **Set Item** again; the last valid value wins; invalid sizes, transforms or non-finite values keep the previous record. **Remove Item** immediately disables a key; **Clear Items** also releases pooled and shared presenters.

```cpp
FDreamSmartWorldItem Contact;
Contact.Marker.Id = 42;
Contact.Marker.LocalTransform.SetTranslation(FVector(600., 30., 180.));
Contact.Marker.Size = FVector2D(100., 8.);
Contact.Marker.Progress = 0.72f;
Contact.bAllowInstances = true;
Markers->SetItem(Contact);

// 受伤时
Markers->SetProgress(42, 0.45f);
```

The default tick runs in Post Update Work and takes the nearest local camera origin (including split screen and stereo eyes); distances are in world units and measured to the marker center. Missing or incomplete perspective data requests full detail but is still bound by the budget. For manual scheduling, disable component tick and call **Refresh** after moving the camera, or call **Refresh For Views** with all relevant world-space origins; an empty list is handled like a missing camera. The component does no line tracing and no gameplay culling; when gameplay logic or occlusion queries decide a marker should disappear, set **Visible** on its record.

| Distance increasing (default) | Requested representation | What is drawn |
| --- | --- | --- |
| Not over `1000` | Widget | A world widget with its own canvas and user widget tree |
| Over `1000`, not over `3000` | Batch | One shared visual for passive bars and icons |
| Over `3000` and instances allowed | Instance | UE instanced meshes for tracks, non-empty fills and icons |

The 10% hysteresis means returning has to cross 2700 and 900 respectively. Distance is independent of the representation kept after the budget; distant records do not oscillate because nearby targets borrowed a slot. **Batch Distance** is clamped to be no smaller than **Full Distance**. **Full Budget** defaults to 24; locked or required widgets take slots first and can exceed the budget. Optional slots go first to the highest `Priority`, then the shortest distance, then the smallest ID; nearby targets that do not get one keep a batch summary. The built-in presenter pool holds 8 by default and suppresses rendering and input before rebinding; custom trees are destroyed when demoting and rebuilt when promoting.

**Keeping interaction and appearance.** Focus, hover, press or drag on an active root keeps it even if visibility changes; before scripted interaction use **Set Interaction Lock** and release it afterwards; call **Refresh** before immediate hit testing; explicit removal and detach always take precedence. **Requires Input**, **Requires Material**, **Requires Clip**, **Requires Order** and any non-zero **Sort Order** require using a widget; custom widgets conservatively start as widgets even without these flags. These flags describe requirements: project widgets carry their own material, input behavior and clipping, which a passive summary cannot interleave with a single widget, nor keep private clipping or accept input. For custom trees, read **Get Full Widget** by ID after evaluation; rebind data if the returned root changes; the root's size is `Marker.Size`. Built-in widgets bind progress, tint and UV automatically — treat them as component-owned subtrees. **Set Atlas** takes a texture and the white block UVs of the solid bar geometry; atlas icons and translucent colors stay on the canvas. Built-in instance meshes use only three fixed colors; do not enable instances when exact tint matters. Missing instance streaming falls back to the shared batch. Edits must be on the game thread outside refresh or detach callbacks; reentrant modification is rejected. Hiding the component, unregistering or ending play releases all presenters; records are kept until the next visible refresh.

**Inspecting the result.** **Get Path** describes the last submission for an ID; unknown and hidden IDs both report Hidden, use **Get Item** to tell them apart. **Get Last Stats** reports one completed evaluation: Items / Locked / Forced Full / Budget Demotions / Instance Fallbacks / Transitions / Created / Reused / Pooled. From C++, `GetBatch()->GetBatchStats()` and `GetInstances()->GetInstanceStats()` are also available; these counts are game-thread records and submissions, and actual draw calls and timings have to be read from a GPU capture. The editor automation filter `DreamGUI.SmartWorld.` covers migration, pointer capture, pooling, a 5000-record workload and a single sparse fill edit.

<a id="world-lod-and-performance"></a>

## Panel LOD and the cost of large amounts of world UI

Pick the representation first: world widgets for a small number of interactive page trees; World LOD on panels that only need detail up close; `UDreamWorldBatch` for dense bars or atlas icons; managed markers for labels of fixed screen size; XR surfaces for curved dashboards that rarely change. No single representation suits everything; when mixing, split them by their clipping, input and draw order boundaries.

World widgets update at full speed by default. After you turn on **World LOD Settings** (`FDreamWorldLODSettings`) for a panel, it checks all local views, including both eyes, before the manager polls bindings; a view without usable perspective data makes it stay at full detail; current focus, hover, press or drag, as well as `SetWorldInteractionPriority(true)` (set before scripted interaction and released afterwards), also request full detail.

| Setting | Default | Meaning |
| --- | --- | --- |
| `bEnabled` | off | World LOD is off by default on existing panels |
| `bSleepOutsideView` | on | Whether it may sleep outside all local views; turn off for panels shown only in scene captures |
| `ReducedDistance` | `1500` | Beyond this distance it is reduced (measured to the bounding sphere's near edge); 0 turns the distance threshold off |
| `ReducedBelowDegrees` | `3` | Reduced when the angular size is below this; 0 turns the angle threshold off |
| `SleepDistance` / `SleepBelowDegrees` | `0` / `0` | Sleep thresholds; off by default |
| `Hysteresis` | `0.1` | 10% hysteresis to avoid flipping back and forth at boundaries |
| `SleepDelay` | `0.2` s | How long after leaving all views it sleeps |
| `ReducedRefreshInterval` | `0.1` s | Refresh interval in the reduced state |
| `BoundsPadding` | `5` cm | Bounding box margin for children extending out of bounds, effects and tracked motion |

Distance is measured to the near edge of the root bounding sphere, and angle uses its diameter in degrees; hitting either threshold demotes the panel; the nearest relevant view decides the level. The work done in the three states — full, reduced and sleeping:

| State | Drawing and input | Scheduled work |
| --- | --- | --- |
| Full | Author-set settings | Normal polling, one content callback per UI tick |
| Reduced | Author-set settings | Refresh on entering and after `ReducedRefreshInterval` |
| Sleeping | Layout visibility suppressed, no hits | No content callbacks scheduled, polling bindings not evaluated |

Movement always follows the parent at full speed; scheduled refresh controls polling and `OnWorldContentRefresh`, while FieldNotify events, custom game ticks, tweens and external code may still run, so put re-aggregation logic in the callback. `RequestWorldContentRefresh()` requests one full update, including sleeping panels. For `.dui` pages, use `UDreamWorldWidgetUserWidget` as the parent class and switch the detail and compact groups with `Shown <- ShowWorldDetails` and `Shown <- ShowWorldSummary`, both notification fields; existing classes can also listen to `OnWorldLODChanged`. Scene captures or geometry extending very far need off-view sleeping disabled, or the panel left unmanaged.

**Repeated geometry.** A `UDreamWorldBatch` under one canvas submits passive bars and icons with `FDreamWorldBatchItem` (unique integer ID, center in `LocalTransform`, width along local Y, height along Z, bar TrackColor / Color / normalized Progress, icon Shape and UV); `SetProgress`, `SetItemTransform` and `RemoveItem` update by stable ID. It keeps insertion order, packs at most 2048 items per mesh section, groups consecutive static records by 128 and changing records by 8; a single change only patches the affected block. `GetBatchStats` reports submissions and section patches. Different clipping, textures or content that must interleave need different visual elements; these items have no individual focus or pointer hits. Adding **Dream World Instances Component** (`UDreamWorldInstancesComponent`) to a scene Actor draws tracks, non-empty fills and icons with three sets of UE instanced static meshes, needing no canvas and no custom art; `GetInstanceStats` shows the counts. Instance order is decided by the engine, with no DreamGUI clipping, individual input or stable translucent ordering; for custom art use `SetAppearance` to supply a centered mesh (100 wide along Y, 100 tall along Z, facing −X, default depth 100 units equals 0.1 local units).

**Pointer queries.** `r.DreamUI.WorldRayIndex` enables a shared conservative spatial index for world pointers; set it to 0 to compare with a full scan; a large number of moving roots rebuilds the index, while a few changes only refit it. Inside a canvas, a local index is enabled at 512 visual elements by `r.DreamUI.CanvasRayIndexMinVisuals`; 0 keeps scanning. Compare cost by subtracting snapshots of `UDreamBaseRaycaster::GetCanvasRaycastStats()`, watching `VisualsTested`, `Visuals`, `IndexBuilds`, `IndexReuses`, `IndexRefits` and `GatherCycles`; `GatherCycles` includes index maintenance, and overall gain should be judged by wall-clock frame time. Console commands available in Development builds and PIE: `DreamUI.WorldStats` (world counts, LOD polling, marker pool, sparse uploads, last query per raycaster), `DreamUI.WorldStats csv`, `DreamUI.WorldDebug 1|2|0` (draws panel and surface bounds: Full green, reduced yellow, sleeping red, surface cyan; `2` also draws cached rays, candidate counts and XR hit points), `DreamUI.Stats`, `DreamUI.Binding.Dump`. When checking batch boundaries, look at differences in adjacent material, blend, texture and mask; `MeshRectCoveragePct` sums clipped local rectangles, and real cost has to be read from a GPU capture.

<a id="screen-space-markers"></a>

## Screen-space markers

Nameplates above targets and waypoint hints are drawn on the screen rather than in the level, projected each frame from a world position, keeping a fixed screen size. Two ways to add them give the same result: place a **DreamUI Screen Widget Actor** (`ADreamScreenWidgetActor`, whose only root component is `UDreamScreenWidgetComponent`) from Place Actors, or add a **DreamUI Screen Widget** (`UDreamScreenWidgetComponent`, inherits `USceneComponent`) to any Actor. The component's own `GetComponentLocation()` is the tracked world point; move it to or attach it to the target.

`WidgetClass` points to a `UDreamUserWidget` Blueprint (a class compiled from `.dui` also works). By default it creates the hierarchy on the owning player's screen root in `BeginPlay`, and removes and destroys the whole tree with `RemoveFromViewport` in `EndPlay`.

| Property | Default | Purpose |
| --- | --- | --- |
| `WidgetClass` | empty | Widget Blueprint to present; changes take effect only on rebuild |
| `SortOrder` | `0` | Draw order among screen pages, passed to `AddToPlayerScreen` |
| `MarkerSize` | `(256, 256)` | Screen size of the marker in canvas units, applied through `SetDesiredSizeInViewport` |
| `bFollowTarget` | on | Refreshes the anchored position from `GetComponentLocation()` every frame |
| `bHideWhenProjectionFails` | on | Collapses the widget when projection fails (target behind the camera, world-to-screen conversion fails) |
| `PlayerIndex` | `0` | Which local player owns the page **and** defines the projection camera |
| `ViewModelName` | empty | Name of the ViewModel entry on `WidgetClass` that receives this component as target |
| `TargetSetterFunctionName` | `SetTarget` | Name of the function called on that ViewModel |
| `LoadedWidget` | read-only | The created screen page, possibly pending or pooled while managed |

At runtime `RefreshScreenPosition()` recalculates the position once (Tick calls it), and `GetLoadedWidget()` returns the active page.

**How the page is placed.** Pages added through the ordinary viewport path fill the screen, and the screen stack's fill refresh reapplies the fill geometry layout, resetting the marker position; this component explicitly opts out of that behavior:

1. Create the widget on `UDreamScreenUISubsystem::GetOrCreateScreenRoot(OwningPlayer)` and register it with `AddToPlayerScreen(LoadedWidget, OwningPlayer, SortOrder)`;
2. Give it a point anchor `(0.5, 0.5)`–`(0.5, 0.5)` (consistent with the origin of `ProjectWorldToAnchoredPosition`), a centered pivot `(0.5, 0.5)` and the size decided by `MarkerSize`;
3. Call `SetPageHasCustomPlacement(LoadedWidget, true)` on the page so the screen stack's fill refresh leaves it alone.

Every frame `RefreshScreenPosition()` calls `UDreamCanvas::ProjectWorldToAnchoredPosition(Player, GetComponentLocation(), AnchoredPosition)` and writes it with `SetPositionInViewport`; the marker keeps its screen size and has no 3D transform. A `.dui` root node still has to fill its parent (anchors `(0,0)`–`(1,1)`, zero `SizeDelta`), otherwise `MarkerSize` is compounded with a second placement inside the page.

**Split screen and ViewModel targets.** `PlayerIndex` decides both the page's owning player and the projection camera: the page is created on that player's screen root and the projection uses the same player's `APlayerController`, so with split screen the page's viewport and camera always belong to the same player. The ViewModel's `SetTarget` must be an instance function, take an object reference that accepts this scene component, and return nothing — not a parameter such as a camera component; with an empty `ViewModelName` the binding stays disabled. The marker calls the setter after the page has resolved its ViewModels and before `OnInitialized` and the first property binding evaluation; the generic pre-register callback comes later, so a ViewModel provided only after initialization does not receive this call. Protect getters with `IsValid` and give templates, previews and unbound targets safe defaults; a missing entry is logged at Verbose, a missing or incompatible setter logs a warning, and both leave a normal marker.

**Managed markers.** For large numbers of passive labels with both `bManagedMarker` and `bFollowTarget` on: the scheduler takes over updates after Actor tick, shares one projection per local player, and follows the player's projection override settings and canvas coordinate conversion. Labels outside the viewport, behind the camera or beyond `MaxDisplayDistance` (0 unlimited) are hidden. A managed page may be empty until it is visible and gets a creation slot; use `OnMarkerPresented(Page, GroupSize)` to supply data on allocation and when the group size changes; higher `DisplayPriority` is allocated first; a non-empty `ClusterGroup` merges overlapping rectangles on the same player's screen, ties by registration order, and unnamed groups are not overlap-processed. `UDreamScreenMarkerSubsystem` provides `Track` / `Untrack` to manage managed markers; `SetMarkerLimits` sets new pages per frame (`CreationBudget` default 16) and the idle pool cap (`PoolBudget` default 64); with 0 creation slots reuse is still allowed; `bPoolPresentation` allows stateless pages of the same widget class, player and sort order to be reassigned — reset all visible state in the presentation callback. Pages with a named ViewModel keep their original target. Hidden private pages are deactivated and kept until the owner ends play. Use `GetMarkerStats` or `DreamUI.WorldStats` to see backlog and reuse.

**Projection failure is not off-screen culling.** `ProjectWorldToAnchoredPosition` returns `false` only when the target is behind the camera or the conversion fails, and then `bHideWhenProjectionFails` collapses the widget with `SetShown(false)`. For points in front of the camera but projected outside the viewport, the API still returns `true`, so this switch does not cull or clamp off-screen markers; edge clamping or culling has to be done in the widget itself. The automation filter `DreamGUI.ScreenWidget.*` uses compiled `.dui` fixtures to cover split-screen ownership and custom placement geometry, setter signatures and default skipped binding, and projection failure collapsing only according to the switch.

<a id="platform-validation"></a>

## Platform and verification scope

- The 1.1.0 release and verification target is **UE 5.8 on Win64**; bundled assets are saved with 5.8. Mac, Linux and iOS have never been compiled or run; consoles are not in any module's allow list; dedicated servers have not been built and do not create panels for spatial interaction zones.
- Android arm64 and Quest 3 have only Development build smoke records; Shipping and full automation are unverified. World space and spatial UI have no separate device verification checklist; layout, ray hits, occlusion and input on target platforms still need testing yourself. For XR device checks see [XR panels, pointers and interaction](xr.md).
- Automation filters in the source (`DreamGUI.Spatial.Callouts`, `DreamGUI.SmartWorld.`, `DreamGUI.ScreenWidget.` and so on) verify logic such as solving, pooling, projection and the manifests, and do not replace on-device rendering and device acceptance. The editor tool (3D Designer) is only within the verified scope of the Win64 editor.
- For the complete wording on platforms and packaging see [Packaging, platforms and known limits](../troubleshooting/platforms.md); for related configuration and diagnostics entry points see [Configuring Project Settings and default assets](../start/settings.md), [Diagnostics, logs and troubleshooting entry points](../troubleshooting/diagnostics.md) and the [API reference](../Reference/index.md).

Related pages: [XR panels, pointers and interaction](xr.md), [Using the editor debugging tools](../tools/editor-debugging.md), [Rendering, blending, masks, gradients and effects](../features/rendering.md), [Upgrading old versions and assets, and migrating source directories](../upgrade/migration.md).
