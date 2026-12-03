# `vulkan/renderer/solid/`

Offscreen solid render targets and the frame's mesh-culling resources. Terrain rasterization no longer exists: `OctreeRaymarchRenderer` writes the solid color/depth targets, and the embedded `IndirectRenderer` survives because the vegetation and debug-overlay culls are folded into its command stream and because it supplies the buffers those passes draw from.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SolidRenderer.hpp`, `.cpp` | Creates/destroys the per-frame solid color and depth images, owns the embedded `IndirectRenderer` (cull + upload path) and exposes target views/layouts to the sky, tree, droplet and post-process passes. |

## Notes

- Targets are `MAX_FRAMES_IN_FLIGHT` color images in the swapchain format plus `D32_SFLOAT` depth images, both sampled and transitioned to `SHADER_READ_ONLY_OPTIMAL` after use.
- `getIndirectRenderer()` is the shared cull owner: vegetation and the debug renderers point at it with `setIndirectRenderer()`.
- Vertex/tessellation sources remain in `../../../shaders/renderer/solid/` (the non-tessellated variant feeds the video layer); shared solid surface shading lives in `../../../shaders/includes/solid/` and is consumed by the octree raymarch shading body.
- The solid pass itself (sky, terrain, tree impostors, droplets, debug overlay) is recorded by `MyApp` into these targets.
