#pragma once
#include <array>
#include <cstdint>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedNode.hpp"

// Connected tapered capsule chain (neck, muzzle/tail spine, tusks, horns,
// limbs, antennae). Consecutive nodes emit one capsule each.
struct WildlifeTaperedChain {
    std::array<WildlifeTaperedNode, kWildlifeMaxChainNodes> nodes{};
    std::uint8_t nodeCount = 0u;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Body;
    std::uint8_t lodMask = 7u;
    bool jointSpheres = false;
};
