#pragma once

#include <glm/glm.hpp>

// Plain-old-data settings for sky appearance. Intentionally public for easy UI binding.
struct SkySettings {
    // Mode
    enum class Mode { Gradient = 0, Grid = 1 } mode = Mode::Gradient;

    // Day colors
    glm::vec3 horizonColor = glm::vec3(0.6f, 0.7f, 0.9f);
    glm::vec3 zenithColor = glm::vec3(0.05f, 0.15f, 0.4f);

    // Day controls
    float warmth = 0.0f; // how warm the horizon becomes when sun is low
    float exponent = 1.0f; // gradient power
    float sunFlare = 1.0f; // sun flare intensity

    // Night parameters
    glm::vec3 nightHorizon = glm::vec3(0.02f, 0.03f, 0.06f);
    glm::vec3 nightZenith = glm::vec3(0.0f, 0.02f, 0.08f);
    float nightIntensity = 1.0f; // how dark/strong the night colors are
    float starIntensity = 0.5f; // brightness/amount of stars

    // ── Celestial sphere: real all-sky photograph (Milky Way) ────────────
    // When the texture is available this replaces the procedural lattice with
    // the ESO panorama (textures/sky/milkyway.jpg). The photo is an
    // equirectangular *galactic* panorama, so the default tilt re-orients the
    // galactic plane to the ~62.6° inclination it has over a mid-latitude
    // observer instead of lying flat on the horizon.
    bool starMapEnabled = true;
    float starMapIntensity = 1.0f;  // radiance multiplier on the photo
    float starMapTiltDeg = 62.6f;   // rotation of the galactic plane (deg)
    float starMapYawDeg = 0.0f;     // spin around the zenith (deg)

    // ── Moon ─────────────────────────────────────────────────────────────
    // The moon is a lit sphere: its phase comes from the current sun
    // direction (dot(surface normal, sun) per pixel), so moving the light
    // through the Light widget produces the correct waxing/waning crescent.
    // Its colour is attenuated per channel through the atmosphere: Rayleigh
    // extinction reddens and dims it near the horizon, while it stays white
    // overhead. No day/night gate, so a daytime moon is visible exactly as it
    // is in reality (low contrast against the bright sky, high contrast at
    // night).
    bool moonEnabled = true;
    float moonAzimuthDeg = 135.0f;      // base position; orbit phase is added
    float moonElevationDeg = 22.0f;     // base position; inclination wobble added
    // Real mean distance and eccentricity. The shader-side angular radius is
    // derived from kMoonRadiusKm / distance, so 384400 km gives the real
    // ~0.52 degree apparent diameter.
    float moonDistanceKm = 384400.0f;
    float moonDistanceVariationKm = 0.0f; // 0..~21000 (perigee/apogee)
    bool moonAutoOrbit = true;
    float moonOrbitPhaseDeg = 0.0f;       // live orbital phase (0 = base position)
    float moonOrbitInclinationDeg = 5.145f;
    float moonOrbitSpeed = 1.0f;          // x real time (sidereal month)
    float moonBrightness = 1.1f;        // art multiplier on the lit surface
    float moonEarthshine = 0.02f;       // faint blue earth-shine on the dark side
    glm::vec3 moonTint = glm::vec3(1.0f); // surface albedo tint (neutral by default)
};

// Mean lunar radius (km). The apparent angular radius is asin(radius/distance),
// so the moon's on-screen size always follows the authored distance.
inline constexpr float kMoonRadiusKm = 1737.4f;
