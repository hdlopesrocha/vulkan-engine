# `shaders/ubo/` API

Canonical std140 uniform-block structs shared byte-for-byte with the host structs in [`src/render/gpu/ubo/`](../../vulkan/ubo/).

## Entry points / bindings

No stage entry points or functions. Each file declares one struct; the block declaration lives at the consumer:

| Struct | Block / binding | Declared by |
|--------|-----------------|-------------|
| `UniformObject` | `SolidParamsBlock`, set 0 binding 0 | [`../includes/SceneBindings.glsl`](../includes/SceneBindings.glsl) as `ubo` |
| `SkyUniform` | `SkyUBOBlock`, set 0 binding 6 | `SceneBindings.glsl` as `sky` |
| `WaterUBO` | `WaterFrameBlock`, set 0 binding 5 | [`../renderer/post/PostProcessRenderer.frag`](../renderer/post/PostProcessRenderer.frag) as `ubo` |
| `SdfParamsUBO` | `SdfParamsBlock`, set 1 binding 6 | [`../renderer/sdf/SdfRenderer.frag`](../renderer/sdf/SdfRenderer.frag) |
| `CaptureUBO` | `CaptureUBOBlock`, set 0 binding 0 | [`../renderer/vegetation/ImpostorCapture.frag`](../renderer/vegetation/ImpostorCapture.frag) as `ubo`; consumed through a dynamic-offset descriptor |
| `WindField` | `WindFieldBlock` member at set 0 binding 27 | [`../includes/weather/WindField.glsl`](../includes/weather/WindField.glsl) as `windField` |
| `WindParamsUBO` | set 1 binding 0 (blade/depth) or set 2 binding 0 (impostor) | vegetation shaders, as `windParams` |
| `WindParticlesUBO` | `WindParticlesBlock`, set 0 binding 0 | wind particle/trail shaders, as `wp` |
| `WindRaymarchUBO` | `WindRaymarchBlock`, set 0 binding 0 | [`../renderer/wind/WindRaymarchRenderer.frag`](../renderer/wind/WindRaymarchRenderer.frag) as `wr` |
| `VolumetricSunlightUniform` | `VolumetricBlock`, set 3 binding 5 | [`../renderer/volumetric/VolumetricSunlight.frag`](../renderer/volumetric/VolumetricSunlight.frag) as `v` |

All blocks are `std140`. Include the type header, then declare the block yourself unless the table names `SceneBindings.glsl` as the owner.

## Functions

None.

## Types

### `UniformObject` — 2256 B, CPU twin `src/render/gpu/ubo/UniformObject.hpp`

| Field (offset) | | |
|---|---|---|
| `mat4 viewProjection` (0) | `mat4 invViewProjection` (64) | `vec3 viewPosition` (128) |
| `float lightElevation` (140) | `vec3 lightDirection` (144, light → scene) | `uint cubemapCapture` (156) |
| `vec3 lightColor` (160) | `float triplanarThreshold` (172) | `float triplanarExponent` (176) |
| `uint normalMappingEnabled` (180) | `uint shadowsEnabled` (184) | `int debugMode` (188) |
| `uint roughnessEnabled` (192) | `uint ambientOcclusionEnabled` (196) | `float tessNearDist` (200) |
| `float tessFarDist` (204) | `float tessellationFactor` (208) | `uint tessellationEnabled` (212) |
| `float nearPlane` (216) | `float farPlane` (220) | `uint brushTextureIndex` (224) |
| `uint brushMode` (228) | `float brushPhase` (232) | `vec3 brushHsv` (240) |
| `float raymarchScreenEps` (252) | `uint displacementEnabled` (256) | `uint displacementAOEnabled` (260) |
| `float displacementMaxBound` (264) | `float shadowSoftness` (268) | `float shadowMaxDistance` (272) |
| `uint shadowMaxSteps` (276) | `uint reflectionsEnabled` (280) | `uint refractionsEnabled` (284) |
| `uint diffuseGIEnabled` (288) | `uint diffuseGISamples` (292) | `float diffuseGIDistance` (296) |
| `float diffuseGIIntensity` (300) | `uint diffuseGISteps` (304) | |
| `vec3 foliageTint` (320) | `float foliageTintStrength` (332) | |

Appended `DirectionalLightData moonLight` at offset 2208 (48 B): `directionEnabled` (scene→Moon direction, enabled), `colorShadow` (linear Moonlight radiance, castShadows), `params` (intensity, shadow softness in y). Size pinned to 2256 B.

Flags are `uint` compared with `== 0u` / `!= 0u`; `debugMode` is `int`.

### `SkyUniform` — 1584 B (99 x `vec4`), CPU twin `src/render/gpu/ubo/SkyUniform.hpp`

Field groups and offsets, in declaration order:

- Sky gradient: `horizonColor` 0, `warmth` 12, `zenithColor` 16, `exponent` 28, `nightHorizonColor` 32, `sunFlare` 44, `nightZenithColor` 48, `nightIntensity` 60, `starIntensity` 64, `skyMode` 68, `cloudsEnabled` 72, `lowEnabled` 76, `midEnabled` 80, `highEnabled` 84.
- Cloud tiers and march: `densityScale` 88, `windResponse` 92, `windTime` 96, `detailStrength` 100, `cloudTime` 104, `shadowStrength` 108, `raymarchSteps` 112, `lightSteps` 116, `lowCoverage` 120, `lowDensity` 124, `lowScale` 128, `lowWindSpeedMul` 132, `lowBaseHeight` 136, `lowThickness` 140, `midCoverage` 144, `midDensity` 148, `midScale` 152, `midWindSpeedMul` 156, `midBaseHeight` 160, `midThickness` 164, `highCoverage` 168, `highDensity` 172, `highScale` 176, `highWindSpeedMul` 180, `highBaseHeight` 184, `highThickness` 188, `silverLining` 192, `ambientBoost` 196, `sunForwardG` 200, `exposure` 204, `timeScale` 208, `cloudRaycastPixelSize` 212, `vec2 invScreenSize` 216, `vec2 cloudWindDrift` 224.
- Atmosphere: `vec3 fogColor` 240, `fogDensity` 252, `vec3 scatterRayleigh` 256, `fogDistanceDensity` 268, `vec3 scatterMie` 272, `fogHeightFalloff` 284, `fogReferenceAltitude` 288, `scatterMieG` 292, `atmosphereHeight` 296, `scatterStrength` 300, `fogMaxDistance` 304, `sunScatterIntensity` 308, `sunScatterAmbient` 312, `fogNoiseStrength` 316, `volumetricShadowSteps` 320, `uint atmosphereEnabled` 324, `uint atmosphereQuality` 328, `cloudShadowSoftness` 332.
- Celestial: `vec3 moonDirection` 336, `moonAngularRadius` 348, `vec3 moonTint` 352, `moonBrightness` 364, `moonEarthshine` 368, `starMapIntensity` 372, `starMapTilt` 376, `starMapYaw` 380, `uint moonEnabled` 384, `uint starMapEnabled` 388.
- Cloud colour: `vec3 cloudTint` 400 (final cloud radiance multiplier), `cloudTintPadding` 412.
- Dynamic snow: `uint snowEnabled` 416, `snowAmount` 420, `snowTemperatureC` 424, `snowLapseRateCPerKm` 428, `snowMaxHeight` 432, `snowMeltTempC` 436, `snowFreezeTempC` 440, `snowSlopeStart` 444, `snowSlopeFull` 448, `snowNoiseScale` 452, `snowTemperatureJitterC` 456, `snowReferenceAltitude` 460, `vec3 snowColor` 464, `snowRoughness` 476, `uint moonTexturesEnabled` 480.
- Aurora: `float auroraType` 484 (pattern 0 IFS, 1 ridged noise, 2 plasma curtain, 3 plasma vortex, 4 vertical volumetric; 488..495 is 8 B std140 padding before the first `vec3`), `vec3 auroraColorLow` 496, `auroraIntensity` 508, `vec3 auroraColorHigh` 512, `auroraCoverage` 524 (density threshold `(1-coverage)*2.5`), `auroraHeight` 528 (elevation top fade), `auroraSpeed` 532, `auroraTwist` 536 (nonlinear twist/warp), `auroraIterations` 540 (chaos-game steps 8..48 per sample chain; IFS only), `auroraGlow` 544 (halo/softness weight), `auroraTime` 548 (global sky clock), `uint auroraEnabled` 552, `auroraFrame` 556 (per-frame IFS aurora texture layer 0..2). `AuroraType::Ifs` (0) drives [`../computation/weather/AuroraAccumulate.comp`](../computation/weather/AuroraAccumulate.comp) and `AuroraResolve.comp`, which fill the 3-layer 256×256 RGBA32F aurora texture array (4 coincident sample chains per bin; resolve normalises by `samples * AURORA_CHAINS`, applies a 3×3 `[1,2,1]/4` density smoothing blended 0.4 raw + 0.6 smoothed before coverage/sqrt shaping and a 5×5 separable Gaussian glow `[0.0625,0.25,0.375,0.25,0.0625]`); types 1..4 are evaluated procedurally in [`../includes/weather/Aurora.glsl`](../includes/weather/Aurora.glsl) / `AuroraVariants.glsl`. All types are read as `sky.aurora*`; only `Ifs` samples that texture array at binding 33 with `sky.auroraFrame`.
- Atmospheric SDF: `vec4 atmSdfMode` 560 (x enabled, y infiniteRepetition, z sdfType, w steps), `vec4 atmSdfLayout` 576 (x spacing, y jitter, z maxDistance, w fadeStart), `vec4 atmSdfMaterial` 592 (x fadeEnd, y opacity, z emission, w roughness), `vec4 atmSdfColor` 608 (rgb colour, w boundRadius), `vec4 atmSdfScale` 624 (xyz shapeScale, w rotationSpeed), `vec4 atmSdfRotation` 640 (quaternion xyzw), `vec4 atmSdfPrimitive0` 656, `vec4 atmSdfPrimitive1` 672 (brush primitive packing by sdfType), `vec4 atmSdfExtras` 688 (x seed, y positionMode 0 Fibonacci / 1 blue noise / 2 Perlin FBM, z fbmFrequency 0.01..8 cell-space, w fbmOctaves 1..8).
- Ground flying dust: `vec4 dustMode` 704 (x enabled 0/1, y steps 8..64, z maxDistance m, w baseHeight m), `vec4 dustShape` 720 (x height m, y coverage 0..1, z noiseScale 1/m, w fbmOctaves 1..6), `vec4 dustWarp` 736 (x domainWarp 0..4, y turbulence 0..1, z windResponse 0..4, w speed 0..5), `vec4 dustMaterial` 752 (x density 0..2, y brightness 0..3, zw reserved 0), `vec4 dustColor` 768 (rgb colour, w reserved 0), `vec4 dustWind` 784 (xy host-integrated shared-wind drift m, zw reserved 0).
- Atmospheric SDF motion/surface: `vec4 atmSdfMotion` 800 (x windDrivenPositions 0/1, y organicRotation 0/1, z surfaceMode 0 solid / 1 water, w brushIndex 0..255).
- Atmospheric SDF mask: `vec4 atmSdfMask` 816 (x maskMode 0 disabled / 1 Perlin FBM / 2 ridged Perlin, y maskFrequency cell units, z maskOctaves, w maskThreshold 0..1), `vec4 atmSdfMaskParams` 832 (x maskMinScale 0.05..1, yzw reserved 0).
- Moon appearance/illusion/Moonlight: `vec3 moonApparentDirection` 848, `moonApparentMagnification` 860, `vec4 moonIllusionParams` 864 (enabled, maxMagnification, horizonInfluence, curve), `vec4 moonAtmosphereParams` 880 (refractionEnabled, refractionLiftRad, verticalCompression, haze01), `vec4 moonHaloParams` 896 (haloEnabled, haloIntensity, haloRadiusRad, elevationDeg), `vec4 moonLightColor` 912 (rgb Moonlight radiance, w active), `vec4 moonPhaseParams` 928 (illuminatedFraction, phaseAngleRad, phaseFactor, lightIntensity), `vec4 moonShadowParams` 944 (castShadows, shadowSoftness, physicalDiameterDeg, apparentDiameterDeg), `vec4 moonTransmittance` 960 (rgb transmittance, w atmosphereEnabled). Source of the fields: [`../../includes/weather/MoonAtmosphere.glsl`](../../includes/weather/MoonAtmosphere.glsl), [`CelestialSphere.glsl`](../../includes/weather/CelestialSphere.glsl), [`Clouds.glsl`](../../includes/weather/Clouds.glsl), [`SolidSurface.glsl`](../../includes/solid/SolidSurface.glsl), and `weather::MoonRuntime`.
- Thunderstorm/surface water tail (976..1088): `vec4 lightningColorFlash` 976 (rgb flash colour, w intensity), `vec4 lightningDirectionDistance` 992 (xyz sky direction, w distance m), `vec4 lightningParams` 1008 (seed, age01, duration, visibility gate), `vec4 precipitationFx` 1024 (rain intensity, particle density, fall velocity, wind turbulence), `vec4 surfaceWaterGrid` 1040 (origin X/Z, cell size, inv cell), `vec4 surfaceWaterLayout` 1056 (pool tiles X/Z, tile cells, enabled gate), `vec4 surfaceWaterVisual` 1072 (puddle threshold, sensitivity, ripple, wetness response), `vec4 surfaceWaterWeather` 1088 (accumulation, evaporation, retention, runoff).
- Phase 8 spatial-climate tail: `vec4 climateSnow` 1104 (x enabled, yz wind dir XZ, w accumulation scale), `vec4 climateAtmosphere` 1120 (x precip scale, y orographic, z rain shadow, w solar), `vec4 climateSnowMelt` 1136 (x snow melt, y snowline offset m, z wetness, w humidity), `vec4 climateSolar` 1152 (xyz to-sun, w moisture availability).
- Phase 9 atmosphere/fog/precipitation tail: `vec4 atmosphereModel` 1168 (x physical sky 0/1, y ozone absorption strength, z multiple-scattering approximation, w sky LUT exposure), `vec4 atmosphereLighting` 1184 (x direct-sun LUT attenuation, y ambient sky tint, zw reserved), `vec4 atmosphereQualityParams` 1200 (x quality tier 0..3, y local-fog taps, z precipitation density scale, w reserved), `vec4 atmosphereFog` 1216 (x local-fog density 1/m, y local-fog scale height m, z local-fog max range m, w wind drift response), `vec4 atmosphereFogMap` 1232 (x enabled 0/1, y origin X, z origin Z, w inv size X), `vec4 atmosphereFogMapRect` 1248 (x inv size Z, y climate cloud coverage −1 off, z climate mean temperature C, w reserved), `vec4 precipitationParams` 1264 (x drop size scale, y wind strength, z visibility scale, w manual wind direction radians). Phase 1 cloud-morphology tail: `vec4 lowMorphology` 1280 (x profile id 0..5, y formationScale 0.35..2.0, z verticalDevelopment 0..1.5, w lobeScale 0.4..1.8), `vec4 lowMorphologyDetail` 1296 (x structuralComplexity, y anvilDevelopment, z edgeErosion, w internalDensityVariation), `vec4 midMorphology` 1312, `vec4 midMorphologyDetail` 1328, `vec4 highMorphology` 1344, `vec4 highMorphologyDetail` 1360, `vec4 cloudLightingA` 1376 (x directLightIntensity, y multipleScattering, z internalLightAttenuation, w densityLightingResponse), `vec4 cloudLightingB` 1392 (x ambientSkyContribution, y moonlightContribution, z lightningIllumination, w reserved). Phase 3 dynamic weather/evolution tail: `vec4 cloudDynamicsA` 1408 (enabled 0/1, simTime s, humidity, temperatureC), `cloudDynamicsB` 1424 (pressureHpa, stability, verticalMotion, convection), `cloudDynamicsC` 1440 (cloudDevelopment, precipitationPotential, stormIntensity, windShear), `cloudDynamicsD` 1456 (frontDirX, frontDirZ, frontPositionKm, frontWidthKm), `cloudDynamicsE` 1472 (frontStrength, stormCenterXKm, stormCenterZKm, stormRadiusKm), `cloudDynamicsF` 1488 (windX, windZ, cloudWater, visibilityKm). Phase 4 planetary-atmosphere tail: `vec4 atmospherePlanet` 1504 (x scaleMode 0 local / 1 planet, y planetRadiusMeters, z topAltitudeMeters, w cloudAtmosphereAttenuation), `vec4 atmosphereOptics` 1520 (x aerosolDensity, y visibilityKm, zw reserved). Phase 5 LOD tail: `vec4 cloudLodA` 1536 (x lodFeaturePixels, y lodTransitionWidth, z lodCloseDetail, w lodMediumDetail), `vec4 cloudLodB` 1552 (x lodDistantQuality, y shadowDetail, zw reserved). Phase 6 cloud/shadow tail: `vec4 cloudShadowParams` 1568 (x cloudShadowOpticalDepth, y cloudShadowOverlapFloor, zw reserved); reserved `atmosphereOptics.zw` at 1520 carry aggregated surface wetness / evaporation potential. The C++ `static_assert` pins the actual 1584-byte size.

### `SdfParamsUBO` — 80 B, CPU twin `src/render/gpu/ubo/SdfParamsUBO.hpp`

`float time` 0, `maxSteps` 4, `safety` 8, `minStep` 12, `maxStep` 16, `epsilon` 20, `earlyTerm` 24, `uint renderMode` 28, `uint debugFlags` 32, `float waterDepthEnabled` 36, `vec2 invScreenSize` 40, `raycastPixelSize` 48, `impostorStart` 52, `impostorFull` 56, `grassImpostorDistance` 60, `sdfLodNear` 64, `sdfLodFar` 68, `smokeSamples` 72, `maxTurbulence` 76.

### `CaptureUBO` — 112 B, CPU twin `src/render/gpu/ubo/CaptureUBO.hpp`

`mat4 viewProjection` 0, `vec3 viewPosition` 64, `vec3 lightDirection` 80, `vec3 lightColor` 96.

### `WaterUBO` — 176 B, CPU twin `src/render/gpu/ubo/WaterUBO.hpp`

`mat4 viewProjection` 0, `mat4 invViewProjection` 64, `vec3 viewPosition` 128, `float brushAlpha` 140, `vec2 screenSize` 144, `vec2 invScreenSize` 152, `float brushMode` 160, `float waterBlurEnabled` 164, `float vegetationScaled` 168.

### `WindField` — 320 B, CPU twin `src/render/gpu/ubo/WindField.hpp`

| Type | Fields | Layout |
|------|--------|--------|
| `WindTornado` | `vec4 a` = baseX, baseZ, groundY, radius; `vec4 b` = height, strength, direction sign, phase; `vec4 c` = delta_time, active, wander radius, wander speed; `vec4 d` = driftVelX, driftVelZ, swing amplitude, swing frequency | 64 B per tornado |
| `WindField` | `vec4 ambientA` (w = advection speed), `vec4 ambientB` = frequency, octaves, lacunarity, gain, `vec4 ambientC` = amplitude, vertical weight, seed, unused, `WindTornado tornadoes[4]`, `vec4 counts` = activeCount, debug mode, isosurface speed, unused | `ambientA` 0, `ambientB` 16, `ambientC` 32, `tornadoes` 48 + i·64, `counts` 304; total 320 B |

`WIND_FIELD_MAX_TORNADOES` = 4; `WIND_FBM_MAX_OCTAVES` = 6.

### `WindParamsUBO` — 80 B, CPU twin `src/render/gpu/ubo/WindParamsUBO.hpp`

`float windStrength` 0, `windBaseFrequency` 4, `windSpeed` 8, `gustFrequency` 12, `gustStrength` 16, `skewAmount` 20, `trunkStiffness` 24, `noiseScale` 28, `verticalFlutter` 32, `turbulence` 36, `uint densityEnabled` 40, `nearDistance` 44, `farDistance` 48, `minFactor` 52, `windLeanSpeed` 56, `windSwirlVelocity` 60, `vec3 cameraPosition` 64, `densityFalloff` 76.

### `WindParticlesUBO` — 224 B, CPU twin `src/render/gpu/ubo/WindParticlesUBO.hpp`

`mat4 viewProjection` 0, `mat4 invViewProjection` 64, `vec4 timing` 128, `vec4 trail` 144, `vec4 style` 160, `vec4 spawn` 176, `vec4 cameraPosition` 192, `vec4 extra` 208.

### `WindRaymarchUBO` — 112 B, CPU twin `src/render/gpu/ubo/WindRaymarchUBO.hpp`

`mat4 invViewProjection` 0, `vec4 surface` 64, `vec4 viewport` 80, `vec4 cameraPosition` 96.

### `VolumetricSunlightUniform` — 272 B, CPU twin `src/render/gpu/ubo/VolumetricSunlightUniform.hpp`

`mat4 prevViewProjection` 0, `prevViewPosition` 64, `sunDirectionDay` 80, `sunColor` 96, `phase` 112, `phase2` 128, `medium0` 144, `medium1` 160, `rangeParams` 176, `shadowParams` 192, `shadowParams2` 208, `temporalParams` 224, `debugParams` 240, `scatteringColor` 256. The CPU header documents each component letter and both sides pin the same byte offsets.

## Contracts

- Every struct mirrors one CPU struct with the same names, fields and offsets; the C++ side verifies size/offset with `static_assert`. Update the `.glsl` and `.hpp` in the same change.
- Do not repack a block to remove std140 padding: the host upload is a verbatim `memcpy`, and dynamic-offset blocks (for example `CaptureUBO`) must keep a stride that is a multiple of `minUniformBufferOffsetAlignment`.
- Appended surface-mapping fields: `mappingFlags` (`x` reserved, `y` stats, `z` seed count, `w` chart count), `mappingSeedGridMin`/`mappingSeedGridDim` (grid word offset + dimensions)/`mappingSeedMeta` (data offset + max connections + steps + curvature-aware), `mappingChartGridMin`/`mappingChartGridDim`/`mappingChartMeta` (`x` chart header word offset in the combined data buffer) and `mappingParams` (`x` seed blend width, `y` chart overlap blend, `z` inverse iterations, `w` inverse tolerance); see [`../../vulkan/ubo/API.md`](../../vulkan/ubo/API.md) for the offsets. Both seed and chart tables can be present simultaneously.
- `CaptureUBO` is only 112 B. The capture vertex stage still declares a `UniformObject` block; only `viewProjection` (offset 0) is in range, and the only other field it reads is dead-branched because capture forces `impostorDistance = 0`. Do not read other `UniformObject` tail fields through the capture descriptor.
- Wind parameters carry no authored direction: the direction comes from the shared 3D fBm field. `WindField` is embedded in set 0 binding 27; `WindParamsUBO` is a separate block bound at set 1 (blade/depth) or set 2 (impostor).
- Related API: [`../types/API.md`](../types/API.md), [`../ssbo/API.md`](../ssbo/API.md), [`../includes/API.md`](../includes/API.md).

- `SkyUniform.glsl` tail (offsets 976..1088): `lightningColorFlash`, `lightningDirectionDistance`, `lightningParams`, `precipitationFx`, `surfaceWaterGrid`, `surfaceWaterLayout`, `surfaceWaterVisual`, `surfaceWaterWeather` (matches `src/render/gpu/ubo/SkyUniform.hpp`).


## `EarthGlobeUniform.glsl` (960 B, shared with `src/render/gpu/ubo/EarthGlobeUniform.hpp`)

Persistent Earth globe/atmosphere/cloud frame block bound at the earth pass
set 0 binding 0. Total 960 B: the original 432 B surface prefix
(`viewProjection`, `invViewProjection`, camera/viewport, planet centre/radius,
relief/map dimensions, sun direction/intensity/colour/ambient, planet-fixed
orientation quaternion, render params, camera basis/tan-half-FOV, 8 refined
terrain spheres) plus 528 B TASK 04 append: `cameraPlanetHi/Lo`
(double-single camera planet-fixed position + altitude), `atmosphereShape/
Shape2`, `atmosphereBetaR/M/O/Haze/Density` (scaled Rayleigh/Mie/ozone/haze
coefficients, exposure/absorption/visibility/density/ambient/sun intensity),
`earthCloudTime/LightA/LightB/LightC/Shadow/Weather`, three cloud layer
parameter pairs (`cloudLayerLow/Mid/High A/B`), `cloudDynamicsA..G` (packed
`CloudDynamicsSettings`), `moonDirectionRadius/TintBrightness`,
`renderDiagnostics/2` (deterministic step/octave budgets) and `cloudTint`
(rgb + cloudsEnabled). Offsets are pinned in both headers with static_assert
and mirrored by `EarthGlobeRenderer::prepareFrame`.
