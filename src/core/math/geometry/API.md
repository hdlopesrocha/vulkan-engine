# `src/core/math/geometry/` API

Bounding volumes, rays, model transforms, vertex/geometry containers and the small wireframe builder shared by the SDF, octree, tessellator and renderers.

## Classes

### `BoundingVolume` (`BoundingVolume.hpp`)
Abstract containment interface implemented by every bounding primitive.
- `virtual ContainmentType test(const AbstractBoundingBox &cube) const = 0`
- `virtual bool intersects(const AbstractBoundingBox &cube) const = 0`
- `virtual bool contains(const glm::vec3 &point) const = 0`
- `virtual ~BoundingVolume() = default`

### `AbstractBoundingBox` (`AbstractBoundingBox.hpp`)
Axis-aligned box contract with min-corner storage; inherits `BoundingVolume`.
- Protected field: `glm::vec3 min`.
- `AbstractBoundingBox(glm::vec3 min_)`
- `float getMinX() const`, `float getMinY() const`, `float getMinZ() const`, `glm::vec3 getMin() const`
- `void setMin(glm::vec3 v)`, `glm::vec3 getCenter() const`
- Pure virtual: `getMaxX()`, `getMaxY()`, `getMaxZ()`, `getMax()`, `getLengthX()`, `getLengthY()`, `getLengthZ()`, `getLength()`.
- `bool contains(const glm::vec3 &point) const`, `bool contains(const BoundingSphere &sphere) const`, `bool contains(const AbstractBoundingBox &cube) const`
- `bool intersects(const AbstractBoundingBox &cube) const`
- `ContainmentType test(const AbstractBoundingBox &cube) const`
- `static glm::vec3 getShift(uint i)` — unit-corner offset from `CUBE_CORNERS`.
- `glm::vec3 getCorner(uint i) const` — `min + getShift(i) * getLength()`.

### `BoundingBox` (`BoundingBox.hpp`)
Arbitrary AABB with an explicit max corner; inherits `AbstractBoundingBox`.
- Inherited constructors via `using AbstractBoundingBox::AbstractBoundingBox`.
- `BoundingBox(glm::vec3 min_, glm::vec3 max_)`, `BoundingBox()`
- `explicit BoundingBox(const BoundingSphere &sphere)` — axis-aligned box enclosing the sphere (`center -/+ radius` on every axis).
- `void setMax(glm::vec3 v)`, `void setMaxY(float v)`, `void setMinY(float v)`
- Overrides all `getLength*`, `getMax*` accessors.

### `BoundingCube` (`BoundingCube.hpp`)
Cube defined by a min corner and one edge length; inherits `AbstractBoundingBox`.
- Inherited constructors via `using AbstractBoundingBox::AbstractBoundingBox`; `using AbstractBoundingBox::intersects`.
- Protected field: `float length`.
- `BoundingCube()`, `BoundingCube(glm::vec3 min_, float length_)`, `BoundingCube(const BoundingCube &other)`, `BoundingCube &operator=(const BoundingCube &other) = default`
- `void setLength(float l)`
- Overrides all `getLength*`, `getMax*` accessors.
- `BoundingCube getChild(int i) const` — half-size child at corner `i`.
- `int getChildIndex(const glm::vec3 &vec) const` — non-virtual child lookup; bit2 = x, bit1 = y, bit0 = z.

### `BoundingSphere` (`BoundingSphere.hpp`)
Sphere volume with public center/radius; inherits `BoundingVolume`.
- Public fields: `glm::vec3 center`, `float radius`.
- `BoundingSphere()`, `BoundingSphere(glm::vec3 center_, float radius_)`
- `bool contains(const glm::vec3 &point) const` — strict interior test.
- `ContainmentType test(const AbstractBoundingBox& cube) const`
- `bool intersects(const AbstractBoundingBox& cube) const`

### `Ray` (`Ray.hpp`)
Origin/direction ray.
- `Ray()` — origin `(0, 0, 0)`, direction `(0, 0, -1)`.
- `Ray(const glm::vec3& origin, const glm::vec3& direction)` — normalizes the direction.
- `glm::vec3 pointAt(float t) const`
- `bool intersectAabb(const glm::vec3& min, const glm::vec3& max, float* tNear = nullptr, float* tFar = nullptr) const` — slab test; near/far parameters start at 0/infinity.
- `bool intersects(const BoundingCube& cube, float* tNear = nullptr, float* tFar = nullptr) const`

### `Transformation` (`Transformation.hpp`)
Scale/translation/quaternion model transform.
- Public fields: `glm::vec3 scale`, `glm::vec3 translate`, `glm::quat quaternion`.
- `Transformation()` — unit scale, zero translation, identity rotation.
- `Transformation(BoundingBox box, float yaw = 0.0f, float pitch = 0.0f, float roll = 0.0f)` — half extents as scale, box center as translation.
- `Transformation(BoundingSphere sphere, float yaw = 0.0f, float pitch = 0.0f, float roll = 0.0f)` — radius as uniform scale, sphere center as translation.
- `Transformation(glm::vec3 scale_, glm::vec3 translate_, float yaw, float pitch, float roll)`
- `Transformation(glm::vec3 scale_, glm::vec3 translate_, const glm::quat& quat_)`
- `static glm::quat getRotation(float yaw, float pitch, float roll)` — degrees, order `Y * X * Z`.

### `Vertex` (`Vertex.hpp`)
16-byte-aligned, 64-byte vertex record.
- Public fields: `glm::vec3 position`, `glm::vec3 color`, `glm::vec2 texCoord`, `glm::vec3 normal`, `int brushIndex`, `int textureType`, `glm::vec3 hsv`.
- `Vertex(glm::vec3 pos, glm::vec3 norm, glm::vec2 tex, int brushIdx)`
- `Vertex()`, `Vertex(glm::vec3 pos)`
- `bool operator==(const Vertex& o) const` — bit-exact comparison of position, normal, texCoord, brushIndex and textureType; color/HSV are not compared.

### `VertexHasher` (`VertexHasher.hpp`)
Hash functor for `Vertex` matching `operator==`.
- `uint64_t operator()(const Vertex& v) const noexcept` — combines position, normal, texCoord, brushIndex and textureType.

### `Geometry` (`Geometry.hpp`)
Vertex/index buffers with build-time deduplication; movable, not copyable.
- Public fields: `std::vector<Vertex> vertices`, `std::vector<uint> indices`, `std::unique_ptr<tsl::robin_map<Vertex, size_t, VertexHasher>> compactMap`.
- `Geometry()`, `~Geometry()`, `Geometry(Geometry&&) = default`, `Geometry& operator=(Geometry&&) = default`
- `void addVertex(const Vertex &vertex)` — appends a deduplicated vertex entry and its index.
- `void addTriangle(const Vertex &v0, const Vertex &v1, const Vertex &v2)` — calls `addVertex` three times in order.

### `BoxLineGeometry` (`BoxLineGeometry.hpp`)
Wireframe box geometry; inherits `Geometry`.
- `BoxLineGeometry(const BoundingBox &box)` — eight corner vertices and 24 indices for the 12 edges.

## Structs and enums

| Type | Header | Fields / values | Notes |
| --- | --- | --- | --- |
| `ContainmentType` | `ContainmentType.hpp` | `Contains`, `Intersects`, `Disjoint` | Unscoped enum used by every `test()` implementation. |
| `Vertex` | `Vertex.hpp` | Layout above; `alignas(16)`, 64 bytes | Matches the GPU vertex stride; no tangent (triplanar is computed in the shader). |

## Free functions

- `uint64_t murmurMix(uint64_t k)` — MurmurHash3 finalizer.
- `uint64_t hashCombine(uint64_t h, uint64_t v)` — order-sensitive combine used by the vertex hasher.
- `uint64_t pack2(float a, float b)` — bit-cast a float pair into one `uint64_t` key.
- `void appendCubeQuadIndices(std::vector<uint32_t>& indices)` — appends the 36 indices of a 24-vertex proxy cube (six CCW quads, four vertices per face).
- `std::hash<glm::vec3>` and `std::hash<glm::vec2>` specializations — bit-exact hashes used by the dedup/cache maps.

## Contracts

- `BoundingCube` child order is bit2 = x, bit1 = y, bit0 = z; `SDF_EDGES` and the shader lattice use the same order.
- `Vertex::operator==` compares float bit patterns (including `-0.0` vs `+0.0` semantics) and ignores `color`/`hsv`; `VertexHasher` hashes exactly the compared fields, so changing either side breaks deduplication.
- `Geometry::compactMap` is kept behind a `unique_ptr` on purpose: moving a `Geometry` is a pointer swap and the map must never be inline.
- `BoundingBox`/`BoundingCube` are polymorphic through `AbstractBoundingBox`; `BoundingBox` may be passed by value as the model-box input to `Transformation`.
- Parent API: [../API.md](../API.md). Consumers: [../../sdf/core/API.md](../../sdf/core/API.md), [../../space/API.md](../../space/API.md) and [../../services/API.md](../../services/API.md).
