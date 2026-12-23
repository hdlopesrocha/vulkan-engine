#ifndef WATER_PARAMS_GLSL
#define WATER_PARAMS_GLSL

// Extracted from shaders/includes/SceneBindings.glsl (single-struct GLSL type).

struct WaterParams {
    vec4 params1;  // x=refractionStrength, y=fresnelPower, z=transparency, w=reflectionStrength
    vec4 params2;  // x=waterTint, y=noiseScale, z=noiseOctaves, w=noisePersistence
    vec4 params3;  // x=noiseTimeSpeed, y=noiseLacunarity, z=specularIntensity, w=specularPower
    vec4 glitterParams; // x=glitterIntensity, yzw=unused
    vec4 blurParams; // x=enableBlur, y=max radius (pixels), z=radius per meter (px/m), w=unused
    vec4 waveParams; // x=tessNoiseInfluence, y=unused, z=waveAmplitude, w=depthFalloff
    vec4 reserved1;  // x=enableReflection, y=enableRefraction, zw=unused
    vec4 reserved2;  // x=reflection skip weight (R4 gate), w=uniformReflection, yz=unused
    vec4 reserved3;  // x=cube360Available, yzw=unused
    vec4 tessParams; // x=tessNearDist, y=tessFarDist, z=tessMinLevel, w=tessMaxLevel
    vec4 causticColor; // rgb = caustic tint, w = unused
    vec4 causticParams; // x = softness (|J| floor), y = intensity, zw = unused
    vec4 causticExtraParams; // reserved (wave-shape caustics: no mode/line/speed knobs)
    vec4 absorptionParams; // xyz = Beer-Lambert coeff, w = absorption scale
    vec4 refractionParams; // x = IOR, y = max thickness cap, z = shore fade depth, w = unused

    // Shore-wave system (mirrors src/render/gpu/ssbo/WaterParams.hpp).
    vec4 waveToggles;      // x=enableWaves, y=enableFoam, z=enableVolumetric, w=unused
    vec4 waveZones;        // x=deep depth(>=), y=break depth, z=shallow depth, w=unused
    vec4 waveDirection;    // xy=shore direction (unit, world XZ), zw=unused
    vec4 waveShape;        // x=shoreWaveSlope (legacy), y=waveCrestSharpness, zw=unused
    vec4 waveShoal;        // xyz reserved, w=breaker tint band half-width
    vec4 waveComponent1;   // x=crest scale(1/period), y=speed(m/s), z=amplitude, w=unused
    vec4 waveComponent2;   // reserved (was: the second/cross swell train)
    // Wind-wave drive: x = response 0..1, y = reference speed (m/s),
    // z = shallow-water direction blend depth (m; 0 = derive from shoreWaveFade),
    // w = unused. The wave direction comes from the shared fBm wind field
    // (set=0 binding 27), not from this block.
    vec4 waveBreaker;
    vec4 waveCurl;         // reserved (was: breaker lip skew / crest hook)
    vec4 waveWarp;         // xyz reserved, w=shore gradient step(texels)
    vec4 waveMask;         // x=shoreWaveFade depth (m), yzw=unused
    vec4 foamParams;       // x=crest threshold, y=trail phase, z=decay/m, w=color amount
    vec4 foamNoise;        // x=scale, y=time speed, z=noise amount, w=unused
    vec4 foamExtra;        // x=mask floor, y=diffuse floor, z=ambient, w=unused
    vec4 foamContact;      // x=contact width(world), y=contact amount, z=contact alpha, w=contact pulse floor
    vec4 foamShape;        // x=edge hardness, y=coverage, zw=reserved
    vec4 foamColor;        // rgb=foam color, a=unused
    vec4 volumetricParams; // x=strength, y=density, z=Henyey-Greenstein g, w=unused
    vec4 volumetricColor;  // rgb=volumetric scatter tint, a=unused

    // Depth-region tint (mirrors src/render/gpu/ssbo/WaterParams.hpp)   // rgb = tint at the waterline (d < zoneShallow) // rgb = foam-decay-band tint (zoneShallow..zoneBreak) // rgb = breaker-line tint (around zoneBreak)   // rgb = shoaling-band tint (zoneBreak..zoneDeep)    // rgb = open-ocean tint (d >= zoneDeep)
    vec4 regionShoreColor;   // rgb = the single water colour (one region)
    vec4 regionShallowColor; // reserved
    vec4 regionBreakerColor; // reserved
    vec4 regionShoalColor;   // reserved
    vec4 regionDeepColor;    // reserved
    vec4 regionTintParams;   // x=unused, y=tint shore fade depth (m), zw=unused   // x=blend softness, y=tint shore fade depth (m), zw=unused

    // Music-reactive audio input (mirrors src/render/gpu/ssbo/WaterParams.hpp):
    // written per frame by the MusicWidget analysis pipeline.
    vec4 musicAudio1; // x=smoothed audioAmplitude 0..1, y=bassEnergy, z=midEnergy, w=highEnergy
    vec4 musicAudio2; // x=beatIntensity 0..1, y=reactive input enabled 1/0, zw=reserved

    // Water rendering overhaul (appended; mirrors WaterParams.hpp exactly).
    vec4 profileInfo;    // x=environmentProfile, y=subProfile, z=flowMode, w=simulationQuality
    vec4 flowParams;     // xy=unit flow direction (world XZ), z=flow speed m/s, w=flow turbulence
    vec4 flowParams2;    // x=obstacleInteraction, y=sediment, z=verticalDrop, w=deriveFlowFromTerrain 0/1
    vec4 waveProfile;    // x=waveSpectrumModel, y=waveComponentCount 1..4, z=directional spread rad, w=cross-swell ratio
    vec4 waveProfile2;   // x=cross-swell angle rad, y=grouping, z=phase variation, w=wave LOD full distance m
    vec4 waveProfile3;   // x=wave LOD fade distance m, y=wind direction influence, z=wind spread influence, w=authored Wave Height m
    vec4 waveBandsA[4];  // per band: x=wavelength m, y=amplitude weight, z=speed m/s (<=0 dispersion), w=steepness
    vec4 waveBandsB[4];  // per band: x=direction offset rad, y=spread rad, z=phase rad, w=environment weight
    vec4 shoreParams;    // x=shoaling, y=breaking depth m, z=breaking steepness, w=refraction strength
    vec4 shoreParams2;   // x=run-up height m, y=backwash strength, z=swash period s, w=secondary wave factor
    vec4 shoreParams3;   // x=wet-sand/foam strength, y=shore foam strength, zw=unused
    vec4 surfaceParams;  // x=ripple scale, y=ripple intensity, z=surface roughness, w=small wave detail
    vec4 foamProfile;    // x=whitecap threshold, y=whitecap strength, z=breaking strength, w=turbulence strength
    vec4 foamProfile2;   // x=spread, y=splash strength, zw=unused
    vec4 opticsParams;   // x=turbidity, y=suspended particle density, z=underwater visibility (0=off), w=scattering scale
    vec4 opticsColor;    // rgb=shallow colour, w=shallow->deep depth range (0=off)
    vec4 opticsScatter;  // rgb=scattering colour, w=Fresnel F0
    vec4 opticsRoughness;// x=reflection roughness, y=refraction roughness, z=caustic depth scale, w=caustic speed
    vec4 opticsTurbidityColor; // rgb=turbidity colour, w=unused
    vec4 weatherResponse; // x=rain response, y=rain splash, z=wind roughness response, w=wind whitecap response
    vec4 qualityParams;  // x=reflection quality, y=refraction quality, zw=unused
};

#endif // WATER_PARAMS_GLSL
