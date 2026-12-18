#pragma once

#include <array>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>

#include "src/world/scenes/BiomeTreeModel.hpp"
#include "src/world/plants/PlantFamily.hpp"

// App-owned cache of the baked desert plant models (four families x two
// generations). Mirrors sceneforest::BiomeTreeCache: generating a plant and
// rasterising its impostor atlas is the expensive half of a desert load, so
// the cache builds the eight models once and every Desert scene only places
// instances, stamps the SDF and reuses the immutable atlases.
//
// Thread-safe: the first caller builds; concurrent callers wait and share the
// result. A failed/cancelled build leaves the cache empty so a later call may
// retry.
class PlantCache {
public:
    static constexpr size_t kLayerCount =
        plantbiome::kPlantFamilyCount * plantbiome::kPlantGenerations;
    using ModelSet = std::array<sceneforest::BiomeTreeModel, kLayerCount>;

    PlantCache() = default;
    PlantCache(const PlantCache&) = delete;
    PlantCache& operator=(const PlantCache&) = delete;

    std::shared_ptr<const ModelSet> getOrBuild(const char* logName = "PlantCache");
    bool ready() const;

private:
    static std::shared_ptr<const ModelSet> build(const char* logName);

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::shared_ptr<const ModelSet> models_;
    bool building_ = false;
};
