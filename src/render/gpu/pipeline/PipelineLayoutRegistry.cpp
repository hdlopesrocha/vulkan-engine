#include "src/render/gpu/pipeline/PipelineLayoutRegistry.hpp"

#include <utility>

namespace {
std::string bytesToKey(const std::vector<uint8_t>& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()),
                       bytes.size());
}
} // namespace

PipelineLayoutRegistry::PipelineLayoutRegistry(CreateFn create,
                                               DestroyFn destroy)
    : create_(std::move(create)), destroy_(std::move(destroy)) {}

PipelineLayoutRegistry::~PipelineLayoutRegistry() { destroyAll(); }

VkPipelineLayout PipelineLayoutRegistry::getOrCreate(
    const PipelineLayoutDesc& desc) {
    const std::string key = bytesToKey(desc.serialize());
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = byKey_.find(key);
    if (it != byKey_.end()) {
        ++it->second->refs;
        ++counters_.reused;
        return it->second->layout;
    }
    if (!create_) return VK_NULL_HANDLE;
    VkPipelineLayout layout = create_(desc);
    if (layout == VK_NULL_HANDLE) return VK_NULL_HANDLE;

    auto entry = std::make_shared<Entry>();
    entry->key = key;
    entry->layout = layout;
    entry->refs = 1;
    byKey_[key] = entry;
    byHandle_[reinterpret_cast<uintptr_t>(layout)] = entry;
    ++counters_.created;
    return layout;
}

bool PipelineLayoutRegistry::release(VkPipelineLayout layout) {
    if (layout == VK_NULL_HANDLE) return false;
    DestroyFn destroy;
    VkPipelineLayout toDestroy = VK_NULL_HANDLE;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = byHandle_.find(reinterpret_cast<uintptr_t>(layout));
        if (it == byHandle_.end()) return false;
        auto& entry = it->second;
        if (entry->refs > 0) --entry->refs;
        if (entry->refs == 0) {
            byHandle_.erase(it);
            byKey_.erase(entry->key);
            toDestroy = entry->layout;
            destroy = destroy_;
            ++counters_.destroyed;
        }
    }
    if (toDestroy != VK_NULL_HANDLE && destroy) destroy(toDestroy);
    return toDestroy != VK_NULL_HANDLE;
}

bool PipelineLayoutRegistry::getKey(VkPipelineLayout layout,
                                    std::vector<uint8_t>& outKey) const {
    if (layout == VK_NULL_HANDLE) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = byHandle_.find(reinterpret_cast<uintptr_t>(layout));
    if (it == byHandle_.end()) return false;
    const std::string& key = it->second->key;
    outKey.assign(key.begin(), key.end());
    return true;
}

void PipelineLayoutRegistry::destroyAll() {
    std::vector<VkPipelineLayout> layouts;
    DestroyFn destroy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        layouts.reserve(byKey_.size());
        for (const auto& [key, entry] : byKey_) {
            (void)key;
            if (entry->layout != VK_NULL_HANDLE) layouts.push_back(entry->layout);
        }
        counters_.destroyed += layouts.size();
        byKey_.clear();
        byHandle_.clear();
        destroy = destroy_;
    }
    if (destroy) {
        for (VkPipelineLayout layout : layouts) destroy(layout);
    }
}

PipelineLayoutRegistry::Counters PipelineLayoutRegistry::counters() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return counters_;
}

size_t PipelineLayoutRegistry::liveCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return byKey_.size();
}
