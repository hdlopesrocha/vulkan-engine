#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterRegion.hpp"

// Diagnostics for incremental anatomy deformation: how many regions were
// rebuilt in the last update, which ones, version counters and layer counts.
struct CharacterAnatomyDeformerDiagnostics {
    bool configured = false;
    uint64_t version = 0;
    uint64_t updateCount = 0;
    uint64_t totalRegionRebuilds = 0;
    uint32_t lastRebuiltRegionCount = 0;
    uint32_t totalPrimitiveCount = 0;
    std::vector<CharacterRegion> lastRebuiltRegions;
    std::array<uint64_t, kCharacterRegionCount> regionVersions{};
    std::array<uint32_t, kAnatomicalLayerCount> layerCounts{};

    void reset() {
        configured = false;
        version = 0;
        updateCount = 0;
        totalRegionRebuilds = 0;
        lastRebuiltRegionCount = 0;
        totalPrimitiveCount = 0;
        lastRebuiltRegions.clear();
        regionVersions.fill(0);
        layerCounts.fill(0);
    }
};
