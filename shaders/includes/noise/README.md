# `shaders/includes/noise/`

Procedural noise shared by every shader family. `Perlin.glsl` is the full 3D/4D gradient-noise library with analytic derivatives and fBm, `Perlin2D.glsl` is a dependency-free 2D variant for shaders that must not pull in the 3D stack, and `MixNoise.glsl` samples the precomputed seamless noise array used by the two-level material mixing.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `Perlin.glsl` | PCG-style integer hash (`pcgHash`, `uintToUnitFloat`), `hash33`/`hash44`, `perlinNoise3D`, `perlinNoise4D`, gradient variants and `fbm()` overloads for 3D/4D. Used by sky, water, SDF, wind, vegetation and post-process shaders. |
| `Perlin2D.glsl` | 2D fade, `perlin2d_hash12`/`hash13`, a gradient table, `perlin2d_grad` and `perlin2()`; used by the grass placement bake, vegetation/impostor vertex shaders, land-brush classification and displacement. |
| `MixNoise.glsl` | Material-mixing mask: declares set 0 binding 14 (`sampler2DArray mixNoiseArray`), picks the world projection that matches the surface orientation (`mixNoiseProject`) and shapes 1–4 fBm octaves into one contrasting/smoothstepped mask (`mixNoiseShaped`). Both mixing levels consume it. |

## Notes

- `Perlin.glsl` uses bit-mixing instead of `fract(sin(dot(...)))` to avoid SFU cost and large-coordinate precision artefacts; the PCG helpers are guarded separately so other libraries can share them.
- Include `Perlin.glsl` before [`../weather/WindField.glsl`](../weather/WindField.glsl), which requires `perlinNoise3D`; `Perlin2D.glsl` has no dependencies and can be included first.
- `Perlin.glsl` and `Perlin2D.glsl` are pure functions of their coordinates and carry no descriptor bindings, so they are safe in vertex, fragment and compute stages.
- `MixNoise.glsl` is the exception: it declares a descriptor binding, so include it exactly once per module (it is guarded) and only in stages that can bind set 0. In practice the fragment stage (solid/raymarch shading) and the retained vegetation placement compute shader. The mask is **sampled, never generated**: the array is uploaded once by [`services/NoiseTextureLibrary`](../../../services/NoiseTextureLibrary.hpp), and nothing regenerates it per frame.
- The shading shaders contain no procedural Perlin for mixing: the material hierarchy reads `mixNoiseArray` only, so terrain masks are identical across vendors and chunk borders.
- Design note: [`docs/material_mixing.md`](../../../docs/material_mixing.md).
