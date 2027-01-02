#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeWingKind.hpp"

// One mirrored wing pair with explicit folded and extended geometry. All
// positions are normalized (L,H,L) on the +Z side and mirrored by the builder;
// lengths/widths are normalized to body length L. Bird wings emit an arm/hand
// capsule chain plus layered feather ellipsoids; insect wings emit a membrane
// ellipsoid per wing. wingPairCount > 1 supports two anatomical pairs (bee).
struct WildlifeWingSpec {
    bool enabled = true;
    WildlifeWingKind kind = WildlifeWingKind::BirdFeathered;
    glm::vec3 root{0.0f};
    glm::vec3 foldedMid{0.0f};
    glm::vec3 foldedTip{0.0f};
    glm::vec3 extendedMid{0.0f};
    glm::vec3 extendedTip{0.0f};
    float rootRadius = 0.045f;
    float midRadius = 0.03f;
    float tipRadius = 0.015f;
    float foldedFeatherLength = 0.20f;
    float extendedFeatherLength = 0.34f;
    float featherWidth = 0.06f;
    float featherThickness = 0.012f;
    float featherSpreadDeg = 35.0f;
    std::uint8_t featherCountNear = 4u;
    std::uint8_t featherCountMid = 2u;
    std::uint8_t featherCountFar = 1u;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Secondary;
    WildlifePaletteSlot featherPalette = WildlifePaletteSlot::Secondary;
    WildlifePaletteSlot tipPalette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
