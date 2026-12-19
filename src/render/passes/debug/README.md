# `src/render/passes/debug/`

Debug overlays for octree visualization. Both renderers have an offscreen color+depth path that is culled by the terrain `IndirectRenderer`'s compute dispatch and composited by `PostProcessRenderer`; `DebugCubeRenderer` additionally offers a direct overlay draw for the octree explorer. They only run when the corresponding settings toggle is enabled.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `DebugCubeRenderer.hpp`, `.cpp` | Wireframe chunk cubes with per-cube color; also used for the octree-explorer overlay drawn directly into the solid scope (`renderOverlay`). |
| `DebugSDFRenderer.hpp`, `.cpp` | Leaf-node cube faces colored by the sign and magnitude of their eight SDF corner samples. |

## Notes

- Both call `setIndirectRenderer()` with the solid `IndirectRenderer`: the bbox and SDF instance culls are folded into its `IndirectRenderer.comp` dispatch, and the draw reads the resulting compact/count buffers.
- `setCullFrame()` must match the frame used for the upload so the draw reads the same cull slot (3 slots).
- Shaders: `../../../shaders/renderer/debug/` (`DebugCubeRenderer.vert/.frag`, `DebugSDFRenderer.vert/.frag`).
- Offscreen targets are `MAX_FRAMES_IN_FLIGHT` color+depth pairs exposed as `getBbox*View()` / `getSdf*View()`. `createRenderTargets()` clears every new color/depth target once (transparent black, depth 1.0) and leaves both in `SHADER_READ_ONLY_OPTIMAL`, so warmup/idle elision frames never sample undefined GPU memory.
