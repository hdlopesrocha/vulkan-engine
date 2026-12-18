#pragma once

#include <functional>
#include <vector>

#include "src/render/gpu/streaming/BufferUpload.hpp"
#include "src/render/gpu/streaming/StreamCategory.hpp"

namespace streaming {

// A fully-specified upload job. Constructed on a worker thread (CPU only) and
// pushed into a lock-free queue; consumed later by UploadManager on the main
// thread, which copies `cpuData` into staging and records the transfer.
struct UploadJob {
    StreamCategory category = StreamCategory::Solid;

    // Scheduling priority: HIGHER uploads sooner. Terrain streaming typically
    // sets this to -distance² from the camera so the nearest chunks stream in
    // first regardless of category. Generation order from the worker pools is
    // non-deterministic, so the manager uses this to pick the next job globally.
    float          priority = 0.0f;

    // One per destination buffer (typically: vertex buffer + index buffer).
    std::vector<BufferUpload> uploads;

    // Invoked ONCE on the main thread when the GPU copy is complete. Use it to
    // publish the new buffers into the live scene and retire the old ones via
    // app->deferDestroyUntilFence / app->deferDestroyUntilAllPending.
    std::function<void()> onComplete;
};

} // namespace streaming
