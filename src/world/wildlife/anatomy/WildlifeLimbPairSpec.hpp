#pragma once
#include <array>
#include <cstdint>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeFootSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeLimbPairId.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedNode.hpp"

// One explicit mirrored limb pair (shoulder/hip to foot). Nodes are the +Z
// side chain in normalized (L,H,L) coordinates; the builder mirrors Z for the
// opposite limb. Each species authors its own limb set (number of pairs,
// segments, proportions, splay, feet), with no generic quadruped/biped loop.
struct WildlifeLimbPairSpec {
    WildlifeLimbPairId id = WildlifeLimbPairId::Fore;
    std::array<WildlifeTaperedNode, kWildlifeMaxLimbNodes> nodes{};
    std::uint8_t nodeCount = 0u;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Body;
    std::uint8_t lodMask = 7u;
    bool jointSpheres = true;
    bool tuckWhenFlying = false;
    float gaitPhaseOffsetRad = 0.0f;
    float gaitSwingFactor = 1.0f;
    WildlifeFootSpec foot;
};
