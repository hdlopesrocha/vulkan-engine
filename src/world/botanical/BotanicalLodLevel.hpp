#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalLodLevel : std::uint8_t {
    Near = 0,
    Intermediate,
    Far,
    VeryFar,
    Count
};

inline constexpr std::size_t kBotanicalLodLevelCount =
    static_cast<std::size_t>(BotanicalLodLevel::Count);

const char* botanicalLodLevelName(BotanicalLodLevel level);
