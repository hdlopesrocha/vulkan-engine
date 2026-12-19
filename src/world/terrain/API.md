# `src/world/terrain/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `OpenWorldSurface.hpp` | `OpenWorldSurface`, nested `BaseShape` (`Sphere`, `CappedCylinder`) and `Parameters` |
| `OpenWorldTerrainAlgorithm.hpp` | `enum class OpenWorldTerrainAlgorithm { ClassicFbm, FibonacciCurves }` |
| `FibonacciTerrainParameters.hpp` | `FibonacciTerrainParameters::validated()` and parameter fields |
| `FibonacciRidgeProfile.hpp` | `enum class FibonacciRidgeProfile { Gaussian, SharpCrest, BroadShoulder }` |
| `FibonacciTerrainCurve.hpp` | `FibonacciTerrainCurve` |
| `FibonacciCurveNetwork.hpp` | `FibonacciCurveNetwork` |
| `FibonacciTerrainSurface.hpp` | `FibonacciTerrainSurface` |
| `TerrainColumnGrid.hpp` | `TerrainColumnGrid` |

### `OpenWorldSurface` (`OpenWorldSurface.hpp`)

Existing Classic fBM terrain SDF. Public API unchanged: constructors
`OpenWorldSurface()`, `OpenWorldSurface(const Parameters&)`,
`OpenWorldSurface(const Parameters&, const BoundingBox& mapBounds, float columnStep)`;
`distance`, `isInfinite`, `check`, `isContained`, `getHeightAt`,
`parameters()`. `Parameters` keeps the MainScene noise/shape/inflation/
smoothness defaults plus optional flattening (`flattenOpenFields`, `waterLevel`,
`flattenTargetOffset`, `flattenBiomeScale`, `flattenBiomeThreshold`,
`flattenBiomeBlend`, `flattenBiomeSeed`, `flattenEdgeSoftness`) and ridged
mountains (`ridgedMountains`, `ridgeAmplitude`, `ridgeFrequency`,
`ridgeOctaves`, `ridgeLacunarity`, `ridgePersistence`,
`ridgeWarpAmplitude`, `ridgeWarpFrequency`, `ridgeCarveThreshold`,
`ridgeErosionStrength`, `ridgeBiomeThreshold`, `ridgeBiomeBlend`, `ridgeSeed`).
The bounded `CappedCylinder` path now delegates its grid/slope baking and
conservative distance to `TerrainColumnGrid` with identical public behaviour.

### `TerrainColumnGrid` (`TerrainColumnGrid.hpp`)

- `void bake(const BoundingBox& mapBounds, float columnStep, const HeightFunction& heightFunction, double* outBakeMs = nullptr, double* outSlopeMs = nullptr)` — samples the height function at grid nodes in parallel rows and builds the conservative slope envelope; optional timing outputs split height sampling and slope construction in milliseconds.
- `bool empty() const`, `bool hasSlopeBounds() const`, `int width() const`, `int height() const`, `float step() const`
- `bool heightAt(float x, float z, float& height) const` — bilinear height inside the grid.
- `bool columnAt(float x, float z, float& height, float& slope) const` — bilinear height plus interpolated conservative local slope bound.
- `float conservativeDistance(float x, float z, float y) const` — signed conservative heightfield distance inside the grid (negative below, positive above; probe-radius clamped).
- `float probeRadius() const`, `float globalMaxSlope() const`

### `FibonacciTerrainParameters` (`FibonacciTerrainParameters.hpp`)

Public fields (all default-initialized for the 8,192 m map and 512 m relief):
- General: `std::uint32_t seed`, `baseElevation`, `maxHeight`, `amplitude` (global ridge/carve multiplier), `mapWidth`, `mapDepth`, `globalScale`, `curveDensity`.
- Primary curves: `primaryCurveDensity`, `primaryLength`, `primaryRidgeWidth`, `primaryRidgeAmplitude`, `curvatureStrength`, `curvatureFrequency`, `angularPhase`, `curveVariation`.
- Fibonacci hierarchy: `hierarchyDepth` (1..4), `fibonacciLevels` (2..8), `scaleNormalization`, `lengthScale`, `widthScale`, `amplitudeScale`, `hierarchicalDensity`.
- Branching: `branchDensity`, `branchAngle`, `goldenAngleInfluence`, `branchVariation`, `childLengthScale`, `childWidthScale`, `childAmplitudeScale`, `branchCurvatureVariation`.
- Ridge/valley: `ridgeProfile` (`FibonacciRidgeProfile`), `ridgeSharpness`, `ridgeShoulderWidth`, `valleyDepth`, `valleyWidth`, `compositionSmoothing`, `maxHeightContribution`.
- Terrain adaptation: `minimumFeatureWidth`, `curveDetailLevel`, `columnSamplingResolution`, `waterLevel`, `flattenTargetOffset`, `flattenBiomeScale`, `flattenBiomeThreshold`, `flattenBiomeBlend`, `flattenBiomeSeed`, `flattenEdgeSoftness`, `biomeInfluence`.
- `FibonacciTerrainParameters validated() const` — returns a sanitized copy: finite checks, range clamps, map/minimum-width/sampling consistency, phase wrapping and enum repair; idempotent.

### `FibonacciTerrainCurve` (`FibonacciTerrainCurve.hpp`)

Public records: `origin`, `direction`, `normal`, `length`, `width`, `amplitude`, `curvature` (lateral sine amplitude in metres), `curvatureFrequency` (cycles over t), `phase`, `seed`, `level`, `parent` (-1 for primary), `points` (sampled polyline), `boundsMin`, `boundsMax` (influence AABB = centerline AABB inflated by `influenceRadius`), `influenceRadius`.
- `glm::vec2 positionAt(float t) const` — analytic centerline.
- `glm::vec2 tangentAt(float t) const` — normalized analytic tangent.
- `float distanceTo(float x, float z, float* outT = nullptr) const` — minimum polyline/segment estimate refined by local Newton on the analytic curve; optional closest parameter in [0,1].

### `FibonacciCurveNetwork` (`FibonacciCurveNetwork.hpp`)

- `FibonacciCurveNetwork(const FibonacciTerrainParameters& parameters = {}, glm::vec2 mapCenter = {0,0})` — validates parameters, generates the deterministic Golden Angle primary anchors, recursively branches by Fibonacci scale ratios, and builds the immutable spatial bins.
- `static float goldenAngle()`, `static float goldenAngleFraction()`
- `static float fibonacciScale(int fibonacciLevels, float scaleNormalization, int level)` — normalized Fibonacci hierarchy scale ratio.
- `static std::vector<glm::vec2> goldenAnchors(const FibonacciTerrainParameters&, glm::vec2 mapCenter = {})` — deterministic disk-to-rectangle mapped primary anchors.
- `const FibonacciTerrainParameters& parameters() const`, `const std::vector<FibonacciTerrainCurve>& curves() const`
- `float heightAt(float x, float z) const` — raw structural height (base + bounded composed curve ridges - valley carve, clamped to `maxHeight`) before open-field flattening.
- `const std::vector<std::uint32_t>& candidatesAt(float x, float z) const`, `std::size_t candidateCount(float x, float z) const` — spatial-bin lookup (empty outside map).
- `std::size_t spatialEntryCount() const`, `curvePointCount() const`, `memoryBytes() const`
- `float spatialCellSize() const`, `int spatialBinsX() const`, `int spatialBinsZ() const`, `glm::vec2 spatialOrigin() const`, `glm::vec2 spatialMax() const`, `glm::vec2 mapCenter() const`

### `FibonacciTerrainSurface` (`FibonacciTerrainSurface.hpp`)

Implements `HeightFunction` and `SignedDistanceFunction`.
- `FibonacciTerrainSurface()`; `explicit FibonacciTerrainSurface(const FibonacciTerrainParameters& parameters)` — unbounded/raw construction.
- `FibonacciTerrainSurface(const FibonacciTerrainParameters& parameters, const BoundingBox& mapBounds, float columnStep = 16.0f)` — map-bounded construction; bakes the column grid at `columnStep` (or `columnSamplingResolution` if non-positive).
- `float distance(const glm::vec3& p) const override` — conservative heightfield SDF with map-bounded grid path and finite fallback outside/unbounded (negative below, positive above).
- `bool isInfinite() const override` — true; `check`/`isContained` follow the infinite-surface contract.
- `float getHeightAt(float x, float z) const override` — interpolated baked height inside the grid, otherwise raw Fibonacci height with optional shared open-field flattening.
- `const FibonacciTerrainParameters& parameters() const`, `const FibonacciCurveNetwork& network() const`, `bool hasBakedGrid() const`, `float maxBakedSlope() const`
