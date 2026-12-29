#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/world/botanical/BotanicalLeafPlacement.hpp"
#include "src/world/botanical/BotanicalLeafProfile.hpp"
#include "src/world/trees/FoliageCluster.hpp"

// Deterministic species-aware leaf placement over generated foliage clusters.
// It does not replace TreeGenerator::placeFoliage; it provides compact
// close-range leaf distributions that respect the same cluster frames and
// preserve identities under LOD/caps/streaming.
class BotanicalLeafDistribution {
public:
    static std::vector<BotanicalLeafPlacement> sampleClusters(
        const BotanicalLeafProfile& profile,
        const std::vector<tree::FoliageCluster>& clusters,
        std::uint64_t seed,
        std::size_t maxLeaves = 0,
        int lod = 0);
};
