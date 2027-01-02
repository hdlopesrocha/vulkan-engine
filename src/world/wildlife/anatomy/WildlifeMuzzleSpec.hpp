#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// Parametric snout/muzzle: tapered capsule from baseCenter to tipCenter with
// rounded tip ellipsoid, optional distinct lower jaw and nose disc.
struct WildlifeMuzzleSpec {
    bool enabled = false;
    glm::vec3 baseCenter{0.0f};
    float baseRadius = 0.05f;
    glm::vec3 tipCenter{0.0f};
    float tipRadius = 0.025f;
    glm::vec3 tipRadii{0.03f, 0.02f, 0.025f};
    bool hasTipRadii = false;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Secondary;
    bool hasJaw = false;
    glm::vec3 jawCenter{0.0f};
    glm::vec3 jawRadii{0.03f, 0.02f, 0.025f};
    WildlifePaletteSlot jawPalette = WildlifePaletteSlot::Secondary;
    bool hasNose = false;
    glm::vec3 noseCenter{0.0f};
    glm::vec3 noseRadii{0.012f, 0.012f, 0.014f};
    WildlifePaletteSlot nosePalette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
