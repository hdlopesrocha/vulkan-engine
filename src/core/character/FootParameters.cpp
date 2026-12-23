#include "src/core/character/FootParameters.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

}  // namespace

FootParameters::FootParameters() = default;

void FootParameters::sanitize() {
    lengthScale = clampFinite(lengthScale, 0.65f, 1.45f, 1.0f);
    widthScale = clampFinite(widthScale, 0.65f, 1.45f, 1.0f);
    archHeight = clampFinite(archHeight, 0.0f, 1.0f, 0.5f);
    heelWidth = clampFinite(heelWidth, 0.6f, 1.5f, 1.0f);
    heelProjection = clampFinite(heelProjection, 0.6f, 1.5f, 1.0f);
    for (size_t i = 0; i < 5; ++i) {
        toeLengthScale[i] = clampFinite(toeLengthScale[i], 0.45f, 1.6f, 1.0f);
        toeCurl[i] = clampFinite(toeCurl[i], -0.15f, 1.15f, 0.05f);
        toeSpreadDeg[i] = clampFinite(toeSpreadDeg[i], -15.0f, 15.0f, 0.0f);
    }
    ankleAlignmentDeg = clampFinite(ankleAlignmentDeg, -25.0f, 25.0f, 0.0f);
    nailLength = clampFinite(nailLength, 0.0f, 1.0f, 0.5f);
    nailWidth = clampFinite(nailWidth, 0.0f, 1.0f, 0.5f);
}

bool FootParameters::valid() const {
    FootParameters copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    if (!eq(copy.lengthScale, lengthScale) ||
        !eq(copy.widthScale, widthScale) || !eq(copy.archHeight, archHeight) ||
        !eq(copy.heelWidth, heelWidth) ||
        !eq(copy.heelProjection, heelProjection) ||
        !eq(copy.ankleAlignmentDeg, ankleAlignmentDeg) ||
        !eq(copy.nailLength, nailLength) || !eq(copy.nailWidth, nailWidth))
        return false;
    for (size_t i = 0; i < 5; ++i) {
        if (!eq(copy.toeLengthScale[i], toeLengthScale[i]) ||
            !eq(copy.toeCurl[i], toeCurl[i]) ||
            !eq(copy.toeSpreadDeg[i], toeSpreadDeg[i]))
            return false;
    }
    return true;
}
