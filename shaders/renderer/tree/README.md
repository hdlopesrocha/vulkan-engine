# `shaders/renderer/tree/`

Draws far-distance tree billboards from a CPU-baked albedo + shading atlas and writes them into the solid colour/depth pass, so they occlude and are occluded like the real SDF trees.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `TreeImpostor.vert` | Vertex | Places a ground-anchored quad per instance, blends the two nearest yaw columns and pitch rows, passes the instance yaw, sways upper vertices with the renderer's wind constant, and culls instances closer than the per-asset near-cull distance (`params.x`) or beyond 20 km. |
| `TreeImpostor.frag` | Fragment | Samples four premultiplied albedo cells, dithers the leaf cut-out coverage, then re-lights the pixel from the packed tree-space normal/leaf-mask/AO atlas with the live sun, ambient, back-light and specular of the near leaf cards, plus the unshadowed scene point-light loop (range cutoff, inverse-power falloff, mask-gated back-light transmission and the same Blinn specular). |

## Notes

- The albedo atlas stores `kAtlasColumns` yaw views (30 degrees apart) by `kAtlasRows` pitch rows (6, 22, 42 and 90 degrees). The quad is camera-facing: its up axis is world up projected onto the view plane, so it stands upright for horizontal views and lies flat under an overhead camera. RGB is linear albedo premultiplied by coverage, A is coverage.
- The vertex stage computes the two nearest columns and rows and passes four UVs plus their bilinear weights. The column blend uses `cameraYaw + instanceYaw`, matching the `R_y(yaw)` transform that stamped the SDF tree. The fragment sums the four samples in premultiplied space and divides by the alpha so the leaf cut-out does not darken.
- The shading atlas (set 1 binding 1) shares the same cell layout at half resolution: RG = octahedral tree-space normal, B = foliage mask, A = baked AO. It is sampled with explicit LOD 0 (no mips) because averaging normals across view cells would cancel opposite-facing leaves into noise. The normal is rotated by the instance yaw and flipped into the viewer hemisphere.
- Lighting mirrors `Foliage.frag` for leaves (`N·L`, back-lit transmission, hemisphere ambient with AO, Blinn-Phong) and uses the solid-surface ambient factor for trunks, selected by the captured foliage mask. Scene point lights (`ubo.pointLights[0..lightCounts.y-1]`) are accumulated unshadowed after the sun/ambient term with the same range cutoff and inverse-power falloff (`SceneLighting.glsl`); the back-lit lobe is multiplied by the foliage mask so trunks do not transmit. The seasonal `applyFoliageTint()` is applied to leaf pixels only, so bark keeps its authored colour.
- The pipeline is opaque with depth write enabled. The solid pass is single-sampled, so the fragment stage uses an ordered-dither coverage threshold as the alpha-to-coverage approximation instead of blending.
- Scene parameters come from [`UniformObject.glsl`](../../ubo/UniformObject.glsl) and the two atlases from set 1 bindings 0/1. The push constant is 48 bytes: `params` (near-cull distance/columns/rows/tile), `rowPitch` (four row elevations) and `wind` (XZ direction, strength, elapsed time). The renderer refreshes `params.x` per asset, so a full-impostor layer can disable the near cull with a near-zero value.
- CPU owner: [`TreeImpostorRenderer`](../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp), one instanced draw per asset. In the normal hand-off, trees closer than the hand-off distance are switched back to SDF geometry by `MyApp`; with the layer's Render gate off the real root stays hidden and the billboard covers every distance.
