# `src/world/weather/` API

Season, weather and time-of-day model plus the system that applies/blends it
into the live renderer settings, including the active scene's directional
light. Every type lives in its own header (the
one-type-per-header rule in [`../docs/specs/coding-rules.md`](../docs/specs/coding-rules.md));
include the owning header directly rather than an umbrella.

## Enums

| Type | Header | Values | Notes |
|---|---|---|---|
| `weather::Season` | `WeatherSeason.hpp` | `Spring = 0`, `Summer`, `Autumn`, `Winter`, `Count` | Base palette index. `builtInSeasonState()` returns the authored look for a value. |
| `weather::Preset` | `WeatherPreset.hpp` | `Clear = 0`, `PartlyCloudy`, `Overcast`, `Rain`, `Storm`, `Fog`, `Snow`, `Count` | Weather modifiers applied on top of the season by `applyPreset()`. |
| `weather::TimeOfDay` | `WeatherTimeOfDay.hpp` | `Dawn = 0`, `Morning`, `Noon`, `Afternoon`, `Sunset`, `Night`, `Count` | Sun position/tint profiles applied by `applyTimeOfDay()`. |
| `CloudMorphologyProfile` | `CloudMorphologyProfile.hpp` | `Cumulus = 0`, `ToweringCumulus = 1`, `Cumulonimbus = 2`, `Stratocumulus = 3`, `Stratus = 4`, `Cirrus = 5`, `Count` | Per-tier cloud morphology archetype; mirrored into `SkyUniform::low/mid/highMorphology.x`. Names `kCloudMorphologyProfileNames`, count `kCloudMorphologyProfileCount`; slugs/parser helpers. |
| `AuroraType` | `AuroraType.hpp` | `Ifs = 0`, `RidgedNoise = 1`, `Plasma = 2`, `PlasmaVortex = 3`, `VerticalVolumetric = 4`, `Count` | Selectable aurora pattern (IFS GPU chaos-game texture vs procedural ridged-noise/plasma/plasma-vortex/vertical-volumetric); mirrored into `SkyUniform::auroraType`. |
| `AtmosphereScaleMode` | `AtmosphereScaleMode.hpp` | `LocalWorld = 0`, `PlanetScale = 1`, `Count` | Operating scale; LocalWorld preserves existing flat scenes, PlanetScale enables curvature-aware sky/horizon/space geometry. Packed into `SkyUniform::atmospherePlanet.x`. |
| `AtmosphereModel` | `AtmosphereModel.hpp` | `ArtisticGradient = 0`, `PhysicalScattering = 1` | Master sky-radiance model; `PhysicalScattering` evaluates the baked Rayleigh/Mie/ozone LUTs, `ArtisticGradient` keeps the authored gradient. Mirrored into `SkyUniform.atmosphereModel.x`; included by `AtmosphereSettings.hpp`. |
| `AtmosphereQuality` | `AtmosphereQuality.hpp` | `Low = 0`, `Medium = 1`, `High = 2`, `Ultra = 3` | Mirrored into `SkyUniform.atmosphereQuality` and `atmosphereQualityParams.x`; concrete budgets in `AtmosphereQualityProfile`; included by `AtmosphereSettings.hpp`. |
| `AtmosphericSdfSurfaceMode` | `AtmosphericSdfSurfaceMode.hpp` | `Solid = 0`, `Water = 1` | Atmospheric-SDF surface shading mode; mirrored into `SkyUniform.atmSdfMotion.z` and included by `AtmosphericSdfSettings.hpp`. |
| `AtmosphericSdfMaskMode` | `AtmosphericSdfMaskMode.hpp` | `Disabled = 0`, `Perlin = 1`, `RidgedPerlin = 2` | Cell-space SDF repetition mask mode; mirrored into `SkyUniform.atmSdfMask.x` and included by `AtmosphericSdfSettings.hpp`. |
| `VolumetricSunlightPreset` | `VolumetricSunlightPreset.hpp` | `Disabled = 0`, `SubtleClearAtmosphere`, `BrightSunlight`, `ForestSunbeams`, `IndoorWindowRays`, `MistyMorning`, `DenseFog`, `CinematicGodRays`, `Count` | Built-in Volumetric Lighting presets. |
| `VolumetricDebugView` | `VolumetricDebugView.hpp` | `Off = 0`, `FinalVolumetricOutput`, `Density`, `SunlightVisibility`, `ShadowVisibility`, `ScatteringContribution`, `AccumulatedTransmittance`, `Count` | Volumetric-pass diagnostic views. |

Name tables (UI labels, same order as the enums):

```cpp
inline constexpr const char* kSeasonNames[];
inline constexpr const char* kPresetNames[];
inline constexpr const char* kTimeOfDayNames[];
inline constexpr const char* kAuroraTypeNames[]; // "IFS Fractal", "Ridged Noise", "Plasma Curtain", "Plasma Vortex", "Vertical Volumetric"
inline constexpr int kSeasonCount;    // 4
inline constexpr int kPresetCount;    // 7
inline constexpr int kTimeOfDayCount; // 6
inline constexpr int kAuroraTypeCount; // 5
```

## Classes

The directional light type moved to [`../lighting/API.md`](../lighting/API.md)
(`lighting::DirectionalLight` / `lighting::LightCollection`). `WeatherSystem`
borrows the active scene's collection and authors its first directional light;
it never owns a light instance.

## Structs

### `weather::State` (`WeatherState.hpp`)

Flat, GPU-independent look. Every field is copied into a settings block by
`WeatherSystem::write()`; the defaults reproduce the engine's original
environment. The celestial, snow and dust values reuse the authored POD blocks
(`NightSettings`, `StarSettings`, `MoonSettings`, `AuroraSettings`,
`SnowSettings`, `DustSettings`), so capture and write are one copy per group. The water fields are **multipliers** over
each layer's authored look (`waterTint`, `causticTint`,
`waterReflectionScale`), not absolute colours, so extra demo/special water
layers keep their identity.

| Group | Fields (types) |
|---|---|
| Sun | `sunColor` (`glm::vec3`), `sunIntensity` (`float`), `sunAzimuthDeg`, `sunElevationDeg` (`float`, elevation **above** the horizon) |
| Day sky | `skyHorizon`, `skyZenith` (`glm::vec3`), `skyWarmth`, `skyExponent`, `sunFlare` (`float`) |
| Night sky | `night` (`NightSettings`): `horizon`, `zenith` (`glm::vec3`), `intensity` (1 = full authored night gradient, 0 = black) |
| Stars | `stars` (`StarSettings`): `intensity`, `mapEnabled` (`bool`), `mapIntensity`, `mapTiltDeg`, `mapYawDeg` |
| Moon | `moon` (`MoonSettings`): `enabled` (`bool`), `azimuthDeg`, `elevationDeg` (base position), `distanceKm`, `distanceVariationKm`, `autoOrbit` (`bool`), `orbitPhaseDeg` (live orbital phase applied to position/distance and preserved across weather writes), `orbitInclinationDeg`, `orbitSpeed`, `brightness`, `earthshine`, `tint` (`glm::vec3`), `illusionEnabled` (`bool`), `illusionMaxMagnification`, `illusionHorizonInfluence`, `illusionCurve`, `atmosphericRefraction` (`bool`), `atmosphericCompression`, `haloEnabled` (`bool`), `haloIntensity`, `haloRadiusDeg`, `moonlightEnabled` (`bool`), `moonlightIntensity`, `moonlightColor` (`glm::vec3`), `moonlightPhaseIntensity` (`bool`), `moonlightAtmosphericAttenuation` (`bool`), `moonlightShadows` (`bool`), `moonlightShadowSoftness` |
| Aurora | `aurora` (`AuroraSettings`): `enabled` (`bool`), `type` (`AuroraType`), `intensity`, `speed`, `coverage` (density threshold), `height` (elevation top fade), `twist` (nonlinear twist/warp), `iterations` (`int`, 8..48 chaos-game steps per compute sample chain; IFS only), `glow` (halo/softness weight), `colorLow`, `colorHigh` (`glm::vec3`) |
| Clouds | `cloudTint` (`glm::vec3`), `cloudExposure`, `cloudDensityScale`, `lowCoverage`, `midCoverage`, `highCoverage`, `lowDensity`, `midDensity`, `highDensity`, `cloudShadowStrength`, `cloudSilverLining`, `cloudAmbientBoost`, `cloudSunForwardG` |
| Atmosphere | `fogColor` (`glm::vec3`), `fogDensity`, `fogDistanceDensity`, `scatteringScale`, `sunScattering`, `ambientTinting` |
| Water | `waterTint`, `causticTint` (`glm::vec3`), `waterReflectionScale` |
| Wind | `windAmplitude` (peak m/s), `windSpeed` (evolution) |
| Foliage | `foliageTint` (`glm::vec3`), `foliageTintStrength` |
| Snow | `snow` (`weather::SnowSettings`) |
| Dust | `dust` (`weather::DustSettings`) |

### Settings blocks

The authored settings blocks are declared in this folder and included by the
renderers and editor tabs by path (`src/world/weather/SkySettings.hpp`, ...):

| Type | Header | Summary |
|---|---|---|
| `SkySettings` | `SkySettings.hpp` | Sky mode, day gradient, sun flare, plus the nested `NightSettings night`, `StarSettings stars`, `MoonSettings moon` and `AuroraSettings aurora` blocks (including `aurora.type`). |
| `NightSettings` | `NightSettings.hpp` | Night gradient: `horizon`, `zenith` (`glm::vec3`), `intensity` (1 = full authored night gradient, 0 = black); `lerpNight()`. |
| `StarSettings` | `StarSettings.hpp` | `intensity` (procedural field), `mapEnabled`, `mapIntensity`, `mapTiltDeg`, `mapYawDeg` (Milky Way photo); `lerpStars()`. |
| `MoonSettings` | `MoonSettings.hpp` | `enabled`, `azimuthDeg`, `elevationDeg`, `distanceKm`, `distanceVariationKm`, `autoOrbit`, `orbitPhaseDeg`, `orbitInclinationDeg`, `orbitSpeed`, `brightness`, `earthshine`, `tint`; Moon Illusion `illusionEnabled`, `illusionMaxMagnification` (clamped 1.0..1.6), `illusionHorizonInfluence` (0..1), `illusionCurve`; atmospheric `atmosphericRefraction`, `atmosphericCompression` (0..1), `haloEnabled`, `haloIntensity`, `haloRadiusDeg`; Moonlight `moonlightEnabled`, `moonlightIntensity` (0..4), `moonlightColor` (default subtle cool white), `moonlightPhaseIntensity`, `moonlightAtmosphericAttenuation`, `moonlightShadows`, `moonlightShadowSoftness`; constants `kMoonRadiusKm = 1737.4f`, `kMoonMeanDistanceKm = 384400.0f`; `lerpMoon()`, `sanitizeMoon()`. |
| `MoonRuntime` | `MoonRuntime.hpp` | Per-frame CPU-derived state filled once by `MyApp`: `physicalDirection`, `apparentDirection`, `lightDirection`, `elevationDeg`, `apparentElevationDeg`, `currentDistanceKm`, double `physicalDistanceMeters`, `glm::dvec3 relativeEarthCentredMeters` (Earth->Moon orbital state derived from the same sanitized `MoonSettings` equations for the planetary coordinate layer), `physicalAngularRadiusRad`, `physicalAngularDiameterDeg`, `apparentMagnification`, `apparentAngularDiameterDeg`, `phaseAngleRad`, `illuminatedFraction`, `phaseFactor`, `waxingSign`, `refractionOffsetRad`, `verticalCompression`, `haze01`, `atmosphericTransmittance`, `atmosphericTransmittanceLuma`, `moonlightEnabled`, `castShadows`, `moonlightColor`, `moonlightIntensity`, `shadowSoftness`, `haloEnabled`, `haloIntensity`, `haloRadiusRad`. |
| `MoonPreset` | `MoonPreset.hpp` | `Realistic = 0`, `Cinematic`, `Exaggerated`, `Count`; `kMoonPresetNames`, `kMoonPresetCount`; `applyMoonPreset(MoonSettings&, MoonPreset)`. |
| `AuroraSettings` | `AuroraSettings.hpp` | Selectable aurora pattern: `enabled` master, `type` (`AuroraType`, default `Ifs`), `intensity`, `speed`, `coverage` (0..1 density threshold; IFS maps it to `(1-coverage)*2.5`, procedural types to their smoothstep core/halo), `height` (elevation top fade), `twist` (nonlinear/warp strength), `iterations` (8..48 IFS steps per compute sample chain, after burn-in `max(1, iterations/4)`; used only by `Ifs`), `glow` (halo/softness weight), `colorLow`/`colorHigh` (`glm::vec3`); `lerpAurora()`. |
| `WeatherRegionType` | `WeatherRegionType.hpp` | `HighPressure = 0`, `LowPressure`, `ColdFront`, `WarmFront`, `StationaryFront`, `OccludedFront`, `StormCell`, `ConvectiveCell`, `PrecipitationRegion`, `WindZone`, `Count` | Editable Weather Lab systems; `kWeatherRegionTypeNames`, names/display/parser and `weatherRegionIsFront()`. |
| `WeatherEvolutionMode` | `WeatherEvolutionMode.hpp` | `Disabled = 0`, `Natural = 1`, `Assisted = 2`, `DirectOverride = 3`, `Count` | Evolution interaction mode; names/slugs/parser. |
| `WeatherEvolutionStage` | `WeatherEvolutionStage.hpp` | `Clear = 0`, `CumulusForming`, `FairCumulus`, `ToweringCumulus`, `Cumulonimbus`, `Thunderstorm`, `Dissipating`, `Overcast`, `Count` | Classified stage readout; rendering consumes continuous fields. |
| `WeatherScenario` | `WeatherScenario.hpp` | `ClearConditions = 0`, `FairWeatherCumulus`, `Overcast`, `IncomingColdFront`, `WarmAndHumid`, `DevelopingThunderstorms`, `MatureThunderstorm`, `WidespreadRain`, `ClearingAfterRain`, `Count` | Starting-condition scenarios via `applyWeatherScenario(scenario, settings)`. |
| `WeatherEvolutionSettings` | `WeatherEvolutionSettings.hpp` | mode, timeScale, fixedStepSeconds, maxSubSteps, seed, autoPrecipitation, humidity, temperatureOffsetC, pressureOffsetHpa, stability, verticalMotion, convectiveActivity, windShear, cloudFormationRate, cloudGrowthRate, cloudDissipationRate, precipitationPotential, stormDevelopment, frontEnabled/DirectionDeg/SpeedKmh/WidthKm/Strength/InitialPositionKm, stormEnabled/InitialStrength/RadiusKm; `sanitize()`. |
| `WeatherEvolutionState` | `WeatherEvolutionState.hpp` | Trivially copyable state (simTime, accumulator, humidity, temperatureC, pressureHpa, stability, verticalMotion, convection, cloudWater, cloudDevelopment, developmentTrend, precipitationPotential/Rate, stormIntensity, windX/Z/shear, frontPositionKm/Strength, stormCenterX/ZKm/RadiusKm, visibilityKm, surfaceWetness, evaporationPotential, external forcing fields (forcingPressureHpa/TemperatureC/Humidity/VerticalMotion/Convection/WindX/WindZ/Precipitation), rngState, stage). |
| `CloudDynamicsSettings` | `CloudDynamicsSettings.hpp` | Renderer snapshot (enabled, time, humidity, temperatureC, pressureHpa, stability, verticalMotion, convection, cloudDevelopment, cloudWater, precipitationPotential/Rate, stormIntensity, windX/Z/shear, frontDirX/Z, frontPositionKm/WidthKm/Strength, stormCenterX/ZKm/RadiusKm, developmentStage, visibilityKm, surfaceWetness, evaporationPotential); `sanitize()`. |
| `WeatherRegion` | `WeatherRegion.hpp` | Lab system record: `type`, `name`, `enabled`, `xKm/zKm`, `extentKm/widthKm`, `strength`, `directionDeg/speedKmh`, `temperatureDeltaC/humidityDelta/pressureDeltaHpa/verticalMotion/convectionDelta/precipitationDelta`, `windX/windZ`, `curvature`, `points[8]`/`pointCount`;  - `make(type,xKm,zKm)` defaults and `sanitize()` (with ≥2 points the centroid and chord normal define `xKm/zKm/directionDeg`). |
| `WeatherLabSample` | `WeatherLabSample.hpp` | Diagnostic sample: altitude/temperature/humidity/pressure/wind speed+dir/vertical/stability/convection/cloud coverage+development/precip potential+rate/storm/wetness/visibility/fog/front+storm influence. |
| `WeatherLabCheckpoint` | `WeatherLabCheckpoint.hpp` | `name`, evolution settings/state, regions. |
| `WeatherLabExperiment` | `WeatherLabExperiment.hpp` | `valid`, `name`, evolution settings/state, regions. |
| `WeatherLabModel` | `WeatherLabModel.hpp` | `name()/setName()`, `regions()/selected()/addRegion()/removeSelected()/duplicateSelected()/clearRegions()`, `applyForcing(evolution,dt)`, `sampleAtmosphere(state,xKm,zKm,altitude)`, `sampleCrossSection(state,xKm,zKm,altMax,samples)`, `captureCheckpoint()/restoreCheckpoint()`, `captureExperiment(slot,evolution)/applyExperiment(slot,evolution)`, `serialize/deserialize/saveScenario/loadScenario` (format `vkweatherlab` v1 with name/settings/state/regions/checkpoints/baseline), `resetAll()`; transient front/storm overrides shadow and restore the authored baseline settings when enabled regions disappear. |
| `WeatherEvolution` | `WeatherEvolution.hpp` | Deterministic fixed-step model: `configure(settings)`, `reset()`, `settings()`, `state()`, `update(realDt, ambientTempC, ambientHumidity, windX, windZ, dayFactor, paused)`, `writeCloudDynamics(out)`, `updateStage()`. |
| `CloudSettings` | `CloudSettings.hpp` | Three altitude tiers (height/thickness/coverage/density/scale/wind speed multiplier), global wind response, time scale, detail/lighting terms, tint, exposure and step budgets; appended per-tier `CloudMorphologySettings lowMorphology/midMorphology/highMorphology` (defaults Cumulus / Stratocumulus / Cirrus); Phase 2 user-owned lighting fields `directLightIntensity` (1), `multipleScattering` (0.55), `internalLightAttenuation` (1), `densityLightingResponse` (0.5), `ambientSkyContribution` (0.65), `moonlightContribution` (1), `lightningIllumination` (1), the Phase 3 `CloudDynamicsSettings dynamics` renderer snapshot; Phase 5 multi-scale LOD controls `lodFeaturePixels` (2.0, 0.25..12), `lodTransitionWidth` (0.6, 0.1..1.8), `lodCloseDetail` (1.0, 0.05..1), `lodMediumDetail` (1.0, 0.05..1), `lodDistantQuality` (0.85, 0..1) `shadowDetail` (0.8, 0..1), Phase 6 `cloudShadowOpticalDepth` (1.0, 0..2) and `cloudShadowOverlapFloor` (0.10, 0..0.5). |
| `CloudMorphologySettings` | `CloudMorphologySettings.hpp` | Per-tier morphology: `profile` (`CloudMorphologyProfile`), `formationScale` (0.35..2), `verticalDevelopment` (0..1.5), `lobeScale` (0.4..1.8), `structuralComplexity` (0..1), `anvilDevelopment` (0..1), `edgeErosion` (0..1), `internalDensityVariation` (0..1); `forProfile()` defaults and `sanitize()`. |
| `AtmosphereSettings` | `AtmosphereSettings.hpp` | Fog colour/density/height falloff, Rayleigh/Mie terms (`rayleigh`, `mie`, `mieAnisotropy`, `scatteringScale`, `atmosphereHeight`, `scatteringStrength`, `sunScattering`, `ambientTinting`, `maxDistance`), Phase 9 physical fields (`model`, `absorption` ozone multiplier, `multiScattering`, `skyExposure`, `sunAttenuation`, `ambientSkyLight`), terrain-aware local fog (`localFogDensity`, `localFogHeight`, `localFogRange`, `localFogWindResponse`), cloud-shadow softness, quality tier, `volumetricSteps` (default `0` = quality-profile tier budget; positive values clamped 1..8 and combined with the tier minimum), `raysEnabled` and the nested `AtmosphericSdfSettings atmosphericSdf` block. `SkySphere::fillSkyUniform` writes zero steps when rays are off, so the shader skips the whole quadrature. The nested SDF block is packed independently of `enabled` and is never captured/written by `WeatherSystem`, so it stays user-owned/live across weather transitions. |
| `AtmosphericSdfSettings` | `AtmosphericSdfSettings.hpp` | Repeated brush-style SDF atmospheric weather mode: `enabled`, `infiniteRepetition`, `sdfType` (BrushEntry ids 0..12), shape/rotation, primitive parameters, configurable positioning (`positionMode` 0 Fibonacci / 1 blue-noise IGN / 2 Perlin FBM, `fbmFrequency`, `fbmOctaves`, `jitter`, `seed`), mask mode (`maskMode` Disabled/Perlin/RidgedPerlin, `maskFrequency`, `maskOctaves`, `maskThreshold`, `maskMinScale`), optional `windDrivenPositions` and `organicRotation` motion toggles (both default off), `surfaceMode` Solid/Water with `brushIndex` (scene material/brush index, 0..255), distance fade/march range, appearance and conservative `boundRadius()`. |
| `WindSettings` | `WindSettings.hpp` | Shared ambient wind block; see below. |
| `DustSettings` | `DustSettings.hpp` | Procedural ground flying-dust volume (3D noise/fBm/turbulence, animated domain warp, shared wind), raymarch reach/steps, brightness and colour; `lerpDust()`. |
| `VolumetricSunlightSettings` | `VolumetricSunlightSettings.hpp` | Shadow-aware volumetric sunlight block stored in `Settings::volumetricSunlight` (disabled by default): `enabled`, `crepuscular`, `intensity`, `scattering`, `maxDistance`, `density`, `resolutionScale` (0.25..1.0), `samples` (8..128), `earlyOutTransmittance`, `sunScattering`, `sunShadows`, `shadowMaxDistance`, `shadowSoftness`, `shadowSteps` (1..256), `shadowCellSize` (0 = auto), `shaftIntensity`, `shaftContrast`, `shaftAnisotropy`, `rayleigh`, `mie`, `mieAnisotropy`, `forwardScattering`, `backwardScattering`, `color`, `homogeneousFog`, `scaleHeight`, `referenceAltitude`, `localDensity`, `localRange`, `cloudShadows`, `cloudShadowStrength`, `temporalEnabled`, `temporalHistory` (0..0.97), `depthRejection`, `debugView`. Helpers: `volumetricSunlightPresetName()`, `volumetricSunlightPresetDisplayName()`, `volumetricDebugViewName()`, `volumetricDebugViewDisplayName()`, `sanitizeVolumetricSunlightSettings()`, `applyVolumetricSunlightPreset()`, `volumetricSunlightSettingsSignature()`; constants `kVolumetricSunlightPresetCount`, `kVolumetricDebugViewCount`. |

### `AtmosphereQualityProfile` (`AtmosphereQualityProfile.hpp`)

Deterministic per-tier budget table (all members public, default-constructible
aggregate):

```cpp
struct AtmosphereQualityProfile {
    int transmittanceWidth, transmittanceHeight; // effective CPU bake size (resident LUT stays 64x32)
    int skyLutAzimuth, skyLutElevation, skyLutSunElevation; // effective 3D bake dims (resident 32x24x24)
    int skyIntegrationSteps;
    int volumetricShadowSteps;
    int localFogSamples;
    float cloudRaymarchScale;
    int cloudLightSteps;
    bool cloudShadowMidHigh;
    float precipitationDensityScale;
    bool temporalAccumulation; // always false (no temporal history buffer)
    static constexpr AtmosphereQualityProfile forQuality(AtmosphereQuality q);
    static constexpr const char* name(AtmosphereQuality q);
};
```

| Tier | Transmittance | Sky LUT | Integration | Cloud-shadow taps | Local-fog taps | Cloud raymarch scale / light steps | Mid/high cloud shadow | Precip density scale |
|---|---|---|---|---|---|---|---|---|
| `Low` | 32×16 | 12×8×8 | 4 | 1 | 1 | 0.5 / 1 | no | 0.5 |
| `Medium` | 48×24 | 16×12×12 | 8 | 2 | 2 | 1.0 / 2 | yes | 0.75 |
| `High` | 64×32 | 24×16×16 | 12 | 4 | 4 | 1.5 / 3 | yes | 1.0 |
| `Ultra` | 64×32 | 32×24×24 | 16 | 6 | 6 | 2.0 / 4 | yes | 1.25 |

### `AtmosphereLut` (`AtmosphereLut.hpp`)

CPU-baked compact atmospheric LUTs; owns no GPU resources and is Vulkan-free.
Resident storage is fixed capacity (`kTransmittanceStorageWidth = 64`,
`kTransmittanceStorageHeight = 32`, `kSkyStorageWidth = 32`,
`kSkyStorageHeight = 24`, `kSkyStorageDepth = 24`, RGBA32F row-major; sky x
fastest, then y, then z); `kPlanetRadius = 6360000`, `kTopAltitude = 100000`.

```cpp
void bake(const AtmosphereSettings& settings, AtmosphereQuality quality);
bool valid() const;
int transmittanceWidth() const; int transmittanceHeight() const;
int skyWidth() const; int skyHeight() const; int skyDepth() const;
int effectiveTransmittanceWidth() const; int effectiveTransmittanceHeight() const;
int effectiveSkyWidth() const; int effectiveSkyHeight() const; int effectiveSkyDepth() const;
int integrationSteps() const;
const std::vector<float>& transmittanceRGBA() const;
const std::vector<float>& skyRGBA() const;
glm::vec3 sampleTransmittance(float altitudeMeters, float cosZenith) const;
glm::vec3 sunTransmittance(float altitudeMeters, const glm::vec3& sunDir) const;
glm::vec3 sampleSkyRaw(const glm::vec3& dir, const glm::vec3& sunDir) const;
glm::vec3 sampleSky(const glm::vec3& dir, const glm::vec3& sunDir,
                    float cameraAltitudeMeters) const;
std::size_t memoryBytes() const;
```

Transmittance LUT = view-zenith × altitude optical depth of Rayleigh + Mie +
ozone through a spherical atmosphere; sky-view LUT = relative sun azimuth ×
view elevation × sun elevation radiance from single scattering plus the
multiple-scattering approximation. `bake()` is deterministic for one
settings/quality pair; CPU sample methods mirror the GLSL lookup formulas in
`shaders/includes/weather/AtmosphereLut.glsl`.

### `AtmosphereFogMap` (`AtmosphereFogMap.hpp`)

Compact CPU-baked terrain + local-fog potential map derived from the Phase 8
`ClimateField` (no duplicate climate model). `kDefaultResolution = 64`;
64×64 RGBA float stores R = terrain elevation (m), G = local fog potential
[0,1] (humidity/wetness/valley pooling/cold fog), B = relative humidity, A =
moisture availability.

```cpp
bool build(const ClimateField& field, int resolution = kDefaultResolution);
void clear();
bool valid() const;
int width() const; int height() const;
float originX() const; float originZ() const;
float sizeX() const; float sizeZ() const;
glm::vec4 sample(float x, float z) const; // clamped; (height, fogPotential, humidity, moisture)
const std::vector<float>& rgba() const;
std::size_t memoryBytes() const;
float localDensityAt(const glm::vec3& worldPos, float densityPerMeter,
                     float heightMeters) const;
```

`build()` returns false when the field is disabled/invalid or its bounds are
degenerate; `sample()` is bilinear clamped to map bounds; `localDensityAt()`
is the CPU mirror of the shader local-fog density used by tests.

`AuroraSettings` is evaluated on the GPU. `type` is packed into
`SkyUniform::auroraType` at offset 484 (0..`kAuroraTypeCount - 1`; invalid
values are clamped) and selects the pattern evaluated by
`shaders/includes/weather/Aurora.glsl` / `AuroraVariants.glsl`:

- `Ifs = 0` (default): the GPU-accumulated IFS texture path. While `enabled`
  and `intensity > 0`, `shaders/computation/weather/AuroraAccumulate.comp`
  dispatches 256×256×4 threads (`AURORA_CHAINS = 4` coincident sample chains per
  bin; 262144 threads = 4096 groups of 64), each thread running one chaos-game
  sample chain over four determinant-weighted affine contractions (sum |det|
  ~0.50), applying the nonlinear twist, carrying a base-4 address and
  atomically accumulating density/address; `AuroraResolve.comp` (16×16 groups,
  256 groups) normalises by `samples * AURORA_CHAINS` where
  `samples = max(iterations - burnIn, 1)`, applies the 3×3 separable Gaussian
  `[1,2,1]/4` smoothing (`0.4 * rawCenter + 0.6 * smoothed`) before
  coverage/sqrt shaping with `(1 - coverage) * 2.5`, blends the 5×5 separable
  Gaussian glow `[0.0625,0.25,0.375,0.25,0.0625]` and writes R = display
  brightness, G = average address to a 3-layer 256×256 RGBA32F texture array.
  The sky shaders sample the layer selected by `SkyUniform::auroraFrame` at
  binding 33 and combine it with the authored colours, height fade, intensity
  and sun-elevation night gate.
- `RidgedNoise = 1`, `Plasma = 2`, `PlasmaVortex = 3` and
  `VerticalVolumetric = 4`: procedural patterns evaluated in the sky shader;
  they skip the compute passes and do not sample the binding-33 texture array,
  and share the same intensity/speed/coverage/height/twist/glow/colour
  controls and sun-elevation night gate. `iterations` is IFS-only.

### `weather::WindSettings` (`WindSettings.hpp`)

Single source for the ambient wind look. `enabled` is the master: `VegetationRenderer` clears the vegetation push-constant flag and packs zero clock, amplitude and tornado count into the shared WindField UBO when it is false, so clouds, water and fire also stop sampling a live field. `VegetationRenderer` owns the live
instance (`getWindSettings()`) and re-exports the name with a class-scope
`using WindSettings = weather::WindSettings;`, so `VegetationRenderer::WindSettings`
keeps working. All tornado slots start inactive (the default 35 m/s funnel at the origin was removed): the field begins with ambient fBm wind only, and funnels are opt-in from the Wind widget. Weather only drives `fbmAmplitude` (realistic m/s) and `speed`.

| Group | Fields (types) |
|---|---|
| Field | `enabled` (`bool`), `speed` (clock multiplier), `fbmFrequency` (1/m), `fbmOctaves` (`int`, 1..`kWindFbmMaxOctaves`), `fbmLacunarity`, `fbmGain`, `fbmAmplitude` (peak m/s), `fbmVertical`, `fbmSeed` |
| Blade sway | `strength` (m), `leanVelocity` (m/s), `swirlVelocity` (m/s), `baseFrequency`, `gustFrequency`, `gustStrength`, `skewAmount`, `trunkStiffness`, `noiseScale`, `verticalFlutter`, `turbulence` |

Weather only drives `fbmAmplitude` and `speed`; everything else stays authored
in the Wind tab.

### `weather::SnowSettings` (`SnowSettings.hpp`)

Dynamic ground-snow block. Snow is never stored in the octree: the raymarch
adds a procedural SDF offset on top of the surface and the solid shader blends
the albedo. `lerpSnow()` provides the transition blend.

| Group | Fields (types) |
|---|---|
| Temperature | `enabled` (`bool`), `amount`, `temperatureC`, `lapseRateCPerKm`, `referenceAltitude`, `meltTempC`, `freezeTempC`, `temperatureJitterC` |
| Shape | `maxHeight` (m), `slopeStart`, `slopeFull` (cos-angle thresholds), `noiseScale` (1/m) |
| Appearance | `color` (`glm::vec3`), `roughness` |

### `weather::DustSettings` (`DustSettings.hpp`)

Procedural ground flying-dust layer (no particles): a volumetric 3D noise
field (fBm octaves, turbulence/ridged mixing, animated domain warping)
confined to a ground-hugging layer, driven by the shared wind velocity field
and composited in the post-process before the atmosphere. The block is copied
into `State::dust`, blended by `WeatherSystem` transitions and owned live as
`WeatherSystem::dust_` (exposed through `dustSettings()`), the same pattern as
`SnowSettings`. `lerpDust()` provides the transition blend.

| Group | Fields (types / units / range) |
|---|---|
| Master | `enabled` (`bool`, default false; off preserves baseline) |
| Shape / density | `density` (extinction multiplier, 0..2, default 0.35), `coverage` (0..1 noise threshold/coverage, default 0.5), `height` (ground layer thickness m, default 45), `baseHeight` (ground reference altitude / world Y m, default 0), `noiseScale` (3D noise frequency 1/m, default 0.018) |
| Noise / motion | `octaves` (`int` 1..6 fBm/turbulence octaves, default 3), `turbulence` (0..1 ridged mixing, default 0.55), `domainWarp` (animated warp amplitude 0..4, default 0.65), `windResponse` (shared-wind speed/direction gain 0..4, default 1.0), `speed` (animation/warp speed multiplier 0..5, default 1.0) |
| Raymarch | `steps` (`int` 8..64, default 20), `maxDistance` (reach cap m, default 350) |
| Appearance | `brightness` (scattered radiance multiplier 0..3, default 1.0), `color` (`glm::vec3` albedo/tint, default `(0.72, 0.62, 0.46)`) |

### `AtmosphericSdfSettings` (`AtmosphericSdfSettings.hpp`)

Plain-old-data block nested as `AtmosphereSettings::atmosphericSdf`. Repeated
SDFs are ray marched in the post-process pass before the atmosphere using the
shared brush SDF definitions. `enabled` defaults off, preserving the baseline
renderer. The block is an independent toggle from `AtmosphereSettings::enabled`
and is copied verbatim with the scene-environment document.

| Group | Fields (types) |
|---|---|
| Mode | `enabled` (`bool`), `infiniteRepetition` (`bool`; false = density fades by distance), `sdfType` (`int`, BrushEntry ids 0..12: 0 sphere, 1 box, 2 capsule, 3 octahedron, 4 pyramid, 5 torus, 6 cone, 7 cylinder, 8 tapered cylinder, 9 tapered capsule, 10 SVG extrusion/tapered-capsule fallback, 11 tetrahedron, 12 prism) |
| Transform | `shapeScale` (`glm::vec3`, same meaning as `BrushEntry::scale`), `rotation` (`glm::vec3`, yaw/pitch/roll degrees matching `Transformation::getRotation`), `rotationSpeed` (`float`, rad/s around world Y; with `organicRotation` it scales the per-cell tumble rate, 0 = intrinsic 0.5 rad/s) |
| Primitive | `capsuleA`, `capsuleB` (`glm::vec3`), `capsuleRadius` (`float`), `torusRadii` (`glm::vec2`), `taperedCylinderRadii` (`glm::vec2`), `taperedCapsuleRadii` (`glm::vec2`), `prismSides` (`int`), `prismRadius` (`float`), `prismHalfDepth` (`float`) |
| Positioning | `positionMode` (`int`, default 0: 0 = Fibonacci golden-ratio sequence, 1 = procedural blue-noise via interleaved gradient noise projections with no texture lookup, 2 = Perlin FBM 3D offsets with a fixed domain phase and full-range fBm normalization), `fbmFrequency` (`float`, cell-space frequency, clamp 0.01..8, default 0.35), `fbmOctaves` (`int`, clamp 1..8, default 4); offsets are in `[-1,1]^3 * jitter` for all modes |
| Mask | `maskMode` (`AtmosphericSdfMaskMode`, default `Disabled`; `Perlin` smooth fBm coverage, `RidgedPerlin` sharp ridge coverage), `maskFrequency` (`float`, cell-space frequency, clamp 0.001..4, default 0.25), `maskOctaves` (`int`, clamp 1..8, default 4), `maskThreshold` (`float`, coverage gate, clamp 0..1, default 0.45), `maskMinScale` (`float`, scale multiplier at the blob edge, clamp 0.05..1, default 0.35) |
| Motion | `windDrivenPositions` (`bool`, default false: blends each cell offset toward the normalized local shared `windSVF` wind direction sampled at the cell center, staying inside the jitter envelope), `organicRotation` (`bool`, default false: replaces the uniform world-Y spin with a per-cell noise-driven 3D tumbling quaternion) |
| Repetition / distance | `spacing` (m), `jitter` (0..0.25 cell units, offset amplitude for all positioning modes), `seed` (`int`, per-mode sequence/noise offset), `fadeStart`, `fadeEnd`, `maxDistance` (m), `steps` (`int`, 16..128) |
| Surface | `surfaceMode` (`AtmosphericSdfSurfaceMode`, default `Solid`; `Water` uses the water palette/Fresnel/ripple response), `brushIndex` (`int`, 0..255 scene brush/material index; solid samples `materials[brushIndex]` + `brushMap[brushIndex]`, water selects `waterParams[brushIndex]` when present and falls back to layer 0) |
| Appearance | `opacity` (0..1), `emission`, `roughness` (0..1), `color` (`glm::vec3` albedo/emission tint; water mode uses the selected water palette layer's colour) |

```cpp
float AtmosphericSdfSettings::boundRadius() const;
```

Conservative world-space bounding radius of one transformed shape for raymarch
pruning: computed from `shapeScale` plus the active primitive parameters per
`sdfType`, padded by 1.25x + 0.01 and always >= 0.01f. Both motion toggles are
off by default; enabling them adds per-candidate-cell cost (`windSVF` sample per
cell per ray-march step; three Perlin taps per cell for organic rotation).

### `weather::WeatherSystem::Targets`

Live objects the system writes. Every pointer is borrowed and may be null;
water may be null/empty.

```cpp
struct Targets {
    lighting::LightCollection* lights; // borrows the ACTIVE scene's collection
    SkySettings* sky;
    CloudSettings* clouds;
    AtmosphereSettings* atmosphere;
    std::vector<WaterSettings>* water;
    WindSettings* wind;                  // peak fBm speed + evolution only
    std::function<void()> onWaterChanged; // re-upload water layer params
};
```

## Free functions

```cpp
weather::State weather::builtInSeasonState(Season value);

float weather::applyTimeOfDay(TimeOfDay value, State& state); // air-temperature delta (C)

void weather::applyPreset(Preset value, State& state, float airTemperatureDeltaC);

weather::State  weather::lerpState(const State& from, const State& to, float t);
NightSettings   weather::lerpNight(const NightSettings& from, const NightSettings& to, float t);
StarSettings    weather::lerpStars(const StarSettings& from, const StarSettings& to, float t);
MoonSettings    weather::lerpMoon(const MoonSettings& from, const MoonSettings& to, float t);
MoonSettings    weather::sanitizeMoon(MoonSettings moon);

MoonRuntime computeMoonRuntime(const MoonSettings& moon,
                               const glm::vec3& sunDirToMoon,
                               const AtmosphereSettings& atmosphere);
const char* moonPhaseName(const MoonRuntime& runtime);
void applyMoonPreset(MoonSettings& moon, MoonPreset preset);
AuroraSettings  weather::lerpAurora(const AuroraSettings& from, const AuroraSettings& to, float t);
weather::SnowSettings weather::lerpSnow(const SnowSettings& from, const SnowSettings& to, float t);
weather::DustSettings weather::lerpDust(const DustSettings& from, const DustSettings& to, float t);
```

`builtInSeasonState()` owns the authored per-season palettes. `applyTimeOfDay()`
positions/tints the sun and adds the diurnal sky warmth on top of the season
palette, returning the air-temperature offset. It never zeroes the authored
star/Milky-Way radiance: the sky shader fades those by the live sun elevation.
`applyPreset()` applies the weather modifiers (sun/cloud/fog/water/wind/snow/dust) and folds that offset into the snow block. It never enables dust on its own: `dustEnable` is `false` for every preset (`dustDensityMul`: Storm `1.10`, Fog `1.00`, others `<= 1`); dust stays owned by dry climate palettes/events or explicit user controls.

Every `lerp*` is a field-wise blend in `[0,1]`. The `night`, `stars`, `moon`,
`aurora`, `snow` and `dust` groups go through their own helper; the moon
azimuth and the State sun azimuth use the shared shortest-arc angle blend.
Enum-like fields (`stars.mapEnabled`, `moon.enabled`, `moon.autoOrbit`,
`aurora.enabled`, `aurora.type`, `snow.enabled`, `dust.enabled`) switch at
`t >= 0.5`; `lerpAurora()` clamps the switched `type` to a valid `AuroraType`
(0..`kAuroraTypeCount - 1`) and rounds the blended `iterations`, clamping it to
8..48; the snow amount and dust density fade continuously so the layers
shrink/expand instead of popping. `lerpDust()` rounds `octaves` (clamped 1..6)
and `steps` (clamped 8..64), so an out-of-range palette value cannot leave the
authored bounds. The
helpers live in the `.cpp` of the type they blend and are declared in its
header; the one-line primitives they share are in `detail/WeatherLerp.hpp`.

## `WeatherSystem`

```cpp
class weather::WeatherSystem {
public:
    WeatherSystem() = default;
    explicit WeatherSystem(Targets targets);

    void configure(Targets targets); // binds targets + rebuilds built-in palettes
    void rebindTargets(Targets targets); // scene activation: keeps palettes/state

    bool enabled() const;
    void setEnabled(bool value);     // enabling applies the active look at once

    bool transitioning() const;
    float transitionProgress() const;

    Season season() const;
    float seasonScroll() const; // continuous 0..kSeasonCount (0 Spring, 1 Summer, ...)
    Preset preset() const;
    TimeOfDay timeOfDay() const;
    void setSeason(Season value);        // starts a blend when enabled
    void setPreset(Preset value);
    void setTimeOfDay(TimeOfDay value);

    void setTransitionSeconds(float seconds); // clamped to [0,30]
    float transitionSeconds() const;

    void save(std::ostream& out) const; // complete authored state; nested format version 7
    bool load(std::istream& in);        // accepts format versions 5 and 6 (legacy defaults Mediterranean/24 min)

    void applyEnvOverrides(); // VULKAN_SEASON/SEASON_SCROLL/WEATHER/TIME/SNOW*/AURORA*/DUST* at boot

    void apply();             // capture current -> compute target -> blend
    void applyImmediately();  // write the target now, no blend
    void update(float deltaTime); // advances transitions + the moon orbit

    State computeTarget() const; // active Season + Preset + TimeOfDay product

    State& seasonState(Season value);
    const State& seasonState(Season value) const;
    State& activeSeasonState();
    void notifySeasonEdited(); // write the active season palette now
    void resetSeason(Season value); // restore the built-in palette

    SnowSettings& snowSettings();
    const SnowSettings& snowSettings() const;

    DustSettings& dustSettings();
    const DustSettings& dustSettings() const;

    // Climate profile + deterministic simulation (see `.vkweather` document API).
    bool applyWeatherProfile(const WeatherDocument& document,
                             const WeatherProfileReference& reference,
                             const WeatherSimulationConfig& config,
                             bool resetClock = true, std::string* error = nullptr,
                             bool applyLook = true);
    void clearWeatherProfile();
    bool hasWeatherProfile() const;
    const WeatherDocument* weatherDocument() const;
    const WeatherProfileReference& weatherProfileReference() const;
    const std::string& weatherProfilePath() const;
    void setWeatherProfilePath(std::string path);
    WeatherSimulation& weatherSimulation();
    const WeatherSimulation& weatherSimulation() const;
    const WeatherClimateSnapshot& climateSnapshot() const;

    float dayDurationMinutes() const;        // default exactly 24.0 (range 1..1440)
    void setDayDurationMinutes(float minutes); // preserves date/time/seed/state
    float simulationSpeed() const;           // independent multiplier
    void setSimulationSpeed(float speed);
    uint64_t simulationSeed() const;
    void setSimulationSeed(uint64_t seed);
    bool simulationPaused() const;
    void setSimulationPaused(bool paused);
    void pauseSimulation(); void resumeSimulation();
    void resetSimulation();
    bool autoAdvance() const; void setAutoAdvance(bool);
    bool autoWeather() const; void setAutoWeather(bool);
    bool autoAstronomy() const; void setAutoAstronomy(bool);
    bool manualWeatherOverride() const; void setManualWeatherOverride(bool);
    void returnToAutomaticWeather();
    bool manualAuroraOverride() const; void setManualAuroraOverride(bool);
    void setSimulatedDate(int year, int month, int day);
    void setSimulatedTime(double hour, double minute = 0.0, double second = 0.0);
    double simulatedSeconds() const;
    bool exportCurrentAsWeatherDocument(const std::string& id,
                                        const std::string& name,
                                        WeatherDocument& out) const;
};
```

### Behaviour

- `configure()` copies the built-in palettes (`builtInSeasonState()`) into the
  editable per-season states and binds the targets. It does **not** write to
  the scene.
- `rebindTargets()` sets the live targets for an already-configured scene-owned
  system, initializes the palettes on its first bind, keeps the selection and
  cancels any in-flight transition. `MyApp` calls it on every scene activation;
  the first directional light of `Targets::lights` is resolved under the
  collection lock for every capture/write, so light creation/deletion cannot
  leave a dangling target.
- `apply()` captures the live target values into `from_`, computes `to_`, and
  blends with smoothstep over `transitionSeconds`; a value of 0 goes straight
  to `applyImmediately()`.
- `computeTarget()` blends the adjacent season palettes at `seasonScroll`
  (integer values are exact peaks; 3.x blends Winter into the next Spring),
  then calls
  `applyTimeOfDay()` and then `applyPreset()`.
- `update()` advances an active transition and, while enabled, the live moon
  orbital phase (real sidereal month scaled by `moon.orbitSpeed`). Snow and dust
  are uploaded as the live `snowSettings()` and `dustSettings()` blocks;
  `write()` copies `State::snow`/`State::dust` into them, sanitises the snow
  melt/freeze and slope thresholds, and sanitises dust (`density` >= 0,
  `coverage` 0..1, `height` >= 0.1, `baseHeight` pass-through, `noiseScale` >=
  1e-5, `octaves` 1..6, `turbulence` 0..1, `domainWarp` 0..4, `windResponse`
  0..4, `speed` 0..5, `steps` 8..64, `maxDistance` >= 1, `brightness` >= 0,
  `color` >= 0) while preserving `enabled`.
- `save()`/`load()` persist the complete authored scene system state: enabled,
  season/scroll/preset/time of day, transition settings, the four season
  palettes (with aurora/dust), snow, dust, foliage tint/strength plus version 6
  climate profile path/ID/reference/flags, serialized `WeatherDocument`,
  day duration/speed/seed/start date, simulated civil clock/elapsed time, pause
  and auto/manual override state. Version 5 streams remain readable and load as
  no-profile/Mediterranean defaults with day duration 24; version 7 restores the
  full climate state. The enclosing `SceneEnvironment` format is 16 (legacy
  versions 1..8 decode with prefix-compatible blocks); LocalScene bundles use
  header V9 while V1..V8 load. Targets are borrowed live pointers and are not
  serialized; `load()` marks the system configured and recaptures the water
  base from live targets on next write.
- `applyWeatherProfile(resetClock=true)` resets the simulation to the scene
  config start date/time; `resetClock=false` changes climate while preserving
  day duration/speed/date/time/seed/pause/manual state. `applyLook=false` attaches
  without writing live targets (used to preserve a legacy/authored look in the
  current profile palette during migration). `update()` advances the simulation
  unless paused/auto-advance off, evaluates monthly/daily/phase meteorology,
  deterministic weather/events, solar/lunar/aurora state and writes the computed
  `State`. `autoWeather=false`/`autoAstronomy=false` preserve the corresponding
  live target groups; `manualWeatherOverride` selects `manualPreset`; paused
  automatic progression stops while manual controls still write on explicit
  changes. `climateSnapshot()` is cached and refreshed lazily; `exportCurrentAsWeatherDocument()`
  writes the live captured State into the active phase palette under a new id/name.
- `capture()`/`write()` copy only the fog/scattering fields of
  `AtmosphereSettings`; `AtmosphereSettings::atmosphericSdf` is never read or
  written, so it remains user-owned/live across weather transitions and scene
  weather writes (it is still saved as part of the scene-environment block).
- `write()` copies `State::night`, `State::stars`, `State::moon` and
  `State::aurora` wholesale, but saves and restores the live
  `SkySettings::moon.orbitPhaseDeg` and the user-owned Moon Illusion,
  refraction/compression, halo and Moonlight settings around the copy: the
  orbit is live state advanced by `update()`, and those styling fields are
  edited by the Moon tab/presets, so a season/preset/time change cannot reset
  them. Existing position/distance/brightness/tint fields remain palette-driven
  and `sanitizeMoon()` clamps the copied block. The aurora block is sanitised on the way out
  (`type` clamped to 0..`kAuroraTypeCount - 1`, `intensity`/`speed` >= 0,
  `coverage`/`glow` in 0..1, `height` in 0.05..1, `twist` in 0..4,
  `iterations` in 8..48, colours >= 0) and its `enabled` master is preserved.
- `capture()`/`write()` still own only the legacy fog/scattering fields
  (`fogColor`, `fogDensity`, `fogDistanceDensity`, `scatteringScale`,
  `sunScattering`, `ambientTinting`); the Phase 9 `AtmosphereSettings` model,
  absorption/multi-scattering/exposure/sun/ambient fields, local-fog fields,
  quality/volumetric budget, `raysEnabled` and `atmosphericSdf` stay
  user-owned and are never overwritten by weather transitions.
- `applyEnvOverrides()` also maps `VULKAN_TIME` and `VULKAN_WEATHER` into the `WeatherSimulation` clock/manual preset when a climate profile is bound, then applies immediately, so headless look overrides survive authored `initialEnvironment` restoration. It also reads `VULKAN_AURORA` (0/1),
  `VULKAN_AURORA_INTENSITY` and `VULKAN_AURORA_TYPE` and writes them into the
  live `SkySettings::aurora` block; enabling with no radiance lifts `intensity`
  to 1.0 so a capture cannot land on an invisible curtain. `VULKAN_AURORA_TYPE`
  accepts names/synonyms (`ifs|fractal`, `ridged|noise`, `plasma|curtain`,
  `vortex|swirl`, `vertical|volumetric`) or numeric ids and clamps to a valid
  type. It reads `VULKAN_DUST` (`0` disables, other enables and lifts a
  non-positive density to 0.35) and `VULKAN_DUST_DENSITY` (clamped >= 0) and
  writes them into the live `dustSettings()` block. It logs the resulting
  `aurora=`/`auroraIntensity=`/`auroraType=<display name>`/`dust=`/
  `dustDensity=` fields on the `[Weather]` line (the type name follows
  `auroraIntensity`).
- Water tint/caustic/reflection are multipliers over every layer's authored
  look (captured by `configure()`), so a weather change keeps per-layer
  identities; `onWaterChanged` is called after the write.
- Wind targets the shared `WindSettings` block but only reads/writes
  `fbmAmplitude` and `speed`; a null pointer leaves the look untouched, so the
  system still has no dependency on the Vulkan renderer.


## Climate simulation and solar/aurora types

- **`SolarPosition`** (`SolarPosition.hpp`): `sunElevationDeg`, `sunAzimuthDeg`, `sunriseHour`, `sunsetHour`, `daylightHours`, `civilDawnHour`, `civilDuskHour`, `nauticalDawnHour`, `nauticalDuskHour`, `astronomicalDawnHour`, `astronomicalDuskHour`, `polarDay`, `polarNight`, `isDay`, `darkness01`, `daylightPhase`, `timeUntilSunriseMinutes`, `timeUntilSunsetMinutes`.
- **`SolarCalculator`** (`SolarCalculator.hpp`): `static SolarPosition compute(year,month,day,hour,const WeatherAstronomyConfig&)`, `static double dayOfYear(...)`, `solarDeclinationDeg(dayOfYear)`, `equationOfTimeMinutes(dayOfYear)`.
- **`WeatherClimateSnapshot`** (`WeatherClimateSnapshot.hpp`): date/time/day-of-year, phase name/type, `preset`, `activeWeatherEvent`, `weatherEventIntensity`, remaining durations, `temperatureC`/min/max, `relativeHumidity`, wind speed/gust/direction, precipitation rate/intensity, rain/snow intensities, cloud coverage, visibility, `lightningActive`/`lightningFlash`, `solar` (`SolarPosition`), moon azimuth/elevation/phase/illumination, aurora suitability/activity/event/visibility/intensity/probability/type, and computed `weather::State state`.
- **`WeatherSimulation`** (`WeatherSimulation.hpp`): `setProfile/reset/resetClock/applyConfig`, `dayDurationMinutes()/setDayDurationMinutes` (clamp 1..1440, default 24), `simulationSpeed()/setSimulationSpeed` (clamp 0..1000), `seed()/setSeed`, `paused()/setPaused/pause/resume`, `autoAdvance/autoWeather/autoAstronomy`, `manualWeatherOverride()/setManualPreset/returnToAutomaticWeather`, `manualAuroraOverride`, `advance(realDeltaSeconds, profile)`, `simulatedSeconds()/simulatedHours()/absoluteSimulatedSeconds()`, `year()/month()/day()/hour()`, `setDate()/setTime()/restoreClockState(...)`, `evaluate(profile)/snapshot(profile)`. Formula `deltaSim = realDelta * (86400 / (dayDurationMinutes * 60)) * simulationSpeed`; fixed-step weather episode boundaries use `simulation.fixedStepSeconds`; deterministic PRNG schedules use seed/year/day. `evaluate()` constructs the unmodulated climate baseline (astronomy + monthly/daily meteorology + palette state) and calls `weather::applyPreset(preset, state, 0)` once at the end, so preset sun dimming, cloud multipliers, fog scale, water tint and wind scale survive into the renderer; `state.windAmplitude = clamp(monthly wind m/s * monthly/daily/event scales, 0, 30)` before the preset's single `windScale`; `snap.cloudCoverage` is taken from the final `state.lowCoverage`; computed `state.moon.azimuthDeg`/`elevationDeg`/`orbitPhaseDeg` are filled (with `autoOrbit=false`); `state.snow.freezeTempC` is clamped below `meltTempC` after the preset.
- **Document module** (`document/`): see [document/API.md](document/API.md) for `WeatherDocument`, metadata/monthly/daily/distribution/event/season/astronomy/aurora/simulation types, `WeatherProfileReference`, `WeatherSimulationConfig`, `WeatherStateJson`, and `WeatherDocumentLibrary`.

## Thunderstorms, lightning and surface water (2026 extension)

### `weather::PrecipitationKind` (`PrecipitationKind.hpp`)
```cpp
enum class PrecipitationKind : int { NoRain=0, Drizzle, LightRain, ModerateRain,
    HeavyRain, TorrentialRain, Thunderstorm, SevereThunderstorm, Count };
extern const char* kPrecipitationKindNames[];         // canonical ids
extern const char* kPrecipitationKindDisplayNames[];  // UI labels
constexpr int kPrecipitationKindCount;                // 8
int precipitationKindFromString(const char* text);    // -1 when unknown
PrecipitationKind precipitationKindFromIndex(int index);
```

### `weather::PrecipitationSettings` (`PrecipitationSettings.hpp`)
Live block fields: `enabled`, `kind`, `automatic`, `rainIntensity` (0..4),
`particleDensity` (0..1.5), `rainVelocity` (m/s), `dropSize`, `windDirectionDeg`,
`windStrength`, `windTurbulence`, `cloudCoverage`, `cloudDarkness`,
`lightningFrequency`, `lightningIntensity`, `lightningDuration`, `boltWidth`,
`thunderVolume`, `thunderAudioEnabled`, `visibilityScale`, `manualIntensity`.
```cpp
PrecipitationSettings defaultPrecipitationSettings(PrecipitationKind kind);
void clampPrecipitationSettings(PrecipitationSettings& s);
PrecipitationSettings lerpPrecipitationSettings(const PrecipitationSettings& from,
                                               const PrecipitationSettings& to, float t);
void approachPrecipitationSettings(PrecipitationSettings& current,
                                   const PrecipitationSettings& target,
                                   float dtSeconds, float tauSeconds);
```

### `weather::SurfaceWaterSettings` (`SurfaceWaterSettings.hpp`)
Live block fields: `enabled`, `cellSize`, `accumulationRate`, `evaporationRate`,
`drainageRate`, `retention`, `runoff`, `flowResistance`, `puddleThreshold`,
`puddleSensitivity`, `rippleIntensity`, `rippleDamping`, `wetnessResponse`,
`wetnessDryingRate`, `wetnessCapacity`, `maxDepth`, `windExposure`, `tileCells`,
`poolTilesX`, `poolTilesZ`.
```cpp
void clampSurfaceWaterSettings(SurfaceWaterSettings& s);
void approachSurfaceWaterSettings(SurfaceWaterSettings& current,
                                  const SurfaceWaterSettings& target,
                                  float dtSeconds, float tauSeconds);
```

### `weather::LightningStrike`, `ThunderEvent`, `LightningRuntime` (`LightningRuntime.hpp`)
`LightningStrike` holds `active, id, seed, age, duration, flash, intensity,
distance, color, direction`; `ThunderEvent` holds `id, seed, delaySeconds,
remainingSeconds, volume, intensity, ready`; `LightningRuntime` holds `strike`,
fixed `thunder[8]`, `thunderCount`, `nextStrikeId`, `rngState`,
`cooldownRemaining`, `totalStrikes`, `totalThunderEvents`.

### `weather::WeatherSystem` additions
```cpp
PrecipitationSettings& precipitationSettings();
const PrecipitationSettings& precipitationSettings() const;
const PrecipitationSettings& precipitationTarget() const;
SurfaceWaterSettings& surfaceWaterSettings();
const SurfaceWaterSettings& surfaceWaterSettings() const;
LightningRuntime& lightningRuntime();
const LightningRuntime& lightningRuntime() const;
void setPrecipitationKind(PrecipitationKind kind, bool manual = true);
void setAutomaticPrecipitation(bool automatic);
void setPrecipitationIntensityOverride(float intensity); // <0 clears override
bool popThunderEvent(ThunderEvent& out);
void updateWeatherEffects(float deltaTime);
```
`defaultPrecipitationSettings(kind)` authors `cloudCoverage`, `cloudDarkness`
and the Phase 9 atmospheric `visibilityScale` (Clear 1.0, Drizzle 0.92, Light
Rain 0.86, Moderate Rain 0.76, Heavy Rain 0.64, Torrential Rain 0.52,
Thunderstorm 0.56, Severe Thunderstorm 0.42); `clampPrecipitationSettings()`
clamps `visibilityScale` to 0.05..1. `SkySphere::fillSkyUniform` consumes
`cloudCoverage` as a low/mid/high cloud-tier coverage multiplier and
`cloudDarkness` as a `cloudTint` darkening factor, and packs `dropSize`/wind/
visibility/direction into `SkyUniform::precipitationParams` for the post
overlay and terrain fog. `WeatherSimulation::evaluate()` derives fog density
from the final preset-modulated visibility (`clamp(18 / visibility, 0.15, 24)`).

`update()` calls `updateWeatherEffects()`; save/load format 7 appends both
precipitation blocks, surface-water settings, lightning runtime and effect clocks.

## Water rendering overhaul profiles (new)

### `WaterProfiles` (`WaterProfiles.hpp`)

- `static void apply(WaterSettings& settings, WaterEnvironmentProfile profile, WaterSubProfile subProfile = WaterSubProfile::Default)` — loads the complete coherent preset (waves, shoreline, surface detail, foam, optics, flow, weather response, quality) and applies sub-profile modulation. `Custom` + `Default` preserves existing values (clamps only) for backward compatibility.
- `static void clamp(WaterSettings& settings)` — clamps every legacy and overhaul field into shader-supported ranges (bands 1..4, wavelengths >0, steepness ≤0.92, quality 0..3/0..2, finite colours/flow directions).
- `static const char* summary(WaterEnvironmentProfile profile)` — one-line display summary used by the widget.

`WeatherSystem::applyEnvOverrides()` applies these headless overrides: `VULKAN_WATER_PROFILE`, `VULKAN_WATER_SUBPROFILE`, `VULKAN_WATER_SPECTRUM`, `VULKAN_WATER_COMPONENTS`, `VULKAN_WATER_WAVE_HEIGHT`, `VULKAN_WATER_FLOW_SPEED`; profile application refreshes `waterBase_` (seasonal tint relative to profile colours) and invokes `onWaterChanged`.

Weather lab headless env hooks: `VULKAN_WEATHER_LAB` selects a deterministic region preset (`low`, `high`, `front`, `storm`, `convective`, `precip`, `wind`, `combined`), `VULKAN_WEATHER_LAB_LOAD` loads a `.vkweatherlab` scenario and `VULKAN_WEATHER_LAB_SAVE` saves one before warm-up; `WeatherSystem::applyEnvOverrides` applies them and `VULKAN_WEATHER_EVOLUTION_WARMUP` advances lab forcing in fixed chunks.

Headless override note: `WeatherSystem::applyEnvOverrides()` records `VULKAN_CLOUD_COVERAGE` and `WeatherSystem::write()` keeps it authoritative across automatic climate/profile writes (low = v, mid = 0.8v, high = 0.7v), so deterministic captures are not overwritten by monthly climate coverage.
