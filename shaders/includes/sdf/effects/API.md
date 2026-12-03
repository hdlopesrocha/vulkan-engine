# `shaders/includes/sdf/effects/` API

GLSL mirrors of the CPU brush distance effects: brightness/contrast transfer, two domain warps and two carve fields.

## Entry points / bindings

None. `Effects.glsl` is the umbrella include for `EffectsCommon.glsl`, `PerlinDistort.glsl`, `PerlinCarve.glsl`, `SineDistort.glsl` and `VoronoiCarve.glsl`; no descriptor bindings.

## Functions

- `float sdfEffectBc(float c, float brightness, float contrast)` — shared brightness/contrast transfer matching the CPU effect base.
- `vec3 sdfEffectPerlinDistort(vec3 p, float frequency, float brightness, float contrast)` — six-octave vector Perlin domain warp.
- `float sdfEffectCarveFractal(vec3 p, float threshold, float frequency)` — positive-only thresholded fractal noise.
- `vec3 sdfEffectSineDisplacement(vec3 p, float frequency)` — three separable sine/cosine products.
- `float sdfEffectCellRand(ivec3 cell, uint channel)` — deterministic per-cell hash for the Voronoi carve.
- `float sdfEffectVoronoi3D(vec3 p, float cellSize)` — 3D Voronoi cell field.

## Types

None. Effects return either a `vec3` domain displacement or a `float` distance offset; the caller supplies the amplitude/frequency/threshold/cell size.

## Contracts

- The functions mirror [`sdf/effects/`](../../../../sdf/effects/) (`PerlinDistortDistanceEffect`, `PerlinCarveDistanceEffect`, `SineDistortDistanceEffect`, `VoronoiCarveDistanceEffect`) but are not bit-identical where `stb_perlin` is replaced by the engine hash (Perlin effects and the Voronoi cell offsets).
- Domain-warp effects (`sdfEffectPerlinDistort`, `sdfEffectSineDisplacement`) return a displacement applied to the sample point; carve effects (`sdfEffectCarveFractal`, `sdfEffectVoronoi3D`) return a distance offset. The Lipschitz divisor/bias is applied by [`../../brush/API.md`](../../brush/API.md), not here.
- Consumer: [`../../brush/BrushSdf.glsl`](../../brush/BrushSdf.glsl). Related API: [`../API.md`](../API.md), [`../../../../docs/`](../../../../docs/).
