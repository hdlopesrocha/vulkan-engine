# `shaders/includes/weather/` API

Dynamic ground-snow shader helpers. Requires the canonical `SkyUniform` block
as `sky` (set 0 binding 6). `Snow.glsl` includes `noise/Perlin.glsl` (guarded).

## Functions

- `bool snowActive()` — true when `sky.snowEnabled != 0`, `snowAmount > 0` and `snowMaxHeight > 0`.
- `float snowNoise01(vec3 p)` — two-octave organic 0..1 sample at `sky.snowNoiseScale`.
- `void snowSample(vec3 p, vec3 n, out float presence, out float height, out float noise01)` — one full sample; `n` is the base terrain normal.
- `float snowPresence(vec3 p, vec3 n)` — albedo coverage in [0,1] (amount applied).
- `float snowHeight(vec3 p, vec3 n)` — outward geometric offset in metres.
- `vec3 snowHeightGradient(vec3 p, vec3 baseN)` — world-space gradient of the height field (tetrahedron stencil).
- `vec3 snowSurfaceNormal(vec3 p, vec3 baseN)` — `normalize(baseN - grad(snow))`, for the raster/bump path.
- `vec3 snowAdjustNormal(vec3 p, vec3 baseN, vec3 fieldN)` — adds the snow gradient to an existing field normal (raymarch path).
- `float snowHeightBound()` — conservative maximum offset, used by the root AABB and march band.
- `float snowFeatureWavelength()` — `0.5 / snowNoiseScale`, the march feature band.

## Contracts

- `n` must be the **base** terrain normal for coverage/slope; the snow-perturbed
  normal would over-gate snow on steep faces.
- `snowHeight()` is the only geometric term. The raymarch subtracts it from the
  field; the shading path uses it for albedo/roughness and normal correction.
- All thresholds are sanitised on the CPU (`SnowSettings` in `weather/`); the
  GLSL still uses defined `smoothstep`/division forms for edited live values.
