# `shaders/includes/noise/`

Procedural noise shared by every shader family. `Perlin.glsl` is the full 3D/4D gradient-noise library with analytic derivatives and fBm, while `Perlin2D.glsl` is a dependency-free 2D variant for shaders that must not pull in the 3D stack.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `Perlin.glsl` | PCG-style integer hash (`pcgHash`, `uintToUnitFloat`), `hash33`/`hash44`, `perlinNoise3D`, `perlinNoise4D`, gradient variants and `fbm()` overloads for 3D/4D. Used by sky, water, SDF, wind, vegetation and post-process shaders. |
| `Perlin2D.glsl` | 2D fade, `perlin2d_hash12`/`hash13`, a gradient table, `perlin2d_grad` and `perlin2()`; used by the grass placement bake, vegetation/impostor vertex shaders, land-brush classification and displacement. |

## Notes

- `Perlin.glsl` uses bit-mixing instead of `fract(sin(dot(...)))` to avoid SFU cost and large-coordinate precision artefacts; the PCG helpers are guarded separately so other libraries can share them.
- Include `Perlin.glsl` before [`../vegetation/WindField.glsl`](../vegetation/WindField.glsl), which requires `perlinNoise3D`; `Perlin2D.glsl` has no dependencies and can be included first.
- Both files are pure functions of their coordinates and carry no descriptor bindings, so they are safe in vertex, fragment and compute stages.
