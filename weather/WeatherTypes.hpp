#pragma once

#include <glm/glm.hpp>

#include "MoonSettings.hpp"
#include "NightSettings.hpp"
#include "SnowSettings.hpp"
#include "StarSettings.hpp"

// Weather, season and time-of-day authoring model.
//
// `State` is the GPU-independent set of atmosphere parameters a weather look
// drives. Day-sky values are flat; the celestial and snow groups reuse the
// authored POD blocks (`NightSettings`, `StarSettings`, `MoonSettings`,
// `SnowSettings`). WeatherSystem captures the live values into a State, blends
// two States and writes the result back, so a transition never depends on the
// UI-facing settings layout.
namespace weather {

enum class Season { Spring = 0, Summer, Autumn, Winter, Count };
enum class Preset { Clear = 0, PartlyCloudy, Overcast, Rain, Storm, Fog, Snow, Count };
enum class TimeOfDay { Dawn = 0, Morning, Noon, Afternoon, Sunset, Night, Count };

inline constexpr const char* kSeasonNames[] = {"Spring", "Summer", "Autumn", "Winter"};
inline constexpr const char* kPresetNames[] = {
    "Clear", "Partly Cloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
inline constexpr const char* kTimeOfDayNames[] = {
    "Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};

inline constexpr int kSeasonCount = static_cast<int>(Season::Count);
inline constexpr int kPresetCount = static_cast<int>(Preset::Count);
inline constexpr int kTimeOfDayCount = static_cast<int>(TimeOfDay::Count);

// Every value below is authored in the same units as the settings struct it
// is written to. Colours are linear RGB in [0,1] unless noted; angles are
// degrees, with `sunElevationDeg` measured ABOVE the horizon (0 = horizon,
// +90 = zenith, negative = below the horizon).
struct State {
    // ── Sun (Light) ──────────────────────────────────────────────────────
    glm::vec3 sunColor = glm::vec3(1.0f, 1.0f, 0.9f);
    float sunIntensity = 1.0f;
    float sunAzimuthDeg = 225.0f;   // 0 = +Z, 90 = +X, 180 = -Z
    float sunElevationDeg = 35.0f;  // above the horizon

    // ── Day sky (SkySettings) ────────────────────────────────────────────
    glm::vec3 skyHorizon = glm::vec3(0.60f, 0.70f, 0.90f);
    glm::vec3 skyZenith = glm::vec3(0.05f, 0.15f, 0.40f);
    float skyWarmth = 0.0f;     // sunset reddening strength
    float skyExponent = 1.0f;   // gradient falloff
    float sunFlare = 1.0f;      // sun disc / glow intensity

    // ── Night sky + stars + moon (SkySettings) ───────────────────────────
    // The three celestial blocks are nested exactly as SkySettings stores
    // them, so capture/write stay a plain copy per group. `moon.orbitPhaseDeg`
    // is live state (see WeatherSystem::write()): weather never authors it.
    NightSettings night;
    StarSettings stars;
    MoonSettings moon;

    // ── Clouds (CloudSettings) ───────────────────────────────────────────
    // `cloudTint` multiplies the final cloud radiance: the single artist
    // control for "what colour are the clouds" (warm white, storm grey,
    // cold blue). Coverage/density are per tier so a season can keep its
    // characteristic cirrus while weather changes the low deck.
    glm::vec3 cloudTint = glm::vec3(1.0f);
    float cloudExposure = 1.0f;
    float cloudDensityScale = 1.0f;
    float lowCoverage = 0.45f;
    float midCoverage = 0.35f;
    float highCoverage = 0.30f;
    float lowDensity = 1.0f;
    float midDensity = 0.8f;
    float highDensity = 0.5f;
    float cloudShadowStrength = 0.75f;
    float cloudSilverLining = 0.6f;
    float cloudAmbientBoost = 0.35f;
    float cloudSunForwardG = 0.55f;

    // ── Fog / scattering (AtmosphereSettings) ────────────────────────────
    glm::vec3 fogColor = glm::vec3(0.62f, 0.70f, 0.82f);
    float fogDensity = 4.0e-5f;          // 1/m at the reference altitude
    float fogDistanceDensity = 2.0e-6f;  // altitude-independent haze, 1/m
    float scatteringScale = 1.0f;
    float sunScattering = 0.25f;
    float ambientTinting = 0.60f;

    // ── Water (multipliers over each layer's authored look) ──────────────
    // Water is global in the weather model but the engine supports several
    // authored water layers (demo/special materials). The season drives a
    // tint relative to each layer's own colour, so a green demo layer stays
    // green while the whole sea cools in winter. 1 = the authored look.
    glm::vec3 waterTint = glm::vec3(1.0f);
    glm::vec3 causticTint = glm::vec3(1.0f);
    float waterReflectionScale = 1.0f;

    // ── Wind (shared fBm field) ──────────────────────────────────────────
    float windAmplitude = 16.0f;  // peak wind speed (m/s), 0 = calm
    float windSpeed = 0.75f;      // temporal evolution multiplier

    // ── Seasonal foliage ─────────────────────────────────────────────────
    // Target colour for grass blades, grass-materials and tree foliage, and
    // how strongly it replaces the authored albedo. 0 strength = untouched.
    glm::vec3 foliageTint = glm::vec3(0.25f, 0.48f, 0.14f);
    float foliageTintStrength = 0.0f;

    // ── Ground snow ──────────────────────────────────────────────────────
    SnowSettings snow;
};

// Component-wise linear blend used by WeatherSystem transitions. Enumerated
// flags switch to the target value at the halfway point, so an enable/disable
// never produces a half-on state.
State lerpState(const State& from, const State& to, float t);

} // namespace weather
