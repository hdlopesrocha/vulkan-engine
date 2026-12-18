#pragma once

#include "src/render/gpu/pipeline/DescriptorSetLayoutDesc.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

// Owns and deduplicates VkDescriptorSetLayout objects by canonical content.
// Reference counting keeps shared layouts alive until the last owner releases
// them; destroyAll() is the shutdown fallback.
class DescriptorSetLayoutRegistry {
public:
    using CreateFn =
        std::function<VkDescriptorSetLayout(const DescriptorSetLayoutDesc&)>;
    using DestroyFn = std::function<void(VkDescriptorSetLayout)>;

    struct Counters {
        uint64_t created = 0;
        uint64_t reused = 0;
        uint64_t destroyed = 0;
    };

    DescriptorSetLayoutRegistry(CreateFn create, DestroyFn destroy);
    ~DescriptorSetLayoutRegistry();

    DescriptorSetLayoutRegistry(const DescriptorSetLayoutRegistry&) = delete;
    DescriptorSetLayoutRegistry& operator=(const DescriptorSetLayoutRegistry&) = delete;

    VkDescriptorSetLayout getOrCreate(const DescriptorSetLayoutDesc& desc);
    bool release(VkDescriptorSetLayout layout);
    bool getKey(VkDescriptorSetLayout layout, std::vector<uint8_t>& outKey) const;
    void destroyAll();
    Counters counters() const;
    size_t liveCount() const;

private:
    struct Entry {
        std::string key;
        VkDescriptorSetLayout layout = VK_NULL_HANDLE;
        uint64_t refs = 0;
    };

    CreateFn create_;
    DestroyFn destroy_;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<Entry>> byKey_;
    std::unordered_map<uintptr_t, std::shared_ptr<Entry>> byHandle_;
    Counters counters_{};
};
