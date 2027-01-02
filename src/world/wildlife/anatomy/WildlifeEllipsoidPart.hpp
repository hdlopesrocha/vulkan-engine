#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// One ellipsoidal body/head/appendage part in normalized anatomical
// coordinates: center and radii components are (L, H, L) ratios and convert to
// metres by componentwise multiplication with the scaled body length/height.
// eulerDeg = (pitch about local +Z, yaw about local +Y, roll about local +X).
struct WildlifeEllipsoidPart {
    glm::vec3 center{0.0f};
    glm::vec3 radii{0.05f, 0.05f, 0.05f};
    glm::vec3 eulerDeg{0.0f};
    WildlifePaletteSlot palette = WildlifePaletteSlot::Body;
    std::uint8_t lodMask = 7u;
};
