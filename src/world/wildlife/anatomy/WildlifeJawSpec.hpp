#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// Lower jaw/mouth placement descriptor (broad amphibian mouth, suid jaw for
// tusk rooting, etc.). Distinct from muzzle and beak specs.
struct WildlifeJawSpec {
    bool enabled = false;
    glm::vec3 center{0.0f};
    glm::vec3 radii{0.04f, 0.02f, 0.04f};
    glm::vec3 eulerDeg{0.0f};
    WildlifePaletteSlot palette = WildlifePaletteSlot::Secondary;
    std::uint8_t lodMask = 7u;
};
