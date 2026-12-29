#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "src/world/worldgen/WorldGenerationStage.hpp"

// Dependency graph for world generation stages. The default/canonical graph is
// the acyclic A -> B -> C -> D -> E -> F -> G -> H -> I chain. Custom graphs can
// be built for validation tests (missing prerequisites, cycles, selective
// invalidation).
class WorldGenerationDependencyGraph {
public:
    WorldGenerationDependencyGraph();

    static WorldGenerationDependencyGraph canonical();
    void clear();
    void resetCanonical();

    bool addDependency(WorldGenerationStage stage,
                       WorldGenerationStage prerequisite);
    bool removeDependency(WorldGenerationStage stage,
                          WorldGenerationStage prerequisite);

    WorldGenerationStageMask prerequisitesOf(WorldGenerationStage stage) const;
    WorldGenerationStageMask dependentsOf(WorldGenerationStage stage) const;
    const std::array<WorldGenerationStageMask, kWorldGenerationStageCount>&
    prerequisiteMasks() const {
        return prerequisites_;
    }

    // Adds all transitive prerequisites to a mask (does not validate cycles).
    WorldGenerationStageMask withPrerequisites(WorldGenerationStageMask mask) const;
    // Deterministic topological order restricted to enabled stages. Returns
    // false if a cycle prevents ordering; disabled prerequisites are ignored
    // here (validate() reports them as missing).
    bool topologicalOrder(WorldGenerationStageMask enabledStages,
                          std::vector<WorldGenerationStage>& order) const;
    // Validates mask bounds, missing prerequisites for enabled stages, self
    // dependencies and cycles. If cycle is non-null, receives a deterministic
    // cycle path when one is found.
    bool validate(WorldGenerationStageMask enabledStages,
                  std::string* error = nullptr,
                  std::vector<WorldGenerationStage>* cycle = nullptr) const;

    // Returns changed enabled stages plus all transitively dependent enabled
    // stages in canonical stage order (bitmask).
    WorldGenerationStageMask invalidatedStages(
        WorldGenerationStageMask changedStages,
        WorldGenerationStageMask enabledStages) const;

private:
    std::array<WorldGenerationStageMask, kWorldGenerationStageCount>
        prerequisites_{};
    static WorldGenerationStageMask validStageMask();
};
