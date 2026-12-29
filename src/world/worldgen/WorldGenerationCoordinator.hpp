#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationDependencyGraph.hpp"
#include "src/world/worldgen/WorldGenerationProgress.hpp"
#include "src/world/worldgen/WorldGenerationRegion.hpp"
#include "src/world/worldgen/WorldGenerationResult.hpp"

// Phase 11 world-generation coordinator. It normalizes/derives deterministic
// stage streams, validates the stage dependency graph, executes or reuses
// stages in topological order, supports cooperative cancellation between
// stages, progress reporting, selective invalidation/regeneration, regional
// derived-field rebuilds and manifest reproducibility. It reuses existing
// terrain/environment/geology/climate/hydrology/erosion/ecosystem/linear
// builders and adds no replacement renderer or GPU resources.
class WorldGenerationCoordinator {
public:
    explicit WorldGenerationCoordinator(
        WorldGenerationDependencyGraph graph =
            WorldGenerationDependencyGraph::canonical());

    const WorldGenerationDependencyGraph& graph() const { return graph_; }
    void setGraph(WorldGenerationDependencyGraph graph) {
        graph_ = std::move(graph);
    }

    // Applies quality/resolution scaling, stage-enable flags and independent
    // deterministic stage seed derivation. The returned config is the
    // effective config stored in the data/manifest; regenerateStageMask is
    // cleared.
    static WorldGenerationConfig effectiveConfig(
        const WorldGenerationConfig& config);

    // Stable per-stage configuration hash of an effective config (terrain /
    // stage-specific blocks, derived seeds, effective resolutions, algorithm
    // version). Runtime-only climate fields and materialTint are excluded from
    // the stages they should not invalidate.
    static std::uint64_t stageConfigHash(
        const WorldGenerationConfig& effectiveConfig,
        WorldGenerationStage stage);

    // Returns changed enabled stages plus transitive dependents between two
    // configurations using the supplied graph.
    static WorldGenerationStageMask invalidatedStages(
        const WorldGenerationConfig& previous,
        const WorldGenerationConfig& next,
        const WorldGenerationDependencyGraph& graph =
            WorldGenerationDependencyGraph::canonical());

    WorldGenerationResult generate(
        const WorldGenerationConfig& config,
        std::shared_ptr<const WorldGenerationData> previous = {},
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const WorldGenerationProgress&)>& progress =
            {}) const;

    // Forces the supplied stages (plus transitive dependents) to rebuild while
    // reusing compatible unchanged outputs from previous.
    WorldGenerationResult regenerateStages(
        const WorldGenerationConfig& config,
        WorldGenerationStageMask forceStages,
        std::shared_ptr<const WorldGenerationData> previous = {},
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const WorldGenerationProgress&)>& progress =
            {}) const;

    // Region-limited re-evaluation of derived surface-formation/ecosystem
    // fields from compatible previous data. Outside the region values are
    // preserved; fields/wrappers with no regional API are reused. Returns a
    // failure when previous data or generation configuration is incompatible.
    WorldGenerationResult regenerateRegion(
        const WorldGenerationConfig& config,
        const WorldGenerationRegion& region,
        std::shared_ptr<const WorldGenerationData> previous,
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const WorldGenerationProgress&)>& progress =
            {}) const;

private:
    WorldGenerationDependencyGraph graph_;
};
