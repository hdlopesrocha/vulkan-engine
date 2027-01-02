#include "src/world/planetary/EarthWeatherProfile.hpp"

#include <algorithm>
#include <cmath>

namespace {

EarthWeatherProfile makeProfile(float coverage, float density, float altitudeOffset,
                                float haze, float storminess, float precipitation,
                                float sunScale, glm::vec3 sunTint, float ambient,
                                float windScale) {
    EarthWeatherProfile p;
    p.cloudCoverageScale = coverage;
    p.cloudDensityScale = density;
    p.cloudAltitudeOffsetMeters = altitudeOffset;
    p.hazeScale = haze;
    p.storminess = storminess;
    p.precipitation = precipitation;
    p.sunIntensityScale = sunScale;
    p.sunTint = sunTint;
    p.ambientScale = ambient;
    p.windScale = windScale;
    return p;
}

float lerpFloat(float a, float b, float t) { return a + (b - a) * t; }

} // namespace

EarthWeatherProfile earthWeatherProfile(EarthWeatherState state) {
    switch (state) {
        case EarthWeatherState::Clear:
            return makeProfile(0.15f, 0.85f, 0.0f, 0.65f, 0.0f, 0.0f, 1.06f,
                               {1.0f, 0.99f, 0.96f}, 1.0f, 0.85f);
        case EarthWeatherState::ThinClouds:
            return makeProfile(0.45f, 0.95f, 250.0f, 0.90f, 0.0f, 0.0f, 0.98f,
                               {1.0f, 0.99f, 0.97f}, 1.0f, 1.0f);
        case EarthWeatherState::DenseClouds:
            return makeProfile(0.85f, 1.15f, 0.0f, 0.85f, 0.15f, 0.0f, 0.78f,
                               {0.94f, 0.95f, 0.97f}, 1.05f, 1.15f);
        case EarthWeatherState::Storm:
            return makeProfile(1.08f, 1.42f, 900.0f, 1.35f, 1.0f, 0.75f, 0.58f,
                               {0.80f, 0.83f, 0.90f}, 1.15f, 1.55f);
        case EarthWeatherState::RainBearing:
            return makeProfile(1.02f, 1.32f, 300.0f, 1.75f, 0.35f, 1.0f, 0.68f,
                               {0.86f, 0.89f, 0.94f}, 1.10f, 1.35f);
        case EarthWeatherState::Haze:
            return makeProfile(0.50f, 1.0f, 0.0f, 2.60f, 0.0f, 0.0f, 0.86f,
                               {1.0f, 0.93f, 0.82f}, 1.15f, 0.65f);
        case EarthWeatherState::SunriseSunset:
            return makeProfile(0.50f, 0.95f, 0.0f, 1.75f, 0.0f, 0.0f, 0.86f,
                               {1.0f, 0.64f, 0.34f}, 1.0f, 0.75f);
        case EarthWeatherState::Night:
            return makeProfile(0.35f, 0.95f, 0.0f, 0.95f, 0.0f, 0.0f, 0.025f,
                               {0.50f, 0.62f, 0.90f}, 0.30f, 0.70f);
        default:
            return EarthWeatherProfile{};
    }
}

EarthWeatherProfile lerpEarthWeatherProfile(const EarthWeatherProfile& a,
                                            const EarthWeatherProfile& b,
                                            float t) {
    const float u = std::clamp(t, 0.0f, 1.0f);
    EarthWeatherProfile out;
    out.cloudCoverageScale = lerpFloat(a.cloudCoverageScale, b.cloudCoverageScale, u);
    out.cloudDensityScale = lerpFloat(a.cloudDensityScale, b.cloudDensityScale, u);
    out.cloudAltitudeOffsetMeters =
        lerpFloat(a.cloudAltitudeOffsetMeters, b.cloudAltitudeOffsetMeters, u);
    out.hazeScale = lerpFloat(a.hazeScale, b.hazeScale, u);
    out.storminess = lerpFloat(a.storminess, b.storminess, u);
    out.precipitation = lerpFloat(a.precipitation, b.precipitation, u);
    out.sunIntensityScale = lerpFloat(a.sunIntensityScale, b.sunIntensityScale, u);
    out.sunTint = glm::mix(a.sunTint, b.sunTint, u);
    out.ambientScale = lerpFloat(a.ambientScale, b.ambientScale, u);
    out.windScale = lerpFloat(a.windScale, b.windScale, u);
    return out;
}

EarthWeatherProfile evaluateEarthWeatherProfile(float stateCoordinate) {
    const float maxIndex = static_cast<float>(
        static_cast<int>(EarthWeatherState::Count) - 1);
    if (!std::isfinite(stateCoordinate) || stateCoordinate < 0.0f)
        return EarthWeatherProfile{};
    const float clamped = std::min(stateCoordinate, maxIndex);
    const int index0 = static_cast<int>(std::floor(clamped));
    const int index1 = std::min(index0 + 1,
                               static_cast<int>(EarthWeatherState::Count) - 1);
    const float frac = clamped - static_cast<float>(index0);
    const EarthWeatherProfile a = earthWeatherProfile(
        static_cast<EarthWeatherState>(index0));
    const EarthWeatherProfile b = earthWeatherProfile(
        static_cast<EarthWeatherState>(index1));
    return lerpEarthWeatherProfile(a, b, frac);
}
