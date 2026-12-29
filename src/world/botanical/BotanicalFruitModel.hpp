#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalFruitModel : std::uint8_t {
    None = 0,
    Drupe,
    Berry,
    Acorn,
    Nut,
    Syconium,
    SpinyBur,
    Capsule,
    Pome,
    Count
};

inline constexpr std::size_t kBotanicalFruitModelCount =
    static_cast<std::size_t>(BotanicalFruitModel::Count);

const char* botanicalFruitModelName(BotanicalFruitModel model);
const char* botanicalFruitModelKey(BotanicalFruitModel model);
bool botanicalFruitModelFromKey(const char* key, BotanicalFruitModel& out);
