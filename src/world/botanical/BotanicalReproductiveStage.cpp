#include "src/world/botanical/BotanicalReproductiveStage.hpp"

#include <cstring>

const char* botanicalReproductiveStageName(BotanicalReproductiveStage stage) {
    switch (stage) {
        case BotanicalReproductiveStage::BudFormation:      return "Bud formation";
        case BotanicalReproductiveStage::FlowerEmergence:   return "Flower emergence";
        case BotanicalReproductiveStage::Flowering:         return "Flowering";
        case BotanicalReproductiveStage::Pollinated:        return "Pollinated";
        case BotanicalReproductiveStage::FruitFormation:    return "Fruit formation";
        case BotanicalReproductiveStage::FruitDevelopment:  return "Fruit development";
        case BotanicalReproductiveStage::Maturation:        return "Maturation";
        case BotanicalReproductiveStage::SeedMaturity:      return "Seed maturity";
        case BotanicalReproductiveStage::DropOrPersistence: return "Drop / persistence";
        default:                                            return "?";
    }
}

const char* botanicalReproductiveStageKey(BotanicalReproductiveStage stage) {
    switch (stage) {
        case BotanicalReproductiveStage::BudFormation:      return "bud";
        case BotanicalReproductiveStage::FlowerEmergence:   return "flower-emergence";
        case BotanicalReproductiveStage::Flowering:         return "flowering";
        case BotanicalReproductiveStage::Pollinated:        return "pollinated";
        case BotanicalReproductiveStage::FruitFormation:    return "fruit-formation";
        case BotanicalReproductiveStage::FruitDevelopment:  return "fruit-development";
        case BotanicalReproductiveStage::Maturation:        return "maturation";
        case BotanicalReproductiveStage::SeedMaturity:      return "seed-maturity";
        case BotanicalReproductiveStage::DropOrPersistence: return "drop-persistence";
        default:                                            return "unknown";
    }
}

bool botanicalReproductiveStageFromKey(const char* key,
                                       BotanicalReproductiveStage& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalReproductiveStageCount; ++i) {
        const auto stage = static_cast<BotanicalReproductiveStage>(i);
        if (std::strcmp(key, botanicalReproductiveStageKey(stage)) == 0) {
            out = stage;
            return true;
        }
    }
    return false;
}
