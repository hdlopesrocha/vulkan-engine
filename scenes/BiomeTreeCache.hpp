#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>

#include "BiomeForestBuildSettings.hpp"
#include "BiomeTreeModel.hpp"
#include "../utils/TreeBiomeFamily.hpp"

namespace sceneforest {

// App-owned cache of the nine baked tree models.
//
// The Main/Open World, Lisbon and Madeira forests all use the same nine
// family/generation trees. Building a model (TreeHandler generation + impostor
// atlas rasterisation) is the expensive half of a forest load; this cache
// builds it once and lets each scene only place/stamp instances.
//
// Thread-safe: GlobalTrees builds on its background thread while a content
// loader may request the same cache on the build thread. The first caller
// builds; the others wait and then share the result.
class BiomeTreeCache {
public:
    static constexpr size_t kLayerCount =
        treebiome::kFamilyCount * treebiome::kGenerations;
    using ModelSet = std::array<BiomeTreeModel, kLayerCount>;

    BiomeTreeCache() = default;
    BiomeTreeCache(const BiomeTreeCache&) = delete;
    BiomeTreeCache& operator=(const BiomeTreeCache&) = delete;

    // Returns the shared model set, building it on first use. `cancel` may be
    // null. Returns null if the build was cancelled/failed; a later call may
    // retry.
    std::shared_ptr<const ModelSet> getOrBuild(
        const BuildSettings& settings, std::atomic<bool>* cancel,
        const char* logName);

    bool ready() const;

private:
    static std::shared_ptr<const ModelSet> build(
        const BuildSettings& settings, std::atomic<bool>* cancel,
        const char* logName);

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::shared_ptr<const ModelSet> models_;
    bool building_ = false;
};

} // namespace sceneforest
