#include "src/world/botanical/BotanicalRegenerationStrategy.hpp"

const char* botanicalRegenerationStrategyName(
    BotanicalRegenerationStrategy strategy) {
    switch (strategy) {
        case BotanicalRegenerationStrategy::Seed:           return "Seed";
        case BotanicalRegenerationStrategy::Resprout:       return "Resprout";
        case BotanicalRegenerationStrategy::SeedAndResprout:return "Seed + resprout";
        case BotanicalRegenerationStrategy::Rhizome:        return "Rhizome";
        case BotanicalRegenerationStrategy::WindSeed:       return "Wind seed";
        default:                                            return "?";
    }
}
