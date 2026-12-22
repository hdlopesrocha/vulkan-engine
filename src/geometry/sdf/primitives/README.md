# `src/geometry/sdf/primitives/`

Concrete signed distance fields used by terrain, water, roads, brushes and the
test-object catalogue. Each field is placed by a `Transformation` and exposes a
conservative bounding sphere so the octree can prune whole cells without
sampling them.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `RoundedBoxDistanceFunction.*` | Rounded box with an exact local-space Euclidean SDF (half extents shrunk by a clamped corner radius, Minkowski sphere radius); used by the Procedural Texture Lab RoundedCube/Plane/Extend viewer shapes. |
| `BoxDistanceFunction.*`, `Box2DDistanceFunction.hpp`, `Circle2DDistanceFunction.hpp` | Axis-aligned box field (with a reusable `boxDistance` helper) and normalized 2D box/circle profiles for extrude/revolve. `BoxDistanceFunction` overrides `check`/`isContained` with the tight oriented box (world AABB disjoint test plus eight-corner containment) so `Octree::expand` stays at an aligned finite map root instead of growing to its diagonal bounding sphere. |
| `SphereDistanceFunction.*`, `CapsuleDistanceFunction.*`, `TaperedCapsuleDistanceFunction.*`, `CylinderDistanceFunction.*`, `TaperedCylinderDistanceFunction.*`, `ConeDistanceFunction.*`, `TorusDistanceFunction.*` | Closed-form analytic solids with their parameters stored directly on the class. `SphereDistanceFunction::getSphere()` computes its bounding sphere from the largest model semi-axis (`max(|scale.x|,|scale.y|,|scale.z|) + max(bias,0)`) instead of the isotropic `|scale|*sqrt(0.5)` approximation, so anisotropic ellipsoids (e.g. elongated rocks) cannot have their tips pruned by `Octree::shape()`. |
| `CappedTorusDistanceFunction.*` | Torus arc around local Y (ring in XZ, centered on +X) with rounded sweep-sphere end caps; `sweepAngle = 2*pi` is a full torus. |
| `ChainLinkDistanceFunction.*` | Stadium-centerline chain link in the local XY plane with a round tube (`halfStraight`, `bendRadius`, `tubeRadius`). |
| `TriangularPrismDistanceFunction.*`, `HexagonalPrismDistanceFunction.*` | Regular triangular (vertex +Y) and hexagonal (flat top/bottom) cross-sections in XY extruded along local Z; exact 2D convex-polygon distance combined with the Z slab. These dedicated definitions remain unchanged. |
| `PrismDistanceFunction.*` | Generic regular N-sided prism (`sides >= 3`, default 6): regular polygon in XY with circumradius `radius` (vertices at `k*2*pi/sides`, first vertex on +X) extruded along local Z from `-halfDepth` to `+halfDepth`. Exact O(1) 2D regular-polygon distance by symmetry folding (rotate by `-pi/N`, fold polar angle into `[-pi/N, +pi/N]`, then edge/corner distance against the apothem and half-edge) combined with the Z slab; non-uniform model scale multiplies by the smallest safe scale axis. |
| `Vesica2DDistanceFunction.*`, `RevolvedVesicaDistanceFunction.*` | Normalized vertical vesica piscis 2D profile and its 360° revolution around an arbitrary local axis (default Y). |
| `PyramidDistanceFunction.*`, `TetrahedronDistanceFunction.*`, `OctahedronDistanceFunction.*`, `DodecahedronDistanceFunction.*`, `IcosahedronDistanceFunction.*` | Polyhedral solids; pyramid/tetrahedron use cached world-space faces, octahedron uses a local closed form, and dodecahedron/icosahedron delegate to `ConvexPolyhedronDistanceFunction`. |
| `ConvexPolyhedronDistanceFunction.*`, `ConvexPolyhedronMesh.hpp`, `RegularPolyhedronMeshes.*` | Exact convex hull field with cached face planes and a sampling-bias bevel; provides the Platonic meshes and hull-face extraction. |
| `StarPolyhedronDistanceFunction.*`, `Star*DistanceFunction.*` | Stellated polyhedra: a convex base plus one pyramid per face, evaluated as a union of convex pieces. |
| `ObjDistanceFunction.*`, `ObjMesh.hpp` | Wavefront OBJ import, BVH-accelerated closest-triangle distance and angle-weighted pseudo-normal sign; keeps non-closed meshes stable. |
| `TriangleDistanceFunction.hpp`, `TriangleStripDistanceFunction.*` | Shared segment/triangle distance math and a thick four-vertex triangle-strip slab brush. |
| `HeightMapDistanceFunction.*` | Infinite heightfield field and `HeightFieldSurface` implementation; callers clip it with a finite `IntersectedDistanceFunction`. |
| `SatelliteDistance.*` | Raster/tile-backed heightfield SDF: owns a 16-bit satellite DEM (`RasterHeightFunction`) plus its `HeightMap`, maps it onto a world box and exposes the image's minimum tile size. It also implements `HeightFunction::getHeightAt`, so the scene-forest builder samples the same DEM. The Lisbon scene feeds it the EU-DEM `/vsizip/` tile list, which GDAL mosaics and warps in memory. |
| `CrenellatedWallDistanceFunction.*` | Crenellated curtain-wall solid: wall body, wall-walk, a merlon row on one outer edge and an optional low inner parapet, evaluated as one field so a long wall needs one octree stamp instead of one per merlon. Used by the Castelo de São Jorge. |
| `RobeDistanceFunction.*` | Flared, elliptical robe solid of revolution with eased hem/waist/shoulder radii and sinusoidal drapery flutes; used by the Cristo Rei figure. |
| `OctreeDifferenceFunction.*` | Box or sphere minus an existing octree field (`max(volume, -(treeSdf + bias))`), used to fill water volumes around already-built terrain. |
| `RoadDistanceFunction.*`, `RoadSpline.*` | Catmull-Rom road spline with closest-point range queries and a width/height ribbon field, including optional end caps. |
| `SvgPolygonDistanceFunction.*`, `SvgShape.*`, `SvgContour.hpp` | Dependency-free SVG parser (paths, primitives, transforms, fills) and its extruded, box-clipped polygon brush. |
| `StadiumBowlDistanceFunction.*` | Extruded rounded-rectangle ring (outer rounded box minus inner rounded box combined with the vertical slab): exact 2D rounded-box distance, conservative 1-Lipschitz CSG/extrusion, finite conservative bounding sphere; shared `roundedBox2D` helper. Used for stadium bowl/facade/roof rings. |
| `TerracedStandDistanceFunction.*` | Finite stepped terraced stand profile over the rounded-rectangle offset coordinate `q` and height `y`; runs `rowCount` finite treads/risers from an elevated `baseHeight` with no periodic continuation; conservative 1-Lipschitz bound. |
| `GoalNetDistanceFunction.*` | Finite rectangular goal-net grid built from uniformly spaced cord capsules on the back, side and top faces; lattice indices are clamped to finite counts and bounds enclose the whole net volume. Conservative distance, 1-Lipschitz cord union. |
| `StadiumRoofDistanceFunction.*` | Extruded rounded-rectangle ring canopy (flat roof annulus) with finite conservative bounds and conservative extrusion distance. |

## Notes

- `bias` is the octree leaf size: sharp polyhedra bevel their edges by roughly one cell so the trilinear lattice can reproduce the silhouette.
- Sphere, capsule, prism (including the generic N-sided `PrismDistanceFunction`), capped-torus and chain-link fields multiply their local distance by the minimum model scale under non-uniform scaling; the box field evaluates `boxDistance` in scaled local space. Prism circumradius/half-depth (`sides` clamped to `>= 3`, `radius` and `halfDepth` to `>= 1e-4`), torus major/minor radii and chain-link centerline/tube parameters are normalized local units scaled by the model transform. Cached world-space polyhedra stay exact for affine transforms.
- `ObjDistanceFunction` and `SvgShape` load from disk and leave the field empty on failure, making the apply a no-op; the SVG loader also tries `bin/<path>` and `../<path>`.
- `SatelliteDistance` owns its `RasterHeightFunction` and `HeightMap` by value, so it is not copyable or movable. Its tile-mosaic constructor accepts a list of GDAL sources, a target SRS and pixel size. It reports `isLoaded() == false` and an infinite distance when the raster cannot be decoded; the Lisbon loader checks it before applying. The field is infinite and must be clipped with a finite `IntersectedDistanceFunction`.
- `BoxDistanceFunction::boxDistance` is shared by the heightmap and the box-volume octree-difference clamp; the sphere-volume `OctreeDifferenceFunction` uses `length(p - center) - radius`.

## Stadium fields

`StadiumBowlDistanceFunction`, `TerracedStandDistanceFunction`,
`GoalNetDistanceFunction` and `StadiumRoofDistanceFunction` are reusable
arena/stadium SDF primitives extracted for the built-in `football-stadium`
scene. They keep the engine's negative-inside/positive-outside convention,
return metres, report finite conservative bounds and document whether each
combination is exact or conservative. CPU coverage lives in
`tests/football_stadium_sdf_test.cpp` (`scripts/test_football_stadium_sdf.sh`).
