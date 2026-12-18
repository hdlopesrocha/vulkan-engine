#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

// Content-addressed (SPIR-V hash + size) shader module cache. VkShaderModule
// objects are shared across pipelines, renderers and scenes; entry points and
// specialization constants live on the pipeline stage key instead.
class ShaderModuleCache {
public:
    using CreateFn = std::function<VkShaderModule(const std::vector<char>&)>;
    using DestroyFn = std::function<void(VkShaderModule)>;
    using ReadFileFn = std::function<std::vector<char>(const std::string&)>;

    struct Identity {
        uint64_t contentHash = 0;
        uint64_t contentSize = 0;
        bool operator==(const Identity& other) const = default;
    };

    struct Counters {
        uint64_t created = 0;
        uint64_t reused = 0;
        uint64_t destroyed = 0;
    };

    ShaderModuleCache(CreateFn create, DestroyFn destroy,
                      ReadFileFn readFile = {});
    ~ShaderModuleCache();

    ShaderModuleCache(const ShaderModuleCache&) = delete;
    ShaderModuleCache& operator=(const ShaderModuleCache&) = delete;

    VkShaderModule getOrCreate(const std::string& path);
    VkShaderModule getOrCreateByContent(const std::vector<char>& code);
    bool getIdentity(VkShaderModule module, Identity& out) const;
    void destroyAll();
    Counters counters() const;
    size_t liveCount() const;

private:
    CreateFn create_;
    DestroyFn destroy_;
    ReadFileFn readFile_;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, VkShaderModule> byContent_;
    std::unordered_map<std::string, VkShaderModule> byPath_;
    std::unordered_map<uintptr_t, Identity> byHandle_;
    Counters counters_{};
};
