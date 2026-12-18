# `src/render/gpu/core/`

Device bootstrap and frame driver for the engine. `VulkanApp::run()` creates the window, instance, surface, device, VMA allocator and swapchain, then alternates `setupStep()` and `drawFrame()` before entering `mainLoop()`. It owns the frame timeline, per-slot command pools and fences, the layout tracker, and the buffer/image/sampler/pipeline factories used by every renderer. Optional features (descriptor buffers, sparse binding, buffer device address, fragment atomics) are detected once at device creation.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `VulkanApp.hpp`, `VulkanApp.cpp` | Application base: instance/device/swapchain, frame loop, command-buffer submission helpers, resource factories, timeline and fence tracking, image-layout tracking, and ImGui bootstrap (including `ImGuiTheme::loadFonts()`). |
| `VulkanResourceManager.hpp`, `.cpp` | Handle registry keyed by integer handle; tracks images, views, buffers, pipelines, layouts, shader modules, pools, sets, semaphores, fences and command pools, and destroys them in dependency order at shutdown. |
| `VmaTypes.hpp`, `VmaConfig.hpp` | Opaque `VmaAllocator`/`VmaAllocation` forward handle types for headers, and the single VMA configuration/include shared by translation units that call the VMA API. |
| `VmaContext.hpp`, `.cpp`, `VmaImpl.cpp` | VMA allocator wrapper with dynamically loaded entry points (`init`/`destroy` in `VmaContext.cpp`); `VmaImpl.cpp` is the single `VMA_IMPLEMENTATION` translation unit. |
| `vulkan.hpp` | Common Vulkan/GLM include set, zero-to-one depth define, validation-layer toggle (`VK_VALIDATION`, `VULKAN_NO_VALIDATION`), window constants and shared helper includes; GLFW and FileReader are included directly by their consumers. |
| `GraphicsPipelineConfig.hpp` | Fill/raster/depth/blend/format defaults consumed by `createGraphicsPipeline()` and `createGraphicsPipelineWithLayout()`. |
| `PipelineCompileLock.hpp`, `.cpp` | Legacy process-wide compile mutex retained for compatibility; unified pipeline creation now serializes/limits driver calls through `PipelineRegistry`'s configurable compile-credit semaphore (`VULKAN_PIPELINE_COMPILE_CONCURRENCY`, default one for RADV stability). |
| `TrackedHandle.hpp` | Non-owning typed handle wrapper: converts to the Vulkan handle, clears on destruction, never destroys the object. |
| `QueueSegment.hpp` | One queue busy interval (queue, fence, frame, start/end nanoseconds) for the queue-timeline widget. |
| `QueueFamilyIndices.hpp` | Graphics/present/transfer queue-family lookup result. |
| `MemoryHeapBudget.hpp` | Snapshot of one `VK_EXT_memory_budget` heap: flags, usage, budget and size. |
| `PendingLayoutUpdate.hpp` | Deferred per-layer layout change recorded while a command buffer is open. |

## Notes

- `drawFrame()` waits on the frame timeline for the oldest in-flight frame, then on the binary slot fence; the timeline wait is bounded so a stale RADV value cannot deadlock the app.
- `createBuffer()` records the exact creation size so descriptor ranges can be clamped to `maxStorageBufferRange`.
- Per-queue submits are serialized by `getQueueSubmitMutex(VkQueue)`; aliased queue handles share the same mutex.
- Debug builds no longer capture a backtrace for every async command buffer. Set `VULKAN_ALLOC_TRACE=1` to re-enable the allocation trail used to correlate a failing `vkQueueSubmit2()` with the recording site; capture is bounded to the first 256 command buffers of the session and the effective mode is logged once at first allocation. With the variable unset (default) the allocator stores nothing, so the double-submit diagnostic reports only the previous submit id. Once the 256-buffer bound is reached, a ring slot's stored trace is erased when that slot is reused, so a later failure cannot print a backtrace from an earlier allocation; traces of captured buffers that have not been recycled yet stay available.
- Startup window sizing overrides for headless captures/benchmarks: `VULKAN_WINDOW_WIDTH` / `VULKAN_WINDOW_HEIGHT` (64..8192) and `VULKAN_WINDOW_FULLSCREEN=1` (create the window fullscreen on the primary monitor at the requested size, which is the reliable exact-1080p path because a desktop work area can otherwise clamp a decorated window). Unset keeps the fixed 1280x720 default window.
- `VulkanApp.hpp` forward-declares `PipelineManager`, `PipelineCacheStore` and `PipelineBinaryCache`; only `VulkanApp.cpp` includes their headers, and the default constructor/destructor are out of line so derived translation units never instantiate their `unique_ptr` destructors.
- Pipeline creation routes through `PipelineManager` (`src/render/gpu/pipeline/`): `createGraphicsPipeline*`, `createComputePipeline`, `createShaderModule`/`getOrCreateShaderModule`, `createDescriptorSetLayout`/`createPipelineLayout`. Shared layouts/modules/pipelines are reference-counted and released with `releasePipelineLayout`/`releaseDescriptorSetLayout`/`releasePipeline` (or destroyed at manager shutdown).
- `createPipelineCache()` loads `cache/pipelines/<device-identity>.bin` first (validated header/checksum/identity, atomic save) and falls back to the legacy raw `pipeline_cache.bin` mirror for `scripts/pipeline_cache_snapshot.sh`; invalid caches are discarded and startup proceeds cold. `savePipelineCache()` writes both atomically before `vkDestroyPipelineCache`.
- `[frame]` lines are a hitch probe, not a per-frame log: a frame above 100 ms prints with `VULKAN_BENCH_REPORT` set, and at most once per second otherwise (`[frame] acquire-timeout` always prints). `[gpu]` follows the same rule: the fixed every-32nd-readback cadence for benchmark logs, at most one line per second otherwise (T12).
- With `VULKAN_HIDE_UI=1` the GLFW backend input poll (`ImGui_ImplGlfw_NewFrame()`: mouse data, cursor, gamepad state) is skipped because `renderImGui()` has no consumer; `ImGui::NewFrame()` still runs so the input-event queue is drained and the ImGui frame contract stays valid (T12).
