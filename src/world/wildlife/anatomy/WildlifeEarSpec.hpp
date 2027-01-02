#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// Mirrored external ear/pinna pair. baseCenter.z is the +Z side offset;
// length/width/thickness are normalized to body length L; outwardDeg tilts the
// ear laterally from +Y, sweepDeg tilts it backwards/forwards. pointed > 0
// adds a tip capsule (triangular canid ears); otherwise a leaf ellipsoid is used.
struct WildlifeEarSpec {
    bool enabled = false;
    glm::vec3 baseCenter{0.0f};
    float length = 0.10f;
    float width = 0.05f;
    float thickness = 0.025f;
    float outwardDeg = 25.0f;
    float sweepDeg = 0.0f;
    float pointed = 0.0f;
    bool hasInner = false;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Accent;
    WildlifePaletteSlot innerPalette = WildlifePaletteSlot::Secondary;
    std::uint8_t lodMask = 7u;
};
