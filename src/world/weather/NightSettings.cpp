#include "src/world/weather/NightSettings.hpp"

#include "src/world/weather/detail/WeatherLerp.hpp"

namespace weather {

NightSettings lerpNight(const NightSettings& from, const NightSettings& to, float t) {
    NightSettings out;
    out.horizon = detail::mixv(from.horizon, to.horizon, t);
    out.zenith = detail::mixv(from.zenith, to.zenith, t);
    out.intensity = detail::mixf(from.intensity, to.intensity, t);
    return out;
}

} // namespace weather
