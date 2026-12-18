#pragma once

#include "src/render/gpu/pipeline/PipelineCacheIdentity.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

// Optional VK_KHR_pipeline_binary support. Pipeline cache data (opaque driver
// cache blobs keyed by shader/state inside VkPipelineCache) and pipeline
// binaries (per-pipeline driver-compiled blobs keyed by pipeline creation
// information) are distinct: this class persists the latter when the runtime
// advertises the extension and all required entry points resolve. Failures are
// non-fatal and always fall back to normal pipeline creation.
class PipelineBinaryCache {
public:
    struct Blob {
        std::vector<uint8_t> key;
        std::vector<uint8_t> data;
        bool valid() const { return !key.empty() && !data.empty(); }
    };

    using DestroyBinaryFn = std::function<void()>;

    PipelineBinaryCache() = default;
    PipelineBinaryCache(VkDevice device, PipelineCacheIdentity identity,
                        bool supported, std::string directory);

    bool available() const { return available_; }
    bool extract(VkPipeline pipeline, Blob& outBlob) const;
    bool restore(const Blob& blob,
                 std::vector<VkPipelineBinaryKHR>& outBinaries) const;
    void destroyBinaries(std::vector<VkPipelineBinaryKHR>& binaries) const;

    bool store(const std::string& pipelineKey, const Blob& blob) const;
    bool load(const std::string& pipelineKey, Blob& outBlob) const;
    std::string filePath(const std::string& pipelineKey) const;

    struct FnTable {
        PFN_vkCreatePipelineBinariesKHR createPipelineBinaries = nullptr;
        PFN_vkDestroyPipelineBinaryKHR destroyPipelineBinary = nullptr;
        PFN_vkGetPipelineBinaryDataKHR getPipelineBinaryData = nullptr;
    };
    static FnTable resolveFunctions(VkDevice device);

private:
    VkDevice device_ = VK_NULL_HANDLE;
    PipelineCacheIdentity identity_;
    std::string directory_;
    bool available_ = false;
    FnTable fn_{};
    mutable std::mutex mutex_;
};
