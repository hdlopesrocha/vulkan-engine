#include "src/world/botanical/BotanicalBiome.hpp"

#include <cstring>

const char* botanicalBiomeName(BotanicalBiome biome) {
    switch (biome) {
        case BotanicalBiome::MediterraneanWoodland: return "Mediterranean woodland";
        case BotanicalBiome::CorkOakWoodland:       return "Cork-oak woodland";
        case BotanicalBiome::HolmOakWoodland:       return "Holm-oak woodland";
        case BotanicalBiome::MaritimePineForest:    return "Maritime pine forest";
        case BotanicalBiome::StonePineWoodland:     return "Stone-pine woodland";
        case BotanicalBiome::MediterraneanScrubland:return "Mediterranean scrubland";
        case BotanicalBiome::Grassland:             return "Grassland";
        case BotanicalBiome::RiparianWoodland:      return "Riparian woodland";
        case BotanicalBiome::MoistWoodland:         return "Moist woodland";
        case BotanicalBiome::RockyVegetation:       return "Rocky vegetation";
        default:                                    return "?";
    }
}

const char* botanicalBiomeKey(BotanicalBiome biome) {
    switch (biome) {
        case BotanicalBiome::MediterraneanWoodland: return "mediterranean-woodland";
        case BotanicalBiome::CorkOakWoodland:       return "cork-oak-woodland";
        case BotanicalBiome::HolmOakWoodland:       return "holm-oak-woodland";
        case BotanicalBiome::MaritimePineForest:    return "maritime-pine-forest";
        case BotanicalBiome::StonePineWoodland:     return "stone-pine-woodland";
        case BotanicalBiome::MediterraneanScrubland:return "mediterranean-scrubland";
        case BotanicalBiome::Grassland:             return "grassland";
        case BotanicalBiome::RiparianWoodland:      return "riparian-woodland";
        case BotanicalBiome::MoistWoodland:         return "moist-woodland";
        case BotanicalBiome::RockyVegetation:       return "rocky-vegetation";
        default:                                    return "unknown";
    }
}

bool botanicalBiomeFromKey(const char* key, BotanicalBiome& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalBiomeCount; ++i) {
        const auto b = static_cast<BotanicalBiome>(i);
        if (std::strcmp(key, botanicalBiomeKey(b)) == 0) {
            out = b;
            return true;
        }
    }
    return false;
}
