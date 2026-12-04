# `vulkan/renderer/tree/`

Far-distance tree billboards. `TreeImpostorRenderer` uploads each procedural-tree layer's impostor atlas (base level plus the alpha-aware mip chain) once and draws it as a single instanced quad pass inside the solid color/depth scope. The vertex shader blends the four nearest atlas views and culls every instance closer than the shared impostor distance, where the layer's real SDF tree geometry is revealed instead, so the hand-off between mesh and billboard stays hidden.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `TreeImpostorRenderer.hpp`, `.cpp` | Per-layer atlas/mip upload, instance buffers, view blending constants, conservative wind state, nearest-instance distance query, the instanced draw, and the read-only atlas/layer inspection API used by `ImpostorWidget`. |

## Notes

- `setLayerImpostor()` publishes or replaces one layer's asset; call `clearAll()` after a device wait when scene content is replaced, and `retainLayers()` when layers are removed.
- The atlas is `LayerImpostor::kAtlasWidth` x `kAtlasHeight` RGBA8 (12 yaw columns x 3 pitch rows of 256 px): 9.0 MiB base + 3.0 MiB mips per layer, 108 MiB of GPU images for the Main scene's nine layers. A base-only asset is still accepted and uploads one mip level.
- The pipeline is opaque with depth write enabled. The fragment shader cross-fades four cells and uses a screen-space dither threshold as the single-sample alpha-to-coverage approximation, so surviving fragments still write depth.
- Wind is a renderer-side setting (`setWind()`); the vertex stage pushes direction, strength and elapsed time in the 48-byte push constant. Only upper vertices move and the impostor-distance cull is untouched.
- `treeLayers()`, `hasTreeImpostor()`, `getAtlasImGuiDescSet()` and `layerLabel()` are read-only inspection helpers for the Impostor widget; `setLayerNameResolver()` supplies display names without requiring `MyApp`.
- Shaders: `../../../shaders/renderer/tree/TreeImpostor.vert` and `.frag`.
- Procedural tree generation and foliage details are documented in `../../../docs/procedural_tree.md`.
