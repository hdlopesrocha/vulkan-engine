#include "MoonSettings.hpp"

#include "detail/WeatherLerp.hpp"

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
    // Live orbital phase: blended only so a captured State is self-consistent.
    // write() always restores the phase currently on SkySettings, so weather
    // never resets the running orbit.
    out.orbitPhaseDeg = detail::mixf(from.orbitPhaseDeg, to.orbitPhaseDeg, t);
    out.orbitInclinationDeg =
        detail::mixf(from.orbitInclinationDeg, to.orbitInclinationDeg, t);
    out.orbitSpeed = detail::mixf(from.orbitSpeed, to.orbitSpeed, t);
    out.brightness = detail::mixf(from.brightness, to.brightness, t);
    out.earthshine = detail::mixf(from.earthshine, to.earthshine, t);
    out.tint = detail::mixv(from.tint, to.tint, t);
    return out;
}

} // namespace weather
