# `shaders/renderer/debug/`

Instanced octree debug overlays: wireframe bounding cubes for nodes and filled leaf cubes coloured by their SDF values. Both draw into their own offscreen colour+depth targets, which the post-process composite blends over the scene.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `DebugCubeRenderer.vert` | Vertex | Transforms an instanced debug cube by its per-instance model matrix (set 1 instance buffer) and forwards UV plus tint colour. |
| `DebugCubeRenderer.frag` | Fragment | Samples the grid texture with the XY coordinates and modulates it by the instance colour, giving tinted wireframe boxes. |
| `DebugSDFRenderer.vert` | Vertex | Emits a leaf cube with the SDF value of the addressed corner and forwards the instance brush index as a flat varying. |
| `DebugSDFRenderer.frag` | Fragment | Discards samples beyond the display range, maps sign to a palette colour selected by brush index and draws a white surface line with `fwidth`. |

## Notes

- `DebugCubeRenderer` is drawn with a line-list pipeline (`VK_POLYGON_MODE_LINE`); `DebugSDFRenderer` draws faces whose corner SDF values are interpolated across the triangle.
- Instance layouts are declared in [`DebugCubeInstanceData.glsl`](../../types/DebugCubeInstanceData.glsl) and [`DebugSdfInstanceData.glsl`](../../types/DebugSdfInstanceData.glsl); both stages include [`SceneBindings.glsl`](../../includes/SceneBindings.glsl) for the scene UBO.
- CPU owners: [`DebugCubeRenderer`](../../../vulkan/renderer/debug/DebugCubeRenderer.hpp) for bounding boxes and [`DebugSDFRenderer`](../../../vulkan/renderer/debug/DebugSDFRenderer.hpp) for leaf SDF cubes. [`PostProcessRenderer`](../../../vulkan/renderer/post/PostProcessRenderer.hpp) resolves both overlays against the scene depth.
