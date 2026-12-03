# `shaders/renderer/wind/` API

Wind visualization interface: speed-coloured trail ribbons generated from the particle simulation and a fullscreen isosurface of the shared wind field's speed.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `WindTrail.vert` | Vertex | none | No vertex attributes; geometry is generated from `gl_VertexIndex` as `(particle, trail segment, quad corner)` with `particleCount * segments * 6` vertices. Set 0 bindings 0 `WindParticlesBlock` (std140, `WindParticlesUBO`), 1 `Particles` (`std430`, `WindParticle[]`), 2 `TrailSamples` (`std430`, `vec4[]`), 3 `TrailSpeeds` (`std430`, `float[]`). Outputs: location 0 `float vLateral`, 1 `float vFade`, 2 `float vSpeed`. |
| `WindTrail.frag` | Fragment | none | Inputs: `vLateral`, `vFade`, `vSpeed`; set 0 `WindParticlesBlock` (binding 0). Output: location 0 `vec4 outColor` (straight alpha); `discard`s when `alpha <= 0.002`. |
| `WindRaymarchRenderer.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | none | Inputs: set 0 `WindRaymarchBlock` (binding 0, std140 `WindRaymarchUBO`), `sceneDepthTex` (binding 1), `WindFieldBlock` (binding 27, declared by `WindField.glsl`). Output: location 0 `vec4 outColor`; `discard`s when the ray has no positive clip distance, the field has no sign change, or the fade alpha is `<= 0.002`. |

## Parameters

- `WindParticlesUBO` (224 B): `viewProjection`, `invViewProjection`, `timing` (x = wind clock, y = dt, z = particle count, w = spawn seed), `trail` (x = duration, y = sample interval, z = ring capacity, w = width px), `style` (x = speed for full red, y = peak opacity), `spawn` (x = spawn near, y = spawn far, z = viewport width, w = height), `cameraPosition`, `extra` (x = frustum margin, y = fade-in time, z = wind-enabled flag). Canonical layout: [`../../ubo/WindParticlesUBO.glsl`](../../ubo/WindParticlesUBO.glsl).
- Wind particle/trail type: [`../../includes/wind/WindParticle.glsl`](../../includes/wind/WindParticle.glsl) (`WindParticle` std430 48 B; `WIND_TRAIL_CAPACITY = 192`).
- `WindRaymarchUBO` (112 B): `invViewProjection`, `surface` (x = target speed m/s, y = max distance m, z = steps, w = opacity), `viewport` (x = width px, y = height px, z = wind clock, w = unused), `cameraPosition`. Canonical layout: [`../../ubo/WindRaymarchUBO.glsl`](../../ubo/WindRaymarchUBO.glsl).
- Shared field block (set 0 binding 27) and sampling helpers: [`../../includes/vegetation/WindField.glsl`](../../includes/vegetation/WindField.glsl); `Perlin.glsl` is included first by the raymarch stage.
- No push constants in this folder.

## Contracts

- Trails are advected particle ribbons: the vertex stage indexes the ring buffer written by `shaders/computation/wind/WindParticles.comp`, expands each segment into a screen-space-oriented quad with width `trail.w`, and fades by age (`trail.x`) plus a spawn fade (`extra.y`). The fragment maps `vSpeed / style.x` through a four-stop blue-green-yellow-red ramp, multiplies by `style.y` and the lateral falloff, and outputs straight-alpha colour.
- Trails are drawn after the post-process composite with alpha blending and depth test/write disabled; they are a screen-space visualization overlay.
- The raymarch stage clips the field volume at the solid-pass scene depth (binding 1) and writes the shaded isosurface where `|wind|` crosses `surface.x`; `surface.y` bounds the march, `surface.z` is the step budget clamped to `[8, 128]`, `surface.w` is the base opacity, and `discard` covers a missing crossing or a faded-out hit.
- CPU owners: [`../../../vulkan/renderer/wind/WindRenderer.hpp`](../../../vulkan/renderer/wind/WindRenderer.hpp) for trails and [`../../../vulkan/renderer/wind/WindRaymarchRenderer.hpp`](../../../vulkan/renderer/wind/WindRaymarchRenderer.hpp) for the isosurface. Post-process wind debug overlay: [`../post/API.md`](../post/API.md).
