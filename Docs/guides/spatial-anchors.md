---
title: Spatial anchors and surface picking
description: Attach a DreamGUI panel to a component, bone, spline or triangle. Pick rigid surfaces with world rays or reuse a physics hit.
---

Keep an `FDreamSpatialAnchor` with the panel and pass the target component to **Resolve Anchor** each time the target
moves. **Resolve Actor Anchor** uses the actor's root component. If the actor's mesh is a child, pass that mesh directly.
C++ callers include `Extensions/DreamSpatialAnchor.h` from `DreamGUIExtensions` and call `Anchor.Resolve(Target, World)`.
Use the result only when the call returns true.

## Choose the attachment

| Mode | Target and input | What follows the target |
| --- | --- | --- |
| Component | Any scene component. Leave `SocketName` empty for a local point, or name a socket or skeletal bone. | Component or socket transform, including scale. |
| Spline | A spline component and `SplineDistance` in cm. | The tangent frame, clamped to the spline ends. Point scale is ignored. |
| Triangle | A component and three local positions `LocalA`, `LocalB`, `LocalC`. | A rigid copy of the selected face. |
| Static Mesh Triangle | An ordinary static mesh component, `LODIndex` and `TriangleIndex`. | The three positions read from the requested render LOD. |
| Skinned Triangle | A skinned mesh component and the same two indices. | Three vertices skinned from the current bone pose on the CPU. |

All triangle modes use `Barycentric` in A, B, C order. For example, `(0.5, 0.5, 0)` selects the midpoint of AB.
Weights must be nonnegative and sum to one. For a render LOD, triangle 7 uses entries 21, 22 and 23 of its index
buffer. Keep this LOD fixed. Changing asset, topology or LOD can give the same index a new meaning.

The panel front is local **−X**. On a triangle it faces the winding normal, reversed when `bFlipNormal` is set.
Local **+Y** runs along AB. The frame is built from the transformed edges, so its normal stays perpendicular even
when the component is scaled unevenly. Triangle offsets are in world centimetres and scale is independent of mesh
scale. Set `LocalPosition.X` to −1 for 1 cm of clearance. `LocalRotation` and `Scale3D` apply in the attachment frame.
In C++, `Anchor.SetFromWorld(Target, World)` updates the three offset fields while preserving the attachment.

## Pick with a pointer or aim ray

1. In Blueprint, use **Construct Object from Class** with **Dream Spatial Surface Snapshot** and keep the object in
   a variable. Call **Build Static Mesh** once for a rigid mesh. For a procedural mesh, pass the component-local
   positions and zero-based index triples to **Build Triangles**. Optional integer tags take one value per triple.
2. Deproject the player pointer, or use the controller's aim location and forward vector. Call **Trace** with the
   component, world origin, world direction and maximum distance in cm. The direction can have any nonzero length.
3. On success, store the returned anchor. The nearest face wins from either side and the panel faces the ray origin.
   The hit includes the tag, original triangle index, weights, local point, world point, normal and distance.
   Test other objects for occlusion separately if needed.
4. Resolve the stored anchor after target movement. Rebuild the snapshot and pick again after changing the geometry.
   Motion alone needs no rebuild. A failed rebuild keeps the last usable snapshot.

For an occasional pick, **Trace Static Mesh** builds and traces a temporary snapshot in one call. Both trace paths
return a rigid **Triangle** anchor. To sample the static render buffers again on each resolve, change the returned
mode to **Static Mesh Triangle**. With a procedural snapshot, the caller owns the mapping from source indices to
render triangles.

```cpp
FDreamSpatialAnchor Pick;
FDreamSpatialHit Hit;
if (Snapshot->Trace(Target, Origin, Direction, 1500., Pick, Hit))
{
    Pick.LocalPosition.X = -1.;
    FTransform World;
    if (Pick.Resolve(Target, World))
    {
        Panel->SetWorldTransform(World);
    }
}
```

If gameplay already has a blocking `FHitResult`, call **Anchor From Hit** and resolve against the hit component.
It preserves the impact point and surface normal relative to the hit bone or component. Penetrating starts and
missing normals fail. Collision face numbers can differ from render triangle indices, so this path ignores them.

## Data and timing

- Use these APIs on the game thread. For skeletal targets, resolve after the pose update. A socket or bone is the
  cheapest option for a moving character. A skinned triangle uses bone weights only. Cloth, morph targets,
  material displacement and GPU deformers are outside this calculation.
- For static snapshots and live mesh triangles, enable **Allow CPU Access** on the mesh or requested LOD before
  cooking. The requested LOD must be resident, with CPU-readable positions, indices and any required skin weights.
  The functions return false during compilation or streaming and when required buffers are missing. They never
  force a GPU readback or change a mesh's CPU-access settings.
- Static mesh picking uses the render index buffer available on the CPU, which can be the fallback mesh for
  Nanite. Instanced and spline mesh components require caller-supplied, transformed triangles for accurate picking.
- An invalid target, missing socket, singular transform, empty spline or degenerate triangle fails resolution.
  A failed C++ resolve leaves the previous output intact. Decide whether to hide the panel or retry on the next
  update. See [world performance](world-performance.md) for scheduling large groups of panels.
