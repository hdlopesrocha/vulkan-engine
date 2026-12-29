#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "src/world/botanical/BotanicalBiome.hpp"
#include "src/world/botanical/BotanicalSpeciesSuitability.hpp"
#include "src/world/botanical/BotanicalStratum.hpp"

// Compact deterministic community descriptor: continuous biome weights,
// vertical layer densities and species composition.
struct BotanicalCommunitySample {
    std::array<float, kBotanicalBiomeCount> biomeWeights{};
    BotanicalBiome dominantBiome = BotanicalBiome::MediterraneanWoodland;
    BotanicalBiome secondaryBiome = BotanicalBiome::MediterraneanWoodland;
    std::array<float, static_cast<std::size_t>(BotanicalStratum::Count)> stratumDensity{};
    float totalDensity = 0.0f;
    float canopyCoverage = 0.0f;
    float litterCoverage = 0.0f;
    float competitionPressure = 0.0f;
    float facilitationBoost = 0.0f;
    int speciesRichness = 0;
    std::vector<BotanicalSpeciesSuitability> species;
};
