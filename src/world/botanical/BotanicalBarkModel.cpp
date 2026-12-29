#include "src/world/botanical/BotanicalBarkModel.hpp"

#include <cstring>

const char* botanicalBarkModelName(BotanicalBarkModel model) {
    switch (model) {
        case BotanicalBarkModel::Generic:        return "Generic";
        case BotanicalBarkModel::CorkOak:        return "Cork Oak";
        case BotanicalBarkModel::HolmOak:        return "Holm Oak";
        case BotanicalBarkModel::Olive:          return "Olive";
        case BotanicalBarkModel::MaritimePine:   return "Maritime Pine";
        case BotanicalBarkModel::StonePine:      return "Stone Pine";
        case BotanicalBarkModel::StrawberryTree: return "Strawberry Tree";
        default:                                 return "?";
    }
}

const char* botanicalBarkModelKey(BotanicalBarkModel model) {
    switch (model) {
        case BotanicalBarkModel::Generic:        return "generic";
        case BotanicalBarkModel::CorkOak:        return "cork-oak";
        case BotanicalBarkModel::HolmOak:        return "holm-oak";
        case BotanicalBarkModel::Olive:          return "olive";
        case BotanicalBarkModel::MaritimePine:   return "maritime-pine";
        case BotanicalBarkModel::StonePine:      return "stone-pine";
        case BotanicalBarkModel::StrawberryTree: return "strawberry-tree";
        default:                                 return "unknown";
    }
}

bool botanicalBarkModelFromKey(const char* key, BotanicalBarkModel& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalBarkModelCount; ++i) {
        const auto model = static_cast<BotanicalBarkModel>(i);
        if (std::strcmp(key, botanicalBarkModelKey(model)) == 0) {
            out = model;
            return true;
        }
    }
    return false;
}
