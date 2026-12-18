#pragma once

#include "src/render/gpu/pipeline/PipelineLayoutDesc.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

// Central pipeline-layout registry with content-based deduplication and
// reference-counted ownership. Identical descriptor-set layout sequences,
// push-constant ranges and flags resolve to one shared VkPipelineLayout.
class PipelineLayoutRegistry {
public:
    using CreateFn = std::function<VkPipelineLayout(const PipelineLayoutDesc&)>;
    using DestroyFn = std::function<void(VkPipelineLayout)>;

    struct Counters {
        uint64_t created = 0;
        uint64_t reused = 0;
        uint64_t destroyed = 0;
    };

    PipelineLayoutRegistry(CreateFn create, DestroyFn destroy);
    ~PipelineLayoutRegistry();

    PipelineLayoutRegistry(const PipelineLayoutRegistry&) = delete;
    PipelineLayoutRegistry& operator=(const PipelineLayoutRegistry&) = delete;

    VkPipelineLayout getOrCreate(const PipelineLayoutDesc& desc);
    bool release(VkPipelineLayout layout);
    bool getKey(VkPipelineLayout layout, std::vector<uint8_t>& outKey) const;
    void destroyAll();
    Counters counters() const;
    size_t liveCount() const;

private:
    struct Entry {
        std::string key;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        uint64_t refs = 0;
    };

    CreateFn create_;
    DestroyFn destroy_;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<Entry>> byKey_;
    std::unordered_map<uintptr_t, std::shared_ptr<Entry>> byHandle_;
    Counters counters_{};
};
