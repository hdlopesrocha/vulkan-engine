#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/botanical/BotanicalFineRootCluster.hpp"
#include "src/world/botanical/BotanicalRootEnvironment.hpp"
#include "src/world/botanical/BotanicalRootLod.hpp"
#include "src/world/botanical/BotanicalRootNode.hpp"
#include "src/world/botanical/BotanicalRootProfile.hpp"
#include "src/world/botanical/BotanicalRootTerrain.hpp"
#include "src/world/trees/TreeSegment.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"

// Species-aware procedural root system with independent underground structural
// and surface-exposed root collections plus aggregated fine-root clusters.
// Surface visibility toggling never regenerates underground architecture.
class BotanicalRootSystem {
public:
    std::vector<BotanicalRootNode> underground;
    std::vector<BotanicalRootNode> surface;
    std::vector<BotanicalFineRootCluster> fineRoots;
    bool surfaceVisible = true;

    static BotanicalRootSystem generate(
        const BotanicalRootProfile& profile, std::uint64_t seed,
        float trunkRadius, tree::TreeAgeStage ageStage,
        const BotanicalRootTerrain& terrain = BotanicalRootTerrain{},
        const BotanicalRootEnvironment& environment = {});

    void setSurfaceVisible(bool visible) { surfaceVisible = visible; }

    std::vector<tree::TreeSegment> toSegments(
        bool includeUnderground = true, bool includeSurface = true) const;
    std::vector<tree::TreeSegment> segmentsForLod(BotanicalRootLod lod) const;
    std::vector<BotanicalRootNode> structuralForLod(BotanicalRootLod lod) const;
    std::vector<BotanicalRootNode> visibleSurface() const;
    std::vector<tree::TreeSegment> exposedSurfaceSegments() const;
    bool validate(std::string* error = nullptr) const;
};
