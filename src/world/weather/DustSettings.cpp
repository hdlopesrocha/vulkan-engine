#include "src/world/weather/DustSettings.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/weather/detail/WeatherLerp.hpp"

namespace weather {

DustSettings lerpDust(const DustSettings& from, const DustSettings& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    DustSettings out;
    out.enabled = detail::pickAtHalf(from.enabled, to.enabled, t);
    out.density = detail::mixf(from.density, to.density, t);
    out.coverage = detail::mixf(from.coverage, to.coverage, t);
    out.height = detail::mixf(from.height, to.height, t);
    out.baseHeight = detail::mixf(from.baseHeight, to.baseHeight, t);
    out.noiseScale = detail::mixf(from.noiseScale, to.noiseScale, t);
    // Integer octave count: blend in float, round, then clamp to the authored
    // 1..6 range (write() and the UBO packing sanitise the same range).
    out.octaves = std::clamp(
        static_cast<int>(std::lroundf(detail::mixf(
            static_cast<float>(from.octaves), static_cast<float>(to.octaves), t))),
        1, 6);
    out.turbulence = detail::mixf(from.turbulence, to.turbulence, t);
    out.domainWarp = detail::mixf(from.domainWarp, to.domainWarp, t);
    out.windResponse = detail::mixf(from.windResponse, to.windResponse, t);
    out.speed = detail::mixf(from.speed, to.speed, t);
    // Integer raymarch step budget: blend in float, round, then clamp to 8..64.
    out.steps = std::clamp(
        static_cast<int>(std::lroundf(detail::mixf(
            static_cast<float>(from.steps), static_cast<float>(to.steps), t))),
        8, 64);
    out.maxDistance = detail::mixf(from.maxDistance, to.maxDistance, t);
    out.brightness = detail::mixf(from.brightness, to.brightness, t);
    out.color = detail::mixv(from.color, to.color, t);
    return out;
}

} // namespace weather
