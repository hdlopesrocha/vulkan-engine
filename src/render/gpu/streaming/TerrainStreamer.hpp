#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "src/render/gpu/streaming/UploadManager.hpp"
#include "src/render/gpu/streaming/StreamCommon.hpp"

class VulkanApp;
class ThreadPool;

namespace streaming {

// Orchestrates the whole subsystem: the UploadManager and two independent
// worker ThreadPools (solid / water). Each category's meshing runs on its own
// pool of threads, so solid and water geometry are generated as parallel as the
// hardware allows; finished jobs stream through the shared UploadManager
// without a per-frame budget.
class TerrainStreamer {
public:
    void init(VulkanApp* app,
              VkDeviceSize chunkVertexBytes,
              VkDeviceSize chunkIndexBytes,
              uint32_t stagingSlots = 32,
              uint32_t workersPerCategory = 2);

    // Call ONCE per frame, before drawFrame's submit:
    void update(VulkanApp* app) {
        upload_.prepareFrameWaits(app);
        upload_.processUploads();
    }

    UploadManager&       uploadManager()  { return upload_; }

    void destroy();
    ~TerrainStreamer();

private:
    UploadManager upload_;
    std::array<std::unique_ptr<class ThreadPool>, (size_t)StreamCategory::Count> pools_;
};

} // namespace streaming
