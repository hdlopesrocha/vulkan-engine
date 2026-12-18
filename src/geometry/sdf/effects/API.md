# `src/geometry/sdf/effects/` API

CPU effect wrappers that perturb an existing signed distance field while preserving it as a conservative field for octree classification and sphere tracing.

## Classes

### `SignedDistanceEffect` (`SignedDistanceEffect.hpp`)
Base wrapper over a referenced source field; inherits `SignedDistanceFunction`.
- `SignedDistanceEffect(SignedDistanceFunction &function_, const Transformation &model, float bias)` — stores the source reference and the effect's conservative sphere.
- `~SignedDistanceEffect()`
- `ContainmentType check(const BoundingCube &cube) const override`
- `bool isContained(const BoundingCube &cube) const override`
- `glm::vec3 getCenter() const override`
- `bool isInfinite() const override` — forwards the source field's infinity flag.
- Protected fields: `SignedDistanceFunction &function`, `BoundingSphere sphere`.

### `PerlinDistortDistanceEffect` (`PerlinDistortDistanceEffect.hpp`)
Fractal Perlin displacement applied as a query-space offset, one decorrelated field per axis; inherits `SignedDistanceEffect`.
- Public fields: `float amplitude`, `float frequency`, `glm::vec3 offset`, `float brightness`, `float contrast`.
- `PerlinDistortDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float frequency_, glm::vec3 offset_, float brightness_, float contrast_, const Transformation &model, float bias)`
- `float distance(const glm::vec3 &p) const override`

### `PerlinCarveDistanceEffect` (`PerlinCarveDistanceEffect.hpp`)
Fractal Perlin carve that contributes only above a threshold, producing eroded pockets; inherits `SignedDistanceEffect`.
- Public fields: `float amplitude`, `float frequency`, `float threshold = 0.1f`, `glm::vec3 offset`, `float brightness`, `float contrast`.
- `PerlinCarveDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float frequency_, glm::vec3 offset_, float brightness_, float contrast_, const Transformation &model, float bias)`
- `float distance(const glm::vec3 &p) const override`
- `threshold` is not a constructor argument; assign the member to override the default.

### `RidgedNoiseDistortDistanceEffect` (`RidgedNoiseDistortDistanceEffect.hpp`)
Six-octave ridged-noise domain warp, one decorrelated field per axis, applied as a query-space offset; inherits `SignedDistanceEffect`.
- Public fields: `float amplitude`, `float frequency`, `glm::vec3 offset`, `float brightness`, `float contrast`.
- `RidgedNoiseDistortDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float frequency_, glm::vec3 offset_, float brightness_, float contrast_, const Transformation &model, float bias)`
- `float distance(const glm::vec3 &p) const override`
- Each octave contributes `amp * (1 - |Perlin|)^2`; the normalized field is remapped to `[-1, 1]` per axis before the amplitude is applied.
- The conservative Lipschitz divisor is `1 + 36.6 * |amplitude| * |frequency| * max(1, |contrast|)` (the `[-1, 1]` remap doubles the `18.3` gradient bound of the raw ridge field).

### `RidgedNoiseCarveDistanceEffect` (`RidgedNoiseCarveDistanceEffect.hpp`)
Thresholded ridged-noise carve: only crests above `threshold` add distance; inherits `SignedDistanceEffect`.
- Public fields: `float amplitude`, `float frequency`, `float threshold = 0.1f`, `glm::vec3 offset`, `float brightness`, `float contrast`.
- `RidgedNoiseCarveDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float frequency_, glm::vec3 offset_, float brightness_, float contrast_, const Transformation &model, float bias)`
- `float distance(const glm::vec3 &p) const override`
- `threshold` is not a constructor argument; assign the member to override the default.
- The conservative Lipschitz divisor is `1 + 18.3 * |amplitude| * |frequency| * max(1, |contrast|)`.

### `SineDistortDistanceEffect` (`SineDistortDistanceEffect.hpp`)
Sinusoidal displacement at a fixed frequency and offset; inherits `SignedDistanceEffect`.
- Public fields: `float amplitude`, `float frequency`, `glm::vec3 offset`.
- `SineDistortDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float frequency_, glm::vec3 offset_, const Transformation &model, float bias)`
- `float distance(const glm::vec3 &p) const override`

### `VoronoiCarveDistanceEffect` (`VoronoiCarveDistanceEffect.hpp`)
Voronoi cell carve with a Perlin domain warp and brightness/contrast shaping; inherits `SignedDistanceEffect`.
- Public fields: `float amplitude`, `float cellSize`, `glm::vec3 offset`, `float brightness`, `float contrast`.
- `VoronoiCarveDistanceEffect(SignedDistanceFunction &function_, float amplitude_, float cellSize_, glm::vec3 offset_, float brightness_, float contrast_, const Transformation &model, float bias)`
- `float distance(const glm::vec3 &p) const override`

### `RockChopDistanceEffect` (`RockChopDistanceEffect.hpp`)
Deterministic position-seeded half-space cuts rounded by a polynomial smooth max, plus low-amplitude four-octave Perlin roughening; inherits `SignedDistanceEffect`.
- Public fields: `float noiseAmplitude`, `float noiseFrequency`.
- `RockChopDistanceEffect(SignedDistanceFunction &function_, float noiseAmplitude_, float noiseFrequency_, float smoothRadius, int cutCount, float cutInsetFraction, const Transformation &model, float bias)` — `cutCount` is clamped to 24; `cutInsetFraction` is the fraction of the base bounding radius pushed into the rock.
- `float distance(const glm::vec3 &p) const override`

## Structs and enums

None declared in this folder.

## Free functions

None.

## Contracts

- Every effect returns a conservative (1-Lipschitz-normalized) field: the zero set is preserved while the octree and sphere tracing remain valid.
- The ridged effects use `sum(amp * (1 - |Perlin|)^2) / sum(amp)` with six octaves (lacunarity 2, gain 0.5); the raw field's conservative gradient bound is `18.3` per unit frequency, doubled to `36.6` once the distort signal is remapped to `[-1, 1]`. Both divisor formulas also include `max(1, |contrast|)` because brightness/contrast scales the field before the final clamp.
- The source `SignedDistanceFunction` is referenced, not owned; it must outlive the effect wrapper.
- `SignedDistanceEffect` stores the source's center at construction; `check()`/`isContained()` use the effect's own conservative sphere, and `isInfinite()` forwards the source.
- `RockChopDistanceEffect` is deterministic for a given world position, so repeated stamps reproduce the same silhouette.
- Effects run on the CPU during octree application; the GPU SDF path uses shader-side effects under `shaders/includes/sdf/`.
- Base contract: [../core/API.md](../core/API.md). Related wrappers: [../operations/API.md](../operations/API.md). Folder overview: [README.md](README.md).
