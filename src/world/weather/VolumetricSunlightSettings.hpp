#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/weather/VolumetricDebugView.hpp"
#include "src/world/weather/VolumetricSunlightPreset.hpp"

// Plain-old-data settings for the shadow-aware volumetric sunlight pass.
//
// The medium is physically motivated: exponential height fog + homogeneous
// fog + a near-camera local density pocket, Rayleigh/Mie scattering with
// Henyey-Greenstein phase (independent forward/backward weights) and a
// separate crepuscular forward lobe modulated by shadow visibility contrast.
// Units are SI (metres, 1/m extinction coefficients). Defaults are disabled so
// the existing renderer output is preserved until the feature is enabled.
struct VolumetricSunlightSettings {
    // ── Master gates ────────────────────────────────────────────────────
    bool enabled = false;
    bool crepuscular = true;

    // ── General illumination / medium ───────────────────────────────────
    float intensity = 1.0f;               // general in-scatter multiplier
    float scattering = 1.0f;              // global scattering strength
    float maxDistance = 300.0f;           // m, ray integration bound
    float density = 0.0012f;              // 1/m at referenceAltitude
    float resolutionScale = 0.5f;         // 0.25..1.0 of the solid target
    int samples = 48;                     // view samples per ray (8..128)
    float earlyOutTransmittance = 0.01f;  // stop below this luminance T

    // ── Sun / shadow / crepuscular shaft controls ───────────────────────
    float sunScattering = 1.0f;           // sun single-scatter multiplier
    bool sunShadows = true;               // SDF scene shadow visibility
    float shadowMaxDistance = 200.0f;     // m, shadow-ray length bound
    float shadowSoftness = 4.0f;          // penumbra k in min(v, k*d/t)
    int shadowSteps = 32;                 // shadow step cap per sample
    float shadowCellSize = 0.0f;          // m, 0 = automatic distance LOD
    float shaftIntensity = 1.0f;          // extra forward-lobe brightness
    float shaftContrast = 1.5f;           // visibility contrast exponent
    float shaftAnisotropy = 0.90f;        // HG g of the shaft lobe

    // ── Rayleigh / Mie phase and colour ────────────────────────────────
    float rayleigh = 1.0f;                // multiplier on atmosphere Rayleigh
    float mie = 1.0f;                     // multiplier on atmosphere Mie
    float mieAnisotropy = 0.76f;          // HG g for general Mie phase
    float forwardScattering = 1.0f;       // forward HG lobe weight
    float backwardScattering = 0.1f;      // backward HG lobe weight
    glm::vec3 color{1.0f, 1.0f, 1.0f};    // scattering tint

    // ── Height / fog / scale height / local density ────────────────────
    float homogeneousFog = 0.00002f;      // 1/m altitude-independent fog
    float scaleHeight = 350.0f;           // m, height-profile e-fold distance
    float referenceAltitude = 0.0f;       // m, where density applies
    float localDensity = 0.00008f;        // 1/m near-camera local pocket
    float localRange = 60.0f;             // m, local pocket e-fold distance

    // ── Cloud shadow response ──────────────────────────────────────────
    bool cloudShadows = true;
    float cloudShadowStrength = 1.0f;     // 0..2 scale on cloud occlusion

    // ── Temporal accumulation ──────────────────────────────────────────
    bool temporalEnabled = true;
    float temporalHistory = 0.88f;        // history blend weight 0..0.97
    float depthRejection = 0.05f;         // relative depth tolerance

    // ── Debug visualisation ────────────────────────────────────────────
    VolumetricDebugView debugView = VolumetricDebugView::Off;
};

constexpr int kVolumetricSunlightPresetCount =
    static_cast<int>(VolumetricSunlightPreset::Count);
constexpr int kVolumetricDebugViewCount =
    static_cast<int>(VolumetricDebugView::Count);

const char* volumetricSunlightPresetName(VolumetricSunlightPreset preset);
const char* volumetricSunlightPresetDisplayName(VolumetricSunlightPreset preset);
const char* volumetricDebugViewName(VolumetricDebugView view);
const char* volumetricDebugViewDisplayName(VolumetricDebugView view);

// Clamp every field into its documented range and replace non-finite numbers
// with safe defaults (used before GPU upload and after JSON/env loads).
void sanitizeVolumetricSunlightSettings(VolumetricSunlightSettings& settings);

// Deterministic preset application. Writes every preset-dependent field
// (including debugView = Off) so switching presets is reproducible.
void applyVolumetricSunlightPreset(VolumetricSunlightSettings& settings,
                                   VolumetricSunlightPreset preset);

// Stable signature of the settings consumed by the GPU pass (all fields).
// Used to reset temporal history when the medium changes.
uint64_t volumetricSunlightSettingsSignature(
    const VolumetricSunlightSettings& settings);
