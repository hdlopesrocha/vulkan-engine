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
    return n;
}

#endif // WATER_PARAMS_NAMED_GLSL
