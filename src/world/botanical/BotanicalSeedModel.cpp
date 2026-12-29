#include "src/world/botanical/BotanicalSeedModel.hpp"

#include <cstring>

const char* botanicalSeedModelName(BotanicalSeedModel model) {
    switch (model) {
        case BotanicalSeedModel::None:         return "None";
        case BotanicalSeedModel::Acorn:        return "Acorn";
        case BotanicalSeedModel::Nut:          return "Nut";
        case BotanicalSeedModel::DrupeStone:   return "Drupe stone";
        case BotanicalSeedModel::BerrySeed:    return "Berry seeds";
        case BotanicalSeedModel::SyconiumSeed: return "Syconium seeds";
        case BotanicalSeedModel::CapsuleSeed:  return "Capsule seeds";
        case BotanicalSeedModel::SpinyBurNut:  return "Chestnut in spiny bur";
        default:                               return "?";
    }
}

const char* botanicalSeedModelKey(BotanicalSeedModel model) {
    switch (model) {
        case BotanicalSeedModel::None:         return "none";
        case BotanicalSeedModel::Acorn:        return "acorn";
        case BotanicalSeedModel::Nut:          return "nut";
        case BotanicalSeedModel::DrupeStone:   return "drupe-stone";
        case BotanicalSeedModel::BerrySeed:    return "berry-seed";
        case BotanicalSeedModel::SyconiumSeed: return "syconium-seed";
        case BotanicalSeedModel::CapsuleSeed:  return "capsule-seed";
        case BotanicalSeedModel::SpinyBurNut:  return "spiny-bur-nut";
        default:                               return "unknown";
    }
}

bool botanicalSeedModelFromKey(const char* key, BotanicalSeedModel& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalSeedModelCount; ++i) {
        const auto model = static_cast<BotanicalSeedModel>(i);
        if (std::strcmp(key, botanicalSeedModelKey(model)) == 0) {
            out = model;
            return true;
        }
    }
    return false;
}
