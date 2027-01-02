#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// Mirrored eye pair. center.z is the non-negative lateral offset of the +Z
// eye; the builder emits mirrored -Z/ +Z eyes. radii is normalized (L,H,L).
struct WildlifeEyeSpec {
    bool enabled = false;
    glm::vec3 center{0.0f};
    glm::vec3 radii{0.012f, 0.012f, 0.012f};
    WildlifePaletteSlot palette = WildlifePaletteSlot::Accent;
    bool compound = false;
    std::uint8_t lodMask = 7u;
};
