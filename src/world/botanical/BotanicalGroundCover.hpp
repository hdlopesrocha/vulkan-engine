#pragma once

#include <cstdint>
#include <vector>

#include "src/world/botanical/BotanicalGroundEnvironment.hpp"
#include "src/world/botanical/BotanicalGroundInstance.hpp"
#include "src/world/botanical/BotanicalRootTerrain.hpp"

// Deterministic ground-cover generator: world-cell hashed placement (chunk
// boundary independent), species habitat suitability, clustering, terrain
// conforming, seasonal update and LOD filtering.
class BotanicalGroundCover {
public:
    static std::vector<BotanicalGroundInstance> generateRegion(
        float minX, float minZ, float maxX, float maxZ,
        const BotanicalGroundEnvironment& environment,
        const BotanicalRootTerrain& terrain = BotanicalRootTerrain{},
        std::uint64_t seed = 1u, float densityScale = 1.0f,
        float cellSize = 1.0f, int lod = 0);

    static void applySeason(std::vector<BotanicalGroundInstance>& instances,
                            float yearProgress, float soilMoisture);
};
