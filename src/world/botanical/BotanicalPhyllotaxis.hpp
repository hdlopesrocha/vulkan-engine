#pragma once

#include <cstddef>
#include <cstdint>

// Leaf arrangement around the supporting shoot.
enum class BotanicalPhyllotaxis : std::uint8_t {
    Alternate = 0,
    Opposite,
    Whorled,
    Fascicle,
    ScaleImbricate,
    Count
};

inline constexpr std::size_t kBotanicalPhyllotaxisCount =
    static_cast<std::size_t>(BotanicalPhyllotaxis::Count);

const char* botanicalPhyllotaxisName(BotanicalPhyllotaxis mode);
const char* botanicalPhyllotaxisKey(BotanicalPhyllotaxis mode);
bool botanicalPhyllotaxisFromKey(const char* key, BotanicalPhyllotaxis& out);
