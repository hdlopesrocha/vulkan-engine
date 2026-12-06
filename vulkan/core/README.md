# `vulkan/core/`

Device bootstrap and frame driver for the engine. `VulkanApp::run()` creates the window, instance, surface, device, VMA allocator and swapchain, then alternates `setupStep()` and `drawFrame()` before entering `mainLoop()`. It owns the frame timeline, per-slot command pools and fences, the layout tracker, and the buffer/image/sampler/pipeline factories used by every renderer. Optional features (descriptor buffers, sparse binding, buffer device address, fragment atomics) are detected once at device creation.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `VulkanApp.hpp`, `VulkanApp.cpp` | Application base: instance/device/swapchain, frame loop, command-buffer submission helpers, resource factories, timeline and fence tracking, image-layout tracking, and ImGui bootstrap (including `app::loadImGuiThemeFonts()`). |
| `VulkanResourceManager.hpp`, `.cpp` | Handle registry keyed by integer handle; tracks images, views, buffers, pipelines, layouts, shader modules, pools, sets, semaphores, fences and command pools, and destroys them in dependency order at shutdown. |
| `VmaContext.hpp`, `VmaImpl.cpp` | VMA allocator wrapper with dynamically loaded entry points; `VmaImpl.cpp` is the single `VMA_IMPLEMENTATION` translation unit. |
| `vulkan.hpp` | Common Vulkan/GLFW/GLM include set, zero-to-one depth define, validation-layer toggle (`VK_VALIDATION`, `VULKAN_NO_VALIDATION`), window constants and shared helper includes. |
| `GraphicsPipelineConfig.hpp` | Fill/raster/depth/blend/format defaults consumed by `createGraphicsPipeline()` and `createGraphicsPipelineWithLayout()`. |
| `PipelineCompileLock.hpp`, `.cpp` | Process-wide mutex plus `withPipelineCompileLock()` that serialize vendor `vkCreate*Pipelines` compilation across setup threads. |
| `TrackedHandle.hpp` | Non-owning typed handle wrapper: converts to the Vulkan handle, clears on destruction, never destroys the object. |
| `QueueSegment.hpp` | One queue busy interval (queue, fence, frame, start/end nanoseconds) for the queue-timeline widget. |
| `QueueFamilyIndices.hpp` | Graphics/present/transfer queue-family lookup result. |
| `MemoryHeapBudget.hpp` | Snapshot of one `VK_EXT_memory_budget` heap: flags, usage, budget and size. |
| `BatchTransition.hpp` | One image transition entry for `recordTransitionBatch()`. |
| `PendingLayoutUpdate.hpp` | Deferred per-layer layout change recorded while a command buffer is open. |

## Notes

- `drawFrame()` waits on the frame timeline for the oldest in-flight frame, then on the binary slot fence; the timeline wait is bounded so a stale RADV value cannot deadlock the app.
- `createBuffer()` records the exact creation size so descriptor ranges can be clamped to `maxStorageBufferRange`.
- Per-queue submits are serialized by `getQueueSubmitMutex(VkQueue)`; aliased queue handles share the same mutex.
- Debug builds no longer capture a backtrace for every async command buffer. Set `VULKAN_ALLOC_TRACE=1` to re-enable the allocation trail used to correlate a failing `vkQueueSubmit2()` with the recording site; capture is bounded to the first 256 command buffers of the session and the effective mode is logged once at first allocation. With the variable unset (default) the allocator stores nothing, so the double-submit diagnostic reports only the previous submit id.
