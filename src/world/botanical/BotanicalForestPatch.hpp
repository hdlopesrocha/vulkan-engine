#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalBiome.hpp"
#include "src/world/botanical/BotanicalLodLevel.hpp"

// Very-far aggregated forest-community patch descriptor. Preserves dominant
// and secondary species identity, canopy coverage/height and seasonal colour.
struct BotanicalForestPatch {
    int chunkX = 0;
    int chunkZ = 0;
    glm::vec3 center{0.0f};
    float extent = 100.0f;
    BotanicalBiome biome = BotanicalBiome::MediterraneanWoodland;
    BotanicalLodLevel lod = BotanicalLodLevel::VeryFar;
    std::string dominantSpecies;
    std::string secondarySpecies;
    std::string tertiarySpecies;
    int speciesCount = 0;
    float canopyCoverage = 0.3f;
    float treeDensity = 0.4f;
    float meanHeight = 10.0f;
    float opacity = 0.8f;
    glm::vec3 dominantColor{0.18f, 0.34f, 0.10f};
    glm::vec3 seasonalColor{0.30f, 0.40f, 0.15f};
    std::uint64_t contentHash = 0u;
};
