# `src/geometry/sdf/` API

Umbrella contract for the CPU signed-distance library: shapes compose as fields, distances are negative inside the solid, and every wrapper references its operands.

## Classes

No classes are declared directly in `src/geometry/sdf/`. The public surface is the union of the subfolder APIs:

| API | Public surface |
| --- | --- |
| [core/API.md](core/API.md) | `SignedDistanceFunction`, `SignedDistance2D`, `HeightFieldSurface`, `SDF` lattice helpers. |
| [primitives/API.md](primitives/API.md) | Concrete analytic, mesh, heightmap, road and SVG fields. |
| [operations/API.md](operations/API.md) | Per-corner CSG operations and wrapper/deformation fields. |
| [composition/API.md](composition/API.md) | Recursive brush compositions, validation, CPU evaluation, compiled GPU program and serialization. |
| [effects/API.md](effects/API.md) | Noise/carve/displacement effect wrappers. |
| [src/core/types/API.md](src/core/types/API.md) | GPU-layout scene records and the CPU `SdfScene` builder. |

## Structs and enums

No structs or enums are declared directly in `src/geometry/sdf/`; see the subfolder APIs above.

## Free functions

No free functions are declared directly in `src/geometry/sdf/`.

## Contracts

- Every field returns a signed distance in world units: negative inside, positive outside, zero on the surface. Wrappers that cannot be exact return a conservative (1-Lipschitz-normalized) distance so octree classification and sphere tracing remain valid.
- A `Transformation` places a shape and supplies its scale; primitives with cached world-space faces remain exact under affine transforms. The sampling `bias` is the octree leaf size and bevels sharp features by roughly one cell.
- Composition wrappers (`InterpolatedDistanceFunction`, `IntersectedDistanceFunction`, `SubtractedDistanceFunction`, `UnitedDistanceFunction`, `MultiUnionDistanceFunction`, effects) reference their operands rather than owning them; the operands must outlive the wrapper and are normally built inside one synchronous `Octree::apply` call.
- `heightFieldSurface()` exposes the optional per-`(x, z)` column cache; infinite heightfields have no finite bounds and are clipped by composing an intersection with a finite shape.
- `sdf/types` records are uploaded verbatim and have GLSL twins under `shaders/types/`; sizes, offsets and enum values are pinned with `static_assert` and must change together with the shader side.
- Engine runtime evaluation is GPU-side in `shaders/renderer/sdf/` (including the wind-reactive `Grass = 11`/`LeafCluster = 13` vegetation primitives in `shaders/includes/sdf/SdfVegetation.glsl` and the dedicated football-pitch `PitchGrass = 14` primitive in `shaders/includes/sdf/SdfPitchGrass.glsl`, built by `app::SdfVegetationSceneBuilder` / `SdfPitchGrass`); these CPU fields drive the octree build, brushes and offline export. `SphereDistanceFunction::getSphere()` bounds anisotropic ellipsoids by the max semi-axis (`max(|scale|) + max(bias,0)`), so `Octree::shape()` cannot prune elongated rock tips. See [../docs/handbook/chapters/geometry/09-octree-and-meshing.tex](../docs/handbook/chapters/geometry/09-octree-and-meshing.tex), [../docs/specs/raymarch-displacement.md](../docs/specs/raymarch-displacement.md) and [../docs/specs/secondary_sdf_blending.md](../docs/specs/secondary_sdf_blending.md).
