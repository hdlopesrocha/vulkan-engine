#pragma once
#include <cstdint>

enum class WildlifeFootKind : std::uint8_t {
    None = 0u,
    Paw = 1u,
    Hoof = 2u,
    Clawed = 3u,
    Webbed = 4u,
    Talon = 5u
};
