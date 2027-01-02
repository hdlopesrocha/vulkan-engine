#include "src/world/planetary/EarthAtmosphereFrame.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "src/world/weather/AtmosphereQuality.hpp"
#include "src/world/weather/CloudSettings.hpp"

namespace {

uint64_t hashMix(uint64_t& h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    return h;
}

uint64_t hashFloat(uint64_t& h, float v) {
    uint32_t bits = 0;
    if (!std::isfinite(v)) v = 0.0f;
    std::memcpy(&bits, &v, sizeof(bits));
    return hashMix(h, bits);
}

uint64_t hashVec3(uint64_t& h, const glm::vec3& v) {
    hashFloat(h, v.x);
    hashFloat(h, v.y);
    hashFloat(h, v.z);
    return h;
}

float finiteNonNegative(float value, float fallback) {
    return std::isfinite(value) ? std::max(value, 0.0f) : fallback;
}

void applyStepsForQuality(EarthAtmosphereFrame& frame,
                          AtmosphereQuality quality) {
    switch (quality) {
        case AtmosphereQuality::Low:
            frame.atmosphereViewSteps = 6;
            frame.atmosphereSunSteps = 3;
            frame.cloudStepsLow = 5;
            frame.cloudStepsMid = 3;
            frame.cloudStepsHigh = 2;
            frame.cloudLightSteps = 1;
            frame.cloudOctavesFar = 2;
            frame.cloudOctavesNear = 2;
            break;
        case AtmosphereQuality::High:
            frame.atmosphereViewSteps = 14;
            frame.atmosphereSunSteps = 6;
            frame.cloudStepsLow = 10;
            frame.cloudStepsMid = 8;
            frame.cloudStepsHigh = 6;
            frame.cloudLightSteps = 2;
            frame.cloudOctavesFar = 3;
            frame.cloudOctavesNear = 3;
            break;
        case AtmosphereQuality::Ultra:
            frame.atmosphereViewSteps = 16;
            frame.atmosphereSunSteps = 8;
            frame.cloudStepsLow = 12;
            frame.cloudStepsMid = 9;
            frame.cloudStepsHigh = 7;
            frame.cloudLightSteps = 2;
            frame.cloudOctavesFar = 3;
            frame.cloudOctavesNear = 4;
            break;
        case AtmosphereQuality::Medium:
        default:
            frame.atmosphereViewSteps = 10;
            frame.atmosphereSunSteps = 4;
            frame.cloudStepsLow = 8;
            frame.cloudStepsMid = 6;
            frame.cloudStepsHigh = 5;
            frame.cloudLightSteps = 1;
            frame.cloudOctavesFar = 2;
            frame.cloudOctavesNear = 3;
            break;
    }
}

} // namespace

EarthAtmosphereFrame buildEarthAtmosphereFrame(
    const EarthAtmosphereBuildInputs& inputs) {
    EarthAtmosphereFrame frame;
    const AtmosphereSettings fallbackAtmosphere;
    const CloudSettings fallbackClouds;
    const AtmosphereSettings& atmosphere =
        inputs.atmosphere != nullptr ? *inputs.atmosphere : fallbackAtmosphere;
    const CloudSettings& clouds =
        inputs.clouds != nullptr ? *inputs.clouds : fallbackClouds;
    const CloudDynamicsSettings dynamics =
        inputs.dynamics != nullptr ? *inputs.dynamics : clouds.dynamics;
    frame.dynamics = dynamics;
    frame.dynamics.sanitize();

    const EarthAtmosphereOverrides& ov = inputs.overrides;
    frame.atmosphereDensityScale =
        std::clamp(std::isfinite(ov.atmosphereDensityScale)
                       ? ov.atmosphereDensityScale : 1.0f, 0.0f, 4.0f);
    frame.cloudDensityScale =
        std::clamp(std::isfinite(ov.cloudDensityScale)
                       ? ov.cloudDensityScale : 1.0f, 0.0f, 4.0f);
    frame.cloudTimeSeconds = std::isfinite(inputs.timeSeconds)
        ? inputs.timeSeconds : 0.0f;

    EarthWeatherProfile profile;
    if (std::isfinite(ov.weatherState) && ov.weatherState >= 0.0f) {
        profile = evaluateEarthWeatherProfile(ov.weatherState);
        const int rounded = std::clamp(
            static_cast<int>(std::lround(ov.weatherState)), 0,
            static_cast<int>(EarthWeatherState::Count) - 1);
        frame.weatherState = static_cast<EarthWeatherState>(rounded);
    }
    frame.weatherProfile = profile;

    frame.planetRadiusMeters = inputs.planetRadiusMeters > 0.0
        ? std::clamp(inputs.planetRadiusMeters, 100000.0, 3.0e7)
        : 6371000.0;
    const double requestedTop =
        std::clamp(static_cast<double>(atmosphere.atmosphereThicknessKm) * 1000.0,
                   5000.0, frame.planetRadiusMeters * 0.5);
    frame.atmosphereTopAltitudeMeters = requestedTop;
    frame.rayleighScaleHeightMeters =
        std::clamp(atmosphere.atmosphereHeight, 500.0f, 100000.0f);
    frame.mieScaleHeightMeters =
        std::max(1200.0f, frame.rayleighScaleHeightMeters * 0.15f);
    frame.ozoneCenterAltitudeMeters = 25000.0f;
    frame.ozoneHalfWidthMeters = 15000.0f;

    const float scatteringScale =
        std::clamp(atmosphere.scatteringScale, 0.0f, 8.0f);
    const float aerosol = std::clamp(atmosphere.aerosolDensity, 0.0f, 4.0f);
    const float density = frame.atmosphereDensityScale;
    frame.rayleighCoefficient = glm::max(atmosphere.rayleigh, glm::vec3(0.0f)) *
        (scatteringScale * density);
    frame.mieCoefficient = glm::max(atmosphere.mie, glm::vec3(0.0f)) *
        (scatteringScale * aerosol * density);
    const float absorption = std::clamp(atmosphere.absorption, 0.0f, 8.0f);
    frame.absorptionScale = absorption;
    frame.ozoneCoefficient =
        glm::vec3(0.65f, 1.0f, 0.30f) * (1.4e-6f * absorption * density);
    frame.mieAnisotropy =
        std::clamp(atmosphere.mieAnisotropy, -0.95f, 0.95f);
    frame.multipleScattering = std::max(atmosphere.multiScattering, 0.0f);
    frame.skyExposure = std::max(atmosphere.skyExposure, 0.0f);
    frame.cloudAtmosphereAttenuation =
        std::clamp(atmosphere.cloudAtmosphereAttenuation, 0.0f, 1.0f);

    const float visibilityKm = std::clamp(
        ov.visibilityKm >= 0.0f && std::isfinite(ov.visibilityKm)
            ? ov.visibilityKm : atmosphere.visibilityKm,
        0.5f, 300.0f);
    frame.visibilityKm = visibilityKm;
    const float hazeExtinction =
        0.09f * 3.912f / (visibilityKm * 1000.0f);
    frame.hazeCoefficient =
        glm::vec3(hazeExtinction * density * profile.hazeScale);

    frame.sunColor = glm::max(inputs.sunColor, glm::vec3(0.0f)) * profile.sunTint;
    frame.sunIntensity =
        finiteNonNegative(inputs.sunIntensity, 1.0f) *
        profile.sunIntensityScale;
    frame.ambientScale =
        finiteNonNegative(inputs.ambientStrength, 0.08f) *
        profile.ambientScale;

    frame.cloudsEnabled = clouds.enabled && inputs.cloudsEnabled;
    frame.cloudTimeScale = std::max(clouds.timeScale, 0.0f);
    frame.cloudWindResponse = std::clamp(clouds.windResponse, 0.0f, 10.0f);
    frame.cloudDensityScale *= profile.cloudDensityScale;
    frame.cloudExposure = std::max(clouds.exposure, 0.0f);
    frame.cloudDetailStrength = std::clamp(clouds.detailStrength, 0.0f, 1.0f);
    frame.cloudShadowStrength = std::clamp(clouds.shadowStrength, 0.0f, 1.0f);
    frame.cloudAmbientBoost = std::max(clouds.ambientBoost, 0.0f);
    frame.cloudSilverLining = std::max(clouds.silverLining, 0.0f);
    frame.cloudSunForwardG = std::clamp(clouds.sunForwardG, -0.95f, 0.95f);
    frame.cloudMultipleScattering = std::clamp(clouds.multipleScattering, 0.0f, 1.0f);
    frame.cloudInternalLightAttenuation =
        std::clamp(clouds.internalLightAttenuation, 0.0f, 2.5f);
    frame.cloudDensityLightingResponse =
        std::clamp(clouds.densityLightingResponse, 0.0f, 1.0f);
    frame.cloudAmbientSkyContribution =
        std::clamp(clouds.ambientSkyContribution, 0.0f, 2.0f);
    frame.cloudMoonlightContribution =
        std::clamp(clouds.moonlightContribution, 0.0f, 2.0f);
    frame.cloudShadowOpticalDepth =
        std::clamp(clouds.cloudShadowOpticalDepth, 0.0f, 2.0f);
    frame.cloudShadowOverlapFloor =
        std::clamp(clouds.cloudShadowOverlapFloor, 0.0f, 0.5f);
    frame.cloudTint = glm::max(clouds.cloudTint, glm::vec3(0.0f));

    const float altitudeOffset =
        ov.cloudAltitudeOffsetMeters + profile.cloudAltitudeOffsetMeters;
    const float coverageScale =
        std::max(ov.cloudCoverageScale, 0.0f) * profile.cloudCoverageScale;
    const float densityScale =
        frame.cloudDensityScale * std::max(clouds.densityScale, 0.0f);

    auto configureLayer = [&](EarthCloudLayerParameters& layer, bool enabled,
                              float baseHeight, float thickness, float coverage,
                              float layerDensity, float scale, float windMul,
                              const CloudMorphologySettings& morphology,
                              float extinction) {
        layer.enabled = enabled && frame.cloudsEnabled;
        const float safeBase = std::isfinite(baseHeight)
            ? std::max(baseHeight, 50.0f) : 2000.0f;
        layer.baseAltitudeMeters =
            std::clamp(safeBase + altitudeOffset, 50.0f,
                       static_cast<float>(frame.atmosphereTopAltitudeMeters) - 100.0f);
        layer.thicknessMeters = std::clamp(
            finiteNonNegative(thickness, 400.0f), 20.0f, 20000.0f);
        layer.coverage = std::clamp(
            finiteNonNegative(coverage, 0.0f) * coverageScale, 0.0f, 1.5f);
        layer.density = std::clamp(
            finiteNonNegative(layerDensity, 1.0f) * densityScale, 0.0f, 8.0f);
        layer.scale = std::clamp(
            std::isfinite(scale) ? scale : 0.00045f, 1.0e-5f, 0.05f);
        layer.windMultiplier = std::clamp(
            std::isfinite(windMul) ? windMul : 1.0f, 0.0f, 8.0f);
        layer.verticalDevelopment =
            std::clamp(morphology.verticalDevelopment, 0.0f, 1.5f);
        layer.edgeErosion = std::clamp(morphology.edgeErosion, 0.0f, 1.0f);
        layer.internalVariation =
            std::clamp(morphology.internalDensityVariation, 0.0f, 1.0f);
        layer.extinctionPerMeter = extinction;
    };
    configureLayer(frame.layers[0], clouds.lowEnabled, clouds.lowBaseHeight,
                   clouds.lowThickness, clouds.lowCoverage, clouds.lowDensity,
                   clouds.lowScale, clouds.lowWindSpeedMul,
                   clouds.lowMorphology, 0.010f);
    configureLayer(frame.layers[1], clouds.midEnabled, clouds.midBaseHeight,
                   clouds.midThickness, clouds.midCoverage, clouds.midDensity,
                   clouds.midScale, clouds.midWindSpeedMul,
                   clouds.midMorphology, 0.007f);
    configureLayer(frame.layers[2], clouds.highEnabled, clouds.highBaseHeight,
                   clouds.highThickness, clouds.highCoverage, clouds.highDensity,
                   clouds.highScale, clouds.highWindSpeedMul,
                   clouds.highMorphology, 0.004f);

    applyStepsForQuality(frame, atmosphere.quality);
    const float stepScale = std::clamp(
        static_cast<float>(clouds.raymarchSteps) / 8.0f, 0.75f, 1.5f);
    frame.cloudStepsLow = std::clamp(
        static_cast<int>(std::lround(frame.cloudStepsLow * stepScale)), 4, 24);
    frame.cloudStepsMid = std::clamp(
        static_cast<int>(std::lround(frame.cloudStepsMid * stepScale)), 4, 20);
    frame.cloudStepsHigh = std::clamp(
        static_cast<int>(std::lround(frame.cloudStepsHigh * stepScale)), 3, 16);
    frame.cloudLightSteps = std::clamp(frame.cloudLightSteps, 1, 4);

    uint64_t h = 1469598103934665603ull;
    hashFloat(h, static_cast<float>(frame.planetRadiusMeters));
    hashFloat(h, static_cast<float>(frame.atmosphereTopAltitudeMeters));
    hashFloat(h, frame.rayleighScaleHeightMeters);
    hashFloat(h, frame.mieScaleHeightMeters);
    hashVec3(h, frame.rayleighCoefficient);
    hashVec3(h, frame.mieCoefficient);
    hashVec3(h, frame.ozoneCoefficient);
    hashVec3(h, frame.hazeCoefficient);
    hashFloat(h, frame.mieAnisotropy);
    hashFloat(h, frame.multipleScattering);
    hashFloat(h, frame.skyExposure);
    hashFloat(h, frame.sunIntensity);
    hashVec3(h, frame.sunColor);
    hashFloat(h, frame.cloudTimeSeconds);
    hashFloat(h, frame.cloudTimeScale);
    hashFloat(h, frame.cloudExposure);
    hashFloat(h, frame.visibilityKm);
    for (const EarthCloudLayerParameters& layer : frame.layers) {
        hashFloat(h, layer.enabled ? 1.0f : 0.0f);
        hashFloat(h, layer.baseAltitudeMeters);
        hashFloat(h, layer.thicknessMeters);
        hashFloat(h, layer.coverage);
        hashFloat(h, layer.density);
        hashFloat(h, layer.scale);
        hashFloat(h, layer.windMultiplier);
    }
    frame.parameterHash = h;
    return frame;
}
