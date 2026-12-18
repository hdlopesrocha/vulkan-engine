# `shaders/includes/noise/`

Procedural noise shared by every shader family. `Perlin.glsl` is the full 3D/4D gradient-noise library with analytic derivatives and fBm, `Perlin2D.glsl` is a dependency-free 2D variant for shaders that must not pull in the 3D stack, and `MixNoise.glsl` samples the precomputed seamless noise array used by the two-level material mixing.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `Perlin.glsl` | PCG-style integer hash (`pcgHash`, `uintToUnitFloat`), `hash33`/`hash44`, `perlinNoise3D`, `perlinNoise4D`, gradient variants and `fbm()` overloads for 3D/4D. Used by sky, water, SDF, wind, vegetation and post-process shaders. |
| `Perlin2D.glsl` | 2D fade, `perlin2d_hash12`/`hash13`, a gradient table, `perlin2d_grad` and `perlin2()`; used by the grass placement bake, vegetation/impostor vertex shaders, land-brush classification and displacement. |
| `MixNoise.glsl` | Material-mixing mask: declares set 0 binding 14 (`sampler2DArray mixNoiseArray`), picks the world projection that matches the surface orientation (`mixNoiseProject`), shapes 1–4 fBm octaves (`mixNoiseShaped`), or evaluates an analytic Voronoi F1 field (`mixVoronoiValue` / `mixNoiseShapedVoronoi`). `mixNoiseShapedSelected` dispatches on the per-mixer noise type. |
| `ProceduralNoise.glsl` | Seamlessly tileable periodic 2D noise for the procedural texture generator: `ProcVoronoi` (`f1`, `f2`, `edge`, `cellHash`), integer-period Perlin (`procTilePerlin`), integer-rounded-octave FBM (`procTileFbm`) and wrapped 3x3 jittered Voronoi (`procTileVoronoi`), reusing `Perlin2D.glsl` hashes/fade/gradient table. Pure functions, no descriptor bindings. |

## Notes

- `Perlin.glsl` uses bit-mixing instead of `fract(sin(dot(...)))` to avoid SFU cost and large-coordinate precision artefacts; the PCG helpers are guarded separately so other libraries can share them.
- Include `Perlin.glsl` before [`../weather/WindField.glsl`](../weather/WindField.glsl), which requires `perlinNoise3D`; `Perlin2D.glsl` has no dependencies and can be included first.
- `Perlin.glsl`, `Perlin2D.glsl` and `ProceduralNoise.glsl` are pure functions of their coordinates and carry no descriptor bindings, so they are safe in vertex, fragment and compute stages.
- `MixNoise.glsl` is the exception: it declares a descriptor binding, so include it exactly once per module (it is guarded) and only in stages that can bind set 0. In practice the fragment stage (solid/raymarch shading) and the retained vegetation placement compute shader. The mask is **sampled, never generated**: the array is uploaded once by [`src/render/gpu/resources/NoiseTextureLibrary`](../../../services/NoiseTextureLibrary.hpp), and nothing regenerates it per frame.
- The Perlin path reads `mixNoiseArray` only; the Voronoi path is analytic with per-mixer parameters. Both are pure functions of world position/normal, so masks stay identical across vendors and chunk borders.
- Design note: [`docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md).
