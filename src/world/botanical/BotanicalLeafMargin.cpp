#include "src/world/botanical/BotanicalLeafMargin.hpp"

#include <cstring>

const char* botanicalLeafMarginName(BotanicalLeafMargin margin) {
    switch (margin) {
        case BotanicalLeafMargin::Entire:   return "Entire";
        case BotanicalLeafMargin::Serrate:  return "Serrated";
        case BotanicalLeafMargin::Dentate:  return "Dentate / spiny";
        case BotanicalLeafMargin::Undulate: return "Undulating";
        case BotanicalLeafMargin::Ciliate:  return "Ciliate";
        case BotanicalLeafMargin::Rolled:   return "Rolled / revolute";
        default:                            return "?";
    }
}

const char* botanicalLeafMarginKey(BotanicalLeafMargin margin) {
    switch (margin) {
        case BotanicalLeafMargin::Entire:   return "entire";
        case BotanicalLeafMargin::Serrate:  return "serrate";
        case BotanicalLeafMargin::Dentate:  return "dentate";
        case BotanicalLeafMargin::Undulate: return "undulate";
        case BotanicalLeafMargin::Ciliate:  return "ciliate";
        case BotanicalLeafMargin::Rolled:   return "rolled";
        default:                            return "unknown";
    }
}

bool botanicalLeafMarginFromKey(const char* key, BotanicalLeafMargin& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalLeafMarginCount; ++i) {
        const auto margin = static_cast<BotanicalLeafMargin>(i);
        if (std::strcmp(key, botanicalLeafMarginKey(margin)) == 0) {
            out = margin;
            return true;
        }
    }
    return false;
}
