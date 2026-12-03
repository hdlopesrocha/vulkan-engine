# `shaders/renderer/wind/`

Two wind visualizations over the shared 3D fBm wind field: speed-coloured trail ribbons for the advected particles, and a fullscreen isosurface of the field's velocity magnitude.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `WindTrail.vert` | Vertex | Generates particle trail geometry from `gl_VertexIndex` alone, expanding each trail segment into a screen-space-oriented quad with lateral falloff, age fade and endpoint speed. |
| `WindTrail.frag` | Fragment | Maps the local wind speed through a four-stop blue-green-yellow-red ramp and outputs straight-alpha colour for blending. |
| `WindRaymarchRenderer.frag` | Fragment | Marches the field along each view ray up to the scene depth, finds and bisects the first sign change of `targetSpeed - abs(wind)`, and shades the isosurface with a gradient normal and local flow direction. |

## Notes

- `WindTrail.vert` reads the particle buffer and trail ring written by `shaders/computation/wind/WindParticles.comp`, plus [`WindParticle.glsl`](../../includes/wind/WindParticle.glsl); the trails are blended over the composited frame with depth test and depth write disabled.
- `WindRaymarchRenderer.frag` uses the shared [`../Fullscreen.vert`](../Fullscreen.vert), declares the parameter block from [`WindRaymarchUBO.glsl`](../../ubo/WindRaymarchUBO.glsl) and samples the solid pass depth (binding 1) only to clip the march.
- Both field consumers sample the same [`WindField.glsl`](../../includes/vegetation/WindField.glsl) binding 27 used by vegetation, fire and clouds.
- CPU owners: [`WindRenderer`](../../../vulkan/renderer/wind/WindRenderer.hpp) for trails and [`WindRaymarchRenderer`](../../../vulkan/renderer/wind/WindRaymarchRenderer.hpp) for the isosurface. Both record after the post-process composite.
