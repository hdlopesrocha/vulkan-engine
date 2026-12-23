#include "src/world/weather/WaterProfiles.hpp"

#include <algorithm>
#include <cmath>

namespace {

WaterWaveBand band(float wavelength, float amplitude, float speed,
                   float steepness, float dirOffsetDeg, float spread,
                   float phase, float weight = 1.0f) {
    WaterWaveBand b;
    b.wavelength = wavelength;
    b.amplitude = amplitude;
    b.speed = speed;
    b.steepness = steepness;
    b.directionOffsetDeg = dirOffsetDeg;
    b.spread = spread;
    b.phase = phase;
    b.weight = weight;
    return b;
}

void setBands(WaterSettings& s, const WaterWaveBand& b0, const WaterWaveBand& b1,
              const WaterWaveBand& b2, const WaterWaveBand& b3) {
    s.waveBands = {{b0, b1, b2, b3}};
}

void setWaves(WaterSettings& s, int count, WaterWaveSpectrumModel model,
              float amplitude, float spread, float crossRatio,
              float crossAngleDeg, float grouping, float phaseVariation,
              float windResponse, float windReference, float lodNear,
              float lodFar) {
    s.enableWaves = true;
    s.waveSpectrumModel = model;
    s.waveComponentCount = count;
    s.waveAmplitude = amplitude;
    s.wavePeriod = s.waveBands[0].wavelength;
    s.waveSpeed = s.waveBands[0].speed;
    s.waveSteepness = s.waveBands[0].steepness;
    s.waveCrestSharpness = 1.35f;
    s.waveDirectionalSpread = spread;
    s.waveCrossSwellRatio = crossRatio;
    s.waveCrossSwellAngleDeg = crossAngleDeg;
    s.waveGrouping = grouping;
    s.wavePhaseVariation = phaseVariation;
    s.windWaveResponse = windResponse;
    s.windWaveReference = windReference;
    s.windWaveShallowBlend = 0.0f;
    s.waveLodDistance = lodNear;
    s.waveLodFade = lodFar;
    s.shoreWaveFade = 120.0f;
    s.shoreGradientStep = 16.0f;
}

void setShore(WaterSettings& s, float shoaling, float breakDepth,
              float breakSteepness, float refraction, float runup,
              float backwash, float swashPeriod, float secondary,
              float wetSand) {
    s.shoreShoalingStrength = shoaling;
    s.shoreBreakingDepth = breakDepth;
    s.shoreBreakingSteepness = breakSteepness;
    s.shoreRefractionStrength = refraction;
    s.shoreRunupHeight = runup;
    s.shoreBackwashStrength = backwash;
    s.shoreSwashPeriod = swashPeriod;
    s.shoreSecondaryWave = secondary;
    s.shoreWetSandFoam = wetSand;
    s.foamContactWidth = std::max(s.foamContactWidth, breakDepth * 2.5f);
}

void setOptics(WaterSettings& s, const glm::vec3& shallow,
               const glm::vec3& deep, const glm::vec3& scatter,
               const glm::vec3& absorption, float shallowDepth,
               float absorptionScale, float turbidity, float particles,
               float visibility, float transparency, float ior,
               float fresnelF0, float reflectionRoughness,
               float refractionRoughness) {
    s.shallowColor = shallow;
    s.waterColor = deep;
    s.scatteringColor = scatter;
    s.volumetricColor = scatter;
    s.absorption = absorption;
    s.shallowColorDepth = shallowDepth;
    s.absorptionScale = absorptionScale;
    s.turbidity = turbidity;
    s.suspendedParticleDensity = particles;
    s.underwaterVisibility = visibility;
    s.transparency = transparency;
    s.ior = ior;
    s.fresnelF0 = fresnelF0;
    s.reflectionRoughness = reflectionRoughness;
    s.refractionRoughness = refractionRoughness;
}

void setFoam(WaterSettings& s, float whitecapThreshold, float whitecap,
             float breaking, float shore, float turbulence, float spread,
             float splash, float decay, float coverage) {
    s.enableFoam = true;
    s.foamWhitecapThreshold = whitecapThreshold;
    s.foamWhitecapStrength = whitecap;
    s.foamBreakingStrength = breaking;
    s.foamShoreStrength = shore;
    s.foamTurbulenceStrength = turbulence;
    s.foamSpread = spread;
    s.foamSplashStrength = splash;
    s.foamDecay = decay;
    s.foamCoverage = coverage;
}

void setFlow(WaterSettings& s, WaterFlowMode mode, float speed, float dirDeg,
             float turbulence, float obstacle, float sediment, float drop) {
    s.flowMode = mode;
    s.flowSpeed = speed;
    s.flowDirectionDeg = dirDeg;
    s.flowTurbulence = turbulence;
    s.flowObstacleInteraction = obstacle;
    s.flowSediment = sediment;
    s.flowVerticalDrop = drop;
    s.deriveFlowFromTerrain = mode == WaterFlowMode::River ||
                              mode == WaterFlowMode::Rapids;
}

void setSurface(WaterSettings& s, float rippleHeight, float rippleScale,
                float roughness, float smallDetail) {
    s.rippleHeight = rippleHeight;
    s.surfaceRippleScale = rippleScale;
    s.surfaceRippleIntensity = 1.0f;
    s.surfaceRoughness = roughness;
    s.smallWaveDetail = smallDetail;
}

void setWeather(WaterSettings& s, float rainResponse, float rainSplash,
                float windRoughness, float windWhitecap) {
    s.rainResponse = rainResponse;
    s.rainSplashStrength = rainSplash;
    s.windRoughnessResponse = windRoughness;
    s.windWhitecapResponse = windWhitecap;
}

} // namespace

void WaterProfiles::apply(WaterSettings& settings, WaterEnvironmentProfile profile,
                          WaterSubProfile subProfile) {
    if (profile == WaterEnvironmentProfile::Custom &&
        subProfile == WaterSubProfile::Default) {
        settings.environmentProfile = WaterEnvironmentProfile::Custom;
        settings.subProfile = WaterSubProfile::Default;
        clamp(settings);
        return;
    }

    // Preserve the identity-independent plumbing/quality-of-life switches a
    // user may have toggled; every water behaviour field is reset from clean
    // defaults so no stale value leaks between profiles.
    const bool keepBlur = settings.enableBlur;
    const float keepBlurRadius = settings.blurRadius;
    const float keepBlurDepth = settings.blurDepthScale;
    const bool keepUniform = settings.uniformReflection;
    const float keepSkip = settings.reflectionSkipWeight;
    const bool keepTess = settings.enableReflection;
    (void)keepTess;

    WaterSettings s{};
    s.enableBlur = keepBlur;
    s.blurRadius = keepBlurRadius;
    s.blurDepthScale = keepBlurDepth;
    s.uniformReflection = keepUniform;
    s.reflectionSkipWeight = keepSkip;
    s.environmentProfile = profile;
    s.subProfile = subProfile;

    // Shared calm-water baseline; each profile overrides every relevant group.
    s.enableReflection = true;
    s.enableRefraction = true;
    s.enableVolumetric = true;
    s.tessNearDist = 128.0f;
    s.tessFarDist = 1024.0f;
    s.tessMinLevel = 1.0f;
    s.tessMaxLevel = 16.0f;
    s.tessNoiseInfluence = 0.3f;
    s.blurRadius = keepBlurRadius;
    s.blurDepthScale = keepBlurDepth;
    s.maxThickness = 96.0f;

    switch (profile) {
    case WaterEnvironmentProfile::Custom:
        // Sub-profile on Custom: start from a neutral calm sea-like baseline
        // so the sub-profile still has a coherent surface to modulate.
        setBands(s, band(48.0f, 1.0f, 8.7f, 0.55f, 0.0f, 0.3f, 0.0f),
                 band(18.0f, 0.35f, 5.3f, 0.45f, 14.0f, 0.45f, 1.1f),
                 band(6.0f, 0.12f, 3.0f, 0.35f, -20.0f, 0.6f, 2.2f),
                 band(1.8f, 0.05f, 1.65f, 0.25f, 28.0f, 0.7f, 3.3f));
        setWaves(s, 3, WaterWaveSpectrumModel::Jonswap, 0.6f, 0.35f, 0.25f,
                 35.0f, 0.4f, 0.35f, 0.85f, 10.0f, 250.0f, 1000.0f);
        setShore(s, 0.5f, 1.8f, 0.5f, 0.4f, 0.25f, 0.5f, 7.0f, 0.25f, 0.5f);
        setOptics(s, glm::vec3(0.08f, 0.36f, 0.42f),
                  glm::vec3(0.04f, 0.22f, 0.36f),
                  glm::vec3(0.10f, 0.35f, 0.40f),
                  glm::vec3(0.35f, 0.12f, 0.08f), 4.0f, 0.3f, 0.1f, 0.05f,
                  30.0f, 0.7f, 1.333f, 0.02f, 0.05f, 0.02f);
        setFoam(s, 0.62f, 0.25f, 0.45f, 0.85f, 0.15f, 1.0f, 0.1f,
                1.0f / 512.0f, 0.85f);
        setSurface(s, 0.35f, 1.0f, 0.05f, 1.0f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 1.0f, 0.05f, 1.0f, 1.0f);
        s.simulationQuality = 2;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::Coastal:
        setBands(s, band(90.0f, 1.0f, 11.9f, 0.68f, 0.0f, 0.28f, 0.0f, 1.0f),
                 band(32.0f, 0.45f, 7.1f, 0.55f, 11.0f, 0.42f, 1.4f, 1.0f),
                 band(11.0f, 0.22f, 4.1f, 0.42f, -16.0f, 0.55f, 2.6f, 1.0f),
                 band(3.2f, 0.10f, 2.2f, 0.30f, 24.0f, 0.7f, 4.1f, 1.0f));
        setWaves(s, 4, WaterWaveSpectrumModel::Jonswap, 1.35f, 0.38f, 0.30f,
                 28.0f, 0.45f, 0.35f, 0.90f, 11.0f, 220.0f, 900.0f);
        setShore(s, 1.0f, 2.6f, 0.52f, 0.9f, 0.45f, 0.65f, 8.0f, 0.4f, 0.65f);
        setOptics(s, glm::vec3(0.12f, 0.48f, 0.50f),
                  glm::vec3(0.03f, 0.20f, 0.32f),
                  glm::vec3(0.08f, 0.36f, 0.38f),
                  glm::vec3(0.32f, 0.10f, 0.085f), 6.0f, 0.35f, 0.18f, 0.10f,
                  18.0f, 0.66f, 1.333f, 0.02f, 0.09f, 0.03f);
        setFoam(s, 0.55f, 0.42f, 0.75f, 1.0f, 0.25f, 1.15f, 0.35f,
                1.0f / 420.0f, 0.92f);
        setSurface(s, 0.45f, 1.1f, 0.07f, 1.05f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 1.2f, 0.15f, 1.0f, 1.1f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::CalmLake:
        setBands(s, band(18.0f, 1.0f, 5.3f, 0.35f, 0.0f, 0.22f, 0.0f, 0.8f),
                 band(6.0f, 0.32f, 3.0f, 0.30f, 18.0f, 0.4f, 1.2f, 0.9f),
                 band(1.8f, 0.10f, 1.65f, 0.25f, -22.0f, 0.55f, 2.4f, 1.0f),
                 band(0.5f, 0.04f, 0.88f, 0.20f, 30.0f, 0.7f, 3.6f, 1.0f));
        setWaves(s, 3, WaterWaveSpectrumModel::PiersonMoskowitz, 0.16f, 0.22f,
                 0.18f, 40.0f, 0.30f, 0.25f, 0.65f, 9.0f, 260.0f, 1100.0f);
        setShore(s, 0.55f, 1.0f, 0.38f, 0.35f, 0.12f, 0.35f, 6.0f, 0.15f, 0.35f);
        setOptics(s, glm::vec3(0.06f, 0.30f, 0.32f),
                  glm::vec3(0.015f, 0.10f, 0.14f),
                  glm::vec3(0.05f, 0.22f, 0.25f),
                  glm::vec3(0.42f, 0.16f, 0.10f), 8.0f, 0.30f, 0.10f, 0.06f,
                  26.0f, 0.82f, 1.333f, 0.02f, 0.02f, 0.01f);
        setFoam(s, 0.72f, 0.10f, 0.25f, 0.65f, 0.05f, 0.9f, 0.05f,
                1.0f / 640.0f, 0.75f);
        setSurface(s, 0.10f, 1.25f, 0.02f, 0.85f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 0.8f, 0.02f, 0.6f, 0.6f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::WindyLake:
        setBands(s, band(22.0f, 1.0f, 5.8f, 0.50f, 0.0f, 0.34f, 0.0f, 1.0f),
                 band(7.5f, 0.45f, 3.4f, 0.42f, 16.0f, 0.5f, 1.3f, 1.0f),
                 band(2.4f, 0.18f, 1.93f, 0.32f, -24.0f, 0.62f, 2.5f, 1.0f),
                 band(0.7f, 0.07f, 1.05f, 0.22f, 32.0f, 0.75f, 3.8f, 1.0f));
        setWaves(s, 4, WaterWaveSpectrumModel::Jonswap, 0.42f, 0.42f, 0.32f,
                 36.0f, 0.50f, 0.45f, 0.95f, 10.0f, 230.0f, 950.0f);
        setShore(s, 0.75f, 1.6f, 0.46f, 0.55f, 0.22f, 0.5f, 6.5f, 0.35f, 0.5f);
        setOptics(s, glm::vec3(0.05f, 0.27f, 0.30f),
                  glm::vec3(0.015f, 0.085f, 0.13f),
                  glm::vec3(0.05f, 0.20f, 0.23f),
                  glm::vec3(0.40f, 0.15f, 0.10f), 8.0f, 0.30f, 0.14f, 0.08f,
                  22.0f, 0.78f, 1.333f, 0.02f, 0.06f, 0.02f);
        setFoam(s, 0.58f, 0.35f, 0.40f, 0.8f, 0.08f, 1.05f, 0.08f,
                1.0f / 560.0f, 0.85f);
        setSurface(s, 0.18f, 1.15f, 0.06f, 1.0f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 1.0f, 0.05f, 1.15f, 1.3f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::OpenOcean:
        setBands(s, band(180.0f, 1.0f, 16.8f, 0.72f, 0.0f, 0.30f, 0.0f, 1.0f),
                 band(65.0f, 0.48f, 10.1f, 0.60f, 10.0f, 0.45f, 1.2f, 1.0f),
                 band(22.0f, 0.24f, 5.9f, 0.48f, -18.0f, 0.58f, 2.3f, 1.0f),
                 band(6.0f, 0.10f, 3.0f, 0.34f, 27.0f, 0.72f, 3.5f, 1.0f));
        setWaves(s, 4, WaterWaveSpectrumModel::PiersonMoskowitz, 2.8f, 0.38f,
                 0.38f, 32.0f, 0.55f, 0.40f, 0.92f, 12.0f, 320.0f, 1500.0f);
        setShore(s, 1.0f, 4.0f, 0.58f, 0.75f, 0.7f, 0.75f, 10.0f, 0.5f, 0.75f);
        setOptics(s, glm::vec3(0.04f, 0.30f, 0.42f),
                  glm::vec3(0.012f, 0.075f, 0.16f),
                  glm::vec3(0.035f, 0.16f, 0.26f),
                  glm::vec3(0.36f, 0.09f, 0.055f), 8.0f, 0.30f, 0.08f, 0.04f,
                  35.0f, 0.72f, 1.333f, 0.02f, 0.10f, 0.03f);
        setFoam(s, 0.56f, 0.55f, 0.70f, 0.9f, 0.15f, 1.15f, 0.4f,
                1.0f / 360.0f, 0.90f);
        setSurface(s, 0.55f, 0.9f, 0.08f, 1.15f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 1.2f, 0.18f, 1.1f, 1.2f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::CalmSea:
        setBands(s, band(60.0f, 1.0f, 9.7f, 0.46f, 0.0f, 0.28f, 0.0f, 0.9f),
                 band(22.0f, 0.35f, 5.9f, 0.40f, 14.0f, 0.42f, 1.3f, 0.9f),
                 band(7.0f, 0.14f, 3.3f, 0.32f, -20.0f, 0.55f, 2.5f, 1.0f),
                 band(2.0f, 0.05f, 1.76f, 0.22f, 30.0f, 0.7f, 3.7f, 1.0f));
        setWaves(s, 3, WaterWaveSpectrumModel::Jonswap, 0.55f, 0.30f, 0.24f,
                 34.0f, 0.38f, 0.30f, 0.80f, 10.0f, 260.0f, 1100.0f);
        setShore(s, 0.8f, 1.8f, 0.44f, 0.55f, 0.25f, 0.45f, 7.5f, 0.25f, 0.45f);
        setOptics(s, glm::vec3(0.07f, 0.40f, 0.47f),
                  glm::vec3(0.025f, 0.15f, 0.28f),
                  glm::vec3(0.06f, 0.28f, 0.32f),
                  glm::vec3(0.34f, 0.11f, 0.08f), 7.0f, 0.32f, 0.10f, 0.05f,
                  28.0f, 0.78f, 1.333f, 0.02f, 0.03f, 0.015f);
        setFoam(s, 0.66f, 0.18f, 0.35f, 0.75f, 0.08f, 0.95f, 0.08f,
                1.0f / 600.0f, 0.80f);
        setSurface(s, 0.22f, 1.15f, 0.03f, 0.9f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 0.9f, 0.05f, 0.75f, 0.75f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::RoughSea:
        setBands(s, band(130.0f, 1.0f, 14.3f, 0.70f, 0.0f, 0.38f, 0.0f, 1.0f),
                 band(48.0f, 0.55f, 8.7f, 0.58f, 12.0f, 0.50f, 1.1f, 1.0f),
                 band(16.0f, 0.30f, 5.0f, 0.46f, -16.0f, 0.62f, 2.2f, 1.0f),
                 band(4.5f, 0.14f, 2.6f, 0.34f, 26.0f, 0.75f, 3.4f, 1.0f));
        setWaves(s, 4, WaterWaveSpectrumModel::Jonswap, 2.0f, 0.46f, 0.42f,
                 30.0f, 0.60f, 0.50f, 0.98f, 12.0f, 260.0f, 1200.0f);
        setShore(s, 1.0f, 3.4f, 0.55f, 0.85f, 0.55f, 0.7f, 9.0f, 0.5f, 0.7f);
        setOptics(s, glm::vec3(0.05f, 0.30f, 0.38f),
                  glm::vec3(0.018f, 0.10f, 0.18f),
                  glm::vec3(0.05f, 0.20f, 0.26f),
                  glm::vec3(0.36f, 0.10f, 0.075f), 7.0f, 0.32f, 0.16f, 0.08f,
                  24.0f, 0.68f, 1.333f, 0.02f, 0.14f, 0.04f);
        setFoam(s, 0.50f, 0.70f, 0.85f, 0.95f, 0.22f, 1.25f, 0.55f,
                1.0f / 300.0f, 0.95f);
        setSurface(s, 0.65f, 0.95f, 0.12f, 1.2f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 1.4f, 0.30f, 1.35f, 1.5f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::StormySea:
        setBands(s, band(190.0f, 1.0f, 17.2f, 0.78f, 0.0f, 0.48f, 0.0f, 1.0f),
                 band(72.0f, 0.65f, 10.6f, 0.65f, 14.0f, 0.58f, 1.0f, 1.0f),
                 band(24.0f, 0.38f, 6.1f, 0.52f, -18.0f, 0.68f, 2.1f, 1.0f),
                 band(6.5f, 0.18f, 3.2f, 0.38f, 30.0f, 0.80f, 3.3f, 1.0f));
        setWaves(s, 4, WaterWaveSpectrumModel::Jonswap, 4.2f, 0.58f, 0.55f,
                 28.0f, 0.70f, 0.65f, 1.0f, 14.0f, 220.0f, 1100.0f);
        setShore(s, 1.0f, 5.0f, 0.48f, 0.9f, 0.9f, 0.85f, 10.5f, 0.65f, 0.85f);
        setOptics(s, glm::vec3(0.07f, 0.22f, 0.25f),
                  glm::vec3(0.025f, 0.085f, 0.12f),
                  glm::vec3(0.075f, 0.16f, 0.18f),
                  glm::vec3(0.42f, 0.15f, 0.12f), 6.0f, 0.40f, 0.38f, 0.20f,
                  12.0f, 0.55f, 1.333f, 0.02f, 0.22f, 0.06f);
        setFoam(s, 0.38f, 0.95f, 1.0f, 1.0f, 0.35f, 1.45f, 0.85f,
                1.0f / 220.0f, 1.0f);
        setSurface(s, 0.95f, 0.85f, 0.20f, 1.3f);
        setFlow(s, WaterFlowMode::Still, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        setWeather(s, 1.8f, 0.55f, 1.6f, 1.8f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        s.volumetricStrength = 0.22f;
        s.volumetricDensity = 0.12f;
        break;

    case WaterEnvironmentProfile::River:
        setBands(s, band(14.0f, 1.0f, 4.4f, 0.30f, 0.0f, 0.35f, 0.0f, 0.6f),
                 band(4.5f, 0.50f, 2.6f, 0.32f, 20.0f, 0.55f, 1.4f, 0.8f),
                 band(1.4f, 0.28f, 1.48f, 0.28f, -28.0f, 0.70f, 2.7f, 1.0f),
                 band(0.45f, 0.12f, 0.84f, 0.22f, 40.0f, 0.8f, 4.0f, 1.0f));
        setWaves(s, 3, WaterWaveSpectrumModel::Phillips, 0.22f, 0.40f, 0.25f,
                 45.0f, 0.35f, 0.45f, 0.45f, 10.0f, 160.0f, 650.0f);
        setShore(s, 0.45f, 0.9f, 0.40f, 0.35f, 0.10f, 0.5f, 5.0f, 0.35f, 0.35f);
        setOptics(s, glm::vec3(0.15f, 0.28f, 0.22f),
                  glm::vec3(0.08f, 0.16f, 0.11f),
                  glm::vec3(0.14f, 0.18f, 0.12f),
                  glm::vec3(0.50f, 0.24f, 0.15f), 3.5f, 0.55f, 0.42f, 0.22f,
                  6.0f, 0.92f, 1.333f, 0.02f, 0.06f, 0.02f);
        setFoam(s, 0.66f, 0.15f, 0.40f, 0.65f, 0.45f, 1.1f, 0.20f,
                1.0f / 140.0f, 0.82f);
        setSurface(s, 0.16f, 1.45f, 0.08f, 1.0f);
        setFlow(s, WaterFlowMode::River, 1.4f, 0.0f, 0.45f, 0.45f, 0.20f, 0.0f);
        setWeather(s, 1.0f, 0.10f, 0.65f, 0.70f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::MountainStream:
        setBands(s, band(5.0f, 1.0f, 2.8f, 0.32f, 0.0f, 0.45f, 0.0f, 0.5f),
                 band(1.8f, 0.58f, 1.68f, 0.34f, 24.0f, 0.62f, 1.3f, 0.8f),
                 band(0.65f, 0.32f, 1.0f, 0.30f, -32.0f, 0.75f, 2.6f, 1.0f),
                 band(0.20f, 0.16f, 0.56f, 0.24f, 44.0f, 0.85f, 3.9f, 1.0f));
        setWaves(s, 3, WaterWaveSpectrumModel::Phillips, 0.12f, 0.45f, 0.28f,
                 50.0f, 0.30f, 0.55f, 0.35f, 9.0f, 110.0f, 480.0f);
        setShore(s, 0.35f, 0.5f, 0.42f, 0.25f, 0.06f, 0.55f, 4.0f, 0.45f, 0.30f);
        setOptics(s, glm::vec3(0.09f, 0.36f, 0.36f),
                  glm::vec3(0.035f, 0.16f, 0.17f),
                  glm::vec3(0.08f, 0.22f, 0.20f),
                  glm::vec3(0.46f, 0.17f, 0.11f), 2.5f, 0.48f, 0.25f, 0.12f,
                  8.0f, 0.94f, 1.333f, 0.02f, 0.05f, 0.02f);
        setFoam(s, 0.60f, 0.20f, 0.55f, 0.55f, 0.70f, 1.25f, 0.35f,
                1.0f / 90.0f, 0.88f);
        setSurface(s, 0.10f, 1.8f, 0.09f, 1.15f);
        setFlow(s, WaterFlowMode::Rapids, 2.8f, 0.0f, 1.1f, 0.9f, 0.15f, 0.0f);
        setWeather(s, 1.1f, 0.20f, 0.45f, 0.55f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::Estuary:
        setBands(s, band(34.0f, 1.0f, 7.3f, 0.42f, 0.0f, 0.42f, 0.0f, 0.9f),
                 band(12.0f, 0.42f, 4.3f, 0.40f, 18.0f, 0.55f, 1.2f, 0.9f),
                 band(4.0f, 0.20f, 2.5f, 0.32f, -26.0f, 0.68f, 2.4f, 1.0f),
                 band(1.1f, 0.08f, 1.31f, 0.22f, 36.0f, 0.80f, 3.6f, 1.0f));
        setWaves(s, 3, WaterWaveSpectrumModel::Jonswap, 0.42f, 0.42f, 0.35f,
                 40.0f, 0.45f, 0.45f, 0.75f, 10.0f, 200.0f, 850.0f);
        setShore(s, 0.8f, 1.5f, 0.44f, 0.60f, 0.25f, 0.55f, 7.0f, 0.45f, 0.55f);
        setOptics(s, glm::vec3(0.13f, 0.32f, 0.27f),
                  glm::vec3(0.055f, 0.16f, 0.14f),
                  glm::vec3(0.10f, 0.20f, 0.16f),
                  glm::vec3(0.46f, 0.20f, 0.13f), 5.0f, 0.46f, 0.36f, 0.20f,
                  10.0f, 0.78f, 1.333f, 0.02f, 0.07f, 0.025f);
        setFoam(s, 0.58f, 0.32f, 0.55f, 0.85f, 0.40f, 1.15f, 0.25f,
                1.0f / 260.0f, 0.88f);
        setSurface(s, 0.24f, 1.25f, 0.08f, 1.0f);
        setFlow(s, WaterFlowMode::River, 0.85f, 0.0f, 0.55f, 0.35f, 0.45f, 0.0f);
        setWeather(s, 1.2f, 0.15f, 0.95f, 1.0f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::Lagoon:
        setBands(s, band(26.0f, 1.0f, 6.4f, 0.34f, 0.0f, 0.24f, 0.0f, 0.6f),
                 band(9.0f, 0.30f, 3.7f, 0.30f, 20.0f, 0.40f, 1.3f, 0.8f),
                 band(2.8f, 0.12f, 2.1f, 0.25f, -24.0f, 0.55f, 2.5f, 1.0f),
                 band(0.75f, 0.05f, 1.08f, 0.20f, 32.0f, 0.70f, 3.7f, 1.0f));
        setWaves(s, 3, WaterWaveSpectrumModel::PiersonMoskowitz, 0.22f, 0.26f,
                 0.20f, 38.0f, 0.30f, 0.30f, 0.60f, 9.0f, 200.0f, 800.0f);
        setShore(s, 0.85f, 1.1f, 0.36f, 0.45f, 0.16f, 0.60f, 7.0f, 0.25f, 0.45f);
        setOptics(s, glm::vec3(0.14f, 0.48f, 0.42f),
                  glm::vec3(0.045f, 0.24f, 0.22f),
                  glm::vec3(0.08f, 0.28f, 0.24f),
                  glm::vec3(0.40f, 0.15f, 0.10f), 4.5f, 0.38f, 0.22f, 0.12f,
                  14.0f, 0.88f, 1.333f, 0.02f, 0.03f, 0.015f);
        setFoam(s, 0.68f, 0.15f, 0.35f, 0.80f, 0.12f, 0.95f, 0.08f,
                1.0f / 420.0f, 0.80f);
        setSurface(s, 0.14f, 1.35f, 0.04f, 0.9f);
        setFlow(s, WaterFlowMode::River, 0.15f, 0.0f, 0.18f, 0.10f, 0.15f, 0.0f);
        setWeather(s, 0.9f, 0.06f, 0.70f, 0.70f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::Rapids:
        setBands(s, band(9.0f, 1.0f, 3.8f, 0.46f, 0.0f, 0.55f, 0.0f, 0.7f),
                 band(3.2f, 0.60f, 2.2f, 0.48f, 22.0f, 0.68f, 1.1f, 0.9f),
                 band(1.1f, 0.38f, 1.3f, 0.40f, -32.0f, 0.80f, 2.3f, 1.0f),
                 band(0.35f, 0.22f, 0.74f, 0.32f, 46.0f, 0.90f, 3.6f, 1.0f));
        setWaves(s, 4, WaterWaveSpectrumModel::Phillips, 0.32f, 0.55f, 0.40f,
                 48.0f, 0.30f, 0.60f, 0.50f, 9.0f, 130.0f, 560.0f);
        setShore(s, 0.45f, 0.7f, 0.48f, 0.30f, 0.10f, 0.65f, 4.5f, 0.55f, 0.35f);
        setOptics(s, glm::vec3(0.12f, 0.32f, 0.31f),
                  glm::vec3(0.05f, 0.15f, 0.15f),
                  glm::vec3(0.10f, 0.22f, 0.20f),
                  glm::vec3(0.48f, 0.20f, 0.13f), 3.0f, 0.50f, 0.30f, 0.16f,
                  7.0f, 0.90f, 1.333f, 0.02f, 0.07f, 0.025f);
        setFoam(s, 0.52f, 0.40f, 0.85f, 0.70f, 0.95f, 1.35f, 0.55f,
                1.0f / 100.0f, 0.95f);
        setSurface(s, 0.14f, 1.75f, 0.10f, 1.2f);
        setFlow(s, WaterFlowMode::Rapids, 3.6f, 0.0f, 1.45f, 1.25f, 0.18f, 0.6f);
        setWeather(s, 1.2f, 0.25f, 0.50f, 0.60f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;

    case WaterEnvironmentProfile::Waterfall:
        setBands(s, band(6.0f, 1.0f, 3.0f, 0.30f, 0.0f, 0.55f, 0.0f, 0.4f),
                 band(2.0f, 0.55f, 1.75f, 0.30f, 25.0f, 0.68f, 1.2f, 0.6f),
                 band(0.7f, 0.32f, 1.05f, 0.26f, -34.0f, 0.80f, 2.4f, 0.9f),
                 band(0.22f, 0.16f, 0.59f, 0.22f, 46.0f, 0.90f, 3.6f, 1.0f));
        setWaves(s, 3, WaterWaveSpectrumModel::Phillips, 0.28f, 0.55f, 0.35f,
                 50.0f, 0.25f, 0.55f, 0.45f, 9.0f, 120.0f, 520.0f);
        setShore(s, 0.40f, 0.8f, 0.45f, 0.25f, 0.12f, 0.6f, 4.0f, 0.5f, 0.45f);
        setOptics(s, glm::vec3(0.12f, 0.36f, 0.35f),
                  glm::vec3(0.05f, 0.18f, 0.18f),
                  glm::vec3(0.10f, 0.24f, 0.22f),
                  glm::vec3(0.44f, 0.17f, 0.12f), 3.0f, 0.48f, 0.22f, 0.18f,
                  8.0f, 0.84f, 1.333f, 0.02f, 0.06f, 0.02f);
        setFoam(s, 0.48f, 0.30f, 0.70f, 0.65f, 1.0f, 1.4f, 0.85f,
                1.0f / 80.0f, 1.0f);
        setSurface(s, 0.12f, 1.8f, 0.08f, 1.1f);
        setFlow(s, WaterFlowMode::Waterfall, 2.2f, 0.0f, 1.3f, 0.8f, 0.12f, 6.5f);
        setWeather(s, 1.1f, 0.35f, 0.45f, 0.55f);
        s.simulationQuality = 3;
        s.reflectionQuality = 2;
        s.refractionQuality = 2;
        break;
    }

    // Sub-profile characteristic modulation.
    switch (subProfile) {
    case WaterSubProfile::Default:
        break;
    case WaterSubProfile::Calm:
        s.waveAmplitude *= 0.45f;
        s.windWaveResponse *= 0.5f;
        s.foamWhitecapStrength *= 0.3f;
        s.surfaceRoughness *= 0.5f;
        s.flowTurbulence *= 0.5f;
        break;
    case WaterSubProfile::Rocky:
        s.flowObstacleInteraction += 0.8f;
        s.foamSplashStrength = std::min(1.0f, s.foamSplashStrength + 0.35f);
        s.shoreSecondaryWave = std::min(1.0f, s.shoreSecondaryWave + 0.2f);
        s.surfaceRoughness = std::min(1.0f, s.surfaceRoughness + 0.05f);
        s.turbidity = std::min(1.0f, s.turbidity + 0.05f);
        break;
    case WaterSubProfile::Sandy:
        s.shallowColor = glm::vec3(0.18f, 0.56f, 0.52f);
        s.shallowColorDepth *= 1.25f;
        s.transparency = std::min(1.0f, s.transparency + 0.06f);
        s.foamShoreStrength *= 1.15f;
        s.shoreBreakingSteepness *= 0.92f;
        s.shoreRunupHeight *= 1.25f;
        s.turbidity = std::min(1.0f, s.turbidity + 0.08f);
        break;
    case WaterSubProfile::Exposed:
        s.waveAmplitude *= 1.35f;
        s.windWaveResponse = std::min(1.0f, s.windWaveResponse + 0.1f);
        s.surfaceRoughness = std::min(1.0f, s.surfaceRoughness + 0.08f);
        s.foamWhitecapStrength = std::min(1.0f, s.foamWhitecapStrength * 1.4f);
        s.shoreBreakingDepth *= 1.2f;
        break;
    case WaterSubProfile::Sheltered:
        s.waveAmplitude *= 0.5f;
        s.windWaveResponse *= 0.6f;
        s.surfaceRoughness *= 0.7f;
        s.shoreBreakingDepth *= 0.75f;
        break;
    case WaterSubProfile::Breeze:
        s.waveAmplitude *= 0.7f;
        s.windWaveResponse *= 0.7f;
        s.foamWhitecapStrength *= 0.4f;
        break;
    case WaterSubProfile::Moderate:
        s.waveAmplitude *= 1.15f;
        s.windWaveResponse *= 0.95f;
        break;
    case WaterSubProfile::Strong:
        s.waveAmplitude *= 1.5f;
        s.windWaveResponse = std::min(1.0f, s.windWaveResponse + 0.05f);
        s.foamWhitecapStrength = std::min(1.0f, s.foamWhitecapStrength * 1.5f);
        s.waveDirectionalSpread *= 1.2f;
        s.surfaceRoughness = std::min(1.0f, s.surfaceRoughness + 0.08f);
        break;
    case WaterSubProfile::Mountain:
        s.shallowColor = glm::vec3(0.05f, 0.34f, 0.40f);
        s.waterColor = glm::vec3(0.012f, 0.09f, 0.15f);
        s.turbidity *= 0.6f;
        s.transparency = std::min(1.0f, s.transparency + 0.05f);
        s.surfaceRoughness = std::min(1.0f, s.surfaceRoughness + 0.03f);
        break;
    case WaterSubProfile::Reservoir:
        s.waveAmplitude *= 0.65f;
        s.windWaveResponse *= 0.7f;
        s.turbidity = std::min(1.0f, s.turbidity + 0.18f);
        s.waterColor = glm::mix(s.waterColor, glm::vec3(0.10f, 0.15f, 0.09f), 0.35f);
        s.shallowColor = glm::mix(s.shallowColor, glm::vec3(0.16f, 0.28f, 0.18f), 0.35f);
        s.shoreBreakingDepth *= 0.8f;
        break;
    case WaterSubProfile::Mediterranean:
        s.shallowColor = glm::vec3(0.12f, 0.56f, 0.60f);
        s.waterColor = glm::vec3(0.02f, 0.18f, 0.32f);
        s.transparency = std::min(1.0f, s.transparency + 0.06f);
        s.turbidity *= 0.4f;
        s.absorption = glm::vec3(0.30f, 0.09f, 0.06f);
        s.surfaceRoughness *= 0.75f;
        break;
    case WaterSubProfile::Atlantic:
        s.waveAmplitude *= 1.25f;
        s.turbidity = std::min(1.0f, s.turbidity + 0.08f);
        s.waterColor = glm::mix(s.waterColor, glm::vec3(0.02f, 0.10f, 0.16f), 0.35f);
        s.surfaceRoughness = std::min(1.0f, s.surfaceRoughness + 0.03f);
        s.foamWhitecapStrength = std::min(1.0f, s.foamWhitecapStrength + 0.08f);
        break;
    case WaterSubProfile::Inland:
        s.waveAmplitude *= 0.7f;
        s.windWaveResponse *= 0.75f;
        s.foamWhitecapStrength *= 0.5f;
        s.turbidity = std::min(1.0f, s.turbidity + 0.15f);
        s.surfaceRoughness *= 0.85f;
        break;
    case WaterSubProfile::Tropical:
        s.shallowColor = glm::vec3(0.16f, 0.66f, 0.62f);
        s.waterColor = glm::vec3(0.015f, 0.16f, 0.32f);
        s.shallowColorDepth *= 1.4f;
        s.transparency = std::min(1.0f, s.transparency + 0.10f);
        s.turbidity *= 0.25f;
        s.suspendedParticleDensity *= 0.5f;
        s.absorption = glm::vec3(0.26f, 0.07f, 0.05f);
        s.underwaterVisibility *= 1.5f;
        break;
    case WaterSubProfile::Cold:
        s.waterColor = glm::mix(s.waterColor, glm::vec3(0.04f, 0.10f, 0.14f), 0.4f);
        s.shallowColor = glm::mix(s.shallowColor, glm::vec3(0.10f, 0.26f, 0.30f), 0.4f);
        s.transparency = std::max(0.2f, s.transparency - 0.08f);
        s.waveAmplitude *= 1.1f;
        s.foamColor = glm::vec3(0.94f, 0.97f, 1.0f);
        break;
    case WaterSubProfile::Northern:
        s.waterColor = glm::mix(s.waterColor, glm::vec3(0.035f, 0.11f, 0.11f), 0.4f);
        s.shallowColor = glm::mix(s.shallowColor, glm::vec3(0.10f, 0.26f, 0.24f), 0.4f);
        s.waveAmplitude *= 1.25f;
        s.windRoughnessResponse *= 1.25f;
        s.turbidity = std::min(1.0f, s.turbidity + 0.1f);
        break;
    case WaterSubProfile::Fast:
        s.flowSpeed *= 1.6f;
        s.flowTurbulence *= 1.4f;
        s.foamTurbulenceStrength = std::min(1.0f, s.foamTurbulenceStrength + 0.3f);
        s.flowObstacleInteraction = std::min(2.0f, s.flowObstacleInteraction + 0.2f);
        break;
    case WaterSubProfile::Wide:
        s.flowTurbulence *= 0.6f;
        s.flowSpeed *= 0.9f;
        s.waveAmplitude *= 1.1f;
        s.turbidity = std::min(1.0f, s.turbidity + 0.05f);
        break;
    case WaterSubProfile::ShallowRocky:
        s.flowSpeed *= 1.2f;
        s.flowObstacleInteraction = std::min(2.0f, s.flowObstacleInteraction + 0.8f);
        s.transparency = std::min(1.0f, s.transparency + 0.08f);
        s.turbidity *= 0.8f;
        s.shoreSecondaryWave = std::min(1.0f, s.shoreSecondaryWave + 0.2f);
        s.foamSplashStrength = std::min(1.0f, s.foamSplashStrength + 0.2f);
        break;
    case WaterSubProfile::DeepSlow:
        s.flowSpeed *= 0.45f;
        s.flowTurbulence *= 0.5f;
        s.transparency = std::max(0.2f, s.transparency - 0.05f);
        s.waterColor = glm::mix(s.waterColor, glm::vec3(0.04f, 0.13f, 0.14f), 0.35f);
        s.waveAmplitude *= 0.8f;
        s.turbidity = std::min(1.0f, s.turbidity + 0.08f);
        break;
    case WaterSubProfile::Cascade:
        s.flowVerticalDrop *= 1.4f;
        s.flowTurbulence *= 1.3f;
        s.foamTurbulenceStrength = std::min(1.0f, s.foamTurbulenceStrength + 0.35f);
        s.foamSplashStrength = std::min(1.0f, s.foamSplashStrength + 0.25f);
        break;
    case WaterSubProfile::Plunge:
        s.flowVerticalDrop *= 1.1f;
        s.foamSplashStrength = std::min(1.0f, s.foamSplashStrength + 0.4f);
        s.foamTurbulenceStrength = std::min(1.0f, s.foamTurbulenceStrength + 0.25f);
        s.transparency = std::max(0.2f, s.transparency - 0.05f);
        break;
    }

    settings = s;
    settings.environmentProfile = profile;
    settings.subProfile = subProfile;
    clamp(settings);
}

void WaterProfiles::clamp(WaterSettings& s) {
    s.environmentProfile = waterEnvironmentProfileFromInt(
        static_cast<int>(s.environmentProfile));
    s.subProfile = waterSubProfileFromInt(static_cast<int>(s.subProfile));
    s.waveSpectrumModel = waterWaveSpectrumModelFromInt(
        static_cast<int>(s.waveSpectrumModel));
    s.flowMode = waterFlowModeFromInt(static_cast<int>(s.flowMode));

    s.refractionStrength = std::clamp(s.refractionStrength, 0.0f, 1.0f);
    s.fresnelPower = std::clamp(s.fresnelPower, 1.0f, 8.0f);
    s.transparency = std::clamp(s.transparency, 0.0f, 1.0f);
    s.depthFalloff = std::clamp(s.depthFalloff, 0.0f, 4.0f);
    s.waterColor = glm::clamp(s.waterColor, glm::vec3(0.0f), glm::vec3(1.0f));
    s.shallowColor = glm::clamp(s.shallowColor, glm::vec3(0.0f), glm::vec3(1.0f));
    s.scatteringColor = glm::clamp(s.scatteringColor, glm::vec3(0.0f), glm::vec3(4.0f));
    s.turbidityColor = glm::clamp(s.turbidityColor, glm::vec3(0.0f), glm::vec3(1.0f));
    s.tintShoreFadeDepth = std::clamp(s.tintShoreFadeDepth, 0.0f, 64.0f);
    s.noiseOctaves = std::clamp(s.noiseOctaves, 0, 8);
    s.noisePersistence = std::clamp(s.noisePersistence, 0.05f, 0.95f);
    s.noiseLacunarity = std::clamp(s.noiseLacunarity, 1.0f, 4.0f);
    s.noisePeriod = std::clamp(s.noisePeriod, 0.0f, 8192.0f);
    s.waterTint = std::clamp(s.waterTint, 0.0f, 1.0f);
    s.noiseTimeSpeed = std::clamp(s.noiseTimeSpeed, 0.0f, 20.0f);
    s.ior = std::clamp(s.ior, 1.0f, 1.8f);
    s.absorption = glm::clamp(s.absorption, glm::vec3(0.0f), glm::vec3(8.0f));
    s.absorptionScale = std::clamp(s.absorptionScale, 0.0f, 4.0f);
    s.maxThickness = std::clamp(s.maxThickness, 1.0f, 1024.0f);
    s.shoreFadeDepth = std::clamp(s.shoreFadeDepth, 0.0f, 64.0f);
    s.reflectionStrength = std::clamp(s.reflectionStrength, 0.0f, 1.0f);
    s.reflectionSkipWeight = std::clamp(s.reflectionSkipWeight, 0.0f, 1.0f);
    s.specularIntensity = std::clamp(s.specularIntensity, 0.0f, 10.0f);
    s.specularPower = std::clamp(s.specularPower, 2.0f, 2048.0f);
    s.glitterIntensity = std::clamp(s.glitterIntensity, 0.0f, 8.0f);
    s.blurRadius = std::clamp(s.blurRadius, 0.0f, 64.0f);
    s.blurDepthScale = std::clamp(s.blurDepthScale, 0.0f, 8.0f);
    s.tessNearDist = std::clamp(s.tessNearDist, 1.0f, 8192.0f);
    s.tessFarDist = std::max(s.tessNearDist + 1.0f, s.tessFarDist);
    s.tessMinLevel = std::clamp(s.tessMinLevel, 0.0f, 64.0f);
    s.tessMaxLevel = std::clamp(s.tessMaxLevel, s.tessMinLevel, 128.0f);
    s.tessNoiseInfluence = std::clamp(s.tessNoiseInfluence, 0.0f, 1.0f);
    s.causticColor = glm::max(s.causticColor, glm::vec3(0.0f));
    s.causticIntensity = std::clamp(s.causticIntensity, 0.0f, 8.0f);
    s.causticSoftness = std::clamp(s.causticSoftness, 0.02f, 1.0f);
    s.waveSpeed = std::clamp(s.waveSpeed, 0.0f, 120.0f);
    s.wavePeriod = std::clamp(s.wavePeriod, 0.25f, 8192.0f);
    s.waveAmplitude = std::clamp(s.waveAmplitude, 0.0f, 256.0f);
    s.waveSteepness = std::clamp(s.waveSteepness, 0.0f, 0.95f);
    s.waveCrestSharpness = std::clamp(s.waveCrestSharpness, 1.0f, 8.0f);
    s.rippleHeight = std::clamp(s.rippleHeight, 0.0f, 8.0f);
    s.shoreWaveFade = std::clamp(s.shoreWaveFade, 0.0f, 1024.0f);
    s.shoreWaveSlope = std::clamp(s.shoreWaveSlope, 0.0f, 1.0f);
    s.shoreWaveAngle = std::clamp(s.shoreWaveAngle, 0.0f, 360.0f);
    s.shoreGradientStep = std::clamp(s.shoreGradientStep, 0.0f, 128.0f);
    s.windWaveResponse = std::clamp(s.windWaveResponse, 0.0f, 1.0f);
    s.windWaveReference = std::clamp(s.windWaveReference, 0.5f, 80.0f);
    s.windWaveShallowBlend = std::clamp(s.windWaveShallowBlend, 0.0f, 2048.0f);

    s.waveComponentCount = std::clamp(s.waveComponentCount, 1, 4);
    for (WaterWaveBand& b : s.waveBands) {
        b.wavelength = std::clamp(b.wavelength, 0.05f, 8192.0f);
        b.amplitude = std::clamp(b.amplitude, 0.0f, 8.0f);
        b.speed = std::clamp(b.speed, -1.0f, 120.0f);
        b.steepness = std::clamp(b.steepness, 0.0f, 0.92f);
        b.directionOffsetDeg = std::clamp(b.directionOffsetDeg, -180.0f, 180.0f);
        b.spread = std::clamp(b.spread, 0.0f, 1.5708f);
        b.phase = std::clamp(b.phase, -1000.0f, 1000.0f);
        b.weight = std::clamp(b.weight, 0.0f, 2.0f);
    }
    s.waveDirectionalSpread = std::clamp(s.waveDirectionalSpread, 0.0f, 1.5708f);
    s.waveCrossSwellRatio = std::clamp(s.waveCrossSwellRatio, 0.0f, 1.0f);
    s.waveCrossSwellAngleDeg = std::clamp(s.waveCrossSwellAngleDeg, -180.0f, 180.0f);
    s.waveGrouping = std::clamp(s.waveGrouping, 0.0f, 1.0f);
    s.wavePhaseVariation = std::clamp(s.wavePhaseVariation, 0.0f, 1.0f);
    s.waveLodDistance = std::clamp(s.waveLodDistance, 1.0f, 16384.0f);
    s.waveLodFade = std::max(s.waveLodDistance + 1.0f, s.waveLodFade);
    s.waveWindDirectionInfluence = std::clamp(s.waveWindDirectionInfluence, 0.0f, 1.0f);
    s.waveWindSpreadInfluence = std::clamp(s.waveWindSpreadInfluence, 0.0f, 2.0f);

    s.shoreShoalingStrength = std::clamp(s.shoreShoalingStrength, 0.0f, 1.0f);
    s.shoreBreakingDepth = std::clamp(s.shoreBreakingDepth, 0.05f, 64.0f);
    s.shoreBreakingSteepness = std::clamp(s.shoreBreakingSteepness, 0.05f, 1.0f);
    s.shoreRefractionStrength = std::clamp(s.shoreRefractionStrength, 0.0f, 1.0f);
    s.shoreRunupHeight = std::clamp(s.shoreRunupHeight, 0.0f, 8.0f);
    s.shoreBackwashStrength = std::clamp(s.shoreBackwashStrength, 0.0f, 1.0f);
    s.shoreSwashPeriod = std::clamp(s.shoreSwashPeriod, 0.5f, 120.0f);
    s.shoreSecondaryWave = std::clamp(s.shoreSecondaryWave, 0.0f, 1.0f);
    s.shoreWetSandFoam = std::clamp(s.shoreWetSandFoam, 0.0f, 1.0f);

    s.surfaceRippleScale = std::clamp(s.surfaceRippleScale, 0.05f, 16.0f);
    s.surfaceRippleIntensity = std::clamp(s.surfaceRippleIntensity, 0.0f, 4.0f);
    s.surfaceRoughness = std::clamp(s.surfaceRoughness, 0.0f, 1.0f);
    s.smallWaveDetail = std::clamp(s.smallWaveDetail, 0.0f, 3.0f);

    s.foamCrestThreshold = std::clamp(s.foamCrestThreshold, -1.0f, 1.0f);
    s.foamTrailPhase = std::clamp(s.foamTrailPhase, 0.0f, 4.0f);
    s.foamDecay = std::clamp(s.foamDecay, 0.0f, 1.0f);
    s.foamColorAmount = std::clamp(s.foamColorAmount, 0.0f, 1.0f);
    s.foamNoisePeriod = std::clamp(s.foamNoisePeriod, 0.1f, 8192.0f);
    s.foamNoiseSpeed = std::clamp(s.foamNoiseSpeed, 0.0f, 10.0f);
    s.foamNoiseAmount = std::clamp(s.foamNoiseAmount, 0.0f, 1.0f);
    s.foamContactWidth = std::clamp(s.foamContactWidth, 0.01f, 256.0f);
    s.foamContactAmount = std::clamp(s.foamContactAmount, 0.0f, 1.0f);
    s.foamContactAlpha = std::clamp(s.foamContactAlpha, 0.0f, 1.0f);
    s.foamContactFloor = std::clamp(s.foamContactFloor, 0.0f, 1.0f);
    s.foamMaskFloor = std::clamp(s.foamMaskFloor, 0.0f, 1.0f);
    s.foamEdge = std::clamp(s.foamEdge, 0.0f, 1.0f);
    s.foamCoverage = std::clamp(s.foamCoverage, 0.0f, 1.0f);
    s.foamDiffuseFloor = std::clamp(s.foamDiffuseFloor, 0.0f, 1.0f);
    s.foamAmbient = std::clamp(s.foamAmbient, 0.0f, 2.0f);
    s.foamColor = glm::max(s.foamColor, glm::vec3(0.0f));
    s.foamWhitecapThreshold = std::clamp(s.foamWhitecapThreshold, 0.0f, 1.0f);
    s.foamWhitecapStrength = std::clamp(s.foamWhitecapStrength, 0.0f, 1.0f);
    s.foamBreakingStrength = std::clamp(s.foamBreakingStrength, 0.0f, 1.0f);
    s.foamShoreStrength = std::clamp(s.foamShoreStrength, 0.0f, 2.0f);
    s.foamTurbulenceStrength = std::clamp(s.foamTurbulenceStrength, 0.0f, 1.0f);
    s.foamSpread = std::clamp(s.foamSpread, 0.1f, 4.0f);
    s.foamSplashStrength = std::clamp(s.foamSplashStrength, 0.0f, 1.0f);

    s.shallowColorDepth = std::clamp(s.shallowColorDepth, 0.0f, 128.0f);
    s.scatteringScale = std::clamp(s.scatteringScale, 0.0f, 4.0f);
    s.turbidity = std::clamp(s.turbidity, 0.0f, 1.0f);
    s.suspendedParticleDensity = std::clamp(s.suspendedParticleDensity, 0.0f, 8.0f);
    s.underwaterVisibility = std::clamp(s.underwaterVisibility, 0.0f, 1024.0f);
    s.fresnelF0 = std::clamp(s.fresnelF0, 0.0f, 0.25f);
    s.reflectionRoughness = std::clamp(s.reflectionRoughness, 0.0f, 1.0f);
    s.refractionRoughness = std::clamp(s.refractionRoughness, 0.0f, 1.0f);
    s.causticDepthScale = std::clamp(s.causticDepthScale, 0.0f, 4.0f);
    s.causticSpeed = std::clamp(s.causticSpeed, 0.0f, 8.0f);

    s.rainResponse = std::clamp(s.rainResponse, 0.0f, 4.0f);
    s.rainSplashStrength = std::clamp(s.rainSplashStrength, 0.0f, 1.0f);
    s.windRoughnessResponse = std::clamp(s.windRoughnessResponse, 0.0f, 3.0f);
    s.windWhitecapResponse = std::clamp(s.windWhitecapResponse, 0.0f, 3.0f);

    s.flowSpeed = std::clamp(s.flowSpeed, 0.0f, 40.0f);
    s.flowDirectionDeg = std::fmod(s.flowDirectionDeg, 360.0f);
    if (s.flowDirectionDeg < 0.0f) s.flowDirectionDeg += 360.0f;
    s.flowTurbulence = std::clamp(s.flowTurbulence, 0.0f, 4.0f);
    s.flowObstacleInteraction = std::clamp(s.flowObstacleInteraction, 0.0f, 4.0f);
    s.flowSediment = std::clamp(s.flowSediment, 0.0f, 1.0f);
    s.flowVerticalDrop = std::clamp(s.flowVerticalDrop, 0.0f, 40.0f);

    s.volumetricStrength = std::clamp(s.volumetricStrength, 0.0f, 4.0f);
    s.volumetricDensity = std::clamp(s.volumetricDensity, 0.0f, 4.0f);
    s.volumetricPhaseG = std::clamp(s.volumetricPhaseG, -0.95f, 0.95f);
    s.volumetricColor = glm::max(s.volumetricColor, glm::vec3(0.0f));

    s.simulationQuality = std::clamp(s.simulationQuality, 0, 3);
    s.reflectionQuality = std::clamp(s.reflectionQuality, 0, 2);
    s.refractionQuality = std::clamp(s.refractionQuality, 0, 2);
}

const char* WaterProfiles::summary(WaterEnvironmentProfile profile) {
    switch (profile) {
    case WaterEnvironmentProfile::Custom:
        return "Custom per-layer water parameters (legacy defaults preserved)";
    case WaterEnvironmentProfile::Coastal:
        return "Coastal: shoaling/breaking swell, turquoise shallows, shoreline swash";
    case WaterEnvironmentProfile::CalmLake:
        return "Calm lake: short low waves, clear dark water, stable mirror reflections";
    case WaterEnvironmentProfile::WindyLake:
        return "Windy lake: choppy multi-band waves, whitecaps, higher roughness";
    case WaterEnvironmentProfile::OpenOcean:
        return "Open ocean: long swell + cross swell, deep blue optics, whitecaps";
    case WaterEnvironmentProfile::CalmSea:
        return "Calm sea: gentle clear swell, transparent shallows, soft foam";
    case WaterEnvironmentProfile::RoughSea:
        return "Rough sea: steep multi-band waves, frequent whitecaps, strong surf";
    case WaterEnvironmentProfile::StormySea:
        return "Stormy sea: large storm swell, heavy whitewater, turbid grey water";
    case WaterEnvironmentProfile::River:
        return "River: dominant current, sediment turbidity, rock interaction foam";
    case WaterEnvironmentProfile::MountainStream:
        return "Mountain stream: fast shallow clear water, rapids/obstacle turbulence";
    case WaterEnvironmentProfile::Estuary:
        return "Estuary: blended tidal waves and current, sediment, gentle surf";
    case WaterEnvironmentProfile::Lagoon:
        return "Sheltered lagoon: calm clear shallow water, weak tidal flow";
    case WaterEnvironmentProfile::Rapids:
        return "Rapids: steep fast turbulent flow, strong localized whitewater";
    case WaterEnvironmentProfile::Waterfall:
        return "Waterfall: steep vertical sheet flow with splash and plunge foam";
    }
    return "Water environment profile";
}
