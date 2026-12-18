# `src/render/gpu/streaming/`

Asynchronous GPU upload pipeline for streamed chunk geometry. Worker threads build an `UploadJob` containing CPU bytes and destination buffer handles, then push it into a per-category lock-free queue. Once per frame the main thread runs `UploadManager::processUploads()`, copies a job into a free staging slot, records the transfer on the geometry-transfer queue (falling back to graphics) and fires `onComplete` when the fence signals. `TerrainStreamer` wires the manager to two worker pools; `PublishTarget` routes finished meshes into a scene layer.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `BufferUpload.hpp` | One destination buffer plus offset and the CPU byte payload for it. |
| `UploadJob.hpp` | A complete job: category, priority, one or more `BufferUpload`s and the main-thread completion callback. |
| `StreamCategory.hpp` | `Solid`, `Water` and `Count`; selects the queue and worker pool. |
| `StreamCommon.hpp` | Umbrella include for the job-side types. |
| `MPSCQueue.hpp` | Vyukov-style MPSC queue used for many producers (workers) and one consumer (`UploadManager`). |
| `StagingSlot.hpp` | Host-visible persistently mapped staging buffer, command buffer, fence, binary signal semaphore and completion callback. |
| `StagingBufferPool.hpp`, `.cpp` | Fixed pool of staging slots; `acquireFree()` returning null is the only back-pressure in the system. |
| `UploadManager.hpp`, `.cpp` | Per-category queues, submission to the geometry-transfer queue (or the graphics queue when no dedicated queue exists), non-blocking fence polling, slot recycling, `prepareFrameWaits()` and blocking `flush()`. |
| `TerrainStreamer.hpp` | Owns the `UploadManager` and one worker `ThreadPool` per category; `update()` runs the frame waits and upload pump. |
| `PublishTarget.hpp` | References to a layer's pending-mesh map, mutex, chunk registry and deferred-slot map, used by publishers. |

## Notes

- `onComplete` runs on the main thread after the GPU copy retired; publish swaps and old-resource retirement happen there.
- Destination buffers are created on the main thread; workers only touch `cpuData`. A job larger than `UploadManager::slotSize()` is rejected by the caller.
- No `vkQueueWaitIdle` / `vkDeviceWaitIdle` on the per-frame path; only `flush()` blocks, for rare full rebuilds.
