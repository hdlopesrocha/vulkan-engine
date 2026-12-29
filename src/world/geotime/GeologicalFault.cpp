#include "src/world/geotime/GeologicalFault.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0 + 1.0e-6f)) return value >= edge1 ? 1.0f : 0.0f;
    const float t =
        std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

void GeologicalFault::sanitize() {
    const int faultValue = static_cast<int>(type);
    if (faultValue >= static_cast<int>(GeologicalFaultType::Count)) {
        type = GeologicalFaultType::Normal;
    }
    originX = std::clamp(finiteOr(originX, 0.0f), -65536.0f, 65536.0f);
    originZ = std::clamp(finiteOr(originZ, 0.0f), -65536.0f, 65536.0f);
    strikeDegrees = std::isfinite(strikeDegrees)
                        ? std::remainder(strikeDegrees, 360.0f)
                        : 0.0f;
    lengthMeters =
        std::clamp(finiteOr(lengthMeters, 4096.0f), 16.0f, 65536.0f);
    throwMeters = std::clamp(finiteOr(throwMeters, 80.0f), -4096.0f, 4096.0f);
    zoneWidthMeters =
        std::clamp(finiteOr(zoneWidthMeters, 64.0f), 1.0f, 4096.0f);
    strikeSlipMeters =
        std::clamp(finiteOr(strikeSlipMeters, 40.0f), -2048.0f, 2048.0f);
    dipDegrees = std::clamp(finiteOr(dipDegrees, 60.0f), 5.0f, 90.0f);
}

float GeologicalFault::alongFaultMeters(float x, float z) const {
    const float angle = strikeDegrees * kDegToRad;
    return (x - originX) * std::cos(angle) +
           (z - originZ) * std::sin(angle);
}

float GeologicalFault::signedPerpendicularDistance(float x, float z) const {
    const float angle = strikeDegrees * kDegToRad;
    return -(x - originX) * std::sin(angle) +
           (z - originZ) * std::cos(angle);
}

float GeologicalFault::zoneWeightAt(float x, float z) const {
    if (!std::isfinite(x) || !std::isfinite(z)) return 0.0f;
    const float along = std::abs(alongFaultMeters(x, z));
    const float halfLength = lengthMeters * 0.5f;
    if (along > halfLength + zoneWidthMeters) return 0.0f;
    const float alongWeight = 1.0f - smoothstep(
        std::max(0.0f, halfLength - zoneWidthMeters), halfLength +
            zoneWidthMeters, along);
    const float across =
        std::abs(signedPerpendicularDistance(x, z)) /
        std::max(zoneWidthMeters, 1.0f);
    const float acrossWeight = 1.0f - smoothstep(0.35f, 1.0f, across);
    return std::clamp(alongWeight * acrossWeight, 0.0f, 1.0f);
}

float GeologicalFault::verticalDisplacementAt(float x, float z) const {
    if (!(throwMeters != 0.0f)) return 0.0f;
    const float along = alongFaultMeters(x, z);
    const float halfLength = lengthMeters * 0.5f;
    if (std::abs(along) > halfLength) return 0.0f;
    const float endTaper = 1.0f - smoothstep(
        std::max(0.0f, halfLength - zoneWidthMeters), halfLength, std::abs(along));
    const float perp = signedPerpendicularDistance(x, z);
    const float halfZone = zoneWidthMeters * 0.5f;
    const float ramp = smoothstep(-halfZone, halfZone, perp);
    const float signedUnit = (ramp - 0.5f) * 2.0f; // -1 .. +1
    const float magnitude = std::abs(throwMeters) * 0.5f * endTaper;
    if (type == GeologicalFaultType::Normal)
        return -signedUnit * magnitude;
    if (type == GeologicalFaultType::Reverse) return signedUnit * magnitude;
    // Strike-slip faults have only a small vertical component from local
    // transpressional/transtensional geometry.
    return signedUnit * magnitude * 0.15f;
}

glm::vec2 GeologicalFault::horizontalShearAt(float x, float z) const {
    if (type != GeologicalFaultType::StrikeSlip ||
        std::abs(strikeSlipMeters) <= 1.0e-5f) {
        return glm::vec2(0.0f);
    }
    const float along = alongFaultMeters(x, z);
    const float halfLength = lengthMeters * 0.5f;
    if (std::abs(along) > halfLength) return glm::vec2(0.0f);
    const float endTaper = 1.0f - smoothstep(
        std::max(0.0f, halfLength - zoneWidthMeters), halfLength, std::abs(along));
    const float perp = signedPerpendicularDistance(x, z);
    const float across =
        std::abs(perp) / std::max(zoneWidthMeters, 1.0f);
    if (across > 3.0f) return glm::vec2(0.0f);
    const float side = smoothstep(-zoneWidthMeters, zoneWidthMeters, perp) - 0.5f;
    const float falloff =
        1.0f - smoothstep(0.5f, 3.0f, across);
    const float shift = strikeSlipMeters * side * falloff * endTaper;
    const float angle = strikeDegrees * kDegToRad;
    return glm::vec2(std::cos(angle), std::sin(angle)) * shift;
}

float GeologicalFault::fractureIntensityAt(float x, float z) const {
    const float zone = zoneWeightAt(x, z);
    if (!(zone > 0.0f)) return 0.0f;
    const float base = type == GeologicalFaultType::StrikeSlip ? 0.85f : 1.0f;
    return std::clamp(zone * base, 0.0f, 1.0f);
}
