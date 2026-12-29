#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalRootOrder : std::uint8_t {
    Collar = 0,
    Primary,
    Secondary,
    Tertiary,
    Fine,
    Count
};

inline constexpr std::size_t kBotanicalRootOrderCount =
    static_cast<std::size_t>(BotanicalRootOrder::Count);

const char* botanicalRootOrderName(BotanicalRootOrder order);
