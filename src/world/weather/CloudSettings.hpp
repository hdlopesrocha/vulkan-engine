#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/CloudDynamicsSettings.hpp"
#include "src/world/weather/CloudMorphologySettings.hpp"

// Volumetric cloud settings: three altitude tiers + global wind/lighting.
// Altitudes follow the standard classification:
//   Low  ~2 km        (stratus, stratocumulus, cumulus; fog = ground-touching stratus)
//   Mid  2..7 km      (altocumulus, altostratus: water/ice mix)
//   High 5..13+ km    (cirrus, cirrocumulus, cirrostratus: ice crystals)
struct CloudSettings {
    // Master enable (also gated by Settings::cloudsEnabled). Minimal preset disables.
    bool enabled = true;

    // --- Low tier (~2 km): dense water-droplet layers ---
    bool lowEnabled = true;
    float lowBaseHeight = 2000.0f;   // m above origin
    float lowThickness = 400.0f;     // m slab thickness
    float lowCoverage = 0.45f;       // 0 = clear, 1 = overcast
    float lowDensity = 1.0f;         // extinction multiplier
    float lowScale = 0.00045f;       // horizontal feature scale (1/m)
    float lowWindSpeedMul = 1.0f;    // multiplier on global wind

    // --- Mid tier (2..7 km): altocumulus / altostratus ---
    bool midEnabled = true;
    float midBaseHeight = 4500.0f;
    float midThickness = 800.0f;
    float midCoverage = 0.35f;
    float midDensity = 0.8f;
    float midScale = 0.00028f;
    float midWindSpeedMul = 1.6f;

    // --- High tier (5..13 km): cirrus ice crystals, wispy streaks ---
    bool highEnabled = true;
    float highBaseHeight = 9000.0f;
    float highThickness = 1000.0f;
    float highCoverage = 0.30f;
    float highDensity = 0.5f;
    float highScale = 0.00016f;
    float highWindSpeedMul = 2.5f;

    // --- Global wind / animation ---
    // Cloud drift gain on the shared wind field. The bulk drift is the wind
    // displacement INTEGRATED on the host from the same 3D fBm velocity the
    // src/world/vegetation/water/fire sample (src/core/math/WindFieldCpu.hpp mirrors the field),
    // so the cloud pattern travels with the live wind; the local gust/tornado
    // shear rides on top of it. 0 = clouds ignore wind.
    float windResponse = 3.0f;
    float timeScale = 0.02f;          // animation speed multiplier
    float detailStrength = 0.35f;    // erosion detail amount (0 = smooth)

    // --- Global look / lighting ---
    float densityScale = 1.0f;       // global extinction multiplier
    float shadowStrength = 0.75f;    // 0 = no ground shadows, 1 = full
    float ambientBoost = 0.35f;      // ambient lift inside clouds
    float silverLining = 0.6f;       // forward-scattering bright edge
    float sunForwardG = 0.55f;       // Henyey-Greenstein g (-0.9..0.9)
    float exposure = 1.0f;           // cloud brightness multiplier
    // Multiplies the final cloud radiance: the artist "cloud colour" control.
    // The weather/season system drives it (warm white in summer, cold blue in
    // winter, grey-blue under rain/storm) and the Clouds tab edits it directly.
    glm::vec3 cloudTint = glm::vec3(1.0f);

    // --- Quality / performance ---
    // Raymarch steps for the fullscreen sky pass (equirect uses half, min 4).
    int raymarchSteps = 8;
    // Light-march steps toward the sun per raymarch sample (2..6).
    int lightSteps = 3;

    // --- Per-tier morphology (Phase 1) ---
    // Appended after the legacy fields so older scene bundles remain
    // prefix-compatible. Defaults keep each altitude tier's historical
    // character: cumulus low clouds, stratocumulus mid deck, cirrus high.
    CloudMorphologySettings lowMorphology{
        CloudMorphologyProfile::Cumulus, 1.00f, 0.45f, 1.00f, 0.60f,
        0.00f, 0.45f, 0.55f};
    CloudMorphologySettings midMorphology{
        CloudMorphologyProfile::Stratocumulus, 1.15f, 0.25f, 1.15f, 0.50f,
        0.00f, 0.45f, 0.45f};
    CloudMorphologySettings highMorphology{
        CloudMorphologyProfile::Cirrus, 1.00f, 0.10f, 1.10f, 0.40f,
        0.00f, 0.65f, 0.40f};

    // --- Phase 2 lighting / light transport (appended, user-owned) ---
    // Not part of WeatherSystem::State so weather transitions never overwrite
    // lighting tuning. Shared extinction (0.012/m per unit density) is used by
    // the camera march, directional light march and cheap probes.
    float directLightIntensity = 1.0f;       // 0..3 direct sun response
    float multipleScattering = 0.55f;        // 0..1 diffusion fill contribution
    float internalLightAttenuation = 1.0f;   // 0..2.5 directional self-shadow bias
    float densityLightingResponse = 0.5f;    // 0..1 density coupling of light response
    float ambientSkyContribution = 0.65f;    // 0..2 sky/height ambient contribution
    float moonlightContribution = 1.0f;      // 0..2 derived Moonlight response
    float lightningIllumination = 1.0f;      // 0..3 localized lightning response

    // --- Phase 3 dynamic atmospheric evolution snapshot (renderer input) ---
    // Written by WeatherEvolution through WeatherSystem; user controls live in
    // WeatherEvolutionSettings (not here). Packed into SkyUniform
    // cloudDynamicsA..F and consumed by Clouds.glsl world-space weather field.
    CloudDynamicsSettings dynamics;

    // --- Phase 5 multi-scale LOD (appended, user-owned) ---
    float lodFeaturePixels = 2.0f;      // 0.25..12 projected pixel threshold
    float lodTransitionWidth = 0.6f;    // 0.1..1.8 smooth transition half-width
    float lodCloseDetail = 1.0f;        // 0.05..1 micro/fine detail persistence
    float lodMediumDetail = 1.0f;       // 0.05..1 meso detail persistence
    float lodDistantQuality = 0.85f;    // 0..1 far simplification control
    float shadowDetail = 0.8f;          // 0..1 shadow meso silhouette detail

    // --- Phase 6 environmental interaction ---
    float cloudShadowOpticalDepth = 1.0f;  // 0..2 optical-depth shadow scale
    float cloudShadowOverlapFloor = 0.10f; // 0..0.5 minimum cloud transmittance
};
