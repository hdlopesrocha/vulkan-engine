#include "src/core/voice/tract/VocalTractConfig.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}
}  // namespace

void VocalTractConfig::sanitize() {
    tongueCoupling = clampFinite(tongueCoupling, 0.0f, 1.5f, 1.0f);
    lipRoundingCoupling =
        clampFinite(lipRoundingCoupling, 0.0f, 1.5f, 1.0f);
    nasalCoupling = clampFinite(nasalCoupling, 0.0f, 1.5f, 1.0f);
    noiseCenterCoupling =
        clampFinite(noiseCenterCoupling, 0.0f, 1.5f, 1.0f);
    bandwidthCoupling = clampFinite(bandwidthCoupling, 0.0f, 1.5f, 1.0f);
}

bool VocalTractConfig::valid(std::string* error) const {
    auto in = [](float v) {
        return std::isfinite(v) && v >= 0.0f && v <= 1.5f;
    };
    if (!in(tongueCoupling) || !in(lipRoundingCoupling) ||
        !in(nasalCoupling) || !in(noiseCenterCoupling) ||
        !in(bandwidthCoupling)) {
        if (error) *error = "vocal tract coupling outside [0, 1.5]";
        return false;
    }
    return true;
}
