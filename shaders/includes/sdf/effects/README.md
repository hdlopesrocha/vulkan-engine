# `shaders/includes/sdf/effects/`

GLSL mirrors of the CPU brush distance effects in [`src/geometry/sdf/effects/`](../../../../sdf/effects/). Each helper reproduces one `*DistanceEffect` evaluation so the GPU brush field matches the brush the host applies to the octree. Formulas are kept in sync with the C++ implementations.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `Effects.glsl` | Umbrella include that pulls in the common helper and all effect mirrors. |
| `EffectsCommon.glsl` | Shared brightness/contrast transfer `sdfEffectBc()` matching the CPU effect base. |
| `PerlinDistort.glsl` | Six-octave vector Perlin domain warp used by `PerlinDistortDistanceEffect`. |
| `PerlinCarve.glsl` | Positive-only thresholded fractal noise added to the distance, mirroring `PerlinCarveDistanceEffect`. |
| `RidgedNoiseCommon.glsl` | Normalized six-octave ridged field `(1 - abs(Perlin))^2`, shared by the ridged distort/carve mirrors. |
| `RidgedNoiseDistort.glsl` | Three decorrelated ridged fields remapped to `[-1, 1]` and used as a domain warp by `RidgedNoiseDistortDistanceEffect`. |
| `RidgedNoiseCarve.glsl` | Positive-only thresholded ridged field added to the distance, mirroring `RidgedNoiseCarveDistanceEffect`. |
| `SineDistort.glsl` | Three separable sine/cosine products used as a domain warp by `SineDistortDistanceEffect`. |
| `VoronoiCarve.glsl` | Voronoi cell carve; the CPU `stb_perlin` cell offsets are replaced by a documented deterministic integer hash. |

## Notes

- Consumer: [`includes/brush/BrushSdf.glsl`](../../brush/BrushSdf.glsl), which builds the effect stack for the brush preview and the solid paint/remove test.
- Domain-warp effects return a displacement that the caller applies to the sample point; carve effects return a distance offset. The Lipschitz scale is applied by the brush wrapper, not by the individual effect.
- The CPU/GPU fields are visually equivalent but not bit-identical where `stb_perlin` is replaced by the engine hash; this approximation is documented at each helper.
