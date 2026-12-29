#include "src/world/botanical/BotanicalLifeStage.hpp"

#include <cstring>

const char* botanicalLifeStageName(BotanicalLifeStage stage) {
    switch (stage) {
        case BotanicalLifeStage::Seedling: return "Seedling";
        case BotanicalLifeStage::Sapling:  return "Sapling";
        case BotanicalLifeStage::Young:    return "Young";
        case BotanicalLifeStage::Mature:   return "Mature";
        case BotanicalLifeStage::Old:      return "Old";
        case BotanicalLifeStage::Ancient:  return "Ancient";
        default:                           return "?";
    }
}

const char* botanicalLifeStageKey(BotanicalLifeStage stage) {
    switch (stage) {
        case BotanicalLifeStage::Seedling: return "seedling";
        case BotanicalLifeStage::Sapling:  return "sapling";
        case BotanicalLifeStage::Young:    return "young";
        case BotanicalLifeStage::Mature:   return "mature";
        case BotanicalLifeStage::Old:      return "old";
        case BotanicalLifeStage::Ancient:  return "ancient";
        default:                           return "unknown";
    }
}

bool botanicalLifeStageFromKey(const char* key, BotanicalLifeStage& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalLifeStageCount; ++i) {
        const auto stage = static_cast<BotanicalLifeStage>(i);
        if (std::strcmp(key, botanicalLifeStageKey(stage)) == 0) {
            out = stage;
            return true;
        }
    }
    return false;
}

tree::TreeAgeStage botanicalTreeAgeStageFor(BotanicalLifeStage stage) {
    switch (stage) {
        case BotanicalLifeStage::Seedling:
        case BotanicalLifeStage::Sapling:
            return tree::TreeAgeStage::Sapling;
        case BotanicalLifeStage::Young:
            return tree::TreeAgeStage::Young;
        case BotanicalLifeStage::Mature:
            return tree::TreeAgeStage::Mature;
        case BotanicalLifeStage::Old:
            return tree::TreeAgeStage::Old;
        case BotanicalLifeStage::Ancient:
            return tree::TreeAgeStage::Ancient;
        default:
            return tree::TreeAgeStage::Mature;
    }
}
