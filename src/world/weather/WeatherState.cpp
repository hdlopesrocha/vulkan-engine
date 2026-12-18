#include "src/world/weather/WeatherState.hpp"

#include <algorithm>

#include <glm/glm.hpp>

#include "src/world/weather/AuroraSettings.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/MoonSettings.hpp"
#include "src/world/weather/NightSettings.hpp"
#include "src/world/weather/SnowSettings.hpp"
#include "src/world/weather/StarSettings.hpp"
#include "src/world/weather/detail/WeatherLerp.hpp"

namespace weather {

State lerpState(const State& from, const State& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    State out;
    out.sunColor = detail::mixv(from.sunColor, to.sunColor, t);
    out.sunIntensity = detail::mixf(from.sunIntensity, to.sunIntensity, t);
    out.sunAzimuthDeg = detail::lerpAngleDegrees(from.sunAzimuthDeg, to.sunAzimuthDeg, t);
    out.sunElevationDeg = detail::mixf(from.sunElevationDeg, to.sunElevationDeg, t);

    out.skyHorizon = detail::mixv(from.skyHorizon, to.skyHorizon, t);
    out.skyZenith = detail::mixv(from.skyZenith, to.skyZenith, t);
    out.skyWarmth = detail::mixf(from.skyWarmth, to.skyWarmth, t);
    out.skyExponent = detail::mixf(from.skyExponent, to.skyExponent, t);
    out.sunFlare = detail::mixf(from.sunFlare, to.sunFlare, t);

    out.night = lerpNight(from.night, to.night, t);
    out.stars = lerpStars(from.stars, to.stars, t);
    out.moon = lerpMoon(from.moon, to.moon, t);
    out.aurora = lerpAurora(from.aurora, to.aurora, t);

    out.cloudTint = detail::mixv(from.cloudTint, to.cloudTint, t);
    out.cloudExposure = detail::mixf(from.cloudExposure, to.cloudExposure, t);
    out.cloudDensityScale = detail::mixf(from.cloudDensityScale, to.cloudDensityScale, t);
    out.lowCoverage = detail::mixf(from.lowCoverage, to.lowCoverage, t);
    out.midCoverage = detail::mixf(from.midCoverage, to.midCoverage, t);
    out.highCoverage = detail::mixf(from.highCoverage, to.highCoverage, t);
    out.lowDensity = detail::mixf(from.lowDensity, to.lowDensity, t);
    out.midDensity = detail::mixf(from.midDensity, to.midDensity, t);
    out.highDensity = detail::mixf(from.highDensity, to.highDensity, t);
    out.cloudShadowStrength =
        detail::mixf(from.cloudShadowStrength, to.cloudShadowStrength, t);
    out.cloudSilverLining = detail::mixf(from.cloudSilverLining, to.cloudSilverLining, t);
    out.cloudAmbientBoost = detail::mixf(from.cloudAmbientBoost, to.cloudAmbientBoost, t);
    out.cloudSunForwardG = detail::mixf(from.cloudSunForwardG, to.cloudSunForwardG, t);

    out.fogColor = detail::mixv(from.fogColor, to.fogColor, t);
    out.fogDensity = detail::mixf(from.fogDensity, to.fogDensity, t);
    out.fogDistanceDensity = detail::mixf(from.fogDistanceDensity, to.fogDistanceDensity, t);
    out.scatteringScale = detail::mixf(from.scatteringScale, to.scatteringScale, t);
    out.sunScattering = detail::mixf(from.sunScattering, to.sunScattering, t);
    out.ambientTinting = detail::mixf(from.ambientTinting, to.ambientTinting, t);

    out.waterTint = detail::mixv(from.waterTint, to.waterTint, t);
    out.causticTint = detail::mixv(from.causticTint, to.causticTint, t);
    out.waterReflectionScale =
        detail::mixf(from.waterReflectionScale, to.waterReflectionScale, t);

    out.windAmplitude = detail::mixf(from.windAmplitude, to.windAmplitude, t);
    out.windSpeed = detail::mixf(from.windSpeed, to.windSpeed, t);
    out.foliageTint = detail::mixv(from.foliageTint, to.foliageTint, t);
    out.foliageTintStrength =
        detail::mixf(from.foliageTintStrength, to.foliageTintStrength, t);
    out.snow = lerpSnow(from.snow, to.snow, t);
    out.dust = lerpDust(from.dust, to.dust, t);
    return out;
}

} // namespace weather
