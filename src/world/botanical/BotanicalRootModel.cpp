#include "src/world/botanical/BotanicalRootModel.hpp"

#include <cstring>

const char* botanicalRootModelName(BotanicalRootModel model) {
    switch (model) {
        case BotanicalRootModel::Generic:                   return "Generic";
        case BotanicalRootModel::CorkOakExtensiveLateral:   return "Cork oak extensive lateral";
        case BotanicalRootModel::HolmOakDualDepth:          return "Holm oak dual depth";
        case BotanicalRootModel::OliveIrregularExposed:     return "Olive irregular exposed";
        case BotanicalRootModel::StonePineLateralDeeper:    return "Stone pine lateral + deep";
        case BotanicalRootModel::MaritimePineSoilAdaptive:  return "Maritime pine soil adaptive";
        case BotanicalRootModel::WhiteWillowMoistureSeeking:
            return "White willow moisture seeking";
        case BotanicalRootModel::BlackPoplarLateralMoisture:
            return "Black poplar lateral moisture";
        default:                                            return "?";
    }
}

const char* botanicalRootModelKey(BotanicalRootModel model) {
    switch (model) {
        case BotanicalRootModel::Generic:                   return "generic";
        case BotanicalRootModel::CorkOakExtensiveLateral:   return "cork-oak-extensive-lateral";
        case BotanicalRootModel::HolmOakDualDepth:          return "holm-oak-dual-depth";
        case BotanicalRootModel::OliveIrregularExposed:     return "olive-irregular-exposed";
        case BotanicalRootModel::StonePineLateralDeeper:    return "stone-pine-lateral-deeper";
        case BotanicalRootModel::MaritimePineSoilAdaptive:
            return "maritime-pine-soil-adaptive";
        case BotanicalRootModel::WhiteWillowMoistureSeeking:
            return "white-willow-moisture-seeking";
        case BotanicalRootModel::BlackPoplarLateralMoisture:
            return "black-poplar-lateral-moisture";
        default:                                            return "unknown";
    }
}

bool botanicalRootModelFromKey(const char* key, BotanicalRootModel& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalRootModelCount; ++i) {
        const auto model = static_cast<BotanicalRootModel>(i);
        if (std::strcmp(key, botanicalRootModelKey(model)) == 0) {
            out = model;
            return true;
        }
    }
    return false;
}
