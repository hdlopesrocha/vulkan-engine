# `src/render/passes/tree/`

Far-distance tree billboards. `TreeImpostorRenderer` uploads each procedural-tree layer's impostor atlas (an unlit albedo atlas with its premultiplied mip chain plus a half-resolution shading atlas) once and draws it as a single instanced quad pass inside the solid color/depth scope. The vertex shader blends the four nearest atlas views and culls every instance closer than the asset's hand-off distance, where the layer's real SDF tree geometry is revealed instead, so the hand-off between mesh and billboard stays hidden. A full-impostor asset (layer Render off, Impostor on) is pushed with a near-zero cull distance instead, so the billboards cover the near range while MyApp hides the real SDF root.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `TreeImpostorRenderer.hpp`, `.cpp` | Per-layer albedo/shading atlas upload, instance buffers, view blending constants, conservative wind state, nearest-instance distance query, the instanced draw, and the read-only atlas/layer inspection API used by `ImpostorWidget`. |

## Notes

- `setLayerImpostor()` publishes or replaces one layer's asset and receives the independent Impostor and Render gates; call `clearAll()` after a device wait when scene content is replaced, and `retainLayers()` when layers are removed.
- A layer with Render off and Impostor on is a *full impostor*: the draw pushes a near-zero near-cull distance so every instance renders even close to the camera, while `MyApp` hides that layer's real raymarch root. Render on keeps the normal distance hand-off (real near, billboards far), and Render on + Impostor off disables the asset draw entirely.
- The albedo atlas is `LayerImpostor::kAtlasWidth` x `kAtlasHeight` RGBA8 (12 yaw columns x 4 pitch rows of 256 px, including the 90-degree top-down row): 12.0 MiB base + 4.0 MiB premultiplied mips. The shading atlas is `kNormalAtlasWidth` x `kNormalAtlasHeight` RGBA8 (same 12x4 layout, 128 px cells, level 0 only): 3.0 MiB. The Main scene's nine layers cost about 144 MiB + 27 MiB of GPU images. A base-only asset is still accepted (one mip level, neutral shading atlas).
- The four-row pitch layout now includes a 90-degree top-down row. The vertex shader builds a camera-facing quad from the atlas' square fit box, so horizontal views stay upright and an overhead camera sees the canopy instead of an edge-on sliver.
- The colour atlas stores linear albedo premultiplied by coverage so filtering/minification cannot pull the transparent background into leaf edges. The fragment shader samples four cells, divides the premultiplied sum by its alpha, applies the coverage dither, and then re-lights the pixel from the shading atlas with the live scene sun.
- The shading atlas packs an octahedral tree-space normal (RG), the foliage/trunk mask (B) and the baked canopy AO (A). It is uploaded without mips and sampled with explicit LOD 0: averaging opposite-facing leaf normals across view cells would turn the canopy shading into noise. The fragment rotates the normal by the instance yaw (the same `R_y(yaw)` the SDF stamp used) and flips it into the viewer hemisphere.
- The pipeline is opaque with depth write enabled. The fragment shader cross-fades four cells and uses a screen-space dither threshold as the single-sample alpha-to-coverage approximation, so surviving fragments still write depth.
- Wind is a renderer-side setting (`setWind()`); the vertex stage pushes direction, strength and elapsed time in the 48-byte push constant. Only upper vertices move and the impostor-distance cull is untouched.
- `treeLayers()`, `hasTreeImpostor()`, `getAtlasImGuiDescSet()` and `layerLabel()` are read-only inspection helpers for the Impostor widget; `setLayerNameResolver()` supplies display names without requiring `MyApp`. The renderer keeps two separate descriptor sets per asset: the two-binding combined-image-sampler set used by `draw()` for the albedo and shading atlases, and a dedicated ImGui backend descriptor set (`ImGui_ImplVulkan_AddTexture` in ImGui's one-binding `SAMPLED_IMAGE` layout) wrapping only the albedo atlas, which `getAtlasImGuiDescSet()` returns and `destroyAsset()` releases through `ImGui_ImplVulkan_RemoveTexture` before tearing down the asset's images, views, sampler and pool.
- Shaders: `../../../shaders/renderer/tree/TreeImpostor.vert` and `.frag`.
- Procedural tree generation and foliage details are documented in `../../../docs/specs/procedural_tree.md`; the desert plant system (`../../../docs/specs/plants.md`) reuses the same renderer and atlas layout for its cactus/agave/yucca/sunflower layers.
