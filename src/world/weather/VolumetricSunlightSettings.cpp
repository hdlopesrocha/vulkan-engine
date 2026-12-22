#include "src/world/weather/VolumetricSunlightSettings.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

const char* const kPresetNames[] = {
    "disabled",
    "subtle-clear-atmosphere",
    "bright-sunlight",
    "forest-sunbeams",
    "indoor-window-rays",
    "misty-morning",
    "dense-fog",
    "cinematic-god-rays",
};

const char* const kPresetDisplayNames[] = {
    "Disabled",
    "Subtle Clear Atmosphere",
    "Bright Sunlight",
    "Forest Sunbeams",
    "Indoor Window Rays",
    "Misty Morning",
    "Dense Fog",
    "Cinematic God Rays",
};

const char* const kDebugViewNames[] = {
    "off",
    "final-volumetric-output",
    "density",
    "sunlight-visibility",
    "shadow-visibility",
    "scattering-contribution",
    "accumulated-transmittance",
};

const char* const kDebugViewDisplayNames[] = {
    "Off",
    "Final Volumetric Output",
    "Density",
    "Sunlight Visibility",
    "Shadow Visibility",
    "Scattering Contribution",
    "Accumulated Transmittance",
};

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

void clamps(float& value, float lo, float hi, float fallback) {
    value = std::clamp(finiteOr(value, fallback), lo, hi);
}

} // namespace

const char* volumetricSunlightPresetName(VolumetricSunlightPreset preset) {
    const int index = static_cast<int>(preset);
    if (index < 0 || index >= kVolumetricSunlightPresetCount) return "custom";
    return kPresetNames[index];
}

const char* volumetricSunlightPresetDisplayName(VolumetricSunlightPreset preset) {
    const int index = static_cast<int>(preset);
    if (index < 0 || index >= kVolumetricSunlightPresetCount) return "Custom";
    return kPresetDisplayNames[index];
}

const char* volumetricDebugViewName(VolumetricDebugView view) {
    const int index = static_cast<int>(view);
    if (index < 0 || index >= kVolumetricDebugViewCount) return "off";
    return kDebugViewNames[index];
}

const char* volumetricDebugViewDisplayName(VolumetricDebugView view) {
    const int index = static_cast<int>(view);
    if (index < 0 || index >= kVolumetricDebugViewCount) return "Off";
    return kDebugViewDisplayNames[index];
}

void sanitizeVolumetricSunlightSettings(VolumetricSunlightSettings& s) {
    clamps(s.intensity, 0.0f, 5.0f, 1.0f);
    clamps(s.scattering, 0.0f, 4.0f, 1.0f);
    clamps(s.maxDistance, 10.0f, 30000.0f, 300.0f);
    clamps(s.density, 0.0f, 0.2f, 0.0012f);
    clamps(s.resolutionScale, 0.25f, 1.0f, 0.5f);
    s.samples = std::clamp(s.samples, 8, 128);
    clamps(s.earlyOutTransmittance, 0.0f, 0.2f, 0.01f);

    clamps(s.sunScattering, 0.0f, 8.0f, 1.0f);
    clamps(s.shadowMaxDistance, 0.0f, 10000.0f, 200.0f);
    clamps(s.shadowSoftness, 0.0f, 100.0f, 4.0f);
    s.shadowSteps = std::clamp(s.shadowSteps, 1, 256);
    clamps(s.shadowCellSize, 0.0f, 100.0f, 0.0f);
    clamps(s.shaftIntensity, 0.0f, 8.0f, 1.0f);
    clamps(s.shaftContrast, 0.1f, 8.0f, 1.5f);
    clamps(s.shaftAnisotropy, -0.95f, 0.95f, 0.9f);

    clamps(s.rayleigh, 0.0f, 4.0f, 1.0f);
    clamps(s.mie, 0.0f, 4.0f, 1.0f);
    clamps(s.mieAnisotropy, -0.95f, 0.95f, 0.76f);
    clamps(s.forwardScattering, 0.0f, 4.0f, 1.0f);
    clamps(s.backwardScattering, 0.0f, 4.0f, 0.1f);
    clamps(s.color.r, 0.0f, 4.0f, 1.0f);
    clamps(s.color.g, 0.0f, 4.0f, 1.0f);
    clamps(s.color.b, 0.0f, 4.0f, 1.0f);

    clamps(s.homogeneousFog, 0.0f, 0.05f, 0.00002f);
    clamps(s.scaleHeight, 1.0f, 20000.0f, 350.0f);
    clamps(s.referenceAltitude, -1000.0f, 6000.0f, 0.0f);
    clamps(s.localDensity, 0.0f, 0.05f, 0.00008f);
    clamps(s.localRange, 1.0f, 5000.0f, 60.0f);

    clamps(s.cloudShadowStrength, 0.0f, 2.0f, 1.0f);
    clamps(s.temporalHistory, 0.0f, 0.97f, 0.88f);
    clamps(s.depthRejection, 0.0f, 0.5f, 0.05f);

    if (static_cast<int>(s.debugView) < 0 ||
        static_cast<int>(s.debugView) >= kVolumetricDebugViewCount) {
        s.debugView = VolumetricDebugView::Off;
    }
}

void applyVolumetricSunlightPreset(VolumetricSunlightSettings& s,
                                   VolumetricSunlightPreset preset) {
    // Start from the documented defaults so every preset fully specifies the
    // state (no field leaks from the previous preset).
    s = VolumetricSunlightSettings{};
    s.debugView = VolumetricDebugView::Off;
    sanitizeVolumetricSunlightSettings(s);

    switch (preset) {
        case VolumetricSunlightPreset::Disabled:
            s.enabled = false;
            return;

        case VolumetricSunlightPreset::SubtleClearAtmosphere:
            s.enabled = true;
            s.crepuscular = true;
            s.intensity = 0.55f;
            s.scattering = 0.8f;
            s.maxDistance = 400.0f;
            s.density = 0.0002f;
            s.resolutionScale = 0.5f;
            s.samples = 40;
            s.earlyOutTransmittance = 0.005f;
            s.sunScattering = 0.75f;
            s.sunShadows = true;
            s.shadowMaxDistance = 220.0f;
            s.shadowSoftness = 3.0f;
            s.shadowSteps = 40;
            s.shadowCellSize = 0.0f;
            s.shaftIntensity = 0.3f;
            s.shaftContrast = 1.2f;
            s.shaftAnisotropy = 0.84f;
            s.rayleigh = 1.0f;
            s.mie = 0.55f;
            s.mieAnisotropy = 0.76f;
            s.forwardScattering = 1.0f;
            s.backwardScattering = 0.15f;
            s.color = glm::vec3(1.0f);
            s.homogeneousFog = 0.000004f;
            s.scaleHeight = 600.0f;
            s.referenceAltitude = 0.0f;
            s.localDensity = 0.0f;
            s.localRange = 50.0f;
            s.cloudShadows = true;
            s.cloudShadowStrength = 1.0f;
            s.temporalEnabled = true;
            s.temporalHistory = 0.90f;
            s.depthRejection = 0.05f;
            break;

        case VolumetricSunlightPreset::BrightSunlight:
            s.enabled = true;
            s.crepuscular = true;
            s.intensity = 0.95f;
            s.scattering = 1.05f;
            s.maxDistance = 500.0f;
            s.density = 0.00045f;
            s.resolutionScale = 0.5f;
            s.samples = 48;
            s.earlyOutTransmittance = 0.01f;
            s.sunScattering = 1.2f;
            s.sunShadows = true;
            s.shadowMaxDistance = 260.0f;
            s.shadowSoftness = 4.0f;
            s.shadowSteps = 48;
            s.shadowCellSize = 0.0f;
            s.shaftIntensity = 0.6f;
            s.shaftContrast = 1.3f;
            s.shaftAnisotropy = 0.86f;
            s.rayleigh = 1.0f;
            s.mie = 0.85f;
            s.mieAnisotropy = 0.76f;
            s.forwardScattering = 1.0f;
            s.backwardScattering = 0.12f;
            s.color = glm::vec3(1.0f, 0.99f, 0.96f);
            s.homogeneousFog = 0.00001f;
            s.scaleHeight = 500.0f;
            s.referenceAltitude = 0.0f;
            s.localDensity = 0.00002f;
            s.localRange = 80.0f;
            s.cloudShadows = true;
            s.cloudShadowStrength = 1.0f;
            s.temporalEnabled = true;
            s.temporalHistory = 0.88f;
            s.depthRejection = 0.05f;
            break;

        case VolumetricSunlightPreset::ForestSunbeams:
            s.enabled = true;
            s.crepuscular = true;
            s.intensity = 0.95f;
            s.scattering = 1.1f;
            s.maxDistance = 180.0f;
            s.density = 0.0022f;
            s.resolutionScale = 0.5f;
            s.samples = 64;
            s.earlyOutTransmittance = 0.008f;
            s.sunScattering = 1.1f;
            s.sunShadows = true;
            s.shadowMaxDistance = 140.0f;
            s.shadowSoftness = 2.5f;
            s.shadowSteps = 80;
            s.shadowCellSize = 0.0f;
            s.shaftIntensity = 1.3f;
            s.shaftContrast = 2.2f;
            s.shaftAnisotropy = 0.88f;
            s.rayleigh = 1.0f;
            s.mie = 1.5f;
            s.mieAnisotropy = 0.78f;
            s.forwardScattering = 1.0f;
            s.backwardScattering = 0.08f;
            s.color = glm::vec3(1.0f, 0.97f, 0.90f);
            s.homogeneousFog = 0.00003f;
            s.scaleHeight = 140.0f;
            s.referenceAltitude = 0.0f;
            s.localDensity = 0.0006f;
            s.localRange = 35.0f;
            s.cloudShadows = true;
            s.cloudShadowStrength = 1.0f;
            s.temporalEnabled = true;
            s.temporalHistory = 0.88f;
            s.depthRejection = 0.05f;
            break;

        case VolumetricSunlightPreset::IndoorWindowRays:
            s.enabled = true;
            s.crepuscular = true;
            s.intensity = 1.0f;
            s.scattering = 1.3f;
            s.maxDistance = 45.0f;
            s.density = 0.018f;
            s.resolutionScale = 0.75f;
            s.samples = 64;
            s.earlyOutTransmittance = 0.01f;
            s.sunScattering = 2.5f;
            s.sunShadows = true;
            s.shadowMaxDistance = 40.0f;
            s.shadowSoftness = 1.5f;
            s.shadowSteps = 128;
            s.shadowCellSize = 0.0f;
            s.shaftIntensity = 3.0f;
            s.shaftContrast = 3.0f;
            s.shaftAnisotropy = 0.89f;
            s.rayleigh = 0.8f;
            s.mie = 1.6f;
            s.mieAnisotropy = 0.78f;
            s.forwardScattering = 1.0f;
            s.backwardScattering = 0.10f;
            s.color = glm::vec3(1.0f, 0.98f, 0.94f);
            s.homogeneousFog = 0.006f;
            s.scaleHeight = 25.0f;
            s.referenceAltitude = 0.0f;
            s.localDensity = 0.004f;
            s.localRange = 9.0f;
            s.cloudShadows = false;
            s.cloudShadowStrength = 0.0f;
            s.temporalEnabled = true;
            s.temporalHistory = 0.90f;
            s.depthRejection = 0.05f;
            break;

        case VolumetricSunlightPreset::MistyMorning:
            s.enabled = true;
            s.crepuscular = true;
            s.intensity = 0.85f;
            s.scattering = 0.95f;
            s.maxDistance = 230.0f;
            s.density = 0.0036f;
            s.resolutionScale = 0.5f;
            s.samples = 56;
            s.earlyOutTransmittance = 0.012f;
            s.sunScattering = 1.3f;
            s.sunShadows = true;
            s.shadowMaxDistance = 160.0f;
            s.shadowSoftness = 5.0f;
            s.shadowSteps = 48;
            s.shadowCellSize = 0.0f;
            s.shaftIntensity = 0.95f;
            s.shaftContrast = 1.5f;
            s.shaftAnisotropy = 0.85f;
            s.rayleigh = 1.2f;
            s.mie = 1.8f;
            s.mieAnisotropy = 0.82f;
            s.forwardScattering = 1.0f;
            s.backwardScattering = 0.12f;
            s.color = glm::vec3(1.0f, 0.98f, 0.95f);
            s.homogeneousFog = 0.00025f;
            s.scaleHeight = 70.0f;
            s.referenceAltitude = 0.0f;
            s.localDensity = 0.0017f;
            s.localRange = 28.0f;
            s.cloudShadows = true;
            s.cloudShadowStrength = 0.85f;
            s.temporalEnabled = true;
            s.temporalHistory = 0.90f;
            s.depthRejection = 0.05f;
            break;

        case VolumetricSunlightPreset::DenseFog:
            s.enabled = true;
            s.crepuscular = true;
            s.intensity = 0.85f;
            s.scattering = 0.95f;
            s.maxDistance = 170.0f;
            s.density = 0.014f;
            s.resolutionScale = 0.5f;
            s.samples = 64;
            s.earlyOutTransmittance = 0.02f;
            s.sunScattering = 1.2f;
            s.sunShadows = true;
            s.shadowMaxDistance = 110.0f;
            s.shadowSoftness = 5.0f;
            s.shadowSteps = 40;
            s.shadowCellSize = 0.0f;
            s.shaftIntensity = 1.0f;
            s.shaftContrast = 1.5f;
            s.shaftAnisotropy = 0.83f;
            s.rayleigh = 1.0f;
            s.mie = 2.4f;
            s.mieAnisotropy = 0.78f;
            s.forwardScattering = 1.0f;
            s.backwardScattering = 0.15f;
            s.color = glm::vec3(0.94f, 0.96f, 1.0f);
            s.homogeneousFog = 0.0015f;
            s.scaleHeight = 55.0f;
            s.referenceAltitude = 0.0f;
            s.localDensity = 0.004f;
            s.localRange = 32.0f;
            s.cloudShadows = true;
            s.cloudShadowStrength = 0.8f;
            s.temporalEnabled = true;
            s.temporalHistory = 0.90f;
            s.depthRejection = 0.05f;
            break;

        case VolumetricSunlightPreset::CinematicGodRays:
            s.enabled = true;
            s.crepuscular = true;
            s.intensity = 1.0f;
            s.scattering = 1.2f;
            s.maxDistance = 320.0f;
            s.density = 0.0040f;
            s.resolutionScale = 0.75f;
            s.samples = 96;
            s.earlyOutTransmittance = 0.008f;
            s.sunScattering = 2.0f;
            s.sunShadows = true;
            s.shadowMaxDistance = 260.0f;
            s.shadowSoftness = 3.0f;
            s.shadowSteps = 96;
            s.shadowCellSize = 0.0f;
            s.shaftIntensity = 3.0f;
            s.shaftContrast = 3.2f;
            s.shaftAnisotropy = 0.90f;
            s.rayleigh = 1.0f;
            s.mie = 2.0f;
            s.mieAnisotropy = 0.80f;
            s.forwardScattering = 1.0f;
            s.backwardScattering = 0.04f;
            s.color = glm::vec3(1.0f, 0.95f, 0.85f);
            s.homogeneousFog = 0.0003f;
            s.scaleHeight = 95.0f;
            s.referenceAltitude = 0.0f;
            s.localDensity = 0.0014f;
            s.localRange = 60.0f;
            s.cloudShadows = true;
            s.cloudShadowStrength = 1.0f;
            s.temporalEnabled = true;
            s.temporalHistory = 0.90f;
            s.depthRejection = 0.05f;
            break;

        case VolumetricSunlightPreset::Count:
            s.enabled = false;
            break;
    }
    sanitizeVolumetricSunlightSettings(s);
}

uint64_t volumetricSunlightSettingsSignature(
    const VolumetricSunlightSettings& s) {
    uint64_t h = 1469598103934665603ull;
    auto mixBytes = [&h](const void* data, size_t bytes) {
        const auto* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < bytes; ++i) {
            h ^= p[i];
            h *= 1099511628211ull;
        }
    };
    auto mixBool = [&](bool v) {
        const uint8_t b = v ? 1u : 0u;
        mixBytes(&b, sizeof(b));
    };
    auto mixInt = [&](int v) {
        const int32_t x = static_cast<int32_t>(v);
        mixBytes(&x, sizeof(x));
    };
    auto mixFloat = [&](float v) {
        const float f = std::isfinite(v) ? v : 0.0f;
        mixBytes(&f, sizeof(f));
    };
    mixBool(s.enabled);
    mixBool(s.crepuscular);
    mixFloat(s.intensity);
    mixFloat(s.scattering);
    mixFloat(s.maxDistance);
    mixFloat(s.density);
    mixFloat(s.resolutionScale);
    mixInt(s.samples);
    mixFloat(s.earlyOutTransmittance);
    mixFloat(s.sunScattering);
    mixBool(s.sunShadows);
    mixFloat(s.shadowMaxDistance);
    mixFloat(s.shadowSoftness);
    mixInt(s.shadowSteps);
    mixFloat(s.shadowCellSize);
    mixFloat(s.shaftIntensity);
    mixFloat(s.shaftContrast);
    mixFloat(s.shaftAnisotropy);
    mixFloat(s.rayleigh);
    mixFloat(s.mie);
    mixFloat(s.mieAnisotropy);
    mixFloat(s.forwardScattering);
    mixFloat(s.backwardScattering);
    mixFloat(s.color.r);
    mixFloat(s.color.g);
    mixFloat(s.color.b);
    mixFloat(s.homogeneousFog);
    mixFloat(s.scaleHeight);
    mixFloat(s.referenceAltitude);
    mixFloat(s.localDensity);
    mixFloat(s.localRange);
    mixBool(s.cloudShadows);
    mixFloat(s.cloudShadowStrength);
    mixBool(s.temporalEnabled);
    mixFloat(s.temporalHistory);
    mixFloat(s.depthRejection);
    mixInt(static_cast<int>(s.debugView));
    return h;
}
