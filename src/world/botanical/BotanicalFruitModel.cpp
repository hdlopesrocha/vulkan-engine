#include "src/world/botanical/BotanicalFruitModel.hpp"

#include <cstring>

const char* botanicalFruitModelName(BotanicalFruitModel model) {
    switch (model) {
        case BotanicalFruitModel::None:     return "None";
        case BotanicalFruitModel::Drupe:    return "Drupe";
        case BotanicalFruitModel::Berry:    return "Berry";
        case BotanicalFruitModel::Acorn:    return "Acorn (cupule + nut)";
        case BotanicalFruitModel::Nut:      return "Nut";
        case BotanicalFruitModel::Syconium: return "Syconium (fig)";
        case BotanicalFruitModel::SpinyBur: return "Spiny bur";
        case BotanicalFruitModel::Capsule:  return "Capsule";
        case BotanicalFruitModel::Pome:     return "Pome";
        default:                            return "?";
    }
}

const char* botanicalFruitModelKey(BotanicalFruitModel model) {
    switch (model) {
        case BotanicalFruitModel::None:     return "none";
        case BotanicalFruitModel::Drupe:    return "drupe";
        case BotanicalFruitModel::Berry:    return "berry";
        case BotanicalFruitModel::Acorn:    return "acorn";
        case BotanicalFruitModel::Nut:      return "nut";
        case BotanicalFruitModel::Syconium: return "syconium";
        case BotanicalFruitModel::SpinyBur: return "spiny-bur";
        case BotanicalFruitModel::Capsule:  return "capsule";
        case BotanicalFruitModel::Pome:     return "pome";
        default:                            return "unknown";
    }
}

bool botanicalFruitModelFromKey(const char* key, BotanicalFruitModel& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalFruitModelCount; ++i) {
        const auto model = static_cast<BotanicalFruitModel>(i);
        if (std::strcmp(key, botanicalFruitModelKey(model)) == 0) {
            out = model;
            return true;
        }
    }
    return false;
}
