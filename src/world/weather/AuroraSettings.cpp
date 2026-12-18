#include "src/world/weather/AuroraSettings.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/weather/detail/WeatherLerp.hpp"

namespace weather {

AuroraSettings lerpAurora(const AuroraSettings& from, const AuroraSettings& to,
                          float t) {
    AuroraSettings out;
    out.enabled = detail::pickAtHalf(from.enabled, to.enabled, t);
    const AuroraType switchedType = t < 0.5f ? from.type : to.type;
    out.type = static_cast<AuroraType>(
        std::clamp(static_cast<int>(switchedType), 0, kAuroraTypeCount - 1));
    out.intensity = detail::mixf(from.intensity, to.intensity, t);
    out.speed = detail::mixf(from.speed, to.speed, t);
    out.coverage = detail::mixf(from.coverage, to.coverage, t);
    out.height = detail::mixf(from.height, to.height, t);
    out.twist = detail::mixf(from.twist, to.twist, t);
    // Integer iteration count: blend in float, round, then clamp to the
    // authored 8..48 range (write() sanitises the same range on the live block).
    out.iterations = std::clamp(
        static_cast<int>(std::lroundf(detail::mixf(
            static_cast<float>(from.iterations), static_cast<float>(to.iterations),
            t))),
        8, 48);
    out.glow = detail::mixf(from.glow, to.glow, t);
    out.colorLow = detail::mixv(from.colorLow, to.colorLow, t);
    out.colorHigh = detail::mixv(from.colorHigh, to.colorHigh, t);
    return out;
}

} // namespace weather
