#include "src/world/botanical/BotanicalGroundCategory.hpp"

#include <cstring>

const char* botanicalGroundCategoryName(BotanicalGroundCategory category) {
    switch (category) {
        case BotanicalGroundCategory::Grasses:     return "Grasses";
        case BotanicalGroundCategory::Ferns:       return "Ferns";
        case BotanicalGroundCategory::Mosses:      return "Mosses";
        case BotanicalGroundCategory::Lichens:     return "Lichens";
        case BotanicalGroundCategory::Wildflowers: return "Wildflowers";
        case BotanicalGroundCategory::LowShrubs:   return "Low shrubs";
        case BotanicalGroundCategory::Seedlings:   return "Seedlings / regeneration";
        case BotanicalGroundCategory::Litter:      return "Forest-floor litter";
        default:                                   return "?";
    }
}

const char* botanicalGroundCategoryKey(BotanicalGroundCategory category) {
    switch (category) {
        case BotanicalGroundCategory::Grasses:     return "grasses";
        case BotanicalGroundCategory::Ferns:       return "ferns";
        case BotanicalGroundCategory::Mosses:      return "mosses";
        case BotanicalGroundCategory::Lichens:     return "lichens";
        case BotanicalGroundCategory::Wildflowers: return "wildflowers";
        case BotanicalGroundCategory::LowShrubs:   return "low-shrubs";
        case BotanicalGroundCategory::Seedlings:   return "seedlings";
        case BotanicalGroundCategory::Litter:      return "litter";
        default:                                   return "unknown";
    }
}

bool botanicalGroundCategoryFromKey(const char* key,
                                    BotanicalGroundCategory& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalGroundCategoryCount; ++i) {
        const auto category = static_cast<BotanicalGroundCategory>(i);
        if (std::strcmp(key, botanicalGroundCategoryKey(category)) == 0) {
            out = category;
            return true;
        }
    }
    return false;
}
