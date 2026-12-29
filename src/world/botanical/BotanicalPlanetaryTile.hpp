#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalBiome.hpp"

// Deterministic planetary vegetation tile descriptor (spherical quad level
// tile) preserving biome composition, species identity, canopy density, height
// and colour across LOD levels and camera views.
struct BotanicalPlanetaryTile {
    int tileX = 0;
    int tileY = 0;
    int level = 0;
    double centerLatDeg = 0.0;
    double centerLonDeg = 0.0;
    double elevationMeters = 0.0;
    BotanicalBiome biome = BotanicalBiome::MediterraneanWoodland;
    bool hasVegetation = true;
    std::string dominantSpecies;
    std::string secondarySpecies;
    float canopyCoverage = 0.0f;
    float vegetationDensity = 0.0f;
    float meanHeight = 0.0f;
    glm::vec3 dominantColor{0.2f, 0.35f, 0.12f};
    glm::vec3 seasonalColor{0.3f, 0.4f, 0.15f};
    std::uint64_t contentHash = 0u;
};
