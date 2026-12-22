#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/PrecipitationKind.hpp"

namespace weather {

// Live precipitation/thunderstorm parameters owned by WeatherSystem.
//
// The continuous fields are smoothed toward the selected condition's target by
// WeatherSystem::update(), so manual presets and automatic climate changes
// never jump. Rain intensity uses the existing 0..4 precipitation scale.
struct PrecipitationSettings {
    bool enabled = true;
    // Selected condition and manual/automatic switch. Manual tuning edits the
    // live values directly; condition changes establish a new target and are
    // blended in WeatherSystem.
    PrecipitationKind kind = PrecipitationKind::NoRain;
    bool automatic = true;
    float rainIntensity = 0.0f;      // smoothed effective intensity 0..4
    float particleDensity = 1.0f;    // visual/GPU particle density multiplier 0..1.5
    float rainVelocity = 9.0f;       // fall speed m/s (baseline before condition)
    float dropSize = 1.0f;           // visual streak scale multiplier
    float windDirectionDeg = 225.0f; // manual precipitation wind bias (weather wind also adds)
    float windStrength = 1.0f;       // multiplier on shared wind influence
    float windTurbulence = 0.5f;     // 0..1 per-drop direction/speed jitter
    float cloudCoverage = 1.0f;      // cloud coverage multiplier/intent
    float cloudDarkness = 0.0f;      // 0..1 manual storm darkening control
    float lightningFrequency = 0.0f; // strikes per second when enabled
    float lightningIntensity = 1.0f; // flash/bolt intensity multiplier
    float lightningDuration = 0.22f; // strike lifetime seconds
    float boltWidth = 1.0f;          // visual bolt width multiplier
    float thunderVolume = 0.8f;      // 0..1 one-shot thunder volume
    bool thunderAudioEnabled = true; // play delayed thunder one-shots
    float visibilityScale = 1.0f;    // 0.1..1 atmospheric visibility multiplier
    // Optional manual override controls (used by UI sliders). When >= 0 the
    // condition target uses this intensity instead of the table baseline.
    float manualIntensity = -1.0f;
};

// Baseline values for each precipitation condition.
PrecipitationSettings defaultPrecipitationSettings(PrecipitationKind kind);

// Clamp every field into its valid domain.
void clampPrecipitationSettings(PrecipitationSettings& s);

// Smoothstep interpolation between two settings (used by WeatherSystem's
// transition filter; enumerated fields switch at the end of the transition).
PrecipitationSettings lerpPrecipitationSettings(
    const PrecipitationSettings& from, const PrecipitationSettings& to, float t);

// Smooth transition helper used by WeatherSystem: moves every continuous
// field exponentially toward `target` with time constant tau seconds.
void approachPrecipitationSettings(PrecipitationSettings& current,
                                   const PrecipitationSettings& target,
                                   float dtSeconds, float tauSeconds);

} // namespace weather
