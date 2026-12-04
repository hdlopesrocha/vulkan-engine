# `shaders/renderer/tree/`

Draws far-distance tree billboards from a CPU-baked impostor atlas and writes them into the solid colour/depth pass, so they occlude and are occluded like the real SDF trees.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `TreeImpostor.vert` | Vertex | Places a ground-anchored quad per instance, blends the two nearest yaw columns and pitch rows, sways upper vertices with the renderer's wind constant, and culls instances closer than the impostor distance or beyond 20 km. |
| `TreeImpostor.frag` | Fragment | Samples the four blended cells, applies alpha-weighted coverage with a screen-space dither, tints with the instance colour and seasonal foliage tint, and writes opaque colour. |

## Notes

- The atlas stores `kAtlasColumns` yaw views (30 degrees apart) by `kAtlasRows` pitch rows (6, 22 and 42 degrees); the quad keeps the world +Y up axis and only turns toward the camera.
- The vertex stage computes the two nearest columns and rows and passes four UVs plus their bilinear weights. The fragment stage sums the four samples in premultiplied space so transparent leaf texels of one view cannot darken a neighbouring view.
- The pipeline is opaque with depth write enabled. The solid pass is single-sampled, so the fragment stage uses an ordered-dither coverage threshold as the alpha-to-coverage approximation instead of blending.
- The leaf colour/normal/params maps are consumed at bake time (card lighting, AO and opacity), so the runtime keeps one RGBA atlas and one sampler per layer; there is no second normal/params binding here.
- Scene parameters come from [`UniformObject.glsl`](../../ubo/UniformObject.glsl) and the atlas from set 1 binding 0. The push constant is 48 bytes: `params` (distance/columns/rows/tile), `rowPitch` (three row elevations) and `wind` (XZ direction, strength, elapsed time).
- CPU owner: [`TreeImpostorRenderer`](../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp), one instanced draw per asset; trees closer than the hand-off distance are switched back to SDF geometry by `MyApp`.
