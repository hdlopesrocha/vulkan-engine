#include "src/world/weather/PrecipitationSettings.hpp"

#include <algorithm>
#include <cmath>

namespace weather {
namespace {

float mixf(float a, float b, float t) { return a + (b - a) * t; }
float clampf(float v, float lo, float hi) { return std::clamp(v, lo, hi); }

float approachf(float current, float target, float dt, float tau) {
    if (tau <= 1.0e-4f) return target;
    const float alpha = 1.0f - std::exp(-std::max(dt, 0.0f) / tau);
    return current + (target - current) * clampf(alpha, 0.0f, 1.0f);
}

} // namespace

PrecipitationSettings defaultPrecipitationSettings(PrecipitationKind kind) {
    PrecipitationSettings s;
    s.kind = kind;
    switch (kind) {
        case PrecipitationKind::NoRain:
            s.rainIntensity = 0.0f; s.particleDensity = 0.0f;
            s.rainVelocity = 6.0f; s.lightningFrequency = 0.0f;
            s.cloudCoverage = 1.0f; s.cloudDarkness = 0.0f;
            s.visibilityScale = 1.0f;
            break;
        case PrecipitationKind::Drizzle:
            s.rainIntensity = 0.25f; s.particleDensity = 0.25f;
            s.rainVelocity = 6.0f; s.lightningFrequency = 0.0f;
            s.cloudCoverage = 1.05f; s.cloudDarkness = 0.15f;
            s.visibilityScale = 0.92f;
            break;
        case PrecipitationKind::LightRain:
            s.rainIntensity = 0.55f; s.particleDensity = 0.45f;
            s.rainVelocity = 7.5f; s.lightningFrequency = 0.0f;
            s.cloudCoverage = 1.10f; s.cloudDarkness = 0.25f;
            s.visibilityScale = 0.86f;
            break;
        case PrecipitationKind::ModerateRain:
            s.rainIntensity = 1.00f; s.particleDensity = 0.65f;
            s.rainVelocity = 9.0f; s.lightningFrequency = 0.0f;
            s.cloudCoverage = 1.25f; s.cloudDarkness = 0.35f;
            s.visibilityScale = 0.76f;
            break;
        case PrecipitationKind::HeavyRain:
            s.rainIntensity = 1.70f; s.particleDensity = 0.85f;
            s.rainVelocity = 10.0f; s.lightningFrequency = 0.0f;
            s.cloudCoverage = 1.45f; s.cloudDarkness = 0.50f;
            s.visibilityScale = 0.64f;
            break;
        case PrecipitationKind::TorrentialRain:
            s.rainIntensity = 2.60f; s.particleDensity = 1.00f;
            s.rainVelocity = 11.0f; s.lightningFrequency = 0.0f;
            s.cloudCoverage = 1.70f; s.cloudDarkness = 0.65f;
            s.visibilityScale = 0.52f;
            break;
        case PrecipitationKind::Thunderstorm:
            s.rainIntensity = 2.00f; s.particleDensity = 0.90f;
            s.rainVelocity = 9.5f; s.lightningFrequency = 0.28f;
            s.cloudCoverage = 1.65f; s.cloudDarkness = 0.65f;
            s.windStrength = 1.35f; s.windTurbulence = 0.7f;
            s.visibilityScale = 0.56f;
            break;
        case PrecipitationKind::SevereThunderstorm:
            s.rainIntensity = 3.40f; s.particleDensity = 1.00f;
            s.rainVelocity = 12.0f; s.lightningFrequency = 0.65f;
            s.cloudCoverage = 1.95f; s.cloudDarkness = 0.85f;
            s.windStrength = 1.8f; s.windTurbulence = 0.95f;
            s.lightningIntensity = 1.35f;
            s.visibilityScale = 0.42f;
            break;
        case PrecipitationKind::Count:
        default:
            break;
    }
    clampPrecipitationSettings(s);
    return s;
}

void clampPrecipitationSettings(PrecipitationSettings& s) {
    if (static_cast<int>(s.kind) < 0 ||
        static_cast<int>(s.kind) >= kPrecipitationKindCount) {
        s.kind = PrecipitationKind::NoRain;
    }
    s.rainIntensity = clampf(s.rainIntensity, 0.0f, 4.0f);
    s.particleDensity = clampf(s.particleDensity, 0.0f, 1.5f);
    s.rainVelocity = clampf(s.rainVelocity, 0.5f, 30.0f);
    s.dropSize = clampf(s.dropSize, 0.2f, 4.0f);
    s.windDirectionDeg = std::fmod(s.windDirectionDeg, 360.0f);
    if (s.windDirectionDeg < 0.0f) s.windDirectionDeg += 360.0f;
    s.windStrength = clampf(s.windStrength, 0.0f, 4.0f);
    s.windTurbulence = clampf(s.windTurbulence, 0.0f, 1.5f);
    s.cloudCoverage = clampf(s.cloudCoverage, 0.0f, 2.5f);
    s.cloudDarkness = clampf(s.cloudDarkness, 0.0f, 1.0f);
    s.lightningFrequency = clampf(s.lightningFrequency, 0.0f, 5.0f);
    s.lightningIntensity = clampf(s.lightningIntensity, 0.0f, 4.0f);
    s.lightningDuration = clampf(s.lightningDuration, 0.03f, 2.0f);
    s.boltWidth = clampf(s.boltWidth, 0.2f, 4.0f);
    s.thunderVolume = clampf(s.thunderVolume, 0.0f, 1.0f);
    s.visibilityScale = clampf(s.visibilityScale, 0.05f, 1.0f);
    s.manualIntensity = std::isfinite(s.manualIntensity)
                            ? clampf(s.manualIntensity, -1.0f, 4.0f)
                            : -1.0f;
}

PrecipitationSettings lerpPrecipitationSettings(
    const PrecipitationSettings& a, const PrecipitationSettings& b, float t) {
    t = clampf(t, 0.0f, 1.0f);
    PrecipitationSettings out = b;
    out.enabled = t >= 0.5f ? b.enabled : a.enabled;
    out.automatic = t >= 0.5f ? b.automatic : a.automatic;
    out.kind = t >= 0.5f ? b.kind : a.kind;
    out.rainIntensity = mixf(a.rainIntensity, b.rainIntensity, t);
    out.particleDensity = mixf(a.particleDensity, b.particleDensity, t);
    out.rainVelocity = mixf(a.rainVelocity, b.rainVelocity, t);
    out.dropSize = mixf(a.dropSize, b.dropSize, t);
    out.windDirectionDeg = mixf(a.windDirectionDeg, b.windDirectionDeg, t);
    out.windStrength = mixf(a.windStrength, b.windStrength, t);
    out.windTurbulence = mixf(a.windTurbulence, b.windTurbulence, t);
    out.cloudCoverage = mixf(a.cloudCoverage, b.cloudCoverage, t);
    out.cloudDarkness = mixf(a.cloudDarkness, b.cloudDarkness, t);
    out.lightningFrequency = mixf(a.lightningFrequency, b.lightningFrequency, t);
    out.lightningIntensity = mixf(a.lightningIntensity, b.lightningIntensity, t);
    out.lightningDuration = mixf(a.lightningDuration, b.lightningDuration, t);
    out.boltWidth = mixf(a.boltWidth, b.boltWidth, t);
    out.thunderVolume = mixf(a.thunderVolume, b.thunderVolume, t);
    out.visibilityScale = mixf(a.visibilityScale, b.visibilityScale, t);
    out.manualIntensity = b.manualIntensity;
    clampPrecipitationSettings(out);
    return out;
}

void approachPrecipitationSettings(PrecipitationSettings& cur,
                                   const PrecipitationSettings& target,
                                   float dtSeconds, float tauSeconds) {
    cur.enabled = target.enabled;
    cur.automatic = target.automatic;
    cur.kind = target.kind;
    cur.rainIntensity = approachf(cur.rainIntensity, target.rainIntensity, dtSeconds, tauSeconds);
    cur.particleDensity = approachf(cur.particleDensity, target.particleDensity, dtSeconds, tauSeconds);
    cur.rainVelocity = approachf(cur.rainVelocity, target.rainVelocity, dtSeconds, tauSeconds);
    cur.dropSize = approachf(cur.dropSize, target.dropSize, dtSeconds, tauSeconds);
    cur.windDirectionDeg = approachf(cur.windDirectionDeg, target.windDirectionDeg, dtSeconds, tauSeconds);
    cur.windStrength = approachf(cur.windStrength, target.windStrength, dtSeconds, tauSeconds);
    cur.windTurbulence = approachf(cur.windTurbulence, target.windTurbulence, dtSeconds, tauSeconds);
    cur.cloudCoverage = approachf(cur.cloudCoverage, target.cloudCoverage, dtSeconds, tauSeconds);
    cur.cloudDarkness = approachf(cur.cloudDarkness, target.cloudDarkness, dtSeconds, tauSeconds);
    cur.lightningFrequency = approachf(cur.lightningFrequency, target.lightningFrequency, dtSeconds, tauSeconds);
    cur.lightningIntensity = approachf(cur.lightningIntensity, target.lightningIntensity, dtSeconds, tauSeconds);
    cur.lightningDuration = approachf(cur.lightningDuration, target.lightningDuration, dtSeconds, tauSeconds);
    cur.boltWidth = approachf(cur.boltWidth, target.boltWidth, dtSeconds, tauSeconds);
    cur.thunderVolume = approachf(cur.thunderVolume, target.thunderVolume, dtSeconds, tauSeconds);
    cur.visibilityScale = approachf(cur.visibilityScale, target.visibilityScale, dtSeconds, tauSeconds);
    cur.manualIntensity = target.manualIntensity;
    clampPrecipitationSettings(cur);
}

} // namespace weather
