#pragma once

#include <cstdint>

#include "src/world/botanical/BotanicalCanopyDescriptor.hpp"
#include "src/world/botanical/BotanicalCommunitySample.hpp"
#include "src/world/botanical/BotanicalForestPatch.hpp"

// Builds procedural far-canopy and aggregated forest-patch descriptors from
// the existing species/leaf/ecology catalogues. No photographic textures.
class BotanicalCanopyBuilder {
public:
    static BotanicalCanopyDescriptor describeSpecies(
        const std::string& speciesId, const glm::vec3& center,
        float heightMeters, BotanicalLodLevel lod, float seasonProgress,
        std::uint64_t seed = 0u);

    static BotanicalForestPatch describeCommunity(
        const BotanicalCommunitySample& community, int chunkX, int chunkZ,
        const glm::vec3& chunkCenter, float extent, float seasonProgress,
        std::uint64_t seed = 0u);
};
