#include "src/world/botanical/BotanicalSuccessionStage.hpp"

#include <cstring>

const char* botanicalSuccessionStageName(BotanicalSuccessionStage stage) {
    switch (stage) {
        case BotanicalSuccessionStage::Bare:           return "Bare / disturbed";
        case BotanicalSuccessionStage::Pioneer:        return "Pioneer vegetation";
        case BotanicalSuccessionStage::Herbaceous:     return "Herbaceous community";
        case BotanicalSuccessionStage::Shrub:          return "Shrub development";
        case BotanicalSuccessionStage::YoungWoodland:  return "Young woodland";
        case BotanicalSuccessionStage::MatureWoodland: return "Mature woodland";
        case BotanicalSuccessionStage::OldWoodland:    return "Old woodland";
        default:                                       return "?";
    }
}

const char* botanicalSuccessionStageKey(BotanicalSuccessionStage stage) {
    switch (stage) {
        case BotanicalSuccessionStage::Bare:           return "bare";
        case BotanicalSuccessionStage::Pioneer:        return "pioneer";
        case BotanicalSuccessionStage::Herbaceous:     return "herbaceous";
        case BotanicalSuccessionStage::Shrub:          return "shrub";
        case BotanicalSuccessionStage::YoungWoodland:  return "young-woodland";
        case BotanicalSuccessionStage::MatureWoodland: return "mature-woodland";
        case BotanicalSuccessionStage::OldWoodland:    return "old-woodland";
        default:                                       return "unknown";
    }
}

bool botanicalSuccessionStageFromKey(const char* key,
                                     BotanicalSuccessionStage& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalSuccessionStageCount; ++i) {
        const auto s = static_cast<BotanicalSuccessionStage>(i);
        if (std::strcmp(key, botanicalSuccessionStageKey(s)) == 0) {
            out = s;
            return true;
        }
    }
    return false;
}
