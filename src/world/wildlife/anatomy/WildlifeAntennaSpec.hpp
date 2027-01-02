#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// Mirrored insect antenna pair built as a multi-segment tapered capsule chain.
struct WildlifeAntennaSpec {
    bool enabled = false;
    glm::vec3 baseCenter{0.0f};
    std::uint8_t segments = 2u;
    float length = 0.16f;
    float baseRadius = 0.012f;
    float tipRadius = 0.005f;
    float outwardDeg = 25.0f;
    float forwardDeg = 35.0f;
    float upwardDeg = 35.0f;
    float bendDeg = 35.0f;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
