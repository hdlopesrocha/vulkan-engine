#pragma once

#include "src/render/gpu/pipeline/ComputePipelineDesc.hpp"
#include "src/render/gpu/pipeline/GraphicsPipelineDesc.hpp"
#include "src/render/gpu/pipeline/PipelineState.hpp"

#include <vulkan/vulkan.h>

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

// Central graphics/compute pipeline registry. Requests are canonicalized to
// byte keys and deduplicated; identical concurrent requests compile once and
// waiters reuse the published result. Different keys do not share registry
// locks (a configurable compile-credit semaphore limits simultaneous vendor
// compiler calls, defaulting to one for RADV stability).
class PipelineRegistry {
public:
    using CreatePipelineFn = std::function<VkResult(VkPipeline*)>;
    using DestroyPipelineFn = std::function<void(VkPipeline)>;

    struct Counters {
        uint64_t totalRequests = 0;
        uint64_t graphicsRequests = 0;
        uint64_t computeRequests = 0;
        uint64_t uniquePipelines = 0;
        uint64_t graphicsUnique = 0;
        uint64_t computeUnique = 0;
        uint64_t deduplicatedRequests = 0;
        uint64_t graphicsDeduplicated = 0;
        uint64_t computeDeduplicated = 0;
        uint64_t creationFailures = 0;
        uint64_t totalCompileCount = 0;
        uint64_t graphicsCompileCount = 0;
        uint64_t computeCompileCount = 0;
        double totalCompileMs = 0.0;
        double graphicsCompileMs = 0.0;
        double computeCompileMs = 0.0;
        double maxCompileMs = 0.0;
        uint64_t activeCompileSlots = 0;
        uint64_t maxConcurrentCompiles = 1;
    };

    PipelineRegistry(DestroyPipelineFn destroy,
                     unsigned maxConcurrentCompiles = 1,
                     bool deduplicate = true);
    ~PipelineRegistry();

    PipelineRegistry(const PipelineRegistry&) = delete;
    PipelineRegistry& operator=(const PipelineRegistry&) = delete;

    VkPipeline getOrCreateGraphics(const GraphicsPipelineDesc& desc,
                                   const CreatePipelineFn& create,
                                   const char* name = nullptr,
                                   std::string* error = nullptr);
    VkPipeline getOrCreateCompute(const ComputePipelineDesc& desc,
                                  const CreatePipelineFn& create,
                                  const char* name = nullptr,
                                  std::string* error = nullptr);

    VkPipeline findGraphics(const GraphicsPipelineDesc& desc) const;
    PipelineState graphicsState(const GraphicsPipelineDesc& desc) const;
    PipelineState computeState(const ComputePipelineDesc& desc) const;

    // Reference-counted release for callers that explicitly destroy a
    // pipeline. The destroy callback runs when the last reference is dropped.
    bool release(VkPipeline pipeline);
    void destroyAll();
    Counters counters() const;
    size_t liveCount() const;

private:
    struct Slot;

    VkPipeline getOrCreate(bool graphics, const std::string& key,
                           const CreatePipelineFn& create, const char* name,
                           std::string* error);
    VkPipeline find(bool graphics, const std::string& key) const;
    PipelineState state(bool graphics, const std::string& key) const;
    void acquireCompileSlot();
    void releaseCompileSlot();

    DestroyPipelineFn destroy_;
    bool deduplicate_ = true;

    mutable std::mutex mapMutex_;
    std::unordered_map<std::string, std::shared_ptr<Slot>> slots_;
    std::unordered_map<uintptr_t, std::shared_ptr<Slot>> handleSlots_;

    mutable std::mutex statsMutex_;
    Counters counters_{};

    mutable std::mutex compileMutex_;
    std::condition_variable compileCv_;
    unsigned activeCompiles_ = 0;
    unsigned maxConcurrentCompiles_ = 1;
};
