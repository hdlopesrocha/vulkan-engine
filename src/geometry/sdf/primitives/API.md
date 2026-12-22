# `src/geometry/sdf/primitives/` API

Concrete signed distance fields (analytic solids, polyhedra, meshes, crenellated walls, heightmaps, roads, SVG extrusion) placed by a `Transformation` and bounded by a conservative sphere.

## Classes

### `BoxDistanceFunction` (`BoxDistanceFunction.hpp`)
Axis-aligned box field in local space; inherits `SignedDistanceFunction`.
- `BoxDistanceFunction(const Transformation &model, float bias)`
- `virtual ~BoxDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override` — returns `Contains` when all eight cube corners lie inside the oriented box, `Disjoint` when the box's conservative world AABB misses the cube, otherwise `Intersects`.
- `bool isContained(const BoundingCube &cube) const override` — true when all eight oriented box corners lie inside the cube. Unlike the base diagonal bounding-sphere test, this keeps `Octree::expand()` on an aligned map root instead of growing it past the box (the Open World 8,192 m root stays 8,192 m rather than 32,768 m).
- `static float boxDistance(const glm::vec3 &p, const glm::vec3 &len)` — shared box distance used by heightmap and octree-difference clamps.

### `Box2DDistanceFunction` (`Box2DDistanceFunction.hpp`)
Normalized 2D box profile; inherits `SignedDistance2D`.
- `Box2DDistanceFunction(const glm::vec2 &center, const glm::vec2 &halfExtents)` — clamps half extents to a `1e-4` minimum.
- `float distance(const glm::vec2 &p) const override`
- `float maxRadius() const override` — `length(center) + length(halfExtents)`.

### `Circle2DDistanceFunction` (`Circle2DDistanceFunction.hpp`)
Normalized 2D circle profile; inherits `SignedDistance2D`.
- `explicit Circle2DDistanceFunction(float radius = 1.0f)` — non-positive radii become `1`.
- `float distance(const glm::vec2 &p) const override`
- `float maxRadius() const override`

### `SphereDistanceFunction` (`SphereDistanceFunction.hpp`)

Unit sphere field (anisotropic model scale becomes an ellipsoid); inherits `SignedDistanceFunction`.
- `SphereDistanceFunction(const Transformation &model, float bias)`
- `virtual ~SphereDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override` — radius `max(|scale.x|, max(|scale.y|, |scale.z|)) + max(bias, 0)` centered at `getCenter()`; uses the largest semi-axis so elongated ellipsoids (e.g. anisotropic rocks) are conservatively enclosed and `Octree::shape()` cannot prune their tips (the isotropic `|scale|*sqrt(0.5)` bound under-covered them).

### `CapsuleDistanceFunction` (`CapsuleDistanceFunction.hpp`)
Capsule between two local points; inherits `SignedDistanceFunction`.
- Public fields: `glm::vec3 a`, `glm::vec3 b`, `float radius`.
- `CapsuleDistanceFunction(glm::vec3 a_, glm::vec3 b_, float r, const Transformation &model, float bias)`
- `virtual ~CapsuleDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `TaperedCapsuleDistanceFunction` (`TaperedCapsuleDistanceFunction.hpp`)
Capsule with per-end radii; inherits `SignedDistanceFunction`.
- Public fields: `glm::vec3 a`, `glm::vec3 b`, `float r1` (at `a`), `float r2` (at `b`) — local-space capsule parameters; treat them as read-only after construction (the constructor caches derived rotation/axis/scale for `distance()`).
- `TaperedCapsuleDistanceFunction(glm::vec3 a_ = glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3 b_ = glm::vec3(0.0f, 1.0f, 0.0f), float r1_ = 0.5f, float r2_ = 0.25f, const Transformation &model = Transformation(), float bias = 0.0f)` — caches the inverse model rotation, the axis and its squared length, and the minimum scale from the immutable transform, so repeated distance queries (the tree union) do not rebuild them.
- `virtual ~TaperedCapsuleDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `CylinderDistanceFunction` (`CylinderDistanceFunction.hpp`)
Y-aligned finite cylinder; inherits `SignedDistanceFunction`.
- `CylinderDistanceFunction(const Transformation &model, float bias)`
- `virtual ~CylinderDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `TaperedCylinderDistanceFunction` (`TaperedCylinderDistanceFunction.hpp`)
Capped tapered cylinder; inherits `SignedDistanceFunction`.
- Public fields: `float r1` (bottom radius at `y = -h`), `float r2` (top radius at `y = +h`).
- `TaperedCylinderDistanceFunction(float r1_ = 0.25f, float r2_ = 0.5f, const Transformation &model = Transformation(), float bias = 0.0f)`
- `virtual ~TaperedCylinderDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `ConeDistanceFunction` (`ConeDistanceFunction.hpp`)
Y-aligned finite cone; inherits `SignedDistanceFunction`.
- `ConeDistanceFunction(const Transformation &model, float bias)`
- `virtual ~ConeDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `TorusDistanceFunction` (`TorusDistanceFunction.hpp`)
Torus in the local XZ plane; inherits `SignedDistanceFunction`.
- Public field: `glm::vec2 radius` (major, minor).
- `TorusDistanceFunction(glm::vec2 radius_, const Transformation &model, float bias)`
- `virtual ~TorusDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `CappedTorusDistanceFunction` (`CappedTorusDistanceFunction.hpp`)
Torus arc in the local XZ plane around local Y, centered on +X and spanning `sweepAngle` radians (`phi` in `[-sweepAngle/2, +sweepAngle/2]`, measured from +X toward +Z) with rounded sweep-sphere caps; inherits `SignedDistanceFunction`.
- Public fields: `glm::vec2 radius` (`x` major radius, `y` tube radius), `float sweepAngle` (radians, clamped to `[0, 2*pi]`); radius components are clamped to at least `1e-4`.
- `CappedTorusDistanceFunction(glm::vec2 radius_ = glm::vec2(0.5f, 0.25f), float sweepAngle_ = 3.14159265358979323846f, const Transformation &model = Transformation(), float bias = 0.0f)`
- `virtual ~CappedTorusDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override` — exact distance to the arc centerline minus the tube radius, scaled by the minimum model scale.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override` — conservative bound around the full `(major + minor)` radial extent and tube height.

### `ChainLinkDistanceFunction` (`ChainLinkDistanceFunction.hpp`)
Chain link around a stadium (racetrack) centerline in the local XY plane: straight segments at `x = +/-bendRadius` from `y = -halfStraight` to `+halfStraight`, joined by semicircular caps of radius `bendRadius` centered at `(0, +/-halfStraight, 0)`, swept by a tube of radius `tubeRadius`; inherits `SignedDistanceFunction`.
- Public fields: `float halfStraight`, `float bendRadius`, `float tubeRadius`.
- `ChainLinkDistanceFunction(float halfStraight_ = 0.45f, float bendRadius_ = 0.30f, float tubeRadius_ = 0.12f, const Transformation &model = Transformation(), float bias = 0.0f)` — clamps `halfStraight >= 0` and radii to at least `1e-4`.
- `virtual ~ChainLinkDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override` — `length(vec2(length(vec2(x, max(|y| - halfStraight, 0))) - bendRadius, z)) - tubeRadius`, scaled by the minimum model scale.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override` — conservative bound from the normalized outer extents.

### `TriangularPrismDistanceFunction` (`TriangularPrismDistanceFunction.hpp`)
Regular triangular prism in normalized local coordinates: equilateral triangle in XY with circumradius `radius` (vertex at `+Y`, vertices at 90°/210°/330°), extruded along local Z from `-halfDepth` to `+halfDepth`; inherits `SignedDistanceFunction`.
- Public fields: `float radius = 1.0f`, `float halfDepth = 1.0f` (clamped to at least `1e-4`).
- `TriangularPrismDistanceFunction(float radius = 1.0f, float halfDepth = 1.0f, const Transformation &model = Transformation(), float bias = 0.0f)`
- `virtual ~TriangularPrismDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override` — exact 2D convex-polygon distance combined with the Z slab (`outside + inside`), scaled by the minimum model scale.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `HexagonalPrismDistanceFunction` (`HexagonalPrismDistanceFunction.hpp`)
Regular hexagonal prism in normalized local coordinates: regular hexagon in XY with circumradius `radius` (vertices at 0°/60°/…/300°, flat top/bottom edges), extruded along local Z from `-halfDepth` to `+halfDepth`; inherits `SignedDistanceFunction`.
- Public fields: `float radius = 1.0f`, `float halfDepth = 1.0f` (clamped to at least `1e-4`).
- `HexagonalPrismDistanceFunction(float radius = 1.0f, float halfDepth = 1.0f, const Transformation &model = Transformation(), float bias = 0.0f)`
- `virtual ~HexagonalPrismDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override` — exact 2D convex-polygon distance combined with the Z slab, scaled by the minimum model scale.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `PrismDistanceFunction` (`PrismDistanceFunction.hpp`)
Generic regular N-sided prism (`sides >= 3`) in normalized local coordinates: regular polygon in XY with circumradius `radius` (vertices at `k*2*pi/sides` for `k = 0..sides-1`, first vertex on +X), extruded along local Z from `-halfDepth` to `+halfDepth`; inherits `SignedDistanceFunction`. The previous `TriangularPrismDistanceFunction` (vertex +Y) and `HexagonalPrismDistanceFunction` (flat top/bottom) definitions remain unchanged.
- Public fields: `int sides = 6` (clamped to at least 3), `float radius = 1.0f`, `float halfDepth = 1.0f` (`radius` and `halfDepth` clamped to at least `1e-4`).
- `PrismDistanceFunction(int sides_ = 6, float radius_ = 1.0f, float halfDepth_ = 1.0f, const Transformation &model = Transformation(), float bias = 0.0f)`
- `virtual ~PrismDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override` — exact regular-polygon 2D SDF evaluated in O(1) by symmetry folding with no per-edge loop: with `an = pi/sides`, rotate XY by `-an`, let `theta = atan2(p1.y, p1.x)`, fold `phi = positive_mod(theta + an, 2*an) - an`, rebuild the point at angle `phi`, and with apothem `a = radius*cos(an)` and half-edge `e = radius*sin(an)` use `q2.x - a` when `q2.x <= a && |q2.y| <= e`, otherwise `length(vec2(max(q2.x - a, 0), max(|q2.y| - e, 0)))`. Combine with `dz = |q.z| - halfDepth` via `outside = length(vec2(max(d2, 0), max(dz, 0)))`, `inside = min(max(d2, dz), 0)`, `d = outside + inside`, multiplied by the minimum safe model scale (`max(|scale|, 1e-4)` per axis); non-uniform model scale uses the same minimum-scale approximation as the other prisms.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override` — conservative bound `sqrt((|sx|*radius)^2 + (|sy|*radius)^2 + (|sz|*halfDepth)^2) + max(bias, 0)` centered at `model.translate`; `bias` only expands the bound, not `distance()`.

### `Vesica2DDistanceFunction` (`Vesica2DDistanceFunction.hpp`)
Normalized vertical vesica piscis (lens) 2D profile: intersection of circles of `radius` centered at `(-offset, 0)` and `(+offset, 0)`; inherits `SignedDistance2D`.
- `Vesica2DDistanceFunction(float radius = 1.0f, float offset = 0.5f)` — `radius` uses `max(abs(radius), 1e-4)`; `offset` is clamped to `[0, 0.999*radius]`.
- `float distance(const glm::vec2 &p) const override` — exact vesica field (top-vertex branch / circle distance).
- `float maxRadius() const override` — conservative enclosing radius `radius`.
- `float radius() const`, `float offset() const`

### `RevolvedVesicaDistanceFunction` (`RevolvedVesicaDistanceFunction.hpp`)
360° revolution of the vesica piscis profile around an arbitrary local axis (default Y); derives `RevolveDistanceFunction`.
- `RevolvedVesicaDistanceFunction(float radius = 1.0f, float offset = 0.5f, const Transformation &model = Transformation(), float bias = 0.0f, const glm::vec3 &axis = glm::vec3(0.0f, 1.0f, 0.0f))` — constructs `RevolveDistanceFunction` with an owned `Vesica2DDistanceFunction` profile; `scale.x` maps radial extent and `scale.y` axial extent.
- Inherits `distance`, `getSphere`, `check`, `isContained`, `getCenter`, `getAxis`.

### `PyramidDistanceFunction` (`PyramidDistanceFunction.hpp`)
Unit square-base pyramid with cached world-space faces; inherits `SignedDistanceFunction`.
- `PyramidDistanceFunction(const Transformation &model, float bias)`
- `virtual ~PyramidDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override` — exact Euclidean distance.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `TetrahedronDistanceFunction` (`TetrahedronDistanceFunction.hpp`)
Regular tetrahedron (base on `y=0`, apex at `y=1`) with cached world-space faces; inherits `SignedDistanceFunction`.
- `TetrahedronDistanceFunction(const Transformation &model, float bias)` — non-zero `bias` bevels edges/vertices by one cell (capped at 15% of the smallest scale and half the inradius).
- `virtual ~TetrahedronDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `OctahedronDistanceFunction` (`OctahedronDistanceFunction.hpp`)
Regular octahedron; inherits `SignedDistanceFunction`.
- `OctahedronDistanceFunction(const Transformation &model, float bias)`
- `virtual ~OctahedronDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `DodecahedronDistanceFunction` (`DodecahedronDistanceFunction.hpp`)
Regular dodecahedron with unit circumradius; inherits `ConvexPolyhedronDistanceFunction`.
- `DodecahedronDistanceFunction(const Transformation &model, float bias)`
- `virtual ~DodecahedronDistanceFunction() = default`

### `IcosahedronDistanceFunction` (`IcosahedronDistanceFunction.hpp`)
Regular icosahedron with unit circumradius; inherits `ConvexPolyhedronDistanceFunction`.
- `IcosahedronDistanceFunction(const Transformation &model, float bias)`
- `virtual ~IcosahedronDistanceFunction() = default`

### `ConvexPolyhedronDistanceFunction` (`ConvexPolyhedronDistanceFunction.hpp`)
Exact convex-polyhedron field with cached world-space face triangles; inherits `SignedDistanceFunction`.
- `ConvexPolyhedronDistanceFunction(const Transformation &model, float bias, const ConvexPolyhedronMesh &mesh)` — non-zero `bias` bevels edges/vertices inward by one cell.
- `virtual ~ConvexPolyhedronDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `static std::vector<std::vector<uint32_t>> hullFaces(const std::vector<glm::vec3> &vertices)` — cyclically ordered face indices for a hull centred on the origin.

### `StarPolyhedronDistanceFunction` (`StarPolyhedronDistanceFunction.hpp`)
Stellated polyhedron: a convex base plus one pyramid per face, evaluated as a union of convex pieces; inherits `SignedDistanceFunction`.
- `StarPolyhedronDistanceFunction(const Transformation &model, float bias, const ConvexPolyhedronMesh &mesh, float spikeHeight = 0.8f)` — `mesh` vertices must lie on the unit sphere; the finished star is normalized to unit circumradius.
- `virtual ~StarPolyhedronDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `StarDodecahedronDistanceFunction` (`StarDodecahedronDistanceFunction.hpp`)
Stellated regular dodecahedron; inherits `StarPolyhedronDistanceFunction`.
- `StarDodecahedronDistanceFunction(const Transformation &model, float bias, float spikeHeight = 0.8f)`

### `StarHexahedronDistanceFunction` (`StarHexahedronDistanceFunction.hpp`)
Stellated regular hexahedron (cube); inherits `StarPolyhedronDistanceFunction`.
- `StarHexahedronDistanceFunction(const Transformation &model, float bias, float spikeHeight = 0.8f)`

### `StarIcosahedronDistanceFunction` (`StarIcosahedronDistanceFunction.hpp`)
Stellated regular icosahedron; inherits `StarPolyhedronDistanceFunction`.
- `StarIcosahedronDistanceFunction(const Transformation &model, float bias, float spikeHeight = 0.8f)`

### `StarOctahedronDistanceFunction` (`StarOctahedronDistanceFunction.hpp`)
Stellated regular octahedron; inherits `StarPolyhedronDistanceFunction`.
- `StarOctahedronDistanceFunction(const Transformation &model, float bias, float spikeHeight = 0.8f)`

### `ObjDistanceFunction` (`ObjDistanceFunction.hpp`)
Wavefront OBJ mesh field with a static BVH and angle-weighted pseudo-normal sign; inherits `SignedDistanceFunction`.
- `ObjDistanceFunction(const std::string &objPath, const Transformation &model, float bias)` — an unreadable/empty file leaves the field empty and the octree apply is a no-op.
- `~ObjDistanceFunction() override = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `bool empty() const` — true when no triangles were loaded.
- `static bool loadObj(const std::string &path, ObjMesh &mesh, std::string *error = nullptr)`

### `TriangleDistanceFunction` (`TriangleDistanceFunction.hpp`)
Stateless shared triangle/segment math; never instantiated as a field.
- `static float segmentDistance(const glm::vec3 &p, const glm::vec3 &a, const glm::vec3 &b)`
- `static float triangleDistance(const glm::vec3 &p, const glm::vec3 &a, const glm::vec3 &b, const glm::vec3 &c)`
- `static float thickTriangleDistance(const glm::vec3 &p, const glm::vec3 &a, const glm::vec3 &b, const glm::vec3 &c, float halfThick)`

### `TriangleStripDistanceFunction` (`TriangleStripDistanceFunction.hpp`)
Thick four-vertex triangle-strip slab brush; inherits `SignedDistanceFunction`.
- Public fields: `glm::vec3 v0, v1, v2, v3`, `float halfThick`.
- `TriangleStripDistanceFunction(const glm::vec3& v0_, const glm::vec3& v1_, const glm::vec3& v2_, const glm::vec3& v3_, float halfThick_, const glm::vec3& sphereCenter = glm::vec3(0.0f), float sphereRadius = 0.0f, const Transformation &model = Transformation(), float bias = 0.0f)`
- `virtual ~TriangleStripDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`

### `HeightMapDistanceFunction` (`HeightMapDistanceFunction.hpp`)
Infinite heightfield SDF and `HeightFieldSurface` implementation; inherits `SignedDistanceFunction` and `HeightFieldSurface`.
- Public field: `HeightMap * map`.
- `explicit HeightMapDistanceFunction(HeightMap * map_)`
- `virtual ~HeightMapDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `HeightFieldColumn sampleColumn(float x, float z) const override`
- `float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const override`
- `glm::vec3 getCenter() const override`
- `bool isInfinite() const override` → `true`
- `const HeightFieldSurface * heightFieldSurface() const override` → `this`
- `ContainmentType check(const BoundingCube &cube) const override` → always `Intersects`
- `bool isContained(const BoundingCube &cube) const override` → always `false`

### `SatelliteDistance` (`SatelliteDistance.hpp`)
Raster-backed infinite heightfield SDF and `HeightFieldSurface` implementation; inherits `SignedDistanceFunction` and `HeightFieldSurface`.
- `SatelliteDistance(const std::string &imagePath, const BoundingBox &worldBounds, float minElevation, float maxElevation)` — loads a 16-bit single-channel PNG or a single GeoTIFF through `RasterHeightFunction`, maps it onto `worldBounds` in metres and builds the internal `HeightMap`; a failed load leaves the field empty with `isLoaded() == false`.
- `SatelliteDistance(const std::vector<std::string> &sourcePaths, const BoundingBox &worldBounds, glm::dvec2 geoOrigin, const std::string &targetSrs, float targetPixelSize, float minElevation, float maxElevation)` — runtime GDAL mosaic of GeoTIFF/`/vsizip/` sources, warped to `targetSrs` at `targetPixelSize` in memory; `geoOrigin` is the target-SRS coordinate of world (0, 0). Used by Lisbon with the 16 EU-DEM zips and EPSG:32629 at 125 m.
- `float getHeightAt(float x, float z) const override` — raw DEM height at a world column (also exposes `SatelliteDistance` as a `HeightFunction`, so the scene-forest builder can sample the same raster that stamped the terrain).
- `float distance(const glm::vec3 &p) const override` — `+INFINITY` when the raster failed to load, otherwise the `HeightMap` signed distance.
- `HeightFieldColumn sampleColumn(float x, float z) const override`
- `float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const override`
- `glm::vec3 getCenter() const override`
- `bool isInfinite() const override` → `true`; clip with a finite `IntersectedDistanceFunction`.
- `const HeightFieldSurface * heightFieldSurface() const override` → `this`
- `ContainmentType check(const BoundingCube &cube) const override` → always `Intersects`
- `bool isContained(const BoundingCube &cube) const override` → always `false`
- `bool isLoaded() const`, `const std::string &error() const` — raster decode status and diagnostic.
- `float tileSize() const` — `RasterHeightFunction::minimumCellSize()`: the coarsest ground footprint of one pixel, i.e. the smallest octree leaf that does not undersample the image.
- `const BoundingBox &bounds() const` — the world-metre box the raster is mapped onto.
- Deleted copy constructor/assignment: the internal `HeightMap` references the owned raster and must not be relocated.

### `CrenellatedWallDistanceFunction` (`CrenellatedWallDistanceFunction.hpp`)
Crenellated curtain wall in local space (+X along the wall, y=0 base, z=0 centreline); inherits `SignedDistanceFunction`.
- `CrenellatedWallDistanceFunction(const Transformation &model, float bias, float length, float height, float thickness, float merlonHeight = 1.5f, float merlonWidth = 1.3f, float merlonGap = 1.3f, bool parapetOnPositiveZ = true, float innerParapetHeight = 0.35f)` — body + wall-walk, a merlon row on the selected outer edge and an optional inner parapet.
- `virtual ~CrenellatedWallDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`

### `RobeDistanceFunction` (`RobeDistanceFunction.hpp`)
Flared, fluted robe volume of revolution; inherits `SignedDistanceFunction`.
- `RobeDistanceFunction(float bottomRadius, float waistRadius, float topRadius, float waistHeight, float foldAmount, int foldCount, float foldTwist, const Transformation &model, float bias)` — radii are local X units, the model Y scale is the world height, and the model Z scale makes the cross-section elliptical. `waistHeight` is normalized 0..1, `foldAmount` is a radial fraction and `foldTwist` is the fold-phase advance over the full height.
- `float distance(const glm::vec3 &p) const override` — eased radius profile with a hem flare, sinusoidal folds and a conservative fold-slope Lipschitz correction.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override` — covers the maximum flared radius and half-height.

### `OctreeDifferenceFunction` (`OctreeDifferenceFunction.hpp`)
Box or sphere minus an existing octree field (`max(volume, -(treeSdf + bias))`); inherits `SignedDistanceFunction`.
- Public fields: `Octree * tree`, `float bias`.
- `OctreeDifferenceFunction(Octree * tree_, const BoundingBox &box_, float bias_, const Transformation &model = Transformation())` — box volume with the legacy model transform.
- `OctreeDifferenceFunction(Octree * tree_, const BoundingSphere &sphere_, float bias_)` — world-space sphere volume; takes no model.
- `float distance(const glm::vec3 &p) const override`
- `glm::vec3 getCenter() const override`
- `BoundingBox getBox(float bias) const` — the active volume's AABB expanded by `bias` on every side.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override` — conservative bound expanded by `bias`.
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override` — exact volume test for pruning; containment uses the expanded AABB.

### `RoadDistanceFunction` (`RoadDistanceFunction.hpp`)
Width/height road ribbon along a `RoadSpline` with optional caps; inherits `SignedDistanceFunction`.
- `RoadDistanceFunction(RoadSpline* spline, float width, float height, float tMin = 0.0f, float tMax = 1.0f, bool applyStartCap = false, bool applyEndCap = false, const glm::vec3& sphereCenter = glm::vec3(0.0f), float sphereRadius = 0.0f, const Transformation &model = Transformation(), float bias = 0.0f)`
- `virtual ~RoadDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `glm::vec3 getCenter() const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`

### `RoadSpline` (`RoadSpline.hpp`)
Catmull-Rom road spline with closest-point range queries.
- `RoadSpline(const std::vector<ControlPoint>& controlPoints)`
- `glm::vec3 position(float t) const`, `glm::vec3 tangent(float t) const`, `glm::vec3 up(float t) const` — parameter `t` in `[0, 1]` across the control polygon.
- `void closestPointInRange(const glm::vec3& p, float tMin, float tMax, float& outT, glm::vec3& outC, glm::vec3& outTan, glm::vec3& outUp) const`
- `BoundingSphere boundingSphereInRange(float tMin, float tMax, float halfDiag) const`
- `glm::vec3 startPoint() const`, `glm::vec3 endPoint() const`
- Nested `struct ControlPoint` listed below.

### `SvgPolygonDistanceFunction` (`SvgPolygonDistanceFunction.hpp`)
SVG profile extruded along local Y and clipped to the model box; inherits `SignedDistanceFunction`.
- `SvgPolygonDistanceFunction(std::shared_ptr<const SvgShape> shape, const Transformation &model, float bias)` — `model.scale` supplies the half extents; the shape is normalized to `[-1,1]^2`.
- `~SvgPolygonDistanceFunction() override = default`
- `float distance(const glm::vec3 &p) const override` — even-odd fill rule, box-intersection combine.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `glm::vec3 localPoint(const glm::vec3 &p) const` — normalized profile coordinates used by `SvgBrush`.

### `SvgShape` (`SvgShape.hpp`)
Dependency-free SVG loader for paths, primitives, transforms and fills.
- Public fields: `std::vector<SvgContour> contours`, `glm::vec2 viewMin = glm::vec2(0.0f)`, `glm::vec2 viewSize = glm::vec2(1.0f)`.
- `static bool loadFromFile(const std::string& path, SvgShape& out, std::string& error)`
- `static bool loadFromFileResolved(const std::string& path, SvgShape& out, std::string& error, std::string* resolvedPath = nullptr)` — also tries `bin/<path>` and `../<path>`.
- `static bool fromString(const std::string& text, SvgShape& out, std::string& error)`

## Structs and enums

| Type | Header | Fields / values | Notes |
| --- | --- | --- | --- |
| `ConvexPolyhedronMesh` | `ConvexPolyhedronMesh.hpp` | `std::vector<glm::vec3> vertices; std::vector<std::vector<uint32_t>> faces;` | Local space, centred on the origin; vertices on/inside the unit sphere; faces are convex polygons in cyclic order (winding is re-oriented by the constructor). |
| `ObjMesh` | `ObjMesh.hpp` | `std::vector<glm::vec3> vertices; std::vector<std::array<uint32_t, 3>> triangles;` | Triangle soup; UVs/normals ignored; faces are fan-triangulated and negative OBJ indices are supported. |
| `RoadSpline::ControlPoint` | `RoadSpline.hpp` | `glm::vec3 position; glm::vec3 up;` | Defaults: position zero, up `(0,1,0)`; also constructible as `ControlPoint(pos, upVec)`. |
| `SvgContour` | `SvgContour.hpp` | `std::vector<glm::vec2> points; bool closed = true;` | Normalized `[-1,1]` polyline; open paths may exceed the range. |

## Free functions

- `const ConvexPolyhedronMesh &RegularPolyhedronMeshes::tetrahedron()`
- `const ConvexPolyhedronMesh &RegularPolyhedronMeshes::hexahedron()`
- `const ConvexPolyhedronMesh &RegularPolyhedronMeshes::octahedron()`
- `const ConvexPolyhedronMesh &RegularPolyhedronMeshes::dodecahedron()`
- `const ConvexPolyhedronMesh &RegularPolyhedronMeshes::icosahedron()`
- All return unit-circumradius meshes centred on the local origin, built with `ConvexPolyhedronDistanceFunction::hullFaces`.

## Contracts

- `bias` is the octree leaf size: sharp polyhedra bevel their edges by roughly one cell so the trilinear lattice can reproduce the silhouette; `SphereDistanceFunction::getSphere()` (and most conservative bounds) add `max(bias, 0)` only to the bounding sphere, never to `distance()`.
- Sphere, capsule, tapered capsule, tapered cylinder, prism, capped-torus and chain-link fields multiply their local distance by the minimum model scale under non-uniform scaling; the box field evaluates `boxDistance` in scaled local space. Prism, torus and chain-link parameters are normalized local units scaled by the model transform. Cached world-space polyhedra stay exact for affine transforms. `SphereDistanceFunction`'s bounding sphere uses the maximum semi-axis (`max(|scale|)`) rather than the isotropic diagonal approximation, preventing clipped anisotropic ellipsoid tips (procedural_biomes rock outcrops).
- `ObjDistanceFunction` and `SvgShape` load from disk and leave the field empty on failure, making the apply a no-op. The SVG loader also tries `bin/<path>` and `../<path>`.
- `HeightMapDistanceFunction` references its `HeightMap`; `SatelliteDistance` owns its raster and `HeightMap`; `OctreeDifferenceFunction` references its `Octree`; `RoadDistanceFunction` references its `RoadSpline`; `SvgPolygonDistanceFunction` shares ownership of its `SvgShape`. All referenced objects must outlive the field.
- `HeightMapDistanceFunction` and `SatelliteDistance` are infinite and unbounded; clip them with a finite `IntersectedDistanceFunction` before use as an octree root bound.
- Base contract: [../core/API.md](../core/API.md). Wrappers: [../operations/API.md](../operations/API.md). Effects: [../effects/API.md](../effects/API.md). Folder overview: [README.md](README.md).


### `RoundedBoxDistanceFunction` (`RoundedBoxDistanceFunction.hpp`)

Rounded box: local-space box distance with half extents `max(model.scale - radius, 1e-4)` minus `radius`; `radius` is clamped to `[0, 0.95 * min(scale)]` in the constructor. Inherits `SignedDistanceFunction`.
- `RoundedBoxDistanceFunction(const Transformation& model, float radius, float bias)`.
- `float radius` (resolved clamped corner radius).
- `float distance(const glm::vec3& p) const override`; `BoundingSphere getSphere(const Transformation& model, float bias) const override`.

### `StadiumBowlDistanceFunction` (`StadiumBowlDistanceFunction.hpp`)
Extruded rounded-rectangle wall/ring; inherits `SignedDistanceFunction`.
- Fields `outerHalfExtents`, `outerCornerRadius`, `innerHalfExtents`, `innerCornerRadius`, `halfHeight`.
- `StadiumBowlDistanceFunction(const glm::vec2& outerHalfExtents, float outerCornerRadius, const glm::vec2& innerHalfExtents, float innerCornerRadius, float halfHeight, const Transformation& model = Transformation(), float bias = 0.0f)`.
- `float distance(const glm::vec3& p) const override` — exact `roundedBox2D` outer minus inner combined with the vertical interval by conservative extrusion; multiplied by the minimum model scale.
- `BoundingSphere getSphere(const Transformation& model, float bias) const override` — finite conservative sphere.
- `static float roundedBox2D(const glm::vec2& p, const glm::vec2& halfExtents, float cornerRadius)` — exact 2D rounded-rectangle distance (negative inside), shared by the stand/roof fields.

### `TerracedStandDistanceFunction` (`TerracedStandDistanceFunction.hpp`)
Finite stepped terrace ring over a rounded-rectangle footprint; inherits `SignedDistanceFunction`.
- Fields `innerHalfExtents`, `innerCornerRadius`, `rowCount`, `treadDepth`, `rowHeight`, `baseHeight`.
- `TerracedStandDistanceFunction(const glm::vec2& innerHalfExtents, float innerCornerRadius, int rowCount, float treadDepth, float rowHeight, float baseHeight = 0.0f, const Transformation& model = Transformation(), float bias = 0.0f)`.
- `float totalDepth() const`, `float topHeight() const`.
- `float distance(const glm::vec3& p) const override` — finite row profile with no periodic continuation outside `[0,rowCount)`; conservative 1-Lipschitz.
- `BoundingSphere getSphere(const Transformation& model, float bias) const override`.

### `GoalNetDistanceFunction` (`GoalNetDistanceFunction.hpp`)
Finite goal-net grid; inherits `SignedDistanceFunction`.
- Fields `halfExtents` (half width/height/depth goal box), `cordRadius`, `cellSize`.
- `GoalNetDistanceFunction(const glm::vec3& halfExtents, float cordRadius, float cellSize, const Transformation& model = Transformation(), float bias = 0.0f)`.
- `float distance(const glm::vec3& p) const override` — hard union of finite capsules on the back, two sides and top; lattice indices clamp to finite counts.
- `BoundingSphere getSphere(const Transformation& model, float bias) const override`.

### `StadiumRoofDistanceFunction` (`StadiumRoofDistanceFunction.hpp`)
Flat extruded rounded-rectangle ring canopy; inherits `SignedDistanceFunction`.
- Fields `outerHalfExtents`, `outerCornerRadius`, `innerHalfExtents`, `innerCornerRadius`, `halfThickness`.
- `StadiumRoofDistanceFunction(const glm::vec2& outerHalfExtents, float outerCornerRadius, const glm::vec2& innerHalfExtents, float innerCornerRadius, float halfThickness, const Transformation& model = Transformation(), float bias = 0.0f)`.
- `float distance(const glm::vec3& p) const override`, `BoundingSphere getSphere(const Transformation& model, float bias) const override`.
