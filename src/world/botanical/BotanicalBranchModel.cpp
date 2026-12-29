#include "src/world/botanical/BotanicalBranchModel.hpp"

#include <cstring>

const char* botanicalBranchModelName(BotanicalBranchModel model) {
    switch (model) {
        case BotanicalBranchModel::Generic:                return "Generic";
        case BotanicalBranchModel::CorkOakBroadIrregular:  return "Cork oak broad irregular";
        case BotanicalBranchModel::HolmOakDenseCompact:    return "Holm oak dense compact";
        case BotanicalBranchModel::OliveTwistedIndividual: return "Olive twisted individual";
        case BotanicalBranchModel::StonePineUmbrella:      return "Stone pine umbrella";
        case BotanicalBranchModel::MaritimePineWhorledApical:
            return "Maritime pine whorled apical";
        case BotanicalBranchModel::SilverBirchDroopingFine:
            return "Silver birch drooping fine";
        case BotanicalBranchModel::WhiteWillowWeeping:     return "White willow weeping";
        case BotanicalBranchModel::SweetChestnutStrongBroad:
            return "Sweet chestnut strong broad";
        default:                                           return "?";
    }
}

const char* botanicalBranchModelKey(BotanicalBranchModel model) {
    switch (model) {
        case BotanicalBranchModel::Generic:                return "generic";
        case BotanicalBranchModel::CorkOakBroadIrregular:  return "cork-oak-broad-irregular";
        case BotanicalBranchModel::HolmOakDenseCompact:    return "holm-oak-dense-compact";
        case BotanicalBranchModel::OliveTwistedIndividual: return "olive-twisted-individual";
        case BotanicalBranchModel::StonePineUmbrella:      return "stone-pine-umbrella";
        case BotanicalBranchModel::MaritimePineWhorledApical:
            return "maritime-pine-whorled-apical";
        case BotanicalBranchModel::SilverBirchDroopingFine:
            return "silver-birch-drooping-fine";
        case BotanicalBranchModel::WhiteWillowWeeping:     return "white-willow-weeping";
        case BotanicalBranchModel::SweetChestnutStrongBroad:
            return "sweet-chestnut-strong-broad";
        default:                                           return "unknown";
    }
}

bool botanicalBranchModelFromKey(const char* key, BotanicalBranchModel& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalBranchModelCount; ++i) {
        const auto model = static_cast<BotanicalBranchModel>(i);
        if (std::strcmp(key, botanicalBranchModelKey(model)) == 0) {
            out = model;
            return true;
        }
    }
    return false;
}
