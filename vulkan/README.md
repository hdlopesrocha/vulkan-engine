# `vulkan/`

The engine's Vulkan layer: instance/device setup, VMA-backed resources, the asynchronous upload pipeline, and the renderer stack. `VulkanApp` in `core/` owns the device and the three-frame-in-flight loop; `MyApp` derives from it and records the scene passes. Shader sources live in `../shaders/` and mirror this tree.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `LavaAnchor.hpp` | One lava/flame emitter sampled from a brush-4 chunk surface; position, normal and seed only. |
| `LodMesh.hpp` | Umbrella header that includes `LavaAnchor.hpp` and `LoDMesh.hpp`. |
| `LoDMesh.hpp` | Per-chunk draw metadata published by the octree build: LoD, version, bounds, packed-pool span, material identity and lava anchors. |
| `PendingMeshData.hpp` | One queued chunk publish (layer, node id, `LoDMesh`, world cube) shared by streaming publishers. |
| [`core/`](core/README.md) | `VulkanApp`, `VulkanResourceManager`, VMA context, pipeline configuration/cache integration and legacy compile lock, queue timing records. |
| [`pipeline/`](pipeline/README.md) | Unified pipeline management: canonical descriptions/hashing, shader-module and layout registries, deduplicating pipeline registry, async compilation/prewarming, persistent cache/binary stores, optional graphics-pipeline-library cache, diagnostics, shader-stage wrapper and push-constant mirrors. |
| [`resources/`](resources/README.md) | Buffers, texture arrays, material palette, sky uniform, staging ring buffer and VBO builders. |
| [`streaming/`](streaming/README.md) | `MPSCQueue`, staging pool, `UploadManager`, `TerrainStreamer` and publish routing. |
| [`sync/`](sync/README.md) | Cross-thread submission ring (`Entry`, `SubmissionTracker`) used to attribute GPU stalls. |
| [`ubo/`](ubo/README.md) | CPU mirrors of GLSL uniform blocks (`../shaders/ubo/`). |
| [`ssbo/`](ssbo/README.md) | CPU mirrors of GLSL storage-buffer element structs (`../shaders/ssbo/`). |
| [`includes/`](includes/README.md) | Shader-interface constants shared with GLSL: attribute/varying locations, vertex layouts, `DebugMode`. |
| [`renderer/`](renderer/README.md) | Scene renderer stack, shared render infrastructure and per-subsystem renderers. |

## Notes

- Frames in flight are three (`VulkanApp::MAX_FRAMES_IN_FLIGHT`); per-frame images, descriptor sets and UBO slots are indexed by `getCurrentFrame()`.
- Vulkan objects created through the helpers are registered with `VulkanResourceManager`; GPU-safe destruction uses `deferDestroyUntilFence()`.
- C++ UBO/SSBO headers never include GLSL; they are kept in sync by hand and by `static_assert` offset checks.

## Frame architecture

### Dynamic rendering

Every pass is a dynamic-rendering scope (`vkCmdBeginRendering` /
`vkCmdEndRendering`); the engine creates no `VkRenderPass` or `VkFramebuffer`.
Load/store ops are chosen per pass: offscreen and depth passes clear their
attachments, while composite passes load the targets they sample. The solid
target uses the swapchain color format plus `D32_SFLOAT`; sky, vegetation and
SDF effects own offscreen targets at the size their composite expects.

### Frames in flight and synchronization

Three frames are in flight. Each submission signals a strictly increasing
`frameTimeline` timeline semaphore; at the start of a frame the CPU waits on the
oldest in-flight value, and `imagesInFlight` records the value that last
acquired each swapchain image. Uploads use their own queue, semaphores and
fences and are registered as frame waits before the graphics submission.

Layout transitions and memory visibility use `vkCmdPipelineBarrier2` with
explicit stage/access masks. `vkDeviceWaitIdle` / `vkQueueWaitIdle` are not used
in the render loop; resources retire through `deferDestroyUntilFence()` and
`SubmissionTracker`.
