# `src/geometry/sdf/core/` API

Base shape contracts, 2D profiles, heightfield capability and the generic SDF lattice helpers shared by every primitive and wrapper.

## Classes

### `SignedDistanceFunction` (`SignedDistanceFunction.hpp`)
Abstract placed signed distance field; all CPU primitives and wrappers derive from it.
- Protected state: `BoundingSphere m_sphere`, `glm::vec3 m_center`, `Transformation m_model`.
- Protected constructors: `SignedDistanceFunction()`, `SignedDistanceFunction(const Transformation &model)`, `SignedDistanceFunction(const glm::vec3 &center, const Transformation &model)`.
- Protected static `BoundingSphere isotropicSphere(const glm::vec3 &center, const Transformation &model, float bias)` — radius `length(scale) * sqrt(0.5) + bias`.
- `virtual ~SignedDistanceFunction() = default`
- `virtual float distance(const glm::vec3 &p) const = 0` — negative inside the solid.
- `virtual glm::vec3 getCenter() const` — default returns `m_center`.
- `glm::quat getRotation() const` — model quaternion.
- `glm::vec3 getScale() const` — model scale.
- `virtual bool isInfinite() const` — default `false`; unbounded fields keep the tree root fixed.
- `virtual const HeightFieldSurface * heightFieldSurface() const` — default `nullptr`; non-null when the octree may cache a column per `(x, z)`.
- `virtual ContainmentType check(const BoundingCube &cube) const` — default `m_sphere.test(cube)`.
- `virtual bool isContained(const BoundingCube &cube) const` — default `cube.contains(m_sphere)`.
- `virtual BoundingSphere getSphere(const Transformation &model, float bias) const` — default returns an empty sphere; derived primitives that do not override it must keep that behavior.
- `const BoundingSphere& getBoundingSphere() const` — conservative bound filled by the constructor.

### `SignedDistance2D` (`SignedDistance2D.hpp`)
Minimal normalized 2D profile interface used by extrude/revolve and 2D glyph profile views.
- `virtual ~SignedDistance2D() = default`
- `virtual float distance(const glm::vec2 &p) const = 0`
- `virtual float maxRadius() const = 0` — conservative distance from the profile origin to its farthest point.

### `HeightFieldSurface` (`HeightFieldSurface.hpp`)
Capability interface for heightfield-backed fields.
- `virtual ~HeightFieldSurface() = default`
- `virtual HeightFieldColumn sampleColumn(float x, float z) const = 0` — expensive terrain height and normal.
- `virtual float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const = 0` — cheap signed distance from a cached column.

### `SDF` (`SDF.hpp`)
Shape-agnostic lattice helpers; the class is never instantiated.
- `static glm::vec3 getPosition(float sdf[8], const BoundingCube &cube)` — Surface-Nets mass point (average of the finite edge crossings); offline Blender export only.
- `static glm::vec3 getNormalFromPosition(float sdf[8], const BoundingCube &cube, const glm::vec3 &position)` — trilinear gradient normal; offline export only.
- `static void getChildSDF(const float sdf[8], unsigned int i, float result[8])` — interpolates the eight corner samples of child `i` from the parent field.
- `static void copySDF(const float src[8], float dst[8])`
- `static float interpolate(const float sdf[8], const glm::vec3 &position, const BoundingCube &cube)` — trilinear interpolation that handles `INFINITY` sentinels without producing NaN (an unknown endpoint dominates interior samples).
- `static SpaceType eval(const float sdf[8])` — classifies the eight corners as `Empty`, `Surface` or `Solid`.

## Structs and enums

| Type | Header | Fields / values | Notes |
| --- | --- | --- | --- |
| `SDF_EDGES` | `SDF.hpp` | 12 `glm::ivec2` corner pairs | Cube-edge table shared with the octree, tessellator and shader lattice; corner numbering is `0…7` with x/y/z bits as in `CUBE_CORNERS`. |

## Free functions

None.

## Contracts

- Derived primitives fill `m_sphere` in their constructor body (after the base exists) because `getSphere()` may read `getCenter()`.
- `INFINITY` marks a corner with no data (pruned or outside the domain); `interpolate` and `eval` deliberately skip such corners.
- `getPosition`/`getNormalFromPosition` are CPU-only reference code for `src/world/scenes/export/BlenderExport.cpp`. The runtime computes the same mass point and trilinear gradient in `shaders/computation/octree/OctreeTriangles.comp`; the two implementations must match `shaders/includes/octree/SdfCell.glsl`. Corner numbering is `CUBE_CORNERS` (bit2=x, bit1=y, bit0=z); `getNormalFromPosition` weights the y corner differences by the `(x,z)` bilinear factors and must keep the mixed x/z terms paired with the matching corner bit.
- `HeightFieldColumn` lives in `src/core/math/HeightFieldColumn.hpp`; the per-apply cache is `src/geometry/octree/ShapeSdfCache.hpp`.
- Shape families are in [../primitives/API.md](../primitives/API.md), [../operations/API.md](../operations/API.md) and [../effects/API.md](../effects/API.md); the scene records are in [../types/API.md](../types/API.md).
