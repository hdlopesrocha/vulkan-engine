# `shaders/renderer/tree/`

Draws far-distance tree billboards from a CPU-baked impostor atlas and writes them into the solid colour/depth pass, so they occlude and are occluded like the real SDF trees.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `TreeImpostor.vert` | Vertex | Places a ground-anchored quad per instance, selects the atlas view column from the yaw to the camera and culls instances closer than the impostor distance or beyond 20 km. |
| `TreeImpostor.frag` | Fragment | Samples the atlas, discards the hard alpha edge instead of blending, applies the instance tint and a sun-elevation term, and writes opaque colour. |

## Notes

- The atlas stores `kAtlasColumns` yaw views (45 degrees apart) by `kAtlasRows` pitch rows; the quad keeps the world +Y up axis and only turns toward the camera.
- The pipeline is opaque with depth write enabled, which is why the alpha edge is a `discard` rather than a blend.
- Scene parameters come from [`UniformObject.glsl`](../../ubo/UniformObject.glsl) and the atlas from set 1 binding 0.
- CPU owner: [`TreeImpostorRenderer`](../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp), one instanced draw per asset; trees closer than the hand-off distance are switched back to SDF geometry by `MyApp`.
