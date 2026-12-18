#include "src/world/weather/MoonSettings.hpp"

#include <algorithm>

#include "src/world/weather/detail/WeatherLerp.hpp"

namespace weather {

MoonSettings lerpMoon(const MoonSettings& from, const MoonSettings& to, float t) {
    MoonSettings out;
    out.enabled = detail::pickAtHalf(from.enabled, to.enabled, t);
    out.azimuthDeg = detail::lerpAngleDegrees(from.azimuthDeg, to.azimuthDeg, t);
    out.elevationDeg = detail::mixf(from.elevationDeg, to.elevationDeg, t);
    out.distanceKm = detail::mixf(from.distanceKm, to.distanceKm, t);
    out.distanceVariationKm =
        detail::mixf(from.distanceVariationKm, to.distanceVariationKm, t);
    out.autoOrbit = detail::pickAtHalf(from.autoOrbit, to.autoOrbit, t);
    out.orbitPhaseDeg = detail::mixf(from.orbitPhaseDeg, to.orbitPhaseDeg, t);
    out.orbitInclinationDeg =
        detail::mixf(from.orbitInclinationDeg, to.orbitInclinationDeg, t);
    out.orbitSpeed = detail::mixf(from.orbitSpeed, to.orbitSpeed, t);
    out.brightness = detail::mixf(from.brightness, to.brightness, t);
    out.earthshine = detail::mixf(from.earthshine, to.earthshine, t);
    out.tint = detail::mixv(from.tint, to.tint, t);
    out.illusionEnabled =
        detail::pickAtHalf(from.illusionEnabled, to.illusionEnabled, t);
    out.illusionMaxMagnification =
        detail::mixf(from.illusionMaxMagnification, to.illusionMaxMagnification, t);
    out.illusionHorizonInfluence =
        detail::mixf(from.illusionHorizonInfluence, to.illusionHorizonInfluence, t);
    out.illusionCurve = detail::mixf(from.illusionCurve, to.illusionCurve, t);
    out.atmosphericRefraction =
        detail::pickAtHalf(from.atmosphericRefraction, to.atmosphericRefraction, t);
    out.atmosphericCompression =
        detail::mixf(from.atmosphericCompression, to.atmosphericCompression, t);
    out.haloEnabled = detail::pickAtHalf(from.haloEnabled, to.haloEnabled, t);
    out.haloIntensity = detail::mixf(from.haloIntensity, to.haloIntensity, t);
    out.haloRadiusDeg = detail::mixf(from.haloRadiusDeg, to.haloRadiusDeg, t);
    out.moonlightEnabled =
        detail::pickAtHalf(from.moonlightEnabled, to.moonlightEnabled, t);
    out.moonlightIntensity =
        detail::mixf(from.moonlightIntensity, to.moonlightIntensity, t);
    out.moonlightColor = detail::mixv(from.moonlightColor, to.moonlightColor, t);
    out.moonlightPhaseIntensity =
        detail::pickAtHalf(from.moonlightPhaseIntensity,
                           to.moonlightPhaseIntensity, t);
    out.moonlightAtmosphericAttenuation =
        detail::pickAtHalf(from.moonlightAtmosphericAttenuation,
                           to.moonlightAtmosphericAttenuation, t);
    out.moonlightShadows =
        detail::pickAtHalf(from.moonlightShadows, to.moonlightShadows, t);
    out.moonlightShadowSoftness =
        detail::mixf(from.moonlightShadowSoftness, to.moonlightShadowSoftness, t);
    return sanitizeMoon(out);
}

MoonSettings sanitizeMoon(MoonSettings moon) {
    const float minDistance = kMoonRadiusKm * 1.01f;
    moon.distanceKm = std::max(moon.distanceKm, minDistance);
    moon.distanceVariationKm =
        std::clamp(moon.distanceVariationKm, 0.0f, 100000.0f);
    moon.orbitInclinationDeg = std::clamp(moon.orbitInclinationDeg, 0.0f, 90.0f);
    moon.orbitSpeed = std::clamp(moon.orbitSpeed, 0.0f, 10000.0f);
    moon.brightness = std::clamp(moon.brightness, 0.0f, 10.0f);
    moon.earthshine = std::clamp(moon.earthshine, 0.0f, 1.0f);
    moon.tint = glm::max(moon.tint, glm::vec3(0.0f));
    moon.illusionMaxMagnification =
        std::clamp(moon.illusionMaxMagnification, 1.0f, 1.6f);
    moon.illusionHorizonInfluence =
        std::clamp(moon.illusionHorizonInfluence, 0.0f, 1.0f);
    moon.illusionCurve = std::clamp(moon.illusionCurve, 0.25f, 8.0f);
    moon.atmosphericCompression =
        std::clamp(moon.atmosphericCompression, 0.0f, 1.0f);
    moon.haloIntensity = std::clamp(moon.haloIntensity, 0.0f, 2.0f);
    moon.haloRadiusDeg = std::clamp(moon.haloRadiusDeg, 0.5f, 15.0f);
    moon.moonlightIntensity = std::clamp(moon.moonlightIntensity, 0.0f, 4.0f);
    moon.moonlightColor = glm::max(moon.moonlightColor, glm::vec3(0.0f));
    moon.moonlightShadowSoftness =
        std::clamp(moon.moonlightShadowSoftness, 0.0f, 64.0f);
    return moon;
}

} // namespace weather
