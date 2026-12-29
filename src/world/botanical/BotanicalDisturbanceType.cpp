#include "src/world/botanical/BotanicalDisturbanceType.hpp"

#include <cstring>

const char* botanicalDisturbanceTypeName(BotanicalDisturbanceType type) {
    switch (type) {
        case BotanicalDisturbanceType::None:      return "None";
        case BotanicalDisturbanceType::Clearing:  return "Clearing";
        case BotanicalDisturbanceType::Trampling: return "Trampling";
        case BotanicalDisturbanceType::Drought:   return "Drought";
        case BotanicalDisturbanceType::Storm:     return "Storm";
        case BotanicalDisturbanceType::Fire:      return "Fire";
        default:                                  return "?";
    }
}

const char* botanicalDisturbanceTypeKey(BotanicalDisturbanceType type) {
    switch (type) {
        case BotanicalDisturbanceType::None:      return "none";
        case BotanicalDisturbanceType::Clearing:  return "clearing";
        case BotanicalDisturbanceType::Trampling: return "trampling";
        case BotanicalDisturbanceType::Drought:   return "drought";
        case BotanicalDisturbanceType::Storm:     return "storm";
        case BotanicalDisturbanceType::Fire:      return "fire";
        default:                                  return "unknown";
    }
}

bool botanicalDisturbanceTypeFromKey(const char* key,
                                     BotanicalDisturbanceType& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < static_cast<std::size_t>(BotanicalDisturbanceType::Count); ++i) {
        const auto d = static_cast<BotanicalDisturbanceType>(i);
        if (std::strcmp(key, botanicalDisturbanceTypeKey(d)) == 0) {
            out = d;
            return true;
        }
    }
    return false;
}
