#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include "src/world/wildlife/WildlifePaletteSlot.hpp"
#include "src/world/wildlife/anatomy/WildlifeFootKind.hpp"

// Foot/extremity descriptor attached to the terminal node of a limb pair.
// length/width/height/clawLength/webSpan are normalized to body length L.
struct WildlifeFootSpec {
    WildlifeFootKind kind = WildlifeFootKind::Paw;
    float length = 0.05f;
    float width = 0.04f;
    float height = 0.025f;
    std::uint8_t toeCount = 3u;
    float clawLength = 0.012f;
    float webSpan = 0.03f;
    float yawDeg = 0.0f;
    WildlifePaletteSlot palette = WildlifePaletteSlot::Body;
    WildlifePaletteSlot clawPalette = WildlifePaletteSlot::Accent;
    std::uint8_t lodMask = 7u;
};
