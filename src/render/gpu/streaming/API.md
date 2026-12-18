# `src/render/gpu/streaming/` API

Lock-free job submission and asynchronous GPU upload of streamed chunk geometry.

## Classes

### `MPSCQueue<T>` (`MPSCQueue.hpp`)

Vyukov-style multiple-producer / single-consumer queue; one consumer drains it on the main thread while any number of workers push. `T` must be move-constructible.

- `MPSCQueue()` — allocates the stub node.
- `~MPSCQueue()` — drains remaining values and frees the surviving node.
- `void push(T&& value)` — producer side, lock-free and thread-safe.
- `bool tryPop(T& out)` — consumer side, single-threaded; returns `false` when empty.
- `bool empty() const`.
- Copy construction and copy assignment are deleted.

### `StagingBufferPool` (`StagingBufferPool.hpp`)

Fixed pool of `StagingSlot` resources; slot exhaustion is the upload pipeline's only back-pressure.

- `void init(VmaAllocator vma, VkDevice device, uint32_t queueFamily, uint32_t slotCount, VkDeviceSize slotSize)`.
- `StagingSlot* acquireFree()` — returns a free slot or `nullptr` when every slot is busy.
- `void reset(StagingSlot& s)` — resets the fence and command buffer and clears state; does not run `onComplete`.
- `std::vector<StagingSlot>& slots()`.
- `void destroy()`.

### `UploadManager` (`UploadManager.hpp`)

Consumes per-category upload jobs and records their copies on the geometry-transfer queue (or the graphics queue when no dedicated queue exists). Runs on the main thread and never blocks in `processUploads()`.

- `void init(VulkanApp* app, VkDeviceSize chunkVertexBytes, VkDeviceSize chunkIndexBytes, uint32_t stagingSlots = 32)`.
- `void enqueue(UploadJob&& job)` — worker-thread entry point; the job must reference existing destination buffers and own only CPU data.
- `VkDeviceSize slotSize() const` — byte capacity of one staging slot.
- `void prepareFrameWaits(VulkanApp* app)` — registers outstanding upload semaphores with the frame submission.
- `void processUploads()` — recycles finished slots and submits queued jobs while staging resources allow; never waits on the GPU.
- `void flush()` — blocking drain: submits every queued job and waits until all in-flight transfers retire, so destination buffers may then be destroyed or recreated.
- `void destroy()`.

### `TerrainStreamer` (`TerrainStreamer.hpp`)

Owns the `UploadManager` and one worker `ThreadPool` per stream category.

- `void init(VulkanApp* app, VkDeviceSize chunkVertexBytes, VkDeviceSize chunkIndexBytes, uint32_t stagingSlots = 32, uint32_t workersPerCategory = 2)`.
- `void update(VulkanApp* app)` — calls `upload_.prepareFrameWaits(app)` followed by `upload_.processUploads()`; call once per frame before the frame submit.
- `UploadManager& uploadManager()`.
- `void destroy()`; `~TerrainStreamer()`.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `streaming::StreamCategory` | `StreamCategory.hpp` | `Solid = 0`, `Water = 1`, `Count = 2` | `enum class StreamCategory : uint8_t`; selects the queue and worker pool, and `Count` sizes the per-category arrays. |
| `streaming::BufferUpload` | `BufferUpload.hpp` | `Buffer dst`; `VkDeviceSize dstOffset = 0`; `std::vector<std::byte> cpuData` | One destination device-local buffer plus the exact bytes to copy. `dst` is created on the main thread. |
| `streaming::UploadJob` | `UploadJob.hpp` | `StreamCategory category = StreamCategory::Solid`; `float priority = 0.0f`; `std::vector<BufferUpload> uploads`; `std::function<void()> onComplete` | Fully specified job. Higher `priority` uploads first; `onComplete` runs once on the main thread. |
| `streaming::StagingSlot` | `StagingSlot.hpp` | `VkBuffer buffer`; `VmaAllocation alloc`; `void* mapped`; `VkDeviceSize size`; `VkCommandBuffer cmd`; `VkFence fence`; `VkSemaphore signalSem`; `bool busy`; `bool waitRegistered`; `std::function<void()> onComplete` | One reusable host-visible staging buffer, command buffer, fence and binary signal semaphore. |
| `PublishTarget` | `PublishTarget.hpp` | `std::unordered_map<NodeID, PendingMeshData>& meshData`; `std::mutex& queueMutex`; `std::unordered_map<NodeID, Model3DVersion>& chunks`; `std::recursive_mutex& chunksMutex`; `std::unordered_map<NodeID, PendingDeleteEntry>& deferredSlots` | Non-owning routing references for publishers; the caller owns every referenced container. |

`StreamCommon.hpp` is an umbrella header that includes `StreamCategory.hpp`, `BufferUpload.hpp` and `UploadJob.hpp`.

## Free functions

This folder declares no free functions.

## Contracts

- Worker threads produce `UploadJob`s and push them into the per-category `MPSCQueue`; only `UploadManager::processUploads()` consumes them, on the main thread.
- `onComplete` fires on the main thread after the GPU copy retired; publish swaps and old-resource retirement happen there.
- Destination buffers are created on the main thread; workers only touch `cpuData`. A job whose footprint exceeds `UploadManager::slotSize()` must be rejected by its caller.
- No `vkQueueWaitIdle` / `vkDeviceWaitIdle` on the per-frame path; only `flush()` blocks, for rare full rebuilds.
- `StagingSlot::waitRegistered` prevents re-adding a binary signal semaphore that was already registered as a frame wait.
- Related APIs: [`../API.md`](../API.md), [`../core/API.md`](../core/API.md), [`../resources/API.md`](../resources/API.md), [`../sync/API.md`](../sync/API.md), [`../renderer/README.md`](../renderer/README.md).
