# `src/render/`

GPU runtime and renderer stack (tier 3). Depends downward on `src/core`,
`src/geometry` and `src/world`; UI and app code may depend on it.

**API reference:** [API.md](API.md)

## Layout

| Folder | Contents |
|---|---|
| [`gpu/`](gpu/README.md) | Vulkan device/runtime: `core/` (`VulkanApp`, `VulkanResourceManager`, VMA), `pipeline/` (canonical registry, async compiler, persistent caches), `resources/` (buffers, texture/material managers, sky sphere, procedural generator), `streaming/` (`UploadManager`, staging pool, publish routing), `sync/`, `ubo/`, `ssbo/`, `includes/` shared shader-interface headers. |
| [`scene/`](scene/README.md) | Renderer integration: `SceneRenderer`, `SceneQueues`, `SceneDescriptorLayout`, descriptor allocators/writers, renderer utilities, `World` bridge and debug overlay. |
| [`passes/`](passes/README.md) | Per-subsystem passes: `water/`, `solid/`, `video/`, `sdf/`, `sky/`, `tree/`, `vegetation/`, `octree/`, `debug/`, `post/`, `sceneview/`, `indirect/`, `brush/`, `wind/`, `foliage/`. |
| [`mapping/`](mapping/README.md) | `SurfaceMappingManager` GPU upload bridge for CPU surface-mapping algorithms. |
| [`offline/`](offline/README.md) | Deterministic offline frame capture (`OfflineFrameCapture`), bounded readback/encoder worker (`OfflineEncoder`), render manifest, FFmpeg MP4/AAC encoder and audio decoder/waveform extraction. |

Shader sources stay at repository root in `shaders/renderer/<subsystem>/`,
mirroring `src/render/passes/<subsystem>/`.

## Notes

- Frames in flight are three (`VulkanApp::MAX_FRAMES_IN_FLIGHT`); per-frame images, descriptor sets and UBO slots are indexed by `getCurrentFrame()`.
- Deterministic offline rendering overrides `VulkanApp::getRenderExtent()`/`getWidth()/getHeight()` to an output resolution independent of the swapchain, resizes `SceneRenderer` targets via `onSwapchainResized()`, and submits scene composites into `OfflineFrameCapture` offscreen targets without acquiring or presenting the swapchain.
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

## Global Earth globe pass (TASK 03)

`src/render/passes/earth/EarthGlobeRenderer` renders the persistent Level-A
global Earth representation (`EarthGlobalRepresentation` map + exact
`EarthTerrainSdf` field) through `shaders/renderer/earth/EarthGlobe.frag` inside
the existing solid color+depth scope. `MyApp` prepares it from the active
`earth-global` scene (`EarthPlanetaryBody`/global map/lighting UBO) and draws
it after local octree shading with depth test `LESS` + depth write, so complete
Earth is visible with zero terrain chunks while closer refined Earth octree
chunks stay on top. No separate terrain/water engine or render pass stack is
added. See `src/render/passes/earth/README.md` and
`docs/specs/earth-global-planetary-representation.md`.
