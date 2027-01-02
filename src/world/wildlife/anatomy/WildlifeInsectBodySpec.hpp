#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"

// Three-region insect body construction (head, thorax, abdomen) with
// geometric yellow/black abdominal segmentation via palette slots. Counts are
// bounded by kWildlifeMaxInsectStripes.
struct WildlifeInsectBodySpec {
    bool enabled = false;
    glm::vec3 headCenter{0.2f, 0.55f, 0.0f};
    glm::vec3 headRadii{0.07f, 0.06f, 0.06f};
    WildlifePaletteSlot headPalette = WildlifePaletteSlot::Secondary;
    glm::vec3 thoraxCenter{0.06f, 0.55f, 0.0f};
    glm::vec3 thoraxRadii{0.11f, 0.10f, 0.10f};
    WildlifePaletteSlot thoraxPalette = WildlifePaletteSlot::Body;
    glm::vec3 abdomenCenter{-0.12f, 0.52f, 0.0f};
    glm::vec3 abdomenRadii{0.17f, 0.11f, 0.11f};
    WildlifePaletteSlot abdomenPalette = WildlifePaletteSlot::Body;
    std::uint8_t stripeCountNear = 0u;
    std::uint8_t stripeCountMid = 0u;
    std::uint8_t stripeCountFar = 0u;
    float stripeWidthScale = 0.16f;
    float stripeRadiusScale = 1.04f;
    WildlifePaletteSlot stripePalette = WildlifePaletteSlot::Secondary;
    std::uint8_t lodMask = 7u;
};
