# `vulkan/renderer/tree/`

Far-distance tree billboards. `TreeImpostorRenderer` uploads each procedural-tree layer's impostor atlas once and draws it as a single instanced quad pass inside the solid color/depth scope. The vertex shader culls every instance closer than the shared impostor distance, where the layer's real SDF tree geometry is revealed instead, so the hand-off between mesh and billboard stays hidden.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `TreeImpostorRenderer.hpp`, `.cpp` | Per-layer asset upload/replacement/removal, instance buffers, atlas sampling, nearest-instance distance query and the instanced draw. |

## Notes

- `setLayerImpostor()` publishes or replaces one layer's asset; call `clearAll()` after a device wait when scene content is replaced, and `retainLayers()` when layers are removed.
- The draw is one instanced quad draw per asset, culled by `impostorDistance` in the vertex shader; no per-tree indirect draw is generated.
- Shaders: `../../../shaders/renderer/tree/TreeImpostor.vert` and `.frag`.
- Procedural tree generation and foliage details are documented in `../../../docs/procedural_tree.md`.
