#include "src/core/voice/tract/ArticulatoryTarget.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}
float mix(float a, float b, float t) {
    return a + (b - a) * clampFinite(t, 0.0f, 1.0f, 0.0f);
}
}  // namespace

void ArticulatoryTarget::sanitize() {
    tongueHeight = clampFinite(tongueHeight, 0.0f, 1.0f, 0.5f);
    tongueBackness = clampFinite(tongueBackness, 0.0f, 1.0f, 0.5f);
    tongueTip = clampFinite(tongueTip, 0.0f, 1.0f, 0.5f);
    tongueBlade = clampFinite(tongueBlade, 0.0f, 1.0f, 0.5f);
    lipRounding = clampFinite(lipRounding, 0.0f, 1.0f, 0.0f);
    lipProtrusion = clampFinite(lipProtrusion, 0.0f, 1.0f, 0.0f);
    jawOpen = clampFinite(jawOpen, 0.0f, 1.0f, 0.3f);
    velum = clampFinite(velum, 0.0f, 1.0f, 0.0f);
    constrictionLocation =
        clampFinite(constrictionLocation, 0.0f, 1.0f, 0.5f);
    constrictionDegree =
        clampFinite(constrictionDegree, 0.0f, 1.0f, 0.05f);
    sibilance = clampFinite(sibilance, 0.0f, 1.0f, 0.0f);
    lateral = clampFinite(lateral, 0.0f, 1.0f, 0.0f);
    rhotic = clampFinite(rhotic, 0.0f, 1.0f, 0.0f);
}

bool ArticulatoryTarget::valid() const {
    auto in = [](float v) {
        return std::isfinite(v) && v >= 0.0f && v <= 1.0f;
    };
    return in(tongueHeight) && in(tongueBackness) && in(tongueTip) &&
           in(tongueBlade) && in(lipRounding) && in(lipProtrusion) &&
           in(jawOpen) && in(velum) && in(constrictionLocation) &&
           in(constrictionDegree) && in(sibilance) && in(lateral) &&
           in(rhotic);
}

ArticulatoryTarget ArticulatoryTarget::interpolate(
    const ArticulatoryTarget& a, const ArticulatoryTarget& b, float t) {
    ArticulatoryTarget r;
    r.tongueHeight = mix(a.tongueHeight, b.tongueHeight, t);
    r.tongueBackness = mix(a.tongueBackness, b.tongueBackness, t);
    r.tongueTip = mix(a.tongueTip, b.tongueTip, t);
    r.tongueBlade = mix(a.tongueBlade, b.tongueBlade, t);
    r.lipRounding = mix(a.lipRounding, b.lipRounding, t);
    r.lipProtrusion = mix(a.lipProtrusion, b.lipProtrusion, t);
    r.jawOpen = mix(a.jawOpen, b.jawOpen, t);
    r.velum = mix(a.velum, b.velum, t);
    r.constrictionLocation =
        mix(a.constrictionLocation, b.constrictionLocation, t);
    r.constrictionDegree =
        mix(a.constrictionDegree, b.constrictionDegree, t);
    r.sibilance = mix(a.sibilance, b.sibilance, t);
    r.lateral = mix(a.lateral, b.lateral, t);
    r.rhotic = mix(a.rhotic, b.rhotic, t);
    return r;
}

float ArticulatoryTarget::distanceTo(const ArticulatoryTarget& other) const {
    const float d[13] = {
        tongueHeight - other.tongueHeight,
        tongueBackness - other.tongueBackness,
        tongueTip - other.tongueTip,
        tongueBlade - other.tongueBlade,
        lipRounding - other.lipRounding,
        lipProtrusion - other.lipProtrusion,
        jawOpen - other.jawOpen,
        velum - other.velum,
        constrictionLocation - other.constrictionLocation,
        constrictionDegree - other.constrictionDegree,
        sibilance - other.sibilance,
        lateral - other.lateral,
        rhotic - other.rhotic};
    float sum = 0.0f;
    for (float v : d) sum += v * v;
    return std::sqrt(sum);
}
