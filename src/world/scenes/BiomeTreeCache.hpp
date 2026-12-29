#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeTreeModel.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/core/memory/MemoryReclaimProvider.hpp"

class MemoryBudgetController;

namespace tree {
struct TreeParameters;
}
class TreeDocument;

namespace sceneforest {

// App-owned cache of baked tree models.
//
// The Main, Lisbon, Madeira and Open World forests use the same nine
// family/generation trees by default. Building a model (TreeHandler generation
// + impostor atlas rasterisation) is the expensive half of a forest load; this
// cache builds it once and lets each scene place/stamp instances. Models are
// keyed by a stable TreeGenerationConfig hash plus canopy atlas family/tint so
// different species, ages, noise, growth strategies and generation LOD cannot
// collide, while identical configurations share one immutable model.
//
// Thread-safe: GlobalTrees builds on its background thread while a content
// loader may request the same cache on the build thread. Per-key builds are
// synchronized; cancellation removes any in-flight key and returns null.
class BiomeTreeCache : public MemoryReclaimProvider {
public:
    static constexpr size_t kLayerCount =
        treebiome::kFamilyCount * treebiome::kGenerations;
    using ModelSet = std::array<BiomeTreeModel, kLayerCount>;

    BiomeTreeCache() = default;
    ~BiomeTreeCache() override;
    BiomeTreeCache(const BiomeTreeCache&) = delete;
    BiomeTreeCache& operator=(const BiomeTreeCache&) = delete;

    // Register this cache as a reconstructible reclaim provider. Non-owning.
    void setMemoryBudgetController(MemoryBudgetController* controller);

    const char* memoryReclaimName() const override;
    MemorySubsystem memoryReclaimSubsystem() const override;
    MemoryCategory memoryReclaimCategory() const override {
        return MemoryCategory::ReconstructibleDerived;
    }
    std::uint64_t memoryReclaimableBytes() const override;
    std::uint64_t memoryCacheBytes() const override;
    std::uint64_t memoryCacheEntries() const override;
    MemoryReclaimProvider::Result memoryReclaim(
        std::uint64_t targetBytes, bool urgent) override;

    // Returns the shared model set, building it on first use. `cancel` may be
    // null. Returns null if the build was cancelled/failed; a later call may
    // retry. Different settings resolve/build models by generation config so
    // a later request cannot receive a stale model from a previous config.
    std::shared_ptr<const ModelSet> getOrBuild(
        const BuildSettings& settings, std::atomic<bool>* cancel,
        const char* logName);

    // Builds or reuses one immutable model for an explicit generation
    // configuration. Used by the nine-layer builder and by callers that want
    // to select an arbitrary species/age profile through BuildSettings.
    std::shared_ptr<const BiomeTreeModel> getOrBuildModel(
        const tree::TreeParameters& params, float worldHeight,
        treebiome::Family family, const BuildSettings& settings,
        std::atomic<bool>* cancel, const char* logName);

    // Builds (or reuses) one immutable model from an authored `.vktree`
    // document. The authored skeleton is loaded directly; the space
    // colonization generator is never run.
    std::shared_ptr<const BiomeTreeModel> getOrBuildAuthoredModel(
        const TreeDocument& document, treebiome::Family family,
        const BuildSettings& settings, std::atomic<bool>* cancel,
        const char* logName);

    bool ready() const;

private:
    std::shared_ptr<const ModelSet> build(
        const BuildSettings& settings, std::atomic<bool>* cancel,
        const char* logName);
    std::uint64_t modelSetKey(const BuildSettings& settings) const;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::shared_ptr<const ModelSet> models_;
    std::uint64_t modelsKey_ = 0;
    bool hasModelsKey_ = false;
    bool building_ = false;
    std::unordered_map<std::uint64_t, std::shared_ptr<const BiomeTreeModel>>
        modelCache_;
    std::unordered_set<std::uint64_t> buildingModels_;
    std::unordered_map<std::uint64_t, std::uint64_t> modelLastUse_;
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    std::uint64_t useTick_ = 0;

    std::shared_ptr<const BiomeTreeModel> trackModel(
        std::shared_ptr<BiomeTreeModel> model);
    static std::uint64_t estimateModelBytes(const BiomeTreeModel& model);
};

} // namespace sceneforest
