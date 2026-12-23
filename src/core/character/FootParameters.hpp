#pragma once

#include <array>

// Foot and toe anatomy controls: overall length/width, medial arch, heel,
// per-toe lengths/curls/spread, ankle alignment and nail proportions.
// Order of toe arrays: 0=hallux (great toe), 1..4 = lesser toes.
struct FootParameters {
    float lengthScale = 1.0f;
    float widthScale = 1.0f;
    float archHeight = 0.5f;       // 0 flat .. 1 high arch
    float heelWidth = 1.0f;
    float heelProjection = 1.0f;
    std::array<float, 5> toeLengthScale{1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    std::array<float, 5> toeCurl{0.05f, 0.06f, 0.07f, 0.08f, 0.10f};
    std::array<float, 5> toeSpreadDeg{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    float ankleAlignmentDeg = 0.0f;
    float nailLength = 0.5f;
    float nailWidth = 0.5f;

    FootParameters();
    void sanitize();
    bool valid() const;
};
