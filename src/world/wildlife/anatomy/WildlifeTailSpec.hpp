#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedChain.hpp"

// Tail/multi-segment chain plus optional bushy volume lobes, distinct tip, and
// feathered fan (pheasant, hawk, mallard). Positions normalized (L,H,L);
// lengths/radii normalized to body length L.
struct WildlifeTailSpec {
    bool enabled = true;
    WildlifeTaperedChain chain;
    std::uint8_t bushyLobes = 0u;
    float bushyWidthScale = 1.0f;
    bool hasTip = false;
    glm::vec3 tipCenter{0.0f};
    glm::vec3 tipRadii{0.02f, 0.02f, 0.02f};
    WildlifePaletteSlot tipPalette = WildlifePaletteSlot::Accent;
    std::uint8_t featherCountNear = 0u;
    std::uint8_t featherCountMid = 0u;
    std::uint8_t featherCountFar = 0u;
    float featherLength = 0.25f;
    float featherWidth = 0.06f;
    float featherThickness = 0.012f;
    float featherSpreadDeg = 40.0f;
    float featherLiftDeg = 8.0f;
    WildlifePaletteSlot featherPalette = WildlifePaletteSlot::Secondary;
    WildlifePaletteSlot featherTipPalette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
