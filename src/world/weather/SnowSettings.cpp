#include "src/world/weather/SnowSettings.hpp"

#include <algorithm>

#include "src/world/weather/detail/WeatherLerp.hpp"

namespace weather {

SnowSettings lerpSnow(const SnowSettings& from, const SnowSettings& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    SnowSettings out;
    out.enabled = detail::pickAtHalf(from.enabled, to.enabled, t);
    out.amount = detail::mixf(from.amount, to.amount, t);
    out.temperatureC = detail::mixf(from.temperatureC, to.temperatureC, t);
    out.lapseRateCPerKm = detail::mixf(from.lapseRateCPerKm, to.lapseRateCPerKm, t);
    out.referenceAltitude = detail::mixf(from.referenceAltitude, to.referenceAltitude, t);
    out.maxHeight = detail::mixf(from.maxHeight, to.maxHeight, t);
    out.meltTempC = detail::mixf(from.meltTempC, to.meltTempC, t);
    out.freezeTempC = detail::mixf(from.freezeTempC, to.freezeTempC, t);
    out.slopeStart = detail::mixf(from.slopeStart, to.slopeStart, t);
    out.slopeFull = detail::mixf(from.slopeFull, to.slopeFull, t);
    out.temperatureJitterC =
        detail::mixf(from.temperatureJitterC, to.temperatureJitterC, t);
    out.noiseScale = detail::mixf(from.noiseScale, to.noiseScale, t);
    out.color = detail::mixv(from.color, to.color, t);
    out.roughness = detail::mixf(from.roughness, to.roughness, t);
    return out;
}

} // namespace weather
