#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalSeedModel : std::uint8_t {
    None = 0,
    Acorn,
    Nut,
    DrupeStone,
    BerrySeed,
    SyconiumSeed,
    CapsuleSeed,
    SpinyBurNut,
    Count
};

inline constexpr std::size_t kBotanicalSeedModelCount =
    static_cast<std::size_t>(BotanicalSeedModel::Count);

const char* botanicalSeedModelName(BotanicalSeedModel model);
const char* botanicalSeedModelKey(BotanicalSeedModel model);
bool botanicalSeedModelFromKey(const char* key, BotanicalSeedModel& out);
