#include "src/render/passes/water/WaterParamsPacking.hpp"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace {

float periodToScale(float period) {
    return period > 0.0f ? 1.0f / period : 0.0f;
}

glm::vec2 directionXZ(float degrees) {
    const float radians = glm::radians(degrees);
    return glm::vec2(std::sin(radians), std::cos(radians));
}

} // namespace

WaterParams WaterParamsPacking::pack(const WaterSettings& p) {
    WaterParams gpu{};
    gpu.params1 = glm::vec4(p.refractionStrength, p.fresnelPower, p.transparency,
                            p.reflectionStrength);
    gpu.params2 = glm::vec4(p.waterTint, p.noisePeriod,
                            static_cast<float>(p.noiseOctaves), p.noisePersistence);
    gpu.params3 = glm::vec4(p.noiseTimeSpeed, p.noiseLacunarity,
                            p.specularIntensity, p.specularPower);
    gpu.glitterParams = glm::vec4(p.glitterIntensity, 0.0f, 0.0f, 0.0f);
    gpu.blurParams = glm::vec4(p.enableBlur ? 1.0f : 0.0f, p.blurRadius,
                               p.blurDepthScale, 0.0f);
    gpu.waveParams = glm::vec4(p.tessNoiseInfluence, 0.0f, p.waveAmplitude,
                               p.depthFalloff);
    gpu.reserved1 = glm::vec4(p.enableReflection ? 1.0f : 0.0f,
                              p.enableRefraction ? 1.0f : 0.0f, 0.0f, 0.0f);
    gpu.reserved2 = glm::vec4(std::clamp(p.reflectionSkipWeight, 0.0f, 1.0f),
                              0.0f, 0.0f, p.uniformReflection ? 1.0f : 0.0f);
    gpu.reserved3 = glm::vec4(0.0f);
    gpu.tessParams = glm::vec4(p.tessNearDist, p.tessFarDist, p.tessMinLevel,
                               p.tessMaxLevel);
    gpu.causticColor = glm::vec4(p.causticColor, 0.0f);
    gpu.causticParams = glm::vec4(p.causticSoftness, p.causticIntensity, 0.0f,
                                  0.0f);
    gpu.causticExtraParams = glm::vec4(0.0f);
    gpu.absorptionParams = glm::vec4(p.absorption, p.absorptionScale);
    gpu.refractionParams = glm::vec4(p.ior, p.maxThickness, p.shoreFadeDepth, 0.0f);
    gpu.waveToggles = glm::vec4(p.enableWaves ? 1.0f : 0.0f,
                                p.enableFoam ? 1.0f : 0.0f,
                                p.enableVolumetric ? 1.0f : 0.0f, 0.0f);

    const glm::vec2 shoreDir = directionXZ(p.shoreWaveAngle);
    gpu.waveZones = glm::vec4(p.shoreBreakingDepth * 2.0f, p.shoreBreakingDepth,
                              p.shoreBreakingDepth * 0.45f, 0.0f);
    gpu.waveDirection = glm::vec4(shoreDir.x, shoreDir.y, 0.0f, 0.0f);
    gpu.waveShape = glm::vec4(p.shoreWaveSlope, p.waveCrestSharpness, 0.0f, 0.0f);
    gpu.waveShoal = glm::vec4(p.shoreShoalingStrength * 0.5f,
                              p.shoreBreakingSteepness, p.waveSteepness, 0.0f);
    gpu.waveComponent1 = glm::vec4(p.wavePeriod, p.waveSpeed, 1.0f, 0.0f);
    gpu.waveComponent2 = glm::vec4(0.0f);
    gpu.waveBreaker = glm::vec4(p.windWaveResponse, p.windWaveReference,
                                p.windWaveShallowBlend, 0.0f);
    gpu.waveCurl = glm::vec4(p.rippleHeight, 0.0f, 0.0f, 0.0f);
    gpu.waveWarp = glm::vec4(0.0f, 0.0f, 0.0f, p.shoreGradientStep);
    // Depth fade stays in metres; convertPeriodsToScales no longer inverts it.
    gpu.waveMask = glm::vec4(p.shoreWaveFade, 0.0f, 0.0f, 0.0f);
    gpu.foamParams = glm::vec4(p.foamCrestThreshold, p.foamTrailPhase,
                               p.foamDecay, p.foamColorAmount);
    gpu.foamNoise = glm::vec4(p.foamNoisePeriod, p.foamNoiseSpeed,
                              p.foamNoiseAmount, 0.0f);
    gpu.foamExtra = glm::vec4(p.foamMaskFloor, p.foamDiffuseFloor, p.foamAmbient,
                              0.0f);
    gpu.foamContact = glm::vec4(p.foamContactWidth, p.foamContactAmount,
                                p.foamContactAlpha, p.foamContactFloor);
    gpu.foamShape = glm::vec4(p.foamEdge, p.foamCoverage, 0.0f, 0.0f);
    gpu.foamColor = glm::vec4(p.foamColor, 0.0f);
    gpu.volumetricParams = glm::vec4(p.volumetricStrength, p.volumetricDensity,
                                     p.volumetricPhaseG, 0.0f);
    gpu.volumetricColor = glm::vec4(p.volumetricColor, 0.0f);
    gpu.regionShoreColor = glm::vec4(p.waterColor, 0.0f);
    gpu.regionShallowColor = glm::vec4(p.shallowColor, 0.0f);
    gpu.regionBreakerColor = glm::vec4(0.0f);
    gpu.regionShoalColor = glm::vec4(0.0f);
    gpu.regionDeepColor = glm::vec4(0.0f);
    gpu.regionTintParams = glm::vec4(0.0f, p.tintShoreFadeDepth, 0.0f, 0.0f);
    gpu.musicAudio1 = glm::vec4(0.0f);
    gpu.musicAudio2 = glm::vec4(0.0f);

    // ── Overhaul fields ───────────────────────────────────────────────────
    gpu.profileInfo = glm::vec4(
        static_cast<float>(static_cast<uint32_t>(p.environmentProfile)),
        static_cast<float>(static_cast<uint32_t>(p.subProfile)),
        static_cast<float>(static_cast<uint32_t>(p.flowMode)),
        static_cast<float>(std::clamp(p.simulationQuality, 0, 3)));
    const glm::vec2 flowDir = directionXZ(p.flowDirectionDeg);
    gpu.flowParams = glm::vec4(flowDir.x, flowDir.y, p.flowSpeed, p.flowTurbulence);
    gpu.flowParams2 = glm::vec4(p.flowObstacleInteraction, p.flowSediment,
                                p.flowVerticalDrop,
                                p.deriveFlowFromTerrain ? 1.0f : 0.0f);
    gpu.waveProfile = glm::vec4(
        static_cast<float>(static_cast<uint32_t>(p.waveSpectrumModel)),
        static_cast<float>(std::clamp(p.waveComponentCount, 1, 4)),
        p.waveDirectionalSpread, p.waveCrossSwellRatio);
    gpu.waveProfile2 = glm::vec4(glm::radians(p.waveCrossSwellAngleDeg),
                                 p.waveGrouping, p.wavePhaseVariation,
                                 p.waveLodDistance);
    gpu.waveProfile3 = glm::vec4(p.waveLodFade, p.waveWindDirectionInfluence,
                                 p.waveWindSpreadInfluence, p.waveAmplitude);
    for (int i = 0; i < 4; ++i) {
        const WaterWaveBand& b = p.waveBands[static_cast<size_t>(i)];
        gpu.waveBandsA[i] = glm::vec4(b.wavelength, b.amplitude, b.speed,
                                      b.steepness);
        gpu.waveBandsB[i] = glm::vec4(glm::radians(b.directionOffsetDeg),
                                      b.spread, b.phase, b.weight);
    }
    gpu.shoreParams = glm::vec4(p.shoreShoalingStrength, p.shoreBreakingDepth,
                                p.shoreBreakingSteepness,
                                p.shoreRefractionStrength);
    gpu.shoreParams2 = glm::vec4(p.shoreRunupHeight, p.shoreBackwashStrength,
                                 p.shoreSwashPeriod, p.shoreSecondaryWave);
    gpu.shoreParams3 = glm::vec4(p.shoreWetSandFoam, p.foamShoreStrength, 0.0f,
                                 0.0f);
    gpu.surfaceParams = glm::vec4(p.surfaceRippleScale, p.surfaceRippleIntensity,
                                  p.surfaceRoughness, p.smallWaveDetail);
    gpu.foamProfile = glm::vec4(p.foamWhitecapThreshold, p.foamWhitecapStrength,
                                p.foamBreakingStrength, p.foamTurbulenceStrength);
    gpu.foamProfile2 = glm::vec4(p.foamSpread, p.foamSplashStrength, 0.0f, 0.0f);
    gpu.opticsParams = glm::vec4(p.turbidity, p.suspendedParticleDensity,
                                 p.underwaterVisibility, p.scatteringScale);
    gpu.opticsColor = glm::vec4(p.shallowColor, p.shallowColorDepth);
    gpu.opticsScatter = glm::vec4(p.scatteringColor, p.fresnelF0);
    gpu.opticsRoughness = glm::vec4(p.reflectionRoughness, p.refractionRoughness,
                                    p.causticDepthScale, p.causticSpeed);
    gpu.opticsTurbidityColor = glm::vec4(p.turbidityColor, 0.0f);
    gpu.weatherResponse = glm::vec4(p.rainResponse, p.rainSplashStrength,
                                    p.windRoughnessResponse,
                                    p.windWhitecapResponse);
    gpu.qualityParams = glm::vec4(std::clamp(p.reflectionQuality, 0, 2),
                                  std::clamp(p.refractionQuality, 0, 2),
                                  0.0f, 0.0f);
    return gpu;
}

void WaterParamsPacking::convertPeriodsToScales(WaterParams& gpu) {
    static const WaterSettings kRef{};
    // Legacy single-band wavelength ratio: amplitude follows wavelength at
    // constant steepness (existing behaviour).
    if (kRef.wavePeriod > 0.0f && gpu.waveComponent1.x > 0.0f)
        gpu.waveComponent1.z *= gpu.waveComponent1.x / kRef.wavePeriod;

    gpu.params2.y = periodToScale(gpu.params2.y);       // noise period -> scale
    gpu.waveComponent1.x = periodToScale(gpu.waveComponent1.x);
    gpu.waveComponent2.x = periodToScale(gpu.waveComponent2.x);
    gpu.foamNoise.x = periodToScale(gpu.foamNoise.x);   // foam noise period -> scale
    // waveMask.x is shoreWaveFade in metres: keep as authored. Legacy code
    // inverted it as a period, turning 40 m into 0.025 m.
}
