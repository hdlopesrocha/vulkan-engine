# `src/world/terrain/`

Open-world height surface math, terrain generators and SDF integration helpers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `OpenWorldSurface.hpp/.cpp` | Existing Inigo Quilez fBM SDF terrain (`OpenWorldSurface`, nested `BaseShape`/`Parameters`). Keeps its public API, defaults, `Sphere` and map-preserving `CappedCylinder` construction, biome-gated open-field flattening and ridged erosion-mimic mountains unchanged. Uses `TerrainColumnGrid` for its baked column height/slope/SDF path. |
| `OpenWorldTerrainAlgorithm.hpp` | `OpenWorldTerrainAlgorithm` enum: `ClassicFbm` (default) and `FibonacciCurves`. |
| `FibonacciTerrainParameters.hpp/.cpp` | Independent parameter block for the Fibonacci generator (general/map, primary curves, Fibonacci hierarchy, branching, ridge/valley, terrain adaptation/flattening) with idempotent validation that clamps/repairs invalid or degenerate values. |
| `FibonacciRidgeProfile.hpp` | Ridge cross-section profile enum: `Gaussian`, `SharpCrest`, `BroadShoulder`. |
| `FibonacciTerrainCurve.hpp/.cpp` | Immutable curve description (origin/direction/length/width/amplitude/curvature/phase/seed/level/parent, sampled polyline and conservative influence bounds) with analytic centerline point/tangent and segment-projection + Newton-refined distance queries. |
| `FibonacciCurveNetwork.hpp/.cpp` | Deterministic Golden Angle primary anchor distribution, Fibonacci-scale recursive branching, raw structural height composition (bounded smooth max of ridge profiles plus curve-distance valley carve) and a 2D uniform-bin spatial acceleration structure. Immutable after construction and safe for concurrent CPU height queries. |
| `FibonacciTerrainSurface.hpp/.cpp` | `HeightFunction` + `SignedDistanceFunction` surface wrapping one `FibonacciCurveNetwork`: map-bounded column-grid bake with shared slope envelope, optional shared open-field biome flattening, conservative SDF sign/distance and unbaked fallback. Classic fBM is never evaluated here. |
| `TerrainColumnGrid.hpp/.cpp` | Shared map-bounded column grid: parallel height sampling of a `HeightFunction`, conservative per-node slope envelope over a probe disk, O(1) bilinear height/slope lookups and conservative signed heightfield distance. Used by both `OpenWorldSurface` and `FibonacciTerrainSurface`. Optional timing outputs split height bake and slope construction for benchmarks. |

## Shared terrain/SDF contract

Both generators implement the same `HeightFunction` and
`SignedDistanceFunction` interfaces over the 8,192 m Open World map box and
feed the same `OpenWorldTerrain` component pipeline. The bounded surface bakes a
$513\times513$ grid at 16 m spacing and stores a local upper bound on
$|\nabla H|$; its SDF scales the vertical height gap by
$1/\sqrt{1+s_{\max}^2}$ and clamps to a four-cell probe radius, which is a
conservative lower bound (not an exact Euclidean SDF) on the true 3D distance.
The map box clips the infinite heightfield through `IntersectedDistanceFunction`.
