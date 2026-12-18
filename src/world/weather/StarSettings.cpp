#include "src/world/weather/StarSettings.hpp"

#include "src/world/weather/detail/WeatherLerp.hpp"

namespace weather {

StarSettings lerpStars(const StarSettings& from, const StarSettings& to, float t) {
    StarSettings out;
    out.intensity = detail::mixf(from.intensity, to.intensity, t);
    out.mapEnabled = detail::pickAtHalf(from.mapEnabled, to.mapEnabled, t);
    out.mapIntensity = detail::mixf(from.mapIntensity, to.mapIntensity, t);
    out.mapTiltDeg = detail::mixf(from.mapTiltDeg, to.mapTiltDeg, t);
    out.mapYawDeg = detail::mixf(from.mapYawDeg, to.mapYawDeg, t);
    return out;
}

} // namespace weather
