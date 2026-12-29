#include "src/world/botanical/BotanicalFlowerModel.hpp"

#include <cstring>

const char* botanicalFlowerModelName(BotanicalFlowerModel model) {
    switch (model) {
        case BotanicalFlowerModel::None:         return "None";
        case BotanicalFlowerModel::FivePetal:    return "Five-petalled flower";
        case BotanicalFlowerModel::BellHanging:  return "Hanging bell flower";
        case BotanicalFlowerModel::SmallCluster: return "Small flower cluster";
        case BotanicalFlowerModel::Catkin:       return "Catkin";
        case BotanicalFlowerModel::Syconium:     return "Syconium";
        case BotanicalFlowerModel::TinyGreenish: return "Tiny greenish flowers";
        case BotanicalFlowerModel::SpinyCluster: return "Spiny catkin cluster";
        default:                                 return "?";
    }
}

const char* botanicalFlowerModelKey(BotanicalFlowerModel model) {
    switch (model) {
        case BotanicalFlowerModel::None:         return "none";
        case BotanicalFlowerModel::FivePetal:    return "five-petal";
        case BotanicalFlowerModel::BellHanging:  return "bell-hanging";
        case BotanicalFlowerModel::SmallCluster: return "small-cluster";
        case BotanicalFlowerModel::Catkin:       return "catkin";
        case BotanicalFlowerModel::Syconium:     return "syconium";
        case BotanicalFlowerModel::TinyGreenish: return "tiny-greenish";
        case BotanicalFlowerModel::SpinyCluster: return "spiny-cluster";
        default:                                 return "unknown";
    }
}

bool botanicalFlowerModelFromKey(const char* key, BotanicalFlowerModel& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalFlowerModelCount; ++i) {
        const auto model = static_cast<BotanicalFlowerModel>(i);
        if (std::strcmp(key, botanicalFlowerModelKey(model)) == 0) {
            out = model;
            return true;
        }
    }
    return false;
}
