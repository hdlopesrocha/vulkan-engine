#pragma once

#include <glm/glm.hpp>

// Mean lunar radius (km). The apparent angular radius is asin(radius/distance),
// so the moon's on-screen size always follows the authored distance.
inline constexpr float kMoonRadiusKm = 1737.4f;

// Moon authored in the Moon tab. The moon is a lit sphere: its phase comes
// from the current sun direction (dot(surface normal, sun) per pixel), so
// moving the light through the Light widget produces the correct
// waxing/waning crescent. Its colour is attenuated per channel through the
// atmosphere: Rayleigh extinction reddens and dims it near the horizon, while
// it stays white overhead. There is no day/night gate, so a daytime moon is
// visible exactly as it is in reality (low contrast against the bright sky,
// high contrast at night).
struct MoonSettings {
    bool enabled = true;
    float azimuthDeg = 135.0f;      // base position; orbit phase is added
    float elevationDeg = 22.0f;     // base position; inclination wobble added
    // Real mean distance and eccentricity. The shader-side angular radius is
    // derived from kMoonRadiusKm / distance, so 384400 km gives the real
    // ~0.52 degree apparent diameter.
    float distanceKm = 384400.0f;
    float distanceVariationKm = 0.0f; // 0..~21000 (perigee/apogee)
    bool autoOrbit = true;
    float orbitPhaseDeg = 0.0f;       // live orbital phase (0 = base position)
    float orbitInclinationDeg = 5.145f;
    float orbitSpeed = 1.0f;          // x real time (sidereal month)
    float brightness = 1.1f;          // art multiplier on the lit surface
    float earthshine = 0.02f;         // faint blue earth-shine on the dark side
    glm::vec3 tint = glm::vec3(1.0f); // surface albedo tint (neutral by default)
};

namespace weather {

// Component-wise blend used by WeatherSystem transitions. The azimuth uses the
// shared shortest-arc helper; flags switch at the halfway point. The live
// orbital phase is blended for bookkeeping only: WeatherSystem::write()
// restores the phase currently on SkySettings, so weather never resets it.
MoonSettings lerpMoon(const MoonSettings& from, const MoonSettings& to, float t);

} // namespace weather
