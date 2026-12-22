# `shaders/renderer/`

GLSL sources for the engine's graphics passes, one subdirectory per subsystem of [`src/render/scene/`](../../vulkan/renderer/). Each subdirectory mirrors the C++ renderer that owns its pipelines.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `Fullscreen.vert` | Vertex | Emits the three-vertex fullscreen triangle from `gl_VertexIndex` with no vertex buffer; shared by the post-process, brush, scene-view, octree, wind-raymarch and sky-equirect passes. |

## Notes

- Subdirectories: [brush/](brush/README.md), [debug/](debug/README.md), [foliage/](foliage/README.md), [octree/](octree/README.md), [post/](post/README.md), [sceneview/](sceneview/README.md), [src/geometry/sdf/](src/geometry/sdf/README.md), [sky/](sky/README.md), [tree/](tree/README.md), [src/world/vegetation/](src/world/vegetation/README.md), [video/](video/README.md), [volumetric/](volumetric/README.md), [water/](water/README.md), [wind/](wind/README.md).
- Shared code lives in [`../includes/`](../includes/); uniform and storage blocks in [`../ubo/`](../ubo/) and [`../ssbo/`](../ssbo/); shared vertex layouts and instance structs in [`../types/`](../types/).
- Build output mirrors this tree under `bin/shaders/`; `make shaders` compiles every source with `glslc` for a Vulkan 1.3 target and adds the `SdfRendererSurface` and `ImpostorCapture` define variants.
- CPU ownership map: [`../../vulkan/renderer/`](../../vulkan/renderer/).
