#pragma once

#include <cstdint>
#include <vector>

#include "src/world/botanical/BotanicalPlanetaryClimate.hpp"
#include "src/world/botanical/BotanicalPlanetaryTile.hpp"

// Planet-scale deterministic vegetation descriptor and streaming selection.
// Produces world-space biome/species/canopy tiles from the shared ecology and
// canopy builders; local-origin rebasing keeps camera-relative geometry
// precise far from the origin.
class BotanicalPlanetaryVegetation {
public:
    static BotanicalPlanetaryCoordinate tileCenter(int tileX, int tileY,
                                                   int level);
    static std::uint64_t tileContentHash(int tileX, int tileY, int level,
                                         std::uint64_t worldSeed);
    static BotanicalPlanetaryTile describeTile(
        int tileX, int tileY, int level, std::uint64_t worldSeed = 1u,
        const BotanicalPlanetaryClimate& climate = {},
        float seasonProgress = 0.4f);
    static std::vector<BotanicalPlanetaryTile> selectVisibleTiles(
        const BotanicalPlanetaryCoordinate& camera,
        const glm::dvec3& viewDirection, int level, int radiusTiles,
        std::uint64_t worldSeed = 1u,
        const BotanicalPlanetaryClimate& climate = {},
        float seasonProgress = 0.4f);
    static glm::vec3 cameraRelativeFloatPosition(
        const BotanicalPlanetaryCoordinate& camera,
        const BotanicalPlanetaryCoordinate& point);
};
