#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalLeafMargin : std::uint8_t {
    Entire = 0,
    Serrate,
    Dentate,
    Undulate,
    Ciliate,
    Rolled,
    Count
};

inline constexpr std::size_t kBotanicalLeafMarginCount =
    static_cast<std::size_t>(BotanicalLeafMargin::Count);

const char* botanicalLeafMarginName(BotanicalLeafMargin margin);
const char* botanicalLeafMarginKey(BotanicalLeafMargin margin);
bool botanicalLeafMarginFromKey(const char* key, BotanicalLeafMargin& out);
