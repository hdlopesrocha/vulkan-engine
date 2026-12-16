# `shaders/includes/noise/` API

Dependency-free procedural noise: integer-hash gradient noise, 3D/4D Perlin with analytic gradients and fBm, plus a 2D Perlin variant and the precomputed-array mask used by the material-mixing hierarchy.

## Entry points / bindings

`Perlin.glsl` and `Perlin2D.glsl` are pure function libraries with no descriptor bindings and are valid in vertex, fragment and compute stages. Each has its own include guard; `Perlin2D.glsl` has no dependencies.

`MixNoise.glsl` declares one binding and must be included by a stage that binds set 0:

| File | Binding | Declaration |
|------|---------|-------------|
| `MixNoise.glsl` | set 0 binding 14 | `layout(set = 0, binding = 14) uniform sampler2DArray mixNoiseArray;` (R8, precomputed, seamless) |

## Functions

### `Perlin.glsl`

- `uint pcgHash(uint v)` — PCG-style integer bit-mix; guarded by `PERLIN_GLSL_PCG_HELPERS` so other libraries can share it.
- `float uintToUnitFloat(uint x)` — map the top 23 bits to [0,1) without transcendentals.
- `vec3 hash33(vec3 p)` — three uncorrelated gradients in [-1,1].
- `vec4 hash44(vec4 p)` — four uncorrelated gradients in [-1,1].
- `float perlinNoise3D(vec3 p)` — 3D gradient noise, roughly [-1,1].
- `float perlinNoise4D(vec4 p)` — 4D gradient noise, roughly [-1,1].
- `float fbm(vec3 p, int octaves, float persistence, float lacunarity)` — normalized 3D fBm.
- `float fbm(vec4 p, int octaves, float persistence, float lacunarity)` — normalized 4D fBm.
- `float fbm(vec3 p, int octaves, float persistence)` — lacunarity 2.0 overload.
- `float fbm(vec4 p, int octaves, float persistence)` — lacunarity 2.0 overload.
- `float fbm(vec3 p, int octaves)` — persistence 0.5, lacunarity 2.0 overload.
- `vec4 perlinNoise4DGrad(vec4 p)` — returns `(value, d/dx, d/dy, d/dz)`; the w (time) derivative is dropped.
- `vec4 fbmGrad4D(vec4 p, int octaves, float persistence, float lacunarity)` — gradient of `fbm(vec4)`, chain rule by `frequency`; returns `(value, d/dx, d/dy, d/dz)`.

### `Perlin2D.glsl`

- `vec2 perlin2d_fade(vec2 t)` — quintic fade curve.
- `float perlin2d_hash12(vec2 p)` — 2D → [0,1) hash.
- `float perlin2d_hash13(vec3 p3)` — 3D → [0,1) hash.
- `vec2 perlin2d_grad(vec2 ip)` — unit gradient selected from the fixed 8-direction table.
- `float perlin2(vec2 p)` — 2D gradient noise, roughly [-1,1].

### `ProceduralNoise.glsl`
Pure periodic noise for the GPU procedural texture generator (includes `Perlin2D.glsl`; no descriptor bindings):
- `struct ProcVoronoi { float f1; float f2; float edge; float cellHash; }` — wrapped Voronoi distances, `f2-f1` edge and per-cell hash.
- `float procHash2(vec2 cell, float seed)`, `vec2 procGradient2(vec2 cell, float seed)` — periodic hash/gradient helpers.
- `float procTilePerlin(vec2 p, float period, float seed)` — periodic 2D gradient noise (wraps lattice indices by rounded integer `period`).
- `float procTileFbm(vec2 uv, float baseFrequency, int octaves, float persistence, float lacunarity, float seed)` — seamlessly tileable normalized fBm with integer-rounded octave frequencies/periods.
- `ProcVoronoi procTileVoronoi(vec2 uv, float cells, float jitter, float seed)` — periodic jittered Voronoi over the wrapped 3x3 cell neighbourhood.

### `MixNoise.glsl`

- `vec2 mixNoiseProject(vec3 worldPos, vec3 geomN)` — 2D world projection matching the surface orientation: `xz` for floors, `zy` when X dominates, `xy` otherwise. Keeps cliffs from stretching the mask and matches the triplanar basis.
- `float mixNoiseShaped(vec3 worldPos, vec3 geomN, vec4 noise, vec4 blend, vec4 height, float coordIndex)` — one shaped fBm mask in [0,1]. `noise` = `{layer, scale, offsetX, offsetY}`; `blend` = `{intensity, contrast, width, octaves}`; `height.w` is reused as the octave falloff (the height gate itself is applied by the caller). `coordIndex` offsets the sample position by a fixed pair (`37.17`, `-19.31`) to decorrelate the second partition coordinate of >2-way mixes without a second texture.
- `float mixVoronoiValue(vec2 p, vec4 voronoi, float seed)` — analytic F1 Voronoi mask in [0,1]. `voronoi` = `{cellScale, jitter, border, metric}` (`metric` 0 = Euclidean, 1 = Manhattan). No texture array is used.
- `float mixNoiseShapedVoronoi(...)` — applies the same contrast/width/intensity shaping to the Voronoi mask.
- `float mixNoiseShapedSelected(vec3 worldPos, vec3 geomN, vec4 noise, vec4 blend, vec4 height, vec4 voronoi, uvec4 flags, float coordIndex)` — dispatches on `flags.y`: `0` Perlin, `1` Voronoi. Both mixing levels call this wrapper.


## Types

| Type | Definition | Contract |
|------|------------|----------|
| `perlin2d_grad_table` | `const vec2[8]` of unit directions at 45° steps | Indexed by `int(perlin2d_hash12(ip) * 8.0) & 7`; avoids `cos`/`sin` in the hot path. |

## Contracts

- `ProceduralNoise.glsl` patterns are exactly periodic over `[0,1)^2` under REPEAT sampling; all frequencies/cell counts are integer-rounded on the GPU. It is included by [`../procedural/ProceduralTextureFields.glsl`](../procedural/ProceduralTextureFields.glsl).
- `Perlin.glsl` uses bit-mixing instead of `fract(sin(dot(...)))`; it is exact at large coordinates and has no vendor-specific behaviour.
- Include `Perlin.glsl` before [`../weather/WindField.glsl`](../weather/WindField.glsl) and [`../weather/Clouds.glsl`](../weather/Clouds.glsl), which require `perlinNoise3D`. `Perlin2D.glsl` can be included first.
- `MixNoise.glsl` uses the precomputed array for Perlin; Voronoi is evaluated analytically per mixer so its cell/jitter/border/metric parameters stay editable. In both cases the mask is world-space and chunk-independent. The mask is world-space and chunk-independent (`worldPos` in, same mask out), so neighbouring chunks agree at their border.
- Include `MixNoise.glsl` exactly once per module; it is included by [`../solid/MaterialMixCore.glsl`](../solid/MaterialMixCore.glsl) and re-exported through [`../solid/MaterialMixSample.glsl`](../solid/MaterialMixSample.glsl). It declares a set-0 binding, so it is only valid in stages whose pipeline layout carries the scene set (fragment shading, retained vegetation placement compute).
- `pcgHash()` / `uintToUnitFloat()` are the shared PCG helpers used by other libraries (for example stars and SDF hash noise); they are guarded separately from the rest of `Perlin.glsl`.
- `fbm()` divides by the accumulated amplitude, so its output stays bounded for any octave count. Octaves are a runtime loop bound; keep it small (≤ 6 in the shared wind field, ≤ 4 in the mixing mask).
- Related API: [`../API.md`](../API.md), [`../solid/API.md`](../solid/API.md), [`../vegetation/API.md`](../vegetation/API.md), [`../weather/API.md`](../weather/API.md), [`../sdf/API.md`](../sdf/API.md).
