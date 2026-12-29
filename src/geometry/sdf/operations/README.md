# `src/geometry/sdf/operations/`

Composable SDF operations and transforms. Two families share the folder:
per-corner `SignedDistanceOperation`s used by the octree brush apply, and
`SignedDistanceFunction` wrappers that build new shape fields from existing
ones.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `SignedDistanceOperation.hpp` | Per-corner combine contract: `combine(existing, shape)` plus flags for infinity propagation, solid/empty preservation and whether pruned vertices may still be painted. |
| `AddSignedDistanceOperation.hpp` | Union: `min(existing, shape)`. |
| `DeleteSignedDistanceOperation.hpp` | Subtraction: `max(existing, -shape)`. |
| `PaintSignedDistanceOperation.hpp` | Material-only paint: `min(existing, max(existing, shape))`, reaching pruned subtrees. |
| `InterpolatedDistanceFunction.*` | Linear blend of two referenced fields; conservative 1-Lipschitz result with the union of both bounds. |
| `IntersectedDistanceFunction.*` | Hard intersection (`max`) that forwards a single operand's heightfield column cache and clip bounds. |
| `SubtractedDistanceFunction.*` | Hard subtraction (`max(base, -cut)`); the result inherits the base's centre, conservative bounds and infinity. |
| `UnitedDistanceFunction.*` | Hard union (`min(a, b)`) with the union of both bounds; infinite when either operand is infinite. |
| `MultiUnionDistanceFunction.*` | Hard union of any number of referenced fields with a BVH-accelerated `distance()`/`check()`, one AABB around all finite operands and `shapeCount()`. Used to stamp a whole procedural tree in one `Octree::apply`. |
| `FiniteRepetitionDistanceFunction.*` | Finite integer lattice repetition of one referenced child field: clamps each axis to `[0,count-1]` and checks neighbouring cells near boundaries so wide copies conservatively union, never wraps +infinitely, returns positive outside the finite array and encloses every copy in its bound. |
| `SweepSignedDistanceFunction.hpp` | Template that sweeps a primitive type between two placements, interpolating rotation/scale along the segment and returning a conservative bound around the whole sweep. |
| `ExtrudeDistanceFunction.*` | Extrudes a normalized `SignedDistance2D` profile along local Z; the model supplies profile scale and half thickness. |
| `RevolveDistanceFunction.*` | Revolving a 2D profile around an arbitrary normalized local axis (default local Y); profile X is radial distance, Y is axial coordinate, `scale.x`/`scale.y` scale the profile and `scale.z` is unused. |
| `BendDistanceFunction.*` / `TwistDistanceFunction.*` | Query-space deformations around local X / an arbitrary normalized local axis (default Y for twist), divided by a conservative Lipschitz factor. |
| `ContourRainbow.hpp/.cpp` | Appearance-only periodic rounded-rectangle contour parameterization and rainbow HSV/RGB mapping shared by the SDF brush painter and impostor instance tint path; supports snapping to finite-repetition lattice cells. |

## Notes

- Add/Delete keep geometry only; Paint also carries material, HSV, texture technique and UV data through the traversal.
- The operation flags let `Octree::shape` skip empty or solid subtrees safely; changing them changes pruning behavior.
- `Interpolated`, `Intersected`, `Subtracted`, `United` and `MultiUnion` reference their operands and are meant for synchronous apply calls. `Extrude` and `Revolve` share ownership of their profile.
- `MultiUnionDistanceFunction` is one N-input union, not a chain of binary wrappers: it copies only the operand pointers, builds a flat BVH and the single enclosing AABB at construction, and has no mutable state, so octree workers can query it concurrently.
- The brush path composes these wrappers in `MyApp`; the test catalogue exercises sweep, interpolation, bend, twist, extrusion and revolution in `src/world/scenes/TestObjectCatalog.hpp`.
