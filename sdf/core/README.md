# `sdf/core/`

Base contracts and lattice math shared by every SDF shape. A primitive answers
`distance(p)`; classification wrappers only need the additional bounds,
containment and heightfield queries declared here.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `SignedDistanceFunction.hpp` | Abstract shape: `distance`, center/rotation/scale, conservative bounding sphere, `check`/`isContained` for `BoundingCube`, `isInfinite`, and the optional `heightFieldSurface()` capability. |
| `SignedDistance2D.hpp` | Minimal 2D profile interface (`distance`, `maxRadius`) consumed by the extrude and revolve wrappers; profiles carry no model transform. |
| `HeightFieldSurface.hpp` | Capability interface for heightfield-backed fields: expensive `sampleColumn(x, z)` plus cheap `distanceFromColumn(p, column)` so the octree can cache terrain columns per apply. |
| `SDF.hpp` / `SDF.cpp` | Generic lattice helpers: child-corner extraction, trilinear interpolation with INFINITY sentinels, corner classification, and the QEF surface-point/normal solvers used by the offline Blender exporter. |

## Notes

- `SDF::getPosition` / `getNormalFromPosition` are CPU-only reference code for export; the engine runtime solves cell vertices in `OctreeTriangles.comp`. The QEF regularization must match `shaders/includes/octree/SdfCell.glsl`.
- `INFINITY` marks corners with no data (pruned or outside the domain); interpolation and classification deliberately skip them.
- Derived primitives fill `m_sphere` in their constructor, since `getSphere()` may read `getCenter()`.
- `HeightFieldColumn` lives in `math/`; the cache that stores it is `space/ShapeSdfCache.hpp`.
