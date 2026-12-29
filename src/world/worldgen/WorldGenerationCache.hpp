#pragma once

#include <atomic>
#include <memory>
#include <mutex>

#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationProgress.hpp"
#include "src/world/worldgen/WorldGenerationResult.hpp"

// Thread-safe scene-independent slot holding the latest completed world
// generation data/manifest and live progress/cancellation flag. Owned above
// Open World builders so same-tab regeneration can reuse unchanged stages and
// the widget can observe/cancel background generation safely.
class WorldGenerationCache {
public:
    void clear();
    std::shared_ptr<const WorldGenerationData> data() const;
    std::shared_ptr<const WorldGenerationManifest> manifest() const;
    WorldGenerationConfig config() const;
    WorldGenerationProgress progress() const;
    bool hasData() const;

    void updateProgress(const WorldGenerationProgress& progress);
    void publishResult(const WorldGenerationResult& result);

    void requestCancel();
    void clearCancel();
    bool cancelRequested() const;
    const std::atomic<bool>* cancelFlag() const { return &cancel_; }

private:
    mutable std::mutex mutex_;
    std::shared_ptr<const WorldGenerationData> data_;
    WorldGenerationProgress progress_;
    std::atomic<bool> cancel_{false};
};
