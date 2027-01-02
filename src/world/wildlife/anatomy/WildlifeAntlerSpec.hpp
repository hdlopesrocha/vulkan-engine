#pragma once
#include <array>
#include <cstdint>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedChain.hpp"
#include "src/world/wildlife/anatomy/WildlifeAntlerTine.hpp"

// Mirrored branching antler recipe: a multi-segment beam (normalized +Z side
// nodes in the chain) with bounded tines attached along the beam. Antlers are
// distinct from straight horns and jaw tusks.
struct WildlifeAntlerSpec {
    bool enabled = false;
    WildlifeTaperedChain beam;
    std::array<WildlifeAntlerTine, kWildlifeMaxAntlerTines> tines{};
    std::uint8_t tineCount = 0u;
    std::uint8_t midTines = 1u;
    std::uint8_t farTines = 1u;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
