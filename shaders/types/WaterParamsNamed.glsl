#ifndef WATER_PARAMS_NAMED_GLSL
#define WATER_PARAMS_NAMED_GLSL

#include "../ssbo/WaterParams.glsl"

// Extracted from shaders/includes/SceneBindings.glsl (single-struct GLSL type).

// ── Named view over the packed WaterParams. ───────────────────────────
// Same data, descriptive names: the packed wave-mask threshold reads as
// `wp.waveMaskThreshold`, the foam-noise period scale as
// `wp.foamNoisePeriodScale`, and so on for every component. Built once where the params are obtained (the
// SSBO array itself stays packed, so the layout is untouched), then passed to
// the helpers BY VALUE - the compiler keeps it in registers and drops every
// field a call site does not read.
//
// Fields ending in `Scale` are spatial scales, i.e. 1/period: the CPU converts
// the authored periods once at the upload boundary (waterGpuPeriodsToScales).
struct WaterParamsNamed {
    float refractionStrength;
    float fresnelPower;
    float transparency;
    float reflectionStrength;
    float waterTint;
    float noiseScale;
    float noiseOctaves;
    float noisePersistence;
    float noiseTimeSpeed;
    float noiseLacunarity;
    float specularIntensity;
    float specularPower;
    float glitterIntensity;
    bool enableBlur;
    float blurRadius;
    float blurDepthScale;
    float tessNoiseInfluence;
    float bumpAmplitude;
    float depthFalloff;
    bool enableReflection;
    bool enableRefraction;
    bool uniformReflection;
    // R4 gate: the reflection lobe is skipped when its composed mirror weight
    // (Fresnel/strength mix) is below this value.
    float reflectionSkipWeight;
    float tessNearDist;
    float tessFarDist;
    float tessMinLevel;
    float tessMaxLevel;
    vec3 causticColor;
    float causticSoftness;
    float causticIntensity;
    vec3 absorption;
    float absorptionScale;
    float waterIor;
    float maxThickness;
    float shoreFadeDepth;
    bool enableWaves;
    bool enableFoam;
    bool enableVolumetric;
    vec2 waveDirection;
    float breakerWidth;
    float wavePeriodScale;
    float shoreWaveFade;
    float shoreWaveSlope;
    float waveSteepness;
    float waveCrestSharpness;
    float rippleHeight;
    // Wind-wave drive (shared fBm wind field): response 0..1, reference speed
    // (m/s) at which the response saturates, and the shallow-water direction
    // blend depth (m; 0 = derive from shoreWaveFade).
    float windWaveResponse;
    float windWaveReference;
    float windWaveShallow;
    vec3 waterColor;
    float waveSpeed;
    float waveAmplitude;
    float shoreGradientStep;
    float foamCrestThreshold;
    float foamTrailPhase;
    float foamDecay;
    float foamColorAmount;
    float foamNoisePeriodScale;
    float foamNoiseSpeed;
    float foamNoiseAmount;
    float foamMaskFloor;
    float foamDiffuseFloor;
    float foamAmbient;
    float foamContactWidth;
    float foamContactAmount;
    float foamContactAlpha;
    float foamContactFloor;
    float foamEdge;
    float foamCoverage;
    vec3 foamColor;
    float volumetricStrength;
    float volumetricDensity;
    float volumetricPhaseG;
    vec3 volumetricColor;
    float tintShoreFadeDepth;
    // Music-reactive audio input (MusicWidget analysis, per-frame upload).
    float audioAmplitude;
    float bassEnergy;
    float midEnergy;
    float highEnergy;
    float beatIntensity;
    bool musicReactive;

    // ── Water rendering overhaul named view ────────────────────────────────
    int environmentProfile;
    int subProfile;
    int flowMode;
    int simulationQuality;
    vec2 flowDirection;
    float flowSpeed;
    float flowTurbulence;
    float flowObstacleInteraction;
    float flowSediment;
    float flowVerticalDrop;
    bool deriveFlowFromTerrain;
    int waveSpectrumModel;
    int waveComponentCount;
    float waveDirectionalSpread;
    float waveCrossSwellRatio;
    float waveCrossSwellAngle;
    float waveGrouping;
    float wavePhaseVariation;
    float waveLodDistance;
    float waveLodFade;
    float waveWindDirectionInfluence;
    float waveWindSpreadInfluence;
    float waveAmplitudeMeters;
    float waveBandWavelength[4];
    float waveBandAmplitude[4];
    float waveBandSpeed[4];
    float waveBandSteepness[4];
    float waveBandDirectionOffset[4];
    float waveBandSpread[4];
    float waveBandPhase[4];
    float waveBandWeight[4];
    float shoreShoalingStrength;
    float shoreBreakingDepth;
    float shoreBreakingSteepness;
    float shoreRefractionStrength;
    float shoreRunupHeight;
    float shoreBackwashStrength;
    float shoreSwashPeriod;
    float shoreSecondaryWave;
    float shoreWetSandFoam;
    float shoreFoamStrength;
    float surfaceRippleScale;
    float surfaceRippleIntensity;
    float surfaceRoughness;
    float smallWaveDetail;
    float foamWhitecapThreshold;
    float foamWhitecapStrength;
    float foamBreakingStrength;
    float foamTurbulenceStrength;
    float foamSpread;
    float foamSplashStrength;
    float turbidity;
    float suspendedParticleDensity;
    float underwaterVisibility;
    float scatteringScale;
    vec3 shallowColor;
    float shallowColorDepth;
    vec3 scatteringColor;
    float fresnelF0;
    float reflectionRoughness;
    float refractionRoughness;
    float causticDepthScale;
    float causticSpeed;
    vec3 turbidityColor;
    float rainResponse;
    float rainSplashStrength;
    float windRoughnessResponse;
    float windWhitecapResponse;
    int reflectionQuality;
    int refractionQuality;
};

// Decode one packed WaterParams record into the named view. Lives here so
// shaders that do not include SceneBindings.glsl (the post-process atmospheric
// SDF pass, which binds the scene descriptor set at set 1) share the exact
// same field mapping.
WaterParamsNamed waterParamsNamed(WaterParams p) {
    WaterParamsNamed n;
    n.enableReflection = p.reserved1.x > 0.5;
    n.enableRefraction = p.reserved1.y > 0.5;
    n.uniformReflection = p.reserved2.w > 0.5;
    n.reflectionSkipWeight = max(p.reserved2.x, 0.0);
    n.enableBlur = p.blurParams.x > 0.5;
    n.enableWaves = p.waveToggles.x > 0.5;
    n.enableFoam = p.waveToggles.y > 0.5;
    n.enableVolumetric = p.waveToggles.z > 0.5;
    n.refractionStrength = p.params1.x;
    n.fresnelPower = p.params1.y;
    n.transparency = p.params1.z;
    n.reflectionStrength = p.params1.w;
    n.waterTint = p.params2.x;
    n.noiseScale = p.params2.y;
    n.noiseOctaves = p.params2.z;
    n.noisePersistence = p.params2.w;
    n.noiseTimeSpeed = p.params3.x;
    n.noiseLacunarity = p.params3.y;
    n.specularIntensity = p.params3.z;
    n.specularPower = p.params3.w;
    n.glitterIntensity = p.glitterParams.x;
    n.blurRadius = p.blurParams.y;
    n.blurDepthScale = p.blurParams.z;
    n.tessNoiseInfluence = p.waveParams.x;
    n.bumpAmplitude = p.waveParams.z;
    n.depthFalloff = p.waveParams.w;
    n.tessNearDist = p.tessParams.x;
    n.tessFarDist = p.tessParams.y;
    n.tessMinLevel = p.tessParams.z;
    n.tessMaxLevel = p.tessParams.w;
    n.causticColor = p.causticColor.rgb;
    n.causticSoftness = p.causticParams.x;
    n.causticIntensity = p.causticParams.y;
    n.absorption = p.absorptionParams.xyz;
    n.absorptionScale = p.absorptionParams.w;
    n.waterIor = p.refractionParams.x;
    n.maxThickness = p.refractionParams.y;
    n.shoreFadeDepth = p.refractionParams.z;
    n.waveDirection = p.waveDirection.xy;
    n.breakerWidth = p.waveShoal.w;
    n.wavePeriodScale = p.waveComponent1.x;
    n.shoreWaveFade = p.waveMask.x;
    n.shoreWaveSlope = p.waveShape.x;
    n.waveSteepness = p.waveShoal.z;
    n.waveCrestSharpness = p.waveShape.y;
    n.rippleHeight = p.waveCurl.x;
    // Wind-wave drive (shared field sampled in the water vertex/TES stage).
    n.windWaveResponse = p.waveBreaker.x;
    n.windWaveReference = p.waveBreaker.y;
    n.windWaveShallow = p.waveBreaker.z;
    n.waterColor = p.regionShoreColor.rgb;
    n.waveSpeed = p.waveComponent1.y;
    n.waveAmplitude = p.waveComponent1.z;
    n.shoreGradientStep = p.waveWarp.w;
    n.foamCrestThreshold = p.foamParams.x;
    n.foamTrailPhase = p.foamParams.y;
    n.foamDecay = p.foamParams.z;
    n.foamColorAmount = p.foamParams.w;
    n.foamNoisePeriodScale = p.foamNoise.x;
    n.foamNoiseSpeed = p.foamNoise.y;
    n.foamNoiseAmount = p.foamNoise.z;
    n.foamMaskFloor = p.foamExtra.x;
    n.foamDiffuseFloor = p.foamExtra.y;
    n.foamAmbient = p.foamExtra.z;
    n.foamContactWidth = p.foamContact.x;
    n.foamContactAmount = p.foamContact.y;
    n.foamContactAlpha = p.foamContact.z;
    n.foamContactFloor = p.foamContact.w;
    n.foamEdge = p.foamShape.x;
    n.foamCoverage = p.foamShape.y;
    n.foamColor = p.foamColor.rgb;
    n.volumetricStrength = p.volumetricParams.x;
    n.volumetricDensity = p.volumetricParams.y;
    n.volumetricPhaseG = p.volumetricParams.z;
    n.volumetricColor = p.volumetricColor.rgb;
    n.tintShoreFadeDepth = p.regionTintParams.y;
    n.audioAmplitude = p.musicAudio1.x;
    n.bassEnergy = p.musicAudio1.y;
    n.midEnergy = p.musicAudio1.z;
    n.highEnergy = p.musicAudio1.w;
    n.beatIntensity = p.musicAudio2.x;
    n.musicReactive = p.musicAudio2.y > 0.5;

    // Water rendering overhaul fields.
    n.environmentProfile = int(p.profileInfo.x + 0.5);
    n.subProfile = int(p.profileInfo.y + 0.5);
    n.flowMode = int(p.profileInfo.z + 0.5);
    n.simulationQuality = int(p.profileInfo.w + 0.5);
    n.flowDirection = p.flowParams.xy;
    n.flowSpeed = p.flowParams.z;
    n.flowTurbulence = p.flowParams.w;
    n.flowObstacleInteraction = p.flowParams2.x;
    n.flowSediment = p.flowParams2.y;
    n.flowVerticalDrop = p.flowParams2.z;
    n.deriveFlowFromTerrain = p.flowParams2.w > 0.5;
    n.waveSpectrumModel = int(p.waveProfile.x + 0.5);
    n.waveComponentCount = int(p.waveProfile.y + 0.5);
    n.waveDirectionalSpread = p.waveProfile.z;
    n.waveCrossSwellRatio = p.waveProfile.w;
    n.waveCrossSwellAngle = p.waveProfile2.x;
    n.waveGrouping = p.waveProfile2.y;
    n.wavePhaseVariation = p.waveProfile2.z;
    n.waveLodDistance = p.waveProfile2.w;
    n.waveLodFade = p.waveProfile3.x;
    n.waveWindDirectionInfluence = p.waveProfile3.y;
    n.waveWindSpreadInfluence = p.waveProfile3.z;
    n.waveAmplitudeMeters = p.waveProfile3.w;
    for (int i = 0; i < 4; ++i) {
        n.waveBandWavelength[i] = p.waveBandsA[i].x;
        n.waveBandAmplitude[i] = p.waveBandsA[i].y;
        n.waveBandSpeed[i] = p.waveBandsA[i].z;
        n.waveBandSteepness[i] = p.waveBandsA[i].w;
        n.waveBandDirectionOffset[i] = p.waveBandsB[i].x;
        n.waveBandSpread[i] = p.waveBandsB[i].y;
        n.waveBandPhase[i] = p.waveBandsB[i].z;
        n.waveBandWeight[i] = p.waveBandsB[i].w;
    }
    n.shoreShoalingStrength = p.shoreParams.x;
    n.shoreBreakingDepth = p.shoreParams.y;
    n.shoreBreakingSteepness = p.shoreParams.z;
    n.shoreRefractionStrength = p.shoreParams.w;
    n.shoreRunupHeight = p.shoreParams2.x;
    n.shoreBackwashStrength = p.shoreParams2.y;
    n.shoreSwashPeriod = p.shoreParams2.z;
    n.shoreSecondaryWave = p.shoreParams2.w;
    n.shoreWetSandFoam = p.shoreParams3.x;
    n.shoreFoamStrength = p.shoreParams3.y;
    n.surfaceRippleScale = p.surfaceParams.x;
    n.surfaceRippleIntensity = p.surfaceParams.y;
    n.surfaceRoughness = p.surfaceParams.z;
    n.smallWaveDetail = p.surfaceParams.w;
    n.foamWhitecapThreshold = p.foamProfile.x;
    n.foamWhitecapStrength = p.foamProfile.y;
    n.foamBreakingStrength = p.foamProfile.z;
    n.foamTurbulenceStrength = p.foamProfile.w;
    n.foamSpread = p.foamProfile2.x;
    n.foamSplashStrength = p.foamProfile2.y;
    n.turbidity = p.opticsParams.x;
    n.suspendedParticleDensity = p.opticsParams.y;
    n.underwaterVisibility = p.opticsParams.z;
    n.scatteringScale = p.opticsParams.w;
    n.shallowColor = p.opticsColor.rgb;
    n.shallowColorDepth = p.opticsColor.w;
    n.scatteringColor = p.opticsScatter.rgb;
    n.fresnelF0 = p.opticsScatter.w;
    n.reflectionRoughness = p.opticsRoughness.x;
    n.refractionRoughness = p.opticsRoughness.y;
    n.causticDepthScale = p.opticsRoughness.z;
    n.causticSpeed = p.opticsRoughness.w;
    n.turbidityColor = p.opticsTurbidityColor.rgb;
    n.rainResponse = p.weatherResponse.x;
    n.rainSplashStrength = p.weatherResponse.y;
    n.windRoughnessResponse = p.weatherResponse.z;
    n.windWhitecapResponse = p.weatherResponse.w;
    n.reflectionQuality = int(p.qualityParams.x + 0.5);
    n.refractionQuality = int(p.qualityParams.y + 0.5);
    return n;
}

#endif // WATER_PARAMS_NAMED_GLSL
