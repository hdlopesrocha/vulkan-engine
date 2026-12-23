#pragma once
#include <cstddef>
#include <glm/glm.hpp>

// GPU-side water params UBO (canonical shared layout, mirrors the GLSL
// WaterParams in shaders/ssbo/WaterParams.glsl; the SSBO array stride is
// sizeof(this)). Packed from the CPU WaterSettings by makeWaterParams.
struct WaterParams {
    glm::vec4 params1;  // x=refractionStrength, y=fresnelPower, z=transparency, w=reflectionStrength
    glm::vec4 params2;  // x=waterTint, y=noise period (converted to scale at upload), z=noiseOctaves, w=noisePersistence
    glm::vec4 params3;  // x=noiseTimeSpeed, y=noiseLacunarity, z=specularIntensity, w=specularPower
    glm::vec4 glitterParams; // x=glitterIntensity, yzw=unused
    glm::vec4 blurParams; // x=enableBlur, y=max radius (pixels), z=radius per meter (px/m), w=unused
    glm::vec4 waveParams; // x=tessNoiseInfluence, y=unused, z=waveAmplitude, w=depthFalloff
    glm::vec4 reserved1;  // x=enableReflection, y=enableRefraction, zw=unused
    glm::vec4 reserved2;  // x=reflection skip weight (R4 gate), w=uniformReflection, yz=unused
    glm::vec4 reserved3;  // unused (legacy cubemap-available flag removed with Solid360)
    glm::vec4 tessParams; // x=tessNearDist, y=tessFarDist, z=tessMinLevel, w=tessMaxLevel
    glm::vec4 causticColor; // xyz = color of the focused sunlight, w = unused
    glm::vec4 causticParams; // x=softness (|J| floor), y=intensity, zw=unused
    glm::vec4 causticExtraParams; // reserved (wave-shape caustics need no mode/line/speed knobs)
    glm::vec4 absorptionParams; // xyz = Beer-Lambert coeff, w = absorption scale
    glm::vec4 refractionParams; // x=IOR, y=max thickness cap, z=shore fade depth, w=unused

    // ── Shore-wave system (all zones/thresholds configurable, no shader
    //    magic numbers; mirrors the GLSL WaterParams struct). ──
    glm::vec4 waveToggles;      // x=enableWaves, y=enableFoam, z=enableVolumetric, w=unused
    glm::vec4 waveZones;        // x=deep depth(>=), y=break depth, z=shallow depth, w=unused
    glm::vec4 waveDirection;    // xy=shore direction fallback (unit, world XZ), zw=unused
    glm::vec4 waveShape;        // x=shoreWaveSlope (legacy, unused by the wave), y=waveCrestSharpness, zw=unused
    glm::vec4 waveShoal;        // z=waveSteepness (Gerstner pinch), xyw=unused
    glm::vec4 waveComponent1;   // x=dominant swell period (scale at upload), y=dispersion scale, z=height scale, w=unused
    glm::vec4 waveComponent2;   // reserved
    // Wind-wave drive (shared fBm wind field, set=0 binding 27):
    // x = response 0..1 (how strongly the wind speed scales the wave height),
    // y = reference speed (m/s) at which the wind response saturates,
    // z = shallow-water direction blend depth (m; 0 = derive from shoreWaveFade),
    // w = unused.
    glm::vec4 waveBreaker;
    glm::vec4 waveCurl;         // reserved
    glm::vec4 waveWarp;         // xyz reserved, w=shore gradient step(texels)
    glm::vec4 waveMask;         // x=shoreWaveFade (depth over which the swell fades out at the shore)
    glm::vec4 foamParams;       // x=crest threshold, y=trail phase, z=decay/m, w=color amount
    glm::vec4 foamNoise;        // x=foam noise period (converted to scale at upload), y=time speed, z=noise amount, w=unused
    glm::vec4 foamExtra;        // x=mask floor, y=diffuse floor, z=ambient, w=unused
    glm::vec4 foamContact;      // x=contact width(world), y=contact amount, z=contact alpha, w=contact pulse floor
    glm::vec4 foamShape;        // x=edge hardness, y=coverage, zw=reserved
    glm::vec4 foamColor;        // rgb=foam color, a=unused
    glm::vec4 volumetricParams; // x=strength, y=density, z=Henyey-Greenstein g, w=unused
    glm::vec4 volumetricColor;  // rgb=volumetric scatter tint, a=unused

    // ── Depth-region tint (mirrors src/core/io/WaterSettings.hpp) ──
    glm::vec4 regionShoreColor;   // rgb = the single water colour (one region)
    glm::vec4 regionShallowColor; // reserved
    glm::vec4 regionBreakerColor; // reserved
    glm::vec4 regionShoalColor;   // reserved
    glm::vec4 regionDeepColor;    // reserved
    glm::vec4 regionTintParams;   // x=unused, y=tint shore fade depth (m), zw=unused

    // ── Music-reactive audio input (written by WaterRenderer::updateMusicAudio,
    //    fed live by the MusicWidget analysis; read by MUSIC_REACTIVE_WATER) ──
    glm::vec4 musicAudio1; // x=smoothed audioAmplitude 0..1, y=bassEnergy 0..1, z=midEnergy 0..1, w=highEnergy 0..1
    glm::vec4 musicAudio2; // x=beatIntensity 0..1, y=music-reactive input enabled 1/0, zw=reserved

    // ── Water rendering overhaul (appended; old slots unchanged) ──────────
    // Environment profile / flow / simulation quality.
    glm::vec4 profileInfo;    // x=environmentProfile enum, y=subProfile enum, z=flowMode enum, w=simulationQuality
    glm::vec4 flowParams;     // xy=unit flow direction (world XZ), z=flow speed m/s, w=flow turbulence
    glm::vec4 flowParams2;    // x=obstacleInteraction, y=sediment, z=verticalDrop m/s, w=deriveFlowFromTerrain 0/1
    // Multi-scale wave spectrum configuration.
    glm::vec4 waveProfile;    // x=waveSpectrumModel enum, y=waveComponentCount 1..4, z=directional spread rad, w=cross-swell ratio
    glm::vec4 waveProfile2;   // x=cross-swell angle rad, y=wave group modulation, z=phase variation, w=wave LOD full-detail distance m
    glm::vec4 waveProfile3;   // x=wave LOD fade distance m, y=wind direction influence, z=wind spread influence, w=authored Wave Height m
    glm::vec4 waveBandsA[4];  // per band: x=wavelength m, y=amplitude weight, z=speed m/s (<=0 deep dispersion), w=steepness
    glm::vec4 waveBandsB[4];  // per band: x=direction offset rad, y=directional spread rad, z=phase rad, w=environment weight
    // Shoreline physics.
    glm::vec4 shoreParams;    // x=shoaling strength, y=breaking depth m, z=breaking steepness, w=refraction strength
    glm::vec4 shoreParams2;   // x=run-up height m, y=backwash strength, z=swash period s, w=secondary wave factor
    glm::vec4 shoreParams3;   // x=wet-sand/foam strength, y=shore foam strength, zw=unused
    // Surface detail.
    glm::vec4 surfaceParams;  // x=ripple scale, y=ripple intensity, z=surface roughness, w=small wave detail
    // Foam / whitewater.
    glm::vec4 foamProfile;    // x=whitecap threshold, y=whitecap strength, z=breaking strength, w=turbulence strength
    glm::vec4 foamProfile2;   // x=foam spread, y=splash strength, zw=unused
    // Optics.
    glm::vec4 opticsParams;   // x=turbidity, y=suspended particle density, z=underwater visibility m (0=off), w=scattering scale
    glm::vec4 opticsColor;    // rgb=shallow colour, w=shallow->deep depth range m (0=off)
    glm::vec4 opticsScatter;  // rgb=scattering colour, w=Fresnel F0
    glm::vec4 opticsRoughness;// x=reflection roughness, y=refraction roughness, z=caustic depth scale, w=caustic speed
    glm::vec4 opticsTurbidityColor; // rgb=turbidity scatter colour, w=unused
    // Weather response.
    glm::vec4 weatherResponse; // x=rain response, y=rain splash strength, z=wind roughness response, w=wind whitecap response
    // Quality controls (reflection/refraction lobe budgets + detail).
    glm::vec4 qualityParams;  // x=reflection quality 0..2, y=refraction quality 0..2, zw=unused
};

// The GLSL mirror (shaders/ssbo/WaterParams.glsl) must declare the exact same
// vec4 sequence; the SSBO array stride is sizeof(this).
static_assert(sizeof(WaterParams) == 69 * sizeof(glm::vec4),
              "WaterParams layout drifted from shaders/ssbo/WaterParams.glsl");
static_assert(alignof(WaterParams) == alignof(glm::vec4),
              "WaterParams alignment drifted from vec4 std430 stride");
static_assert(offsetof(WaterParams, params1) == 0, "WaterParams.params1 offset");
static_assert(offsetof(WaterParams, musicAudio1) == 40 * sizeof(glm::vec4), "WaterParams.musicAudio1 offset");
static_assert(offsetof(WaterParams, musicAudio2) == 41 * sizeof(glm::vec4), "WaterParams.musicAudio2 offset");
static_assert(offsetof(WaterParams, profileInfo) == 42 * sizeof(glm::vec4), "WaterParams.profileInfo offset");
static_assert(offsetof(WaterParams, waveBandsA) == 48 * sizeof(glm::vec4), "WaterParams.waveBandsA offset");
static_assert(offsetof(WaterParams, waveBandsB) == 52 * sizeof(glm::vec4), "WaterParams.waveBandsB offset");
static_assert(offsetof(WaterParams, shoreParams) == 56 * sizeof(glm::vec4), "WaterParams.shoreParams offset");
static_assert(offsetof(WaterParams, opticsParams) == 62 * sizeof(glm::vec4), "WaterParams.opticsParams offset");
static_assert(offsetof(WaterParams, weatherResponse) == 67 * sizeof(glm::vec4), "WaterParams.weatherResponse offset");
static_assert(offsetof(WaterParams, qualityParams) == 68 * sizeof(glm::vec4), "WaterParams.qualityParams offset");
