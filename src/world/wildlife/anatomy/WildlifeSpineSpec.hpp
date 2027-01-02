#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// Bounded deterministic dorsal spine array (hedgehog). Spines are distributed
// on a dorsal ellipsoid shell region with a forward cutoff so eyes, snout and
// feet stay uncovered; countNear/Mid/Far cap repeated features per LOD.
struct WildlifeSpineSpec {
    bool enabled = false;
    glm::vec3 regionCenter{0.0f};
    glm::vec3 regionRadii{0.15f, 0.12f, 0.12f};
    float maxForward = 0.12f;
    std::uint8_t countNear = 0u;
    std::uint8_t countMid = 0u;
    std::uint8_t countFar = 0u;
    float length = 0.12f;
    float baseRadius = 0.014f;
    float tipRadius = 0.004f;
    float sweepBack = 0.35f;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
