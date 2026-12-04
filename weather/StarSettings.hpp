#pragma once

// Star field authored in the Stars tab: the procedural lattice plus the real
// all-sky Milky Way photograph that replaces it when the texture is available.
//
// The photo is an equirectangular *galactic* panorama, so the default tilt
// re-orients the galactic plane to the ~62.6 degree inclination it has over a
// mid-latitude observer instead of lying flat on the horizon.
struct StarSettings {
    float intensity = 0.5f;       // procedural star field
    bool mapEnabled = true;       // real Milky Way photo
    float mapIntensity = 1.0f;    // radiance multiplier on the photo
    float mapTiltDeg = 62.6f;     // rotation of the galactic plane (deg)
    float mapYawDeg = 0.0f;       // spin around the zenith (deg)
};

namespace weather {

// Component-wise blend used by WeatherSystem transitions. `mapEnabled` is a
// flag and switches at the halfway point.
StarSettings lerpStars(const StarSettings& from, const StarSettings& to, float t);

} // namespace weather
