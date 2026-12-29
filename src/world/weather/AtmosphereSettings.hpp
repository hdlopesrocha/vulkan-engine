#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/AtmosphereModel.hpp"
#include "src/world/weather/AtmosphereQuality.hpp"
#include "src/world/weather/AtmosphereScaleMode.hpp"
#include "src/world/weather/AtmosphericSdfSettings.hpp"

// Plain-old-data settings for atmospheric depth fog, exponential height fog,
// aerial perspective, Rayleigh/Mie/absorption scattering and the volumetric
// (cloud shadowed) in-scatter probe. Intentionally public for easy UI binding,
// in the same style as SkySettings / CloudSettings.
//
// Units are SI: metres, 1/m extinction coefficients, radians-free (HG g is
// the usual cosine anisotropy). The values are uploaded verbatim into the
// SkyUniform atmosphere block by SkySphere::fillSkyUniform, so this struct is
// the single authored source of truth for the shader parameters.
struct AtmosphereSettings {
    // Master gate. Off = the exact pre-atmosphere rendering path (every
    // call site early-outs and the composite is a copy).
    bool enabled = true;
    // Cloud-shadowed atmospheric rays (the N-tap transmittance quadrature in
    // the fog in-scatter). The Minimal graphics preset turns these off while
    // keeping analytic fog; the Maximum preset and this widget turn them on.
    // Weather transitions never write this flag.
    bool raysEnabled = true;

    // ── Sky scattering model ─────────────────────────────────────────────
    // PhysicalScattering evaluates the precomputed Rayleigh/Mie/ozone LUTs
    // (skylight, transmittance, sun/moon extinction); ArtisticGradient keeps
    // the legacy authored horizon/zenith gradient path.
    AtmosphereModel model = AtmosphereModel::PhysicalScattering;

    // ── Exponential height fog ───────────────────────────────────────────
    // Extinction at `referenceAltitude` (1/m). 4e-5 gives ~20% haze at 5 km
    // at ground level: visible aerial perspective without washing the scene.
    float density = 0.00004f;
    // Homogeneous extinction that does not follow the height profile (1/m):
    // the thin haze that survives above the boundary layer.
    float distanceDensity = 0.000002f;
    // e-folding height of the density profile (m). 0 = no height dependence.
    float heightFalloff = 1.0f / 600.0f;
    // Altitude (m) the authored `density` applies at (sea level / valley floor).
    float referenceAltitude = 0.0f;
    // Artist tint for the ambient (sky-dome) in-scatter. Should stay close to
    // the SkySettings horizon colour so terrain fades into the horizon.
    glm::vec3 color = glm::vec3(0.62f, 0.70f, 0.82f);
    // Optional low-frequency 3D noise on the fog density (0 = smooth).
    float noiseStrength = 0.0f;

    // ── Rayleigh / Mie scattering ────────────────────────────────────────
    // Per-channel Rayleigh coefficient (1/m). Real sea-level values, scaled by
    // `scatteringScale`. Blue scatters ~6x more than red, which is what makes
    // the sky blue and a low sun red.
    glm::vec3 rayleigh = glm::vec3(5.8e-6f, 13.5e-6f, 33.1e-6f);
    // Per-channel Mie (aerosol) coefficient (1/m).
    glm::vec3 mie = glm::vec3(4.0e-6f);
    // Henyey-Greenstein anisotropy of the Mie lobe: 0 = isotropic,
    // ~0.76 = strong forward scatter (bright halo around the sun).
    float mieAnisotropy = 0.76f;
    // Global multiplier on both coefficients.
    float scatteringScale = 1.0f;
    // Scale height (m) of the exponential Rayleigh scattering layer.
    float atmosphereHeight = 8000.0f;
    // Artistic blend 0..1 between sky-coloured and physically tinted
    // in-scatter (0 = fog invisible against the sky).
    float scatteringStrength = 0.50f;
    // Sun single-scatter strength relative to the local sky luminance. The
    // post pass writes straight to the sRGB swapchain with no tone mapping, so
    // ambient + sun must stay near the sky's own magnitude: values around 1
    // would clip a dense fog to white and desaturate the authored tint.
    float sunScattering = 0.25f;
    // How much the fog tint replaces the pure sky radiance (0 = pure sky).
    float ambientTinting = 0.60f;
    // Longest distance (m) the atmosphere is integrated over (sky rays).
    float maxDistance = 30000.0f;

    // ── Physical scattering extensions (Phase 9) ─────────────────────────
    // Ozone/Chappuis absorption multiplier. 0 disables the absorbing species;
    // 1 uses the standard total ozone column in AtmosphereLut.
    float absorption = 1.0f;
    // Isotropic multiple-scattering approximation [0..2] added to the
    // single-scattered sky LUT so zenith/horizon transitions stay smooth.
    float multiScattering = 0.35f;
    // Exposure applied to the physical sky LUT radiance.
    float skyExposure = 1.0f;
    // Strength of the LUT-derived direct-sun transmittance applied to the
    // primary directional light (0 = legacy unattenuated, 1 = full).
    float sunAttenuation = 0.65f;
    // Strength of the LUT-derived ambient sky tint applied to ambient terms.
    float ambientSkyLight = 0.45f;

    // ── Terrain-aware local / valley fog (Phase 9) ───────────────────────
    // Extra ground-hugging fog layer evaluated against the compact climate
    // fog map (height + humidity/moisture potential) in the post composite.
    // Disabled automatically when no fog map is bound (no climate field).
    float localFogDensity = 0.00018f; // 1/m at the terrain surface
    float localFogHeight = 90.0f;     // e-folding height above local terrain (m)
    float localFogRange = 5000.0f;    // longest local-fog integration (m)
    float localFogWindResponse = 1.0f; // shared wind drift on the fog map

    // ── Cloud shadow transmittance ───────────────────────────────────────
    // Penumbra width in metres: widens the cloud coverage remap so a moving
    // cloud never produces a hard-edged shadow. 0 = crisp.
    float cloudShadowSoftness = 150.0f;

    // ── Quality ──────────────────────────────────────────────────────────
    AtmosphereQuality quality = AtmosphereQuality::Medium;
    // Optional manual lower bound for shadow taps along the fog ray. 0 = use
    // the AtmosphereQualityProfile tier budget (Low 1, Medium 2, High 4,
    // Ultra 6); positive values are clamped 1..8 and combined with the tier
    // minimum.
    int volumetricSteps = 0;

    // ── Atmospheric SDF ──────────────────────────────────────────────────
    // Repeated brush-style SDFs ray marched in the post-process pass before
    // the atmosphere so fog applies to them. Independent of `enabled` above:
    // SkySphere packs this block whenever AtmosphereSettings are attached, and
    // WeatherSystem capture/write never touches it (user-owned/live).
    AtmosphericSdfSettings atmosphericSdf;

    // ── Phase 4 planetary atmosphere / sky geometry ──────────────────────
    // Appended after the legacy/Phase9 blocks (prefix-compatible serialization).
    // scaleMode LocalWorld keeps the existing flat local path; PlanetScale
    // enables curvature-aware sky/horizon/space geometry using the configured
    // spherical shell. Terrain stays in the existing local world convention.
    AtmosphereScaleMode scaleMode = AtmosphereScaleMode::LocalWorld;
    float planetRadiusKm = 6360.0f;          // 100..30000 km
    float atmosphereThicknessKm = 100.0f;    // 5..500 km (LUT top altitude)
    float aerosolDensity = 1.0f;             // 0..4x Mie/aerosol extinction
    float visibilityKm = 25.0f;              // 1..200 km planet-mode haze scale
    float cloudAtmosphereAttenuation = 1.0f; // 0..1 atmosphere -> cloud sunlight
};
