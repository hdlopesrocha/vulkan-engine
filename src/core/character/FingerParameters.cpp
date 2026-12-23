#include "src/core/character/FingerParameters.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

}  // namespace

void FingerParameters::sanitize() {
    lengthScale = clampFinite(lengthScale, 0.65f, 1.45f, 1.0f);
    thickness = clampFinite(thickness, 0.55f, 1.6f, 1.0f);
    proximalCurl = clampFinite(proximalCurl, -0.15f, 1.60f, 0.12f);
    middleCurl = clampFinite(middleCurl, -0.10f, 1.70f, 0.18f);
    distalCurl = clampFinite(distalCurl, -0.10f, 1.40f, 0.10f);
    spreadDeg = clampFinite(spreadDeg, -22.0f, 22.0f, 0.0f);
}
