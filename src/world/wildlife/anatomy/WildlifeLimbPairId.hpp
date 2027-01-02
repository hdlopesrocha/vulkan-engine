#pragma once
#include <cstdint>

// Stable semantic identity for one explicit limb pair in the anatomy schema.
enum class WildlifeLimbPairId : std::uint8_t {
    Fore = 0u,
    Mid = 1u,
    Hind = 2u,
    Fourth = 3u
};
