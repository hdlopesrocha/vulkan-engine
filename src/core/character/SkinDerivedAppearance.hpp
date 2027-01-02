#pragma once

#include <glm/glm.hpp>

#include "src/core/character/SkinUndertoneClass.hpp"

// Derived linear-light appearance of the dermatological pigmentation model.
// linearRgb is the reduced-basis diffuse reflectance converted to linear sRGB;
// undertone is a colour-model classification derived only from that
// reflectance, never an identity or population classification.
struct SkinDerivedAppearance {
    glm::vec3 linearRgb{0.0f};
    float warmth = 0.0f;
    float saturation = 0.0f;
    SkinUndertoneClass undertone = SkinUndertoneClass::Neutral;
};
