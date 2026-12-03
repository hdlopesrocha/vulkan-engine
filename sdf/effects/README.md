# `sdf/effects/`

CPU effect wrappers that perturb an existing signed distance field. They are
used when a shape needs natural detail (rock, eroded terrain, carved caves)
without changing the underlying primitive.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `SignedDistanceEffect.hpp` | Base wrapper: stores the referenced source field, inherits its infinite flag, and forwards center/containment to the effect's own conservative sphere. |
| `PerlinDistortDistanceEffect.*` | Fractal Perlin displacement, one decorrelated field per axis, applied as a 3D query-space offset before the base field is evaluated. |
| `PerlinCarveDistanceEffect.*` | Fractal Perlin carve that only contributes above a threshold, producing eroded pockets instead of symmetric bumps. |
| `SineDistortDistanceEffect.*` | Sinusoidal displacement at a fixed frequency and offset. |
| `VoronoiCarveDistanceEffect.*` | Voronoi cell field with a Perlin domain warp, brightness/contrast shaping and a conservative Lipschitz normalization. |
| `RockChopDistanceEffect.*` | Deterministic position-seeded half-space cuts, rounded by a polynomial smooth max, plus a low-amplitude four-octave Perlin roughening. |

## Notes

- Every effect returns a conservative (1-Lipschitz-normalized) field: the zero set is preserved while the octree and sphere tracing remain valid.
- The source function is referenced, not owned; it must outlive the effect wrapper.
- `RockChopDistanceEffect` is deterministic for a given world position, so repeated stamps reproduce the same silhouette.
- Effects run on the CPU during octree application; the GPU SDF path uses its own shader-side effects under `shaders/includes/sdf/`.
