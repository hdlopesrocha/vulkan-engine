#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalBiome : std::uint8_t {
    MediterraneanWoodland = 0,
    CorkOakWoodland,
    HolmOakWoodland,
    MaritimePineForest,
    StonePineWoodland,
    MediterraneanScrubland,
    Grassland,
    RiparianWoodland,
    MoistWoodland,
    RockyVegetation,
    Count
};

inline constexpr std::size_t kBotanicalBiomeCount =
    static_cast<std::size_t>(BotanicalBiome::Count);

const char* botanicalBiomeName(BotanicalBiome biome);
const char* botanicalBiomeKey(BotanicalBiome biome);
bool botanicalBiomeFromKey(const char* key, BotanicalBiome& out);
