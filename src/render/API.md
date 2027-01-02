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
| `offline/` | See [`offline/API.md`](offline/API.md): `OfflineFrameCapture`, `OfflineEncoder`, `OfflineFrameJob`, `RenderManifest`, `Mp4Encoder`, `AudioClipDecoder`. |
| `gpu/core/VulkanApp.hpp` offline hooks | `setRenderExtentOverride`/`clearRenderExtentOverride`/`hasRenderExtentOverride`/`getRenderExtent`, `virtual bool renderOfflineFrame()`, `submitOfflineCommandBuffer(cmd, fence)`, `advanceOfflineFrameSlot()`, `resetOfflineFrameSlot()`. |

- **`EarthGlobeRenderer`** (`src/render/passes/earth/EarthGlobeRenderer.hpp`): `FrameParams` (global map pixels/dims/revision, planet centre/radius/max relief/sea level/orientation, sun direction/colour/intensity/ambient, view/inverse view matrices, camera position/time, viewport), `init`, `cleanup`, `ready`, `prepareFrame`, `draw`, `gpuMapBytes`, `uploadCount`; `SceneRenderer::earthGlobeRenderer` owns the lazily initialized pass; `EarthGlobeUniform` (`src/render/gpu/ubo/EarthGlobeUniform.hpp`) is the 432 B std140 UBO shared with `shaders/ubo/EarthGlobeUniform.glsl`; shader entry `shaders/renderer/earth/EarthGlobe.frag`.
