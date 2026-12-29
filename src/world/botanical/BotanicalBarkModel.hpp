#pragma once

#include <cstddef>
#include <cstdint>

// Distinct procedural bark construction model per species. Values are stable
// (serialized by name, not numeric id).
enum class BotanicalBarkModel : std::uint8_t {
    Generic = 0,
    CorkOak,
    HolmOak,
    Olive,
    MaritimePine,
    StonePine,
    StrawberryTree,
    Count
};

inline constexpr std::size_t kBotanicalBarkModelCount =
    static_cast<std::size_t>(BotanicalBarkModel::Count);

const char* botanicalBarkModelName(BotanicalBarkModel model);
const char* botanicalBarkModelKey(BotanicalBarkModel model);
bool botanicalBarkModelFromKey(const char* key, BotanicalBarkModel& out);
