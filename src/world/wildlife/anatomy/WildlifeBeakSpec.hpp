#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeBeakKind.hpp"

// Bird beak descriptor. baseCenter is in normalized (L,H,L) coordinates,
// direction is a local-space forward/up/lateral vector, length/width/height are
// normalized to body length L. upper/lowerPalette keep the bill visually
// distinct from a generic head ellipsoid.
struct WildlifeBeakSpec {
    bool enabled = false;
    WildlifeBeakKind kind = WildlifeBeakKind::Tapered;
    glm::vec3 baseCenter{0.0f};
    glm::vec3 direction{1.0f, 0.0f, 0.0f};
    float length = 0.08f;
    float width = 0.035f;
    float height = 0.03f;
    float hookDrop = 0.025f;
    float lowerLengthScale = 0.85f;
    WildlifePaletteSlot upperPalette = WildlifePaletteSlot::Accent;
    WildlifePaletteSlot lowerPalette = WildlifePaletteSlot::Secondary;
    WildlifePaletteSlot tipPalette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
