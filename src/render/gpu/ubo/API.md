# `src/render/gpu/ubo/` API

CPU mirrors of the engine's `std140` uniform blocks, their sizes/offsets, GLSL twins and descriptor bindings.

## Classes

This folder declares no classes; every type is an aggregate struct.

## Structs and enums

Block overview:

| Type | Header | Size | Binding | GLSL twin |
|---|---|---|---|---|
| `UniformObject` | `UniformObject.hpp` | 2288 B | set 0, binding 0 | `../../shaders/ubo/UniformObject.glsl` |
| `DirectionalLightUniform` | `DirectionalLightUniform.hpp` | 48 B | embedded array in `UniformObject` | `../../shaders/ubo/UniformObject.glsl` |
| `PointLightUniform` | `PointLightUniform.hpp` | 48 B | embedded array in `UniformObject` | `../../shaders/ubo/UniformObject.glsl` |
| `SkyUniform` | `SkyUniform.hpp` | 1280 B (80 x `vec4`) | set 0, binding 6 | `../../shaders/ubo/SkyUniform.glsl` |
| `WaterUBO` | `WaterUBO.hpp` | 176 B | post-process set 0, binding 5 | `../../shaders/ubo/WaterUBO.glsl` |
| `BrushSdfUBO` | `BrushSdfUBO.hpp` | 352 B (22 x `vec4`) | set 1, binding 0 | `../../shaders/includes/brush/BrushSdf.glsl` |
| `CaptureUBO` | `CaptureUBO.hpp` | 112 B | capture set 0, binding 0 | `../../shaders/ubo/CaptureUBO.glsl` |
| `SdfParamsUBO` | `SdfParamsUBO.hpp` | 80 B | set 1, binding 6 | `../../shaders/ubo/SdfParamsUBO.glsl` |
| `WindField` | `WindField.hpp` | 320 B | set 0, binding 27 | `../../shaders/ubo/WindField.glsl` |
| `WindTornado` | `WindTornado.hpp` | 64 B | embedded in `WindField` | `../../shaders/ubo/WindField.glsl` |
| `WindParamsUBO` | `WindParamsUBO.hpp` | 80 B | set 1, binding 0 (blade/depth) or set 2, binding 0 (impostor) | `../../shaders/ubo/WindParamsUBO.glsl` |
| `WindParticlesUBO` | `WindParticlesUBO.hpp` | 224 B | particle/trail set 0, binding 0 | `../../shaders/ubo/WindParticlesUBO.glsl` |
| `WindRaymarchUBO` | `WindRaymarchUBO.hpp` | 112 B | raymarch set 0, binding 0 | `../../shaders/ubo/WindRaymarchUBO.glsl` |
| `VolumetricSunlightUniform` | `VolumetricSunlightUniform.hpp` | 272 B | volumetric set 3, binding 5 | `../../shaders/ubo/VolumetricSunlightUniform.glsl` |
| `MatrixSphereUniform` | `MatrixSphereUniform.hpp` | 672 B | matrix scene set 0, binding 0 | `../../shaders/ubo/MatrixSphereUniform.glsl` |
| `MatrixLensFlareUniform` | `MatrixLensFlareUniform.hpp` | 80 B | post-process set 0, binding 42 | `../../shaders/ubo/MatrixLensFlareUniform.glsl` |
| `EarthGlobeUniform` | `EarthGlobeUniform.hpp` | 960 B | earth-globe set 0, binding 0 | `../../shaders/ubo/EarthGlobeUniform.glsl` |
| `TornadoSettings` | `TornadoSettings.hpp` | CPU-only | none | none (packed into `WindTornado`) |
| `WindFieldSettings` | `WindFieldSettings.hpp` | CPU-only | none | none (packed into `WindField`) |

### `UniformObject` (2288 B)

| Group | Fields / offsets |
|---|---|
| Matrices | `glm::mat4 viewProjection` @0; `glm::mat4 invViewProjection` @64 |
| Camera / light | `glm::vec3 viewPosition` @128; `float lightElevation` @140; `glm::vec3 lightDirection` @144; `uint32_t cubemapCapture` @156; `glm::vec3 lightColor` @160 |
| Triplanar / material flags | `float triplanarThreshold` @172; `float triplanarExponent` @176; `uint32_t normalMappingEnabled` @180; `uint32_t shadowsEnabled` @184; `int32_t debugMode` @188; `uint32_t roughnessEnabled` @192; `uint32_t ambientOcclusionEnabled` @196 |
| Tessellation | `float tessNearDist` @200; `float tessFarDist` @204; `float tessellationFactor` @208; `uint32_t tessellationEnabled` @212 |
| Clipping | `float nearPlane` @216; `float farPlane` @220 |
| Brush | `uint32_t brushTextureIndex` @224; `uint32_t brushMode` @228 (0 overlay, 1 remove, 2 PAINT); `float brushPhase` @232; `glm::vec3 brushHsv` @240 |
| Raymarch / displacement | `float raymarchScreenEps` @252; `uint32_t displacementEnabled` @256; `uint32_t displacementAOEnabled` @260; `float displacementMaxBound` @264; `float raymarchLodPixels` @308, `raymarchLodFullDist` @312, `raymarchLodFarDist` @316 (octree LOD cell target in pixels and the primary step-budget ramp distances) |
| SDF shadow | `float shadowSoftness` @268; `float shadowMaxDistance` @272; `uint32_t shadowMaxSteps = 256u` @276 |
| Secondary rays | `uint32_t reflectionsEnabled = 1u` @280; `uint32_t refractionsEnabled = 1u` @284 |
| Diffuse GI | `uint32_t diffuseGIEnabled` @288; `uint32_t diffuseGISamples = 4u` @292; `float diffuseGIDistance = 128.0f` @296; `float diffuseGIIntensity = 1.0f` @300; `uint32_t diffuseGISteps = 48u` @304 |
| Foliage | `glm::vec3 foliageTint` @320; `float foliageTintStrength` @332 (0 = authored vegetation colour) |
| Scene lights | `glm::uvec4 lightCounts` @336 (x directional count, y point count); `DirectionalLightUniform directionalLights[4]` @352; `PointLightUniform pointLights[32]` @544 |
| Surface mapping | `glm::uvec4 mappingFlags` @2080 (x reserved, y optional GPU stats enable, z seed count, w chart count); `glm::vec4 mappingSeedGridMin` @2096 (xyz grid min, w cell size); `glm::uvec4 mappingSeedGridDim` @2112 (x grid word offset, yzw dims); `glm::uvec4 mappingSeedMeta` @2128 (x seed data word offset, y max connections, z walk steps, w curvature-aware); `glm::vec4 mappingChartGridMin` @2144; `glm::uvec4 mappingChartGridDim` @2160 (x grid word offset, yzw dims); `glm::uvec4 mappingChartMeta` @2176 (x chart header word offset in the combined data buffer); `glm::vec4 mappingParams` @2192 (x seed blend width, y chart overlap blend, z inverse iterations, w inverse tolerance) |
| Moonlight | `DirectionalLightUniform moonLight` @2208 — derived physical moonlight direction (scene→Moon in `directionEnabled.xyz`), linear radiance (`colorShadow.rgb`), shadow enable (`colorShadow.w`), intensity (`params.x`), penumbra softness (`params.y`) |
| Unified ray transport | `glm::uvec4 rayTransport` @2256 — x = flags (1 unified traversal/B, 2 adaptive medium/C, 4 interval merging/D, 8 contribution-aware/E; 15 = combined/F), y = bounded-medium segment budget clamped 2..16 (default 8), zw reserved; `glm::vec4 rayTransportParams` @2272 — x = contribution epsilon clamped 0..0.05 (default 0.01), yzw reserved. Packed from `Settings` in `MyApp::preRenderPass()` and read by the post composite adaptive-medium path (and debug view 136). |

`static_assert` pins the size to 2288 bytes and every listed offset. All fields
before @2080 keep their original offsets, `moonLight` is appended at 2208 and
the unified-transport pair at 2256/2272. The mapping table data/grid/stats
buffers are bound at set 0 bindings 42/43/44 (see `SceneDescriptorLayout`).

### `DirectionalLightUniform` (48 B)

| Field | Type / offset |
|---|---|
| `directionEnabled` | `glm::vec4` @0 — xyz normalized direction FROM light toward scene, w enabled |
| `colorShadow` | `glm::vec4` @16 — rgb colour × intensity, w `castShadows` |
| `params` | `glm::vec4` @32 — x intensity, zw reserved; y carries per-light penumbra softness for the derived `moonLight` entry |

### `PointLightUniform` (48 B)

| Field | Type / offset |
|---|---|
| `positionRange` | `glm::vec4` @0 — xyz world position, w effective range (0 = unlimited) |
| `colorShadow` | `glm::vec4` @16 — rgb colour × intensity, w `castShadows` |
| `attenuation` | `glm::vec4` @32 — x constant, y linear, z quadratic, w enabled |

`fillLightingUniform()` (`LightingUpload.hpp/.cpp`) writes these arrays every
frame from the active scene's `LightCollection`; only enabled lights are packed.
A non-zero `extraPointRadiance` appends one extra unshadowed point light (the
tree emitter) at `pointLights[pointCount]` when `pointCount < kMaxPointLights`:
`positionRange = (extraPointPosition, extraPointRange)`,
`colorShadow = (extraPointRadiance, 0)`, and
`attenuation = (1.0, 0.09, 0.032, 1.0)`.

### `SkyUniform` (1280 B)

| Group | Fields / offsets |
|---|---|
| Sky gradient | `glm::vec3 horizonColor` @0; `float warmth` @12; `glm::vec3 zenithColor` @16; `float exponent` @28; `glm::vec3 nightHorizonColor` @32; `float sunFlare` @44; `glm::vec3 nightZenithColor` @48; `float nightIntensity` @60; `float starIntensity` @64; `uint32_t skyMode` @68 (0 gradient, 1 grid) |
| Cloud toggles / clock | `uint32_t cloudsEnabled` @72; `lowEnabled` @76; `midEnabled` @80; `highEnabled` @84; `float densityScale` @88; `float windResponse` @92; `float windTime` @96; `float detailStrength` @100; `float cloudTime` @104; `float shadowStrength` @108; `float raymarchSteps` @112; `float lightSteps` @116 |
| Low tier | `float lowCoverage` @120; `lowDensity` @124; `lowScale` @128; `lowWindSpeedMul` @132; `lowBaseHeight` @136; `lowThickness` @140 |
| Mid tier | `float midCoverage` @144; `midDensity` @148; `midScale` @152; `midWindSpeedMul` @156; `midBaseHeight` @160; `midThickness` @164 |
| High tier | `float highCoverage` @168; `highDensity` @172; `highScale` @176; `highWindSpeedMul` @180; `highBaseHeight` @184; `highThickness` @188 |
| Lighting / quality | `float silverLining` @192; `ambientBoost` @196; `sunForwardG` @200; `exposure` @204; `timeScale` @208; `cloudRaycastPixelSize = 2.0f` @212; `glm::vec2 invScreenSize` @216; `glm::vec2 cloudWindDrift` @224 |
| Atmosphere | `glm::vec3 fogColor` @240; `float fogDensity` @252; `glm::vec3 scatterRayleigh` @256; `float fogDistanceDensity` @268; `glm::vec3 scatterMie` @272; `float fogHeightFalloff` @284; `fogReferenceAltitude` @288; `scatterMieG` @292; `atmosphereHeight` @296; `scatterStrength` @300; `fogMaxDistance` @304; `sunScatterIntensity` @308; `sunScatterAmbient` @312; `fogNoiseStrength` @316; `volumetricShadowSteps` @320; `uint32_t atmosphereEnabled` @324; `atmosphereQuality` @328; `float cloudShadowSoftness` @332 |
| Celestial | `glm::vec3 moonDirection` @336; `float moonAngularRadius` @348; `glm::vec3 moonTint` @352; `float moonBrightness` @364; `moonEarthshine` @368; `starMapIntensity` @372; `starMapTilt` @376; `starMapYaw` @380; `uint32_t moonEnabled` @384; `starMapEnabled` @388 |
| Cloud colour | `glm::vec3 cloudTint` @400 (final cloud radiance multiplier); `float cloudTintPadding` @412 |
| Dynamic snow | `uint32_t snowEnabled` @416; `float snowAmount` @420; `snowTemperatureC` @424; `snowLapseRateCPerKm` @428; `snowMaxHeight` @432; `snowMeltTempC` @436; `snowFreezeTempC` @440; `snowSlopeStart` @444; `snowSlopeFull` @448; `snowNoiseScale` @452; `snowTemperatureJitterC` @456; `snowReferenceAltitude` @460; `glm::vec3 snowColor` @464; `snowRoughness` @476 |
| Lunar maps | `uint32_t moonTexturesEnabled` @480 (real albedo/normal/surface bound at 30/31/32) |
| Aurora | `float auroraType` @484 (pattern 0 IFS, 1 ridged noise, 2 plasma curtain, 3 plasma vortex, 4 vertical volumetric; 488..495 is 8 B std140 padding before the first `vec3`); `glm::vec3 auroraColorLow` @496; `float auroraIntensity` @508; `glm::vec3 auroraColorHigh` @512; `float auroraCoverage` @524 (density threshold); `auroraHeight` @528 (elevation top fade); `auroraSpeed` @532; `auroraTwist` @536 (nonlinear twist/warp); `auroraIterations` @540 (chaos-game steps 8..48; IFS only); `auroraGlow` @544 (halo/softness weight); `auroraTime` @548 (global sky clock); `uint32_t auroraEnabled` @552; `float auroraFrame` @556 (per-frame IFS aurora texture layer 0..2) |
| Atmospheric SDF | `glm::vec4 atmSdfMode` @560 (x enabled 0/1, y infiniteRepetition 0/1, z sdfType 0..12, w steps 16..128); `atmSdfLayout` @576 (x spacing, y jitter 0..0.25, z maxDistance, w fadeStart); `atmSdfMaterial` @592 (x fadeEnd, y opacity 0..1, z emission, w roughness 0..1); `atmSdfColor` @608 (rgb colour, w boundRadius); `atmSdfScale` @624 (xyz shapeScale, w rotationSpeed); `atmSdfRotation` @640 (quaternion xyzw from yaw/pitch/roll); `atmSdfPrimitive0` @656; `atmSdfPrimitive1` @672; `atmSdfExtras` @688 (x seed, y positionMode 0 Fibonacci / 1 blue noise / 2 Perlin FBM, z fbmFrequency 0.01..8, w fbmOctaves 1..8) |
| Ground flying dust | `glm::vec4 dustMode` @704 (x enabled 0/1, y steps 8..64, z maxDistance m, w baseHeight m); `dustShape` @720 (x height m, y coverage 0..1, z noiseScale 1/m, w fbmOctaves 1..6); `dustWarp` @736 (x domainWarp 0..4, y turbulence 0..1, z windResponse 0..4, w speed 0..5); `dustMaterial` @752 (x density 0..2, y brightness 0..3, zw reserved 0); `dustColor` @768 (rgb colour, w reserved 0); `dustWind` @784 (xy host-integrated shared-wind drift m, zw reserved 0) |
| Atmospheric SDF motion/surface | `glm::vec4 atmSdfMotion` @800 (x windDrivenPositions 0/1, y organicRotation 0/1, z surfaceMode 0 solid / 1 water, w brushIndex 0..255) |
| Atmospheric SDF mask | `glm::vec4 atmSdfMask` @816 (x maskMode 0 disabled / 1 Perlin FBM / 2 ridged Perlin, y maskFrequency cell units, z maskOctaves, w maskThreshold 0..1); `glm::vec4 atmSdfMaskParams` @832 (x maskMinScale 0.05..1, yzw reserved 0) |
| Moon appearance / illusion | `glm::vec3 moonApparentDirection` @848 (refraction-lifted sky direction for disc/halo); `float moonApparentMagnification` @860; `glm::vec4 moonIllusionParams` @864 (x enabled, y maxMagnification 1..1.6, z horizonInfluence, w curve); `glm::vec4 moonAtmosphereParams` @880 (x refractionEnabled, y refractionLiftRad, z verticalCompression, w haze01); `glm::vec4 moonHaloParams` @896 (x haloEnabled, y haloIntensity, z haloRadiusRad, w elevationDeg) |
| Moonlight / phase / debug | `glm::vec4 moonLightColor` @912 (rgb final linear Moonlight radiance, w active 0/1); `glm::vec4 moonPhaseParams` @928 (x illuminatedFraction, y phaseAngleRad, z phaseFactor, w lightIntensity); `glm::vec4 moonShadowParams` @944 (x castShadows, y shadowSoftness, z physicalDiameterDeg, w apparentDiameterDeg); `glm::vec4 moonTransmittance` @960 (rgb atmospheric transmittance along the Moon path, w atmosphereEnabled) |
| Thunderstorm / surface water | `glm::vec4 lightningColorFlash` @976 (rgb flash colour, w intensity); `lightningDirectionDistance` @992 (xyz sky direction, w distance); `lightningParams` @1008 (seed, age01, duration, visibility gate); `precipitationFx` @1024 (rain intensity, particle density, fall velocity, wind turbulence); `surfaceWaterGrid` @1040 (origin X/Z, cell size, inv cell); `surfaceWaterLayout` @1056 (pool tiles X/Z, tile cells, enabled gate); `surfaceWaterVisual` @1072 (puddle threshold, sensitivity, ripple intensity, wetness response); `surfaceWaterWeather` @1088 (accumulation, evaporation, retention, runoff) |
| Phase 8 spatial climate | `glm::vec4 climateSnow` @1104 (x enabled, yz prevailing wind direction XZ, w snow accumulation scale); `climateAtmosphere` @1120 (x precipitation scale, y orographic strength, z rain-shadow strength, w solar aspect/melt strength); `climateSnowMelt` @1136 (x snow melt scale, y snowline offset m, z ambient wetness, w relative humidity); `climateSolar` @1152 (xyz to-sun direction for aspect melt, w moisture) |
| Phase 9 atmosphere / fog / precipitation | `glm::vec4 atmosphereModel` @1168 (x physical sky 0/1, y ozone absorption strength, z multiple-scattering approximation, w sky LUT exposure); `atmosphereLighting` @1184 (x direct-sun LUT attenuation strength, y ambient sky tint strength, zw reserved); `atmosphereQualityParams` @1200 (x quality tier 0..3, y local-fog taps, z precipitation density scale, w reserved); `atmosphereFog` @1216 (x local-fog density 1/m, y local-fog scale height m, z local-fog max range m, w wind drift response); `atmosphereFogMap` @1232 (x enabled 0/1, y origin X, z origin Z, w inv size X); `atmosphereFogMapRect` @1248 (x inv size Z, y climate cloud coverage −1 off, z climate mean temperature C, w reserved); `precipitationParams` @1264 (x drop size scale, y wind strength, z visibility scale, w manual wind direction radians) |

`static_assert` pins the size to 1280 bytes (80 x `vec4`) and every listed offset. The tail fields are the thunderstorm/surface-water block at 976..1088, the Phase 8 spatial-climate block at 1104..1152 and the Phase 9 atmosphere/fog/precipitation block at 1168..1264. `SkySphere::fillSkyUniform` derives `volumetricShadowSteps` from `AtmosphereQualityProfile` (tier budget 1/2/4/6, or `AtmosphereSettings::volumetricSteps` clamped 1..8 when positive, 0 when `raysEnabled` is false), scales cloud `raymarchSteps` (clamped 4..24) by `cloudRaymarchScale`, clamps `lightSteps` to the tier cap, multiplies all three cloud-tier coverages by `PrecipitationSettings::cloudCoverage` and darkens `cloudTint` by `1 - 0.45 * cloudDarkness`; it packs the model/lighting/quality/local-fog fields from `AtmosphereSettings`, the fog-map origin/inv-size and climate coverage/mean temperature when an `AtmosphereFogMap` is attached, and `precipitationParams` from `PrecipitationSettings`. `moonDirection` remains the authoritative physical direction used by Moonlight/shadows; `moonApparentDirection`, `moonApparentMagnification` and `moonAtmosphereParams.z` drive only the sky disc/halo. The Moon fields are filled from `weather::MoonRuntime` by `SkySphere::fillSkyUniform` (with a defensive fallback when no runtime was set). `SkySphere::fillSkyUniform` packs the aurora block from `SkySettings::aurora` (`src/world/weather/AuroraSettings.hpp`), clamping `auroraType` to 0..`kAuroraTypeCount - 1` and sanitising every value. `AuroraType::Ifs` (0) drives the GPU chaos-game compute passes (`auroraCoverage`, `auroraTwist`, `auroraIterations` and `auroraGlow` feed the resolves; `auroraFrame` selects the per-frame layer 0..2 of the 3-layer 256×256 RGBA32F aurora texture array sampled at binding 33, with 4 coincident sample chains per bin, resolve normalisation by `samples * AURORA_CHAINS`, 3×3 smoothing blended 0.4 raw + 0.6 smoothed before coverage/sqrt shaping and a 5×5 separable Gaussian glow). Types 1..4 (ridged noise, plasma curtain, plasma vortex, vertical volumetric) are evaluated procedurally in the sky shader from the same block and do not read the texture array; `auroraIterations` is IFS-only. `auroraTime` is the global sky clock (`setCloudTime`) scaled by `auroraSpeed`. `SkySphere::init`/`update` set `auroraFrame` from `app->getCurrentFrame() % 3` after `fillSkyUniform`. It also packs the atmospheric SDF block from `AtmosphereSettings::atmosphericSdf` (`src/world/weather/AtmosphericSdfSettings.hpp`) whenever `AtmosphereSettings` are attached, even when `AtmosphereSettings::enabled` is false, sanitising every value (including `positionMode` 0..2, `fbmFrequency` 0.01..8, `fbmOctaves` 1..8), packing the primitive parameters with the shared brush conventions (`params0`/`params1`) and packing the `windDrivenPositions`/`organicRotation` booleans as 0/1 into `atmSdfMotion.xy`, the `surfaceMode` into `.z` (0 solid, 1 water), the clamped 0..255 `brushIndex` into `.w`, the mask mode/frequency/octaves/threshold into `atmSdfMask` (mode 0..2, frequency 0.001..4, octaves 1..8, threshold 0..1) and the clamped 0.05..1 minimum scale into `atmSdfMaskParams.x` (yzw 0); without attached settings the block stays zero/disabled. The ground flying-dust block is packed from the attached `DustSettings` (`src/world/weather/DustSettings.hpp`) with every value sanitised (steps 8..64, coverage 0..1, height >= 0.1, octaves 1..6, domainWarp/windResponse 0..4, turbulence 0..1, speed 0..5, maxDistance >= 1, density/brightness/colour >= 0, `baseHeight` pass-through, `enabled` preserved); `dustWind` carries the host-integrated shared-wind drift (`setDustWindDrift`) regardless of the settings pointer. Without attached settings all dust fields stay zero/disabled.

### `WaterUBO` (176 B)

| Field | Type / offset |
|---|---|
| `viewProjection` | `glm::mat4` @0 |
| `invViewProjection` | `glm::mat4` @64 |
| `viewPosition` | `glm::vec3` @128 |
| `brushAlpha` | `float` @140 |
| `screenSize` | `glm::vec2` @144 |
| `invScreenSize` | `glm::vec2` @152 |
| `brushMode` | `float` @160 (0 overlay, 2 PAINT) |
| `waterBlurEnabled` | `float` @164 |
| `vegetationScaled` | `float` @168 |

### `BrushSdfUBO` (352 B)

All fields are `glm::vec4` unless noted; offsets are sequential from 0 in 16-byte steps.

| Fields | Notes |
|---|---|
| `translate` @0; `scale` @16; `rotation` @32 | xyz translate; xyz scale; rotation quaternion `(x, y, z, w)`. |
| `params0` @48; `params1` @64 | Primitive parameters, per-`sdfType` convention: capsule A/radius, torus radii, tapered radii, or for prism (`sdfType` 12) `x = sides (N >= 3)`, `y = circumradius`, `z = half depth along local Z`, `w = 0`; `params1` holds capsule B / r2. |
| `effect0` @80; `effect1` @96 | `effect0 = amplitude, frequency, threshold, cellSize`; `effect1 = brightness, contrast, unused, unused`. |
| `sweepStart` @112; `bounds` @128 | Previous world translate; xyz bounding-sphere center + w radius (`0` = no brush). |
| `flags` @144 (`glm::uvec4`); `hsv` @160 | `flags = sdfType (0..12), effectType + 1, material index, sweepMode`; xyz paint tint HSV. |
| `viewport` @176; `interp` @192 | `viewport.xy` = target pixels; `interp = factor, enabled`. |
| `targetTranslate` @208; `targetScale` @224; `targetRotation` @240 | Second SDF interpolation target. |
| `targetParams0` @256; `targetParams1` @272; `targetSweepStart` @288; `targetFlags` @304 (`glm::uvec4`) | Second SDF parameters and flags. |
| `bevel` @320 | Tetrahedron edge bevel: x current, y target. |
| `composite` @336 (`glm::uvec4`) | x = program enabled, y = instruction count, z = result stack slot, w = parameter count. |

`static_assert` pins the size to `22 * 16` bytes.

### `CaptureUBO` (112 B)

| Field | Type / offset |
|---|---|
| `viewProjection` | `glm::mat4` @0 |
| `viewPosition` | `glm::vec3` @64 |
| `lightDirection` | `glm::vec3` @80 |
| `lightColor` | `glm::vec3` @96 |

### `SdfParamsUBO` (80 B)

| Field | Type / offset |
|---|---|
| `time` | `float` @0 |
| `maxSteps` | `float = 64.0f` @4 |
| `safety` | `float = 0.7f` @8 |
| `minStep` | `float = 0.05f` @12 |
| `maxStep` | `float = 32.0f` @16 |
| `epsilon` | `float = 0.01f` @20 |
| `earlyTerm` | `float = 0.99f` @24 |
| `renderMode` | `uint32_t = 1u` @28 |
| `debugFlags` | `uint32_t = 0u` @32 |
| `waterDepthEnabled` | `float` @36 |
| `invScreenSize` | `glm::vec2` @40 |
| `raycastPixelSize` | `float = 2.0f` @48 |
| `impostorStart` | `float = 48.0f` @52 |
| `impostorFull` | `float = 80.0f` @56 |
| `grassImpostorDistance` | `float` @60 |
| `sdfLodNear` | `float = 120.0f` @64 |
| `sdfLodFar` | `float = 360.0f` @68 |
| `smokeSamples` | `float = 12.0f` @72 |
| `maxTurbulence` | `float = 0.6f` @76 |

### `WindField` (320 B) and `WindTornado` (64 B)

| Field | Type / offset | Contents |
|---|---|---|
| `WindField::ambientA` | `glm::vec4` @0 | xyz reserved (no mean flow); w = fBm/sway advection speed. |
| `WindField::ambientB` | `glm::vec4` @16 | x base frequency (1/m), y octaves, z lacunarity, w gain. |
| `WindField::ambientC` | `glm::vec4` @32 | x amplitude (m/s), y vertical weight, z seed, w unused. |
| `WindField::tornadoes` | `WindTornado[kWindFieldMaxTornadoes]` @48 | Four wire records (4 x 64 B). |
| `WindField::counts` | `glm::vec4` @304 | x active count, y wind debug mode, z isosurface speed (m/s), w unused. |
| `WindTornado::a` | `glm::vec4` | x baseX, y baseZ, z groundY, w radius (Rankine core). |
| `WindTornado::b` | `glm::vec4` | x height, y strength, z direction sign (-1/0/+1), w phase. |
| `WindTornado::c` | `glm::vec4` | x time scale, y active flag, z wander radius, w wander speed. |
| `WindTornado::d` | `glm::vec4` | x/y drift velocity, z swing amplitude, w swing frequency. |

### `WindParamsUBO` (80 B)

| Field | Type / offset |
|---|---|
| `windStrength` | `float` @0 |
| `windBaseFrequency` | `float` @4 |
| `windSpeed` | `float` @8 |
| `gustFrequency` | `float` @12 |
| `gustStrength` | `float` @16 |
| `skewAmount` | `float` @20 |
| `trunkStiffness` | `float` @24 |
| `noiseScale` | `float` @28 |
| `verticalFlutter` | `float` @32 |
| `turbulence` | `float` @36 |
| `densityEnabled` | `uint32_t` @40 |
| `nearDistance` | `float` @44 |
| `farDistance` | `float` @48 |
| `minFactor` | `float` @52 |
| `windLeanSpeed` | `float = 6.0f` @56 |
| `windSwirlVelocity` | `float = 12.0f` @60 |
| `cameraPosition` | `glm::vec3` @64 |
| `densityFalloff` | `float` @76 |

### `WindParticlesUBO` (224 B)

| Field | Type / offset | Contents |
|---|---|---|
| `viewProjection` | `glm::mat4` @0 | World to clip (frustum test). |
| `invViewProjection` | `glm::mat4` @64 | Clip to world (respawn inside). |
| `timing` | `glm::vec4` @128 | x wind clock, y frame dt, z particle count, w spawn seed. |
| `trail` | `glm::vec4` @144 | x trail duration, y sample interval, z ring capacity, w width (px). |
| `style` | `glm::vec4` @160 | x speed at full red, y peak opacity, zw reserved. |
| `spawn` | `glm::vec4` @176 | x near distance, y far plane, z width (px), w height (px). |
| `cameraPosition` | `glm::vec4` @192 | xyz camera world position, w unused. |
| `extra` | `glm::vec4` @208 | x frustum margin, y fade-in, z wind enabled, w reserved. |

### `VolumetricSunlightUniform` (272 B, std140)

`prevViewProjection` (`glm::mat4` @0); `prevViewPosition` @64; `sunDirectionDay` @80; `sunColor` @96 (rgb scene sun radiance, w sunScattering); `phase` @112 (rayleigh, mie, mieAnisotropy, forwardScattering); `phase2` @128 (backwardScattering, shaftAnisotropy, shaftIntensity, shaftContrast); `medium0` @144 (density, homogeneousFog, scaleHeight, referenceAltitude); `medium1` @160 (localDensity, localRange, intensity, scattering); `rangeParams` @176 (maxDistance, earlyOutTransmittance, samples, crepuscular); `shadowParams` @192 (sunShadows, shadowMaxDistance, shadowSoftness, shadowSteps); `shadowParams2` @208 (shadowCellSize, cloudShadows, cloudShadowStrength, temporalEnabled); `temporalParams` @224 (historyWeight, depthRejection, historyValid, frameIndex); `debugParams` @240 (debugView, jitterStrength, reserved, reserved); `scatteringColor` @256 (rgb, reserved). All offsets are pinned by `static_assert` in both C++ and GLSL.

### `WindRaymarchUBO` (112 B)

| Field | Type / offset | Contents |
|---|---|---|
| `invViewProjection` | `glm::mat4` @0 | Clip to world. |
| `surface` | `glm::vec4` @64 | x target speed (m/s), y max march distance, z steps, w opacity. |
| `viewport` | `glm::vec4` @80 | x width, y height, z wind clock, w unused. |
| `cameraPosition` | `glm::vec4` @96 | xyz camera world position, w unused. |

### Settings structs (CPU only)

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `TornadoSettings` | `TornadoSettings.hpp` | `glm::vec2 baseXZ`; `float groundY = 0.0f`, `radius = 25.0f`, `height = 120.0f`, `strength = 30.0f`, `direction = 1.0f`, `phase = 0.0f`, `deltaTime = 1.0f`; `glm::vec2 driftVelocity`; `float wanderRadius = 0.0f`, `wanderSpeed = 0.0f`, `swingAmplitude = 0.0f`, `swingFrequency = 0.0f`; `bool active = false` | Edited by the wind widget; packed into `WindTornado` by `VegetationRenderer`. |
| `WindFieldSettings` | `WindFieldSettings.hpp` | `std::array<TornadoSettings, kWindFieldMaxTornadoes> tornadoes`; `int windDebugMode = 0`; `float windDebugIso = 8.0f` | Debug modes: 0 off, 1 velocity heat volume, 2 velocity isosurface, 3 compression heat volume, 4 direction volume. |
| `kWindFieldMaxTornadoes` | `WindFieldConstants.hpp` | `inline constexpr uint32_t = 4` | Mirrored in `shaders/ubo/WindField.glsl`. |
| `kWindFieldBinding` | `WindFieldConstants.hpp` | `inline constexpr uint32_t = 27` | Shared wind-field descriptor binding. |
| `kWindFbmMaxOctaves` | `WindFieldConstants.hpp` | `inline constexpr uint32_t = 6` | GLSL fBm loop bound (`WIND_FBM_MAX_OCTAVES`). |

## Free functions

```cpp
void fillLightingUniform(UniformObject& ubo,
                         const lighting::LightCollection& lights,
                         const glm::vec3& extraPointPosition = glm::vec3(0.0f),
                         const glm::vec3& extraPointRadiance = glm::vec3(0.0f),
                         float extraPointRange = 0.0f);
```

`LightingUpload.hpp/.cpp`: packs only enabled lights (up to 4 directional/32
point), fills `lightCounts`, and mirrors the first enabled directional into
`lightDirection`/`lightElevation`/`lightColor`. With no enabled directional it
writes zero colour and a night-safe `(0, 1, 0)` direction. If any component of
`extraPointRadiance` is positive and a point slot is free, one extra point
light is appended after the scene-owned point lights with
`positionRange = (extraPointPosition, extraPointRange)`,
`colorShadow = (extraPointRadiance, 0)` (no shadow rays) and fixed attenuation
`(1.0, 0.09, 0.032)` (`attenuation.w = 1`); `pointCount` is incremented. The
extra arguments default to disabled, so existing two-argument callers are
unchanged.

## Contracts

- `std140` rules apply: `vec3`/`vec4`/`mat4` align to 16 bytes, so scalars are placed explicitly and padded. GLSL `bool` is not host-shareable; flags are `uint32_t` on the CPU.
- Each struct is uploaded verbatim with `memcpy` into a host-visible buffer; its `static_assert`s pin size and offsets. Change the C++ struct and the GLSL twin in the same commit.
- The canonical scene block is `UniformObject`; renderers that need a subset still bind the same full block at set 0, binding 0.
- `WindField` lives in one shared buffer at set 0, binding 27; `WindFieldSettings`/`TornadoSettings` are CPU-side widget state and are not uploaded directly.
- Related APIs: [`../ssbo/API.md`](../ssbo/API.md), [`../resources/API.md`](../resources/API.md), [`../includes/shader/API.md`](../includes/shader/API.md), [`../../shaders/ubo/README.md`](../../shaders/ubo/README.md).

### `MatrixSphereUniform` (672 B)

| Offset | Field |
|---|---|
| 0 | `glm::mat4 viewProjection` |
| 64 | `glm::mat4 invViewProjection` |
| 128 | `glm::vec4 cameraPosTime` (xyz camera, w absolute time) |
| 144 | `glm::vec4 viewportSize` (xy pixels, zw inverse) |
| 160 | `glm::vec4 sphereCenterRadius` (xyz centre, w radius) |
| 176 | `glm::vec4 sphereBaseParams` (rgb shell colour, w transparency) |
| 192 | `glm::vec4 emissionParams` (rgb emission, w intensity) |
| 208 | `glm::vec4 internalParams` (x internal light, y rim, z local light, w rain brightness) |
| 224 | `glm::vec4 rainParams` (x trail, y glyph size, z chars/stream, w stream count) |
| 240 | `glm::vec4 shadowParams0` (x enabled, y intensity, z softness, w bias) |
| 256 | `glm::vec4 shadowParams1` (x opacity, y distance, z receiver strength, w on shell) |
| 272 | `glm::vec4 shadowFlags` (x between symbols, y shadow far, z resolution, w reserved) |
| 288 | `glm::mat4 faceViewProjection[6]` (cube face view-projections) |

### `MatrixLensFlareUniform` (80 B)

`sphereCenterRadius` @0, `emissionColorIntensity` @16, `flareShape0` @32 (threshold, halo radius, streak intensity, streak length), `flareShape1` @48 (ghost intensity, ghost count, chromatic strength, starburst intensity), `flareFlags` @64 (enabled, occlusion strength, matrix active, reserved).

`SkyUniform` is triple-buffered per frame slot by `SkySphere` (`skyBuffers[3]`) so offline frames in flight never read a later frame's `windTime`/`cloudTime`/atmosphere/moon state; binding 6 in each main descriptor set and descriptor-buffer slot points at that frame's buffer.

## `ProceduralLighting.hpp` and spot encoding

```cpp
namespace proceduralLighting {
inline constexpr float kDirectionalSpotSoftness = 0.35f;
float outerCosineFromBeamAngleDeg(float beamAngleDeg);
float encodedDirectionalEnabledW(float outerCosine);
bool directionalIsSpot(float enabledW);
float directionalSpotOuterCosine(float enabledW);
float directionalSpotInnerCosine(float outerCosine);
float directionalSpotFactor(float enabledW, float cosAngle);
float schlickFresnel(float f0, float cosTheta);
float dielectricFresnel(float cosTheta, float f0 = 0.04f);
float reflectionMix(float reflectionStrength, float metallic, float roughness,
                    float cosTheta, float ao);
}
```

`fillLightingUniform(..., float spotLightFactor = 1.0f)` writes spot
directional records as `directionEnabled = (direction, 1 + cos(beam/2))`,
`params = (intensity, spotPosition)`, with `colorShadow.rgb = color * intensity
* spotLightFactor * 0.08` for spots (clamped factor 0..2; the 0.08
`kSpotFlatCompatibilityScale` keeps the flat fallback at legacy directional
brightness while the live shader applies the inverse 12.5 cone gain). Non-spot lights keep the
legacy layout (`enabled.w = 1`, `params = (intensity, 0,0,0)`) and are
unaffected. The `ProceduralLighting` formulas are unit-tested in
`tests/stadium_procedural_materials_test.cpp`.
