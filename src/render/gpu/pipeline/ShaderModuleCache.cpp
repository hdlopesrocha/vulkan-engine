#include "src/render/gpu/pipeline/ShaderModuleCache.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <stdexcept>
#include <utility>

namespace {
std::string contentKey(const std::vector<char>& code) {
    const uint64_t hash =
        PipelineHash::fnv1a64(code.data(), code.size());
    return PipelineHash::hex64(hash) + ":" + std::to_string(code.size());
}
} // namespace

ShaderModuleCache::ShaderModuleCache(CreateFn create, DestroyFn destroy,
                                     ReadFileFn readFile)
    : create_(std::move(create)),
      destroy_(std::move(destroy)),
      readFile_(std::move(readFile)) {}

ShaderModuleCache::~ShaderModuleCache() { destroyAll(); }

VkShaderModule ShaderModuleCache::getOrCreate(const std::string& path) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = byPath_.find(path);
        if (it != byPath_.end()) {
            ++counters_.reused;
            return it->second;
        }
    }
    if (!readFile_) return VK_NULL_HANDLE;
    std::vector<char> code;
    try {
        code = readFile_(path);
    } catch (const std::exception&) {
        return VK_NULL_HANDLE;
    }
    if (code.empty()) return VK_NULL_HANDLE;

    const std::string key = contentKey(code);
    std::lock_guard<std::mutex> lock(mutex_);
    // Another thread may have loaded the same path while we read the file.
    auto pathIt = byPath_.find(path);
    if (pathIt != byPath_.end()) {
        ++counters_.reused;
        return pathIt->second;
    }
    auto contentIt = byContent_.find(key);
    if (contentIt != byContent_.end()) {
        byPath_[path] = contentIt->second;
        ++counters_.reused;
        return contentIt->second;
    }
    if (!create_) return VK_NULL_HANDLE;
    VkShaderModule module = create_(code);
    if (module == VK_NULL_HANDLE) return VK_NULL_HANDLE;
    byContent_[key] = module;
    byPath_[path] = module;
    byHandle_[reinterpret_cast<uintptr_t>(module)] =
        Identity{PipelineHash::fnv1a64(code.data(), code.size()),
                 static_cast<uint64_t>(code.size())};
    ++counters_.created;
    return module;
}

VkShaderModule ShaderModuleCache::getOrCreateByContent(
    const std::vector<char>& code) {
    if (code.empty()) return VK_NULL_HANDLE;
    const std::string key = contentKey(code);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = byContent_.find(key);
    if (it != byContent_.end()) {
        ++counters_.reused;
        return it->second;
    }
    if (!create_) return VK_NULL_HANDLE;
    VkShaderModule module = create_(code);
    if (module == VK_NULL_HANDLE) return VK_NULL_HANDLE;
    byContent_[key] = module;
    byHandle_[reinterpret_cast<uintptr_t>(module)] =
        Identity{PipelineHash::fnv1a64(code.data(), code.size()),
                 static_cast<uint64_t>(code.size())};
    ++counters_.created;
    return module;
}

bool ShaderModuleCache::getIdentity(VkShaderModule module,
                                    Identity& out) const {
    if (module == VK_NULL_HANDLE) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = byHandle_.find(reinterpret_cast<uintptr_t>(module));
    if (it == byHandle_.end()) return false;
    out = it->second;
    return true;
}

void ShaderModuleCache::destroyAll() {
    std::vector<VkShaderModule> modules;
    DestroyFn destroy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        modules.reserve(byContent_.size());
        for (const auto& [key, module] : byContent_) {
            (void)key;
            if (module != VK_NULL_HANDLE) modules.push_back(module);
        }
        counters_.destroyed += modules.size();
        byContent_.clear();
        byPath_.clear();
        byHandle_.clear();
        destroy = destroy_;
    }
    if (destroy) {
        for (VkShaderModule module : modules) destroy(module);
    }
}

ShaderModuleCache::Counters ShaderModuleCache::counters() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return counters_;
}

size_t ShaderModuleCache::liveCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return byContent_.size();
}
