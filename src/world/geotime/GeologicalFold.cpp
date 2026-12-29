#include "src/world/geotime/GeologicalFold.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
constexpr float kTwoPi = 6.28318530717958647692f;

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float smoothFalloff(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float u = 1.0f - t;
    return u * u * (3.0f - 2.0f * u);
}
} // namespace

void GeologicalFold::sanitize() {
    const int styleValue = static_cast<int>(style);
    if (styleValue >= static_cast<int>(GeologicalFoldStyle::Count))
        style = GeologicalFoldStyle::Anticline;
    centerX = std::clamp(finiteOr(centerX, 0.0f), -65536.0f, 65536.0f);
    centerZ = std::clamp(finiteOr(centerZ, 0.0f), -65536.0f, 65536.0f);
    wavelengthMeters =
        std::clamp(finiteOr(wavelengthMeters, 2048.0f), 16.0f, 65536.0f);
    amplitudeMeters =
        std::clamp(finiteOr(amplitudeMeters, 120.0f), 0.0f, 8192.0f);
    orientationDegrees = std::isfinite(orientationDegrees)
                             ? std::remainder(orientationDegrees, 360.0f)
                             : 0.0f;
    phaseRadians = std::isfinite(phaseRadians)
                       ? std::remainder(phaseRadians, kTwoPi)
                       : 0.0f;
    extentMeters = std::clamp(finiteOr(extentMeters, 0.0f), 0.0f, 65536.0f);
    sharpness = std::clamp(finiteOr(sharpness, 0.5f), 0.0f, 1.0f);
}

glm::vec3 GeologicalFold::axisDirection() const {
    const float angle = orientationDegrees * kDegToRad;
    return glm::vec3(std::cos(angle), 0.0f, std::sin(angle));
}

float GeologicalFold::envelopeAt(float x, float z) const {
    if (!(extentMeters > 0.0f)) return 1.0f;
    const float dx = x - centerX;
    const float dz = z - centerZ;
    const float r = std::sqrt(dx * dx + dz * dz) / extentMeters;
    return smoothFalloff(r);
}

float GeologicalFold::displacementAt(float x, float z) const {
    if (!std::isfinite(x) || !std::isfinite(z) ||
        !(wavelengthMeters > 0.0f)) {
        return 0.0f;
    }
    const float angle = orientationDegrees * kDegToRad;
    const float dx = x - centerX;
    const float dz = z - centerZ;
    // Distance perpendicular to the fold axis.
    const float perpendicular = -dx * std::sin(angle) + dz * std::cos(angle);
    const float phase =
        kTwoPi * perpendicular / wavelengthMeters + phaseRadians;
    float wave = std::cos(phase);
    // Sharpen the hinge while keeping C1 continuity.
    const float s = std::clamp(sharpness, 0.0f, 1.0f);
    if (s > 1.0e-4f) {
        const float cubed = wave * wave * wave;
        wave = (1.0f - s) * wave + s * cubed;
    }
    const float sign = style == GeologicalFoldStyle::Syncline ? -1.0f : 1.0f;
    return sign * amplitudeMeters * wave * envelopeAt(x, z);
}
