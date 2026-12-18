# `src/render/` API

See `gpu/API.md`, `scene/API.md`, `passes/README.md` and each pass's `API.md`.
Top-level shared entry points:

| Header | Contract |
|---|---|
| `gpu/core/VulkanApp.hpp` | Device, swapchain, frame-in-flight loop, resource and pipeline ownership. |
| `scene/SceneRenderer.hpp` | Scene renderer orchestration across pass modules. |
| `passes/octree/OctreeRaymarchRenderer.hpp` | Fullscreen octree SDF trace/shade path. |
| `mapping/SurfaceMappingManager.hpp` | GPU surface-mapping build/upload interface. |
| `gpu/Service.hpp` | `Service` base class for GPU services (`init(VulkanApp*)`, `cleanup()`). |
