#pragma once

#include <cstddef>
#include <cstdint>

// Species branching archetypes. Each model selects distinct structural rules
// (crown spread, trunk dominance, whorl/plagiotropy, droop, limb complexity)
// in addition to profile numeric ranges.
enum class BotanicalBranchModel : std::uint8_t {
    Generic = 0,
    CorkOakBroadIrregular,
    HolmOakDenseCompact,
    OliveTwistedIndividual,
    StonePineUmbrella,
    MaritimePineWhorledApical,
    SilverBirchDroopingFine,
    WhiteWillowWeeping,
    SweetChestnutStrongBroad,
    Count
};

inline constexpr std::size_t kBotanicalBranchModelCount =
    static_cast<std::size_t>(BotanicalBranchModel::Count);

const char* botanicalBranchModelName(BotanicalBranchModel model);
const char* botanicalBranchModelKey(BotanicalBranchModel model);
bool botanicalBranchModelFromKey(const char* key, BotanicalBranchModel& out);
