#pragma once
#include <cstdint>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedChain.hpp"

// Mirrored curved horn pair (+Z side chain nodes, Z mirrored by the builder).
struct WildlifeHornSpec {
    bool enabled = false;
    WildlifeTaperedChain chain;
    std::uint8_t lodMask = 7u;
};
