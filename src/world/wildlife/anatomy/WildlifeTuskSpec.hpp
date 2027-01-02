#pragma once
#include <cstdint>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedChain.hpp"

// Mirrored tusk pair anchored at the jaw/muzzle region (never on top of the
// skull). chain positions are the +Z side in normalized (L,H,L) coordinates;
// the builder mirrors Z. Tusks are anatomically distinct from horns/antlers.
struct WildlifeTuskSpec {
    bool enabled = false;
    WildlifeTaperedChain chain;
    std::uint8_t lodMask = 7u;
};
