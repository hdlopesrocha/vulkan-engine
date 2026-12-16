#pragma once

#include <glm/glm.hpp>

// Mean lunar radius (km). The apparent angular radius is asin(radius/distance),
// so the moon's physical on-screen size always follows the authored distance.
inline constexpr float kMoonRadiusKm = 1737.4f;
inline constexpr float kMoonMeanDistanceKm = 384400.0f;

// Moon authored in the Moon tab. The moon is a lit sphere: its phase and
// Moonlight radiometric curve come from the live Sun-Moon geometry. Its colour
// is attenuated per channel through the atmosphere: Rayleigh/Mie extinction
// reddens and dims it near the horizon, while it stays white overhead.
struct MoonSettings {
    bool enabled = true;
    float azimuthDeg = 135.0f;      // base position; orbit phase is added
    float elevationDeg = 22.0f;     // base position; inclination wobble added
    // Real mean distance and eccentricity. The shader-side physical angular
    // radius is derived from kMoonRadiusKm / distance, so 384400 km gives the
    // real ~0.52 degree apparent diameter.
    float distanceKm = 384400.0f;
    float distanceVariationKm = 0.0f; // 0..~21000 (perigee/apogee)
    bool autoOrbit = true;
    float orbitPhaseDeg = 0.0f;       // live orbital phase (0 = base position)
    float orbitInclinationDeg = 5.145f;
    float orbitSpeed = 1.0f;          // x real time (sidereal month)
    float brightness = 1.1f;          // art multiplier on the lit surface
    float earthshine = 0.02f;         // faint blue earth-shine on the dark side
    glm::vec3 tint = glm::vec3(1.0f); // surface albedo tint (neutral by default)

    // ── Artistic Moon Illusion (independent of physical distance/size) ──
    bool illusionEnabled = true;
    float illusionMaxMagnification = 1.35f; // clamped 1.0..1.6
    float illusionHorizonInfluence = 0.5f;  // 0..1, horizon curve width
    float illusionCurve = 2.2f;             // smooth horizon falloff exponent

    // ── Atmospheric refraction / vertical disc compression ──
    bool atmosphericRefraction = true;
    float atmosphericCompression = 0.6f; // 0..1, slight vertical flattening

    // ── Atmospheric halo ──
    bool haloEnabled = true;
    float haloIntensity = 0.25f; // 0..2
    float haloRadiusDeg = 4.0f;  // 0.5..15 degrees

    // ── Physical moonlight (independent of the Moon Illusion) ──
    bool moonlightEnabled = true;
    float moonlightIntensity = 1.0f; // user multiplier 0..4
    glm::vec3 moonlightColor = glm::vec3(0.88f, 0.92f, 1.0f); // subtle cool white
    bool moonlightPhaseIntensity = true; // Lambert radiometric vs linear fraction
    bool moonlightAtmosphericAttenuation = true;
    bool moonlightShadows = true;
    float moonlightShadowSoftness = 16.0f; // penumbra k (0 = hard)
};

namespace weather {

// Component-wise blend used by WeatherSystem transitions. The azimuth uses the
// shared shortest-arc helper; flags switch at the halfway point. The live
// orbital phase is blended for bookkeeping only: WeatherSystem::write()
// restores the phase currently on SkySettings, so weather never resets it.
MoonSettings lerpMoon(const MoonSettings& from, const MoonSettings& to, float t);

// Clamps new Moon fields into their documented ranges while preserving radius
// and distance invariants. Called by SkySphere packing and WeatherSystem write.
MoonSettings sanitizeMoon(MoonSettings moon);

} // namespace weather
