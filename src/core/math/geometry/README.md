# `src/core/math/geometry/`

Small geometry vocabulary shared by the SDF, octree, tessellator and renderers:
bounding volumes, rays, model transforms and the vertex/geometry containers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `BoundingVolume.hpp`, `AbstractBoundingBox.hpp`, `BoundingBox.hpp` / `.cpp`, `BoundingCube.hpp` / `.cpp`, `BoundingSphere.hpp` / `.cpp`, `ContainmentType.hpp` | Bounding primitives with `Contains`/`Intersects`/`Disjoint` tests, cube subdivision (`getChild`), point/index helpers and sphere-to-AABB conversion (`BoundingBox(const BoundingSphere&)`). |
| `Ray.hpp` / `Ray.cpp` | Origin/direction ray with AABB and `BoundingCube` intersection returning near/far parameters. |
| `Transformation.hpp` / `Transformation.cpp` | Scale, translation and quaternion model transform, constructible from a box or sphere plus Euler angles. |
| `Vertex.hpp`, `VertexHasher.hpp` | 64-byte vertex (position, color, texCoord, normal, brush index, texture type, HSV), bit-exact equality for deduplication, and the matching hasher plus `std::hash` specializations for GLM vectors. |
| `Geometry.hpp` / `Geometry.cpp` | Vertex/index buffers with `addVertex` deduplication, `addTriangle`, and `appendCubeQuadIndices` for the 24-vertex proxy cube. |
| `BoxLineGeometry.hpp` / `BoxLineGeometry.cpp` | Wireframe box geometry (12 edges) for debug drawing. |

## Notes

- `BoundingCube` encodes child/corner order as bit2 = x, bit1 = y, bit0 = z; `SDF_EDGES` and the shader lattice use the same ordering.
- Vertex equality compares float bit patterns, so `VertexHasher` hashes the same packed bits; changing either side breaks deduplication.
- `Geometry::compactMap` is a heap-owned `tsl::robin_map` deliberately kept behind a pointer so moving a `Geometry` is a pointer swap.
- `Transformation` is the common model type passed to every `SignedDistanceFunction` constructor and used by the brush system.
