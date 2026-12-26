---
title: Smart World markers
description: Route a stable marker ID between a detailed world widget, shared bar and icon geometry, and opaque hardware instances.
---

# Smart World markers

A patrol can have thousands of health bars and only a few nearby targets with names and buttons.
Add **Dream Smart World Component** to their common scene actor. It evaluates the collection in one tick.
For a single panel with a persistent tree, see [World LOD](world-performance.md#control-the-cost-of-a-whole-panel).

## Set up a collection

1. Give each contact a stable integer `Marker.Id`. Keep gameplay state under that key. Renderer indices
   and live widgets can change after any evaluation.
2. Call **Set Item** or **Set Items** with a `Dream Smart World Item`. Use the component's local space.
   A marker's centre is its transform origin. Width follows Y, height follows Z and its face points toward −X.
   The caller supplies rotation and scale, including any billboard behaviour.
3. Set **Allow Instances** only when the stock opaque appearance is acceptable. The far path otherwise keeps
   the marker in the shared canvas. For a custom **Widget Class**, opt into **Allow Widget Summary** only
   when a simple bar or icon conveys everything required at a distance.
4. Edit an existing marker with **Set Progress**, **Set Item Transform** or another **Set Item**.
   The last valid value wins. Invalid sizes, transforms and non-finite values leave the previous record intact.
   **Remove Item** retires a key immediately. **Clear Items** also releases all pooled and shared presenters.

The example uses the `DreamGUIExtensions` module and a registered component called `Markers`.

```cpp
#include "Extensions/DreamSmartWorldComponent.h"

FDreamSmartWorldItem Contact;
Contact.Marker.Id = 42;
Contact.Marker.LocalTransform.SetTranslation(FVector(600., 30., 180.));
Contact.Marker.Size = FVector2D(100., 8.);
Contact.Marker.Progress = 0.72f;
Contact.bAllowInstances = true;
Markers->SetItem(Contact);

// Later, when damage arrives
Markers->SetProgress(42, 0.45f);
```

The default tick runs in Post Update Work. It uses the nearest local camera origin, including split-screen
players and stereo eyes. The distance is to the marker centre in world units. Missing or incomplete
perspective data requests full detail subject to budget. To schedule manually, disable component tick and
call **Refresh** after moving the cameras or **Refresh For Views** with all relevant world-space origins.
An empty list follows the missing-camera rule. The component performs no line traces or gameplay culling.
Set **Visible** on the record when gameplay or an occlusion query decides it should disappear.

## Read a transition

| Distance moving away, default settings | Requested representation | What renders |
| --- | --- | --- |
| Up to 1,000 | Widget | A [world widget](../concepts/world-space.md) with its own canvas and a user widget tree |
| Above 1,000 through 3,000 | Batch | One [shared visual](world-performance.md#submit-repeated-geometry) for passive bars and icons |
| Above 3,000 | Instances when allowed | [UE instanced meshes](world-performance.md#use-hardware-instances-instead) for tracks, non-empty fills and icons |

At 10 percent hysteresis a returning marker must cross 2,700 and 900 respectively. Distances are independent
of the representation that survived budgeting. A distant record never oscillates just because a nearby
contact borrowed its slot. Batch Distance is clamped to at least Full Distance.

**Full Budget** defaults to 24. Locked and mandatory widgets take slots first and can exceed the budget.
Optional slots go to the highest Priority, then the shortest distance, then the lowest ID. Excess near
contacts keep a batch summary. A pooled built-in presenter has rendering and input suppressed until rebound.
The default pool holds eight. Custom trees are destroyed on demotion and recreated on promotion.

## Preserve interaction and appearance

- Focus, hover, press or drag on a live root retains it, including when visibility changes. Use **Set
  Interaction Lock** before a scripted interaction and release it afterwards. Call **Refresh** before an
  immediate hit test. Explicit removal and teardown always win.
- **Requires Input**, **Requires Material**, **Requires Clip**, **Requires Order** and any nonzero
  **Sort Order** require a widget. A custom widget starts in this conservative mode even without flags.
  These flags describe requirements. The project widget supplies its material, input behaviour and clip.
  A passive summary cannot interleave with individual widgets, preserve a private clip or accept input.
- For a custom tree, read **Get Full Widget** by ID after an evaluation. Bind data when the returned root
  changes and update the project's fields as needed. The root is sized to `Marker.Size`. Only the built-in
  widget automatically binds progress, tint and UVs. Treat its child tree as owned by the component.
  Use a custom class for per-ID callbacks or extra children.
- **Set Atlas** takes a texture and the UV of a white patch for solid bar geometry. Atlas icons and
  translucent colours stay on a canvas. The stock instance mesh uses three fixed colours. Keep instances
  disabled if the precise tint matters. A missing instance stream falls back to the shared batch.
- Apply edits on the game thread outside a refresh or teardown callback. Reentrant mutations are declined.
  Hiding the whole component, unregistering it or ending play releases all presenters, including the shared
  batch tree. Records survive for the next visible refresh. Actor-level hiding is checked during refresh.

## Inspect the result

**Get Path** describes the latest submission for an ID. Unknown and hidden IDs both report Hidden.
Use **Get Item** to distinguish the two. **Get Last Stats** reports one completed evaluation.

| Counter | Interpretation |
| --- | --- |
| Items | Full + Batched + Instanced + Hidden + Failed |
| Locked, Forced Full | Interaction holds and other mandatory roots, counted separately |
| Budget Demotions, Instance Fallbacks | Decisions that reduced detail or kept a marker on the canvas |
| Transitions | Changed paths including initial presentation |
| Created, Reused, Pooled | Presenter acquisitions by source this evaluation and current inactive pool size |

C++ callers can inspect `GetBatch()->GetBatchStats()` and `GetInstances()->GetInstanceStats()` after checking
the pointers. The counters describe game-thread records and submissions. A GPU capture is needed for actual
draw calls and time. The editor automation filter `DreamGUI.SmartWorld.` covers migration, pointer capture,
pooling, a 5,000-record workload and a single sparse fill edit.
