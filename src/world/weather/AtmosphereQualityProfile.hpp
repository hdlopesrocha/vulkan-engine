#pragma once

#include "src/world/weather/AtmosphereQuality.hpp"

// Deterministic budget table for one AtmosphereQuality tier. The CPU LUT
// baker uses the effective lookup dimensions and integration step counts; the
// GPU packer uses the cloud/fog/precipitation budgets. Low..Ultra are ordered
// monotonically so tests can assert the cost ladder without a GPU.
//
// `temporalAccumulation` is intentionally false: the current sky pass has no
// view-independent history buffer and temporal accumulation is not required
// for the bounded single-frame budgets.
struct AtmosphereQualityProfile {
    // Effective CPU bake resolution of the compact transmittance / sky LUTs.
    // The resident GPU textures stay at fixed capacity so descriptors never
    // need to be rewritten when the tier changes.
    int transmittanceWidth = 48;
    int transmittanceHeight = 24;
    int skyLutAzimuth = 16;
    int skyLutElevation = 12;
    int skyLutSunElevation = 12;
    int skyIntegrationSteps = 8;

    // Bounded per-pixel sampling budgets consumed by the shaders/packer.
    int volumetricShadowSteps = 2;
    int localFogSamples = 2;
    float cloudRaymarchScale = 1.0f;
    int cloudLightSteps = 2;
    bool cloudShadowMidHigh = true;
    float precipitationDensityScale = 1.0f;
    bool temporalAccumulation = false;

    static constexpr AtmosphereQualityProfile forQuality(AtmosphereQuality q) {
        switch (q) {
            case AtmosphereQuality::Low:
                return {32, 16, 12, 8, 8, 4, 1, 1, 0.5f, 1, false, 0.5f, false};
            case AtmosphereQuality::Medium:
                return {48, 24, 16, 12, 12, 8, 2, 2, 1.0f, 2, true, 0.75f, false};
            case AtmosphereQuality::High:
                return {64, 32, 24, 16, 16, 12, 4, 4, 1.5f, 3, true, 1.0f, false};
            case AtmosphereQuality::Ultra:
            default:
                return {64, 32, 32, 24, 24, 16, 6, 6, 2.0f, 4, true, 1.25f, false};
        }
    }

    static constexpr const char* name(AtmosphereQuality q) {
        switch (q) {
            case AtmosphereQuality::Low: return "Low";
            case AtmosphereQuality::Medium: return "Medium";
            case AtmosphereQuality::High: return "High";
            case AtmosphereQuality::Ultra: return "Ultra";
            default: return "Medium";
        }
    }
};
