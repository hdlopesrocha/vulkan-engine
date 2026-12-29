#include "src/world/worldgen/WorldGenerationCache.hpp"

void WorldGenerationCache::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    data_.reset();
    progress_ = WorldGenerationProgress{};
    cancel_.store(false, std::memory_order_release);
}

std::shared_ptr<const WorldGenerationData> WorldGenerationCache::data() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}

std::shared_ptr<const WorldGenerationManifest> WorldGenerationCache::manifest()
    const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!data_) return {};
    return std::make_shared<const WorldGenerationManifest>(data_->manifest);
}

WorldGenerationConfig WorldGenerationCache::config() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_ ? data_->config : WorldGenerationConfig{};
}

WorldGenerationProgress WorldGenerationCache::progress() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return progress_;
}

bool WorldGenerationCache::hasData() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<bool>(data_);
}

void WorldGenerationCache::updateProgress(
    const WorldGenerationProgress& progress) {
    std::lock_guard<std::mutex> lock(mutex_);
    progress_ = progress;
}

void WorldGenerationCache::publishResult(const WorldGenerationResult& result) {
    std::lock_guard<std::mutex> lock(mutex_);
    progress_ = result.progress;
    if (result.success && result.data) {
        data_ = result.data;
        cancel_.store(false, std::memory_order_release);
    }
}

void WorldGenerationCache::requestCancel() {
    cancel_.store(true, std::memory_order_release);
}

void WorldGenerationCache::clearCancel() {
    cancel_.store(false, std::memory_order_release);
}

bool WorldGenerationCache::cancelRequested() const {
    return cancel_.load(std::memory_order_acquire);
}
