# `src/world/weather/`

Scene-owned weather, season and time-of-day model. One `State` captures
every atmosphere parameter a look drives, `WeatherSystem` blends between
states and writes them into the live settings blocks the renderers already
read. There is no parallel rendering path: the weather system only authors
values.

The authored settings blocks it drives are plain POD structs that live here
(`SkySettings`, `NightSettings`, `StarSettings`, `MoonSettings`,
`AuroraSettings`, `CloudSettings`, `AtmosphereSettings`,
`AtmosphericSdfSettings`, `WindSettings`, `SnowSettings`, `DustSettings`). Each
`Scene` owns one `SceneEnvironment` (`src/world/scenes/SceneEnvironment.hpp`) containing
its own `WeatherSystem`, those blocks and the scene's independent
`LightCollection`; there is no application-global weather system or sun. On a
tab switch the live renderer blocks are mirrored back into the outgoing scene
and restored from the incoming scene, then that scene's weather system is
rebound to the live blocks. The editor tabs under `src/ui/widgets/weather/` always edit
the active scene through the live mirror.

**API reference:** [API.md](API.md)

TASK 04 Earth planetary atmosphere/clouds consume the live blocks authored here through `buildEarthAtmosphereFrame` and deterministic `EarthWeatherState`/`EarthWeatherProfile` modulation in `src/world/planetary/`; see [`docs/specs/earth-atmosphere-volumetric-clouds.md`](../../../docs/specs/earth-atmosphere-volumetric-clouds.md). No second weather engine or generated cloud volume is added.

## Contents

| File | Purpose |
|---|---|
| `WeatherSeason.hpp/.cpp` | `Season` enum, `kSeasonNames`/`kSeasonCount` and `builtInSeasonState()`, the built-in palette for each season. |
| `WeatherPreset.hpp/.cpp` | `Preset` enum, `kPresetNames`/`kPresetCount` and `applyPreset()`, the cloud/fog/light/wind/snow/dust modifiers applied on top of a season. |
| `WeatherTimeOfDay.hpp/.cpp` | `TimeOfDay` enum, `kTimeOfDayNames`/`kTimeOfDayCount` and `applyTimeOfDay()`, the diurnal sun/sky/star/temperature profile. |
| `WeatherState.hpp/.cpp` | The `State` POD (day sky, nested `night`/`stars`/`moon`/`aurora` blocks, clouds, fog, water, wind, foliage, `snow`, `dust`) and `lerpState()`. |
| `SnowSettings.hpp/.cpp` | Dynamic ground-snow block: temperature/lapse, melt/freeze, slope, organic noise, SDF height, colour and roughness; `lerpSnow()`. |
| `PrecipitationKind.hpp/.cpp` | Eight-value precipitation condition selector (No rain..Severe thunderstorm), display names and case-insensitive parser; legacy `Preset` stays unchanged. |
| `PrecipitationSettings.hpp/.cpp` | Live precipitation/thunderstorm parameter block, per-condition baselines, clamping, smooth interpolation and exponential approach; includes thunder audio enable/volume. |
| `WaterProfiles.hpp/.cpp` | `WaterProfiles` preset/clamp service for the water rendering overhaul: `apply(WaterSettings&, WaterEnvironmentProfile, WaterSubProfile)`, `clamp(WaterSettings&)`, `summary(...)`. Loads complete coherent water presets (spectral wave bands, shoreline physics, optics/turbidity, foam, flow, rain/wind response, quality) with sub-profile modulation; `Custom/Default` preserves authored values. Used by `WaterWidget` and headless `VULKAN_WATER_PROFILE` overrides. |
| `SurfaceWaterSettings.hpp/.cpp` | Live sparse surface-water simulation/shading tuning block (accumulation/evaporation/drainage/retention/runoff/flow resistance, puddle/ripple/wetness response, grid/pool shape) and clamping/approach. |
| `LightningRuntime.hpp` | Deterministic strike record, bounded delayed thunder-event queue (`distance/343` delay) and RNG/counter state owned live by `WeatherSystem`. |
| `DustSettings.hpp/.cpp` | Procedural ground flying-dust block: master enable, extinction density, coverage, layer height/base altitude, 3D noise scale/octaves/turbulence/domain warp, wind response/speed, raymarch steps/max distance, brightness and albedo colour; `lerpDust()`. |
| `SkySettings.hpp` | Sky dome authoring block: day gradient plus the nested `NightSettings night`, `StarSettings stars`, `MoonSettings moon` and `AuroraSettings aurora` blocks. Read by the sky renderer and the Sky/Night/Stars/Moon/Aurora tabs. |
| `NightSettings.hpp/.cpp` | Night gradient (horizon/zenith colour and intensity) the shader fades into as the sun sets; `lerpNight()`. |
| `StarSettings.hpp/.cpp` | Procedural star intensity and the real Milky Way photo (enable, radiance, galactic tilt/yaw); `lerpStars()`. |
| `MoonSettings.hpp/.cpp` | Moon enable, base position, physical distance/eccentricity, live orbit phase/rate/inclination, brightness, earthshine and tint, plus Moon Illusion (enable/max magnification/horizon influence/curve), atmospheric refraction/vertical compression, halo (enable/intensity/radius) and Moonlight (enable/intensity/colour/phase curve/atmospheric attenuation/shadows/softness); `kMoonRadiusKm`, `kMoonMeanDistanceKm`, `lerpMoon()`, `sanitizeMoon()`. |
| `MoonRuntime.hpp/.cpp` | `MoonRuntime` per-frame CPU-derived lunar state (physical/apparent directions and diameters, magnification, refraction lift, vertical compression, illuminated fraction, Lambert/linear phase factor, atmospheric transmittance, final Moonlight radiance/shadow settings) plus double-precision physical orbital twin `physicalDistanceMeters`/`relativeEarthCentredMeters` derived from the same sanitized `MoonSettings` equations for the planetary coordinate layer, `computeMoonRuntime()` and `moonPhaseName()`. Filled once by `MyApp` for `SkyUniform` and `UniformObject::moonLight`. |
| `MoonPreset.hpp/.cpp` | `MoonPreset` enum (`Realistic`, `Cinematic`, `Exaggerated`), `kMoonPresetNames` and `applyMoonPreset()`; only modifies Moon illusion/atmosphere/halo/Moonlight fields. |
| `AuroraType.hpp` | `AuroraType` enum (`Ifs = 0`, `RidgedNoise`, `Plasma`, `PlasmaVortex`, `VerticalVolumetric`, `Count`), display names `kAuroraTypeNames` (`"IFS Fractal"`, `"Ridged Noise"`, `"Plasma Curtain"`, `"Plasma Vortex"`, `"Vertical Volumetric"`) and `kAuroraTypeCount`; mirrored into `SkyUniform::auroraType`. |
| `AuroraSettings.hpp/.cpp` | Selectable aurora pattern (`type`; IFS GPU chaos-game texture or procedural ridged-noise/plasma/plasma-vortex/vertical-volumetric): enable, intensity, drift speed, coverage density threshold, elevation fade, nonlinear twist/warp, IFS iterations (chaos-game steps per compute sample chain), glow and low/high colours; `lerpAurora()` switches `enabled`/`type` at halfway and clamps `type`. |
| `CloudMorphologyProfile.hpp/.cpp` | `CloudMorphologyProfile` enum (`Cumulus`, `ToweringCumulus`, `Cumulonimbus`, `Stratocumulus`, `Stratus`, `Cirrus`, `Count`), display names, stable slugs and case/separator-insensitive parser. |
| `CloudMorphologySettings.hpp/.cpp` | Per-tier morphology POD: `profile`, `formationScale`, `verticalDevelopment`, `lobeScale`, `structuralComplexity`, `anvilDevelopment`, `edgeErosion`, `internalDensityVariation`; profile defaults (`forProfile`) and `sanitize()`. |
| `WeatherEvolutionMode.hpp/.cpp` | `WeatherEvolutionMode` enum (Disabled, Natural, Assisted, DirectOverride), names/slugs/parser. |
| `WeatherEvolutionStage.hpp/.cpp` | `WeatherEvolutionStage` enum (Clear, CumulusForming, FairCumulus, ToweringCumulus, Cumulonimbus, Thunderstorm, Dissipating, Overcast) and display/slug helpers. |
| `WeatherEvolutionSettings.hpp/.cpp` | Authored boundary conditions and timeline controls for dynamic evolution (mode, time scale, fixed step, seed, humidity, temperature/pressure offsets, stability, vertical motion, convective activity, wind shear, formation/growth/dissipation rates, precipitation potential, storm development, front and storm-cell parameters); `sanitize()`. |
| `WeatherEvolutionState.hpp` | Trivially copyable fixed-step state snapshot (simulated time, temperature, pressure, humidity, stability, vertical motion, convection, cloud water/development/trend, precipitation potential/rate, storm intensity, wind/shear, front/storm positions, visibility, RNG state, stage). |
| `WeatherRegionType.hpp/.cpp` | Editable Weather Lab region type enum (HighPressure, LowPressure, Cold/Warm/Stationary/Occluded fronts, StormCell, ConvectiveCell, PrecipitationRegion, WindZone), display names/parser and `weatherRegionIsFront()`. |
| `WeatherRegion.hpp/.cpp` | Editable lab system record: world-space km position/extent/width/strength, motion/direction, temperature/humidity/pressure/vertical/convection/precipitation deltas, wind vector, curvature and up to 8 map polyline points (polyline centroid/normal define centre/direction); `make(type,x,z)` defaults and `sanitize()`. |
| `WeatherLabSample.hpp` | Diagnostic atmospheric sample (altitude, temperature, humidity, pressure, wind, vertical motion, stability, cloud cover/development, precipitation, storm, wetness, visibility, fog, front/storm influence). |
| `WeatherLabCheckpoint.hpp` | Named deterministic checkpoint of evolution settings/state plus lab regions. |
| `WeatherLabExperiment.hpp` | Captured comparison experiment (valid flag, name, settings, state, regions). |
| `WeatherLabModel.hpp/.cpp` | Weather & Climate Lab model: region CRUD/selection, external-forcing summation into `WeatherEvolutionState` + primary front/storm mapping, live field/cross-section diagnostics (polyline-aware front influence), baseline-settings shadowing/restoration for scalar front/storm overrides, checkpoints, A/B experiments, scenario name and versioned `.vkweatherlab` JSON serialize/deserialize/save/load, reset. |
| `WeatherEvolution.hpp/.cpp` | Deterministic fixed-step evolution model owned by `WeatherSystem`: applies scenarios/settings, integrates atmospheric/convection/cloud/precipitation/storm/front/wind equations, classifies stage, writes `CloudDynamicsSettings`. |
| `WeatherScenario.hpp/.cpp` | Nine evolving starting-condition scenarios (Clear, Fair Weather Cumulus, Overcast, Incoming Cold Front, Warm and Humid, Developing Thunderstorms, Mature Thunderstorm, Widespread Rain, Clearing After Rain), names/parser and `applyWeatherScenario()`. |
| `CloudDynamicsSettings.hpp/.cpp` | Renderer-facing weather/evolution snapshot appended to `CloudSettings` and packed into `SkyUniform` (`cloudDynamicsA..F`) for the shader world-space weather field; `sanitize()`. |
| `CloudSettings.hpp` | Three altitude cloud tiers (including appended `lowMorphology`/`midMorphology`/`highMorphology` blocks), global wind response, detail, tint and lighting; Phase 2 appended user-owned light-transport controls (`directLightIntensity`, `multipleScattering`, `internalLightAttenuation`, `densityLightingResponse`, `ambientSkyContribution`, `moonlightContribution`, `lightningIllumination`), and the Phase 3 `CloudDynamicsSettings dynamics` renderer snapshot written by `WeatherEvolution`; Phase 5 appended multi-scale LOD controls (`lodFeaturePixels`, `lodTransitionWidth`, `lodCloseDetail`, `lodMediumDetail`, `lodDistantQuality`, `shadowDetail`); Phase 6 appends shadow optical-depth/overlap-floor controls (`cloudShadowOpticalDepth`, `cloudShadowOverlapFloor`). Read by the sky/cloud passes and the Clouds tab. |
| `AtmosphereScaleMode.hpp/.cpp` | `AtmosphereScaleMode` enum (`LocalWorld`, `PlanetScale`), names/slugs/parser for the dual-mode atmosphere. |
| `AtmosphereQuality.hpp` | `AtmosphereQuality` enum (`Low`/`Medium`/`High`/`Ultra`) mirrored into `SkyUniform.atmosphereQuality`; concrete budgets live in `AtmosphereQualityProfile`. |
| `AtmosphereModel.hpp` | `AtmosphereModel` enum (`ArtisticGradient = 0`, `PhysicalScattering = 1`) selecting the legacy authored sky gradient or the physical LUT sky/scattering path; mirrored into `SkyUniform.atmosphereModel.x`. |
| `AtmosphereQualityProfile.hpp` | Deterministic four-tier budget table (`forQuality(AtmosphereQuality)`): effective CPU LUT bake dimensions (transmittance 32×16..64×32, sky-view 12×8×8..32×24×24), sky integration steps (4..16), volumetric cloud-shadow taps (1/2/4/6), local-fog taps (1/2/4/6), cloud raymarch scale (0.5..2.0) and light-step cap (1..4), mid/high cloud-shadow inclusion, precipitation density scale (0.5..1.25) and `temporalAccumulation = false`; `name()`. |
| `AtmosphereLut.hpp/.cpp` | CPU-baked compact atmospheric lookup tables: 64×32 RGBA32F transmittance LUT and 32×24×24 RGBA32F sky-view LUT (single scattering + multiple-scattering approximation, Rayleigh/Mie/ozone, planet radius 6360 km, top 100 km). `bake(settings, quality)` uses the tier's effective resolution/steps into fixed-capacity resident arrays; CPU sample mirrors (`sampleTransmittance`, `sunTransmittance`, `sampleSkyRaw`, `sampleSky`), `valid()`, `memoryBytes()`. No GPU resources or Vulkan dependency; shader twin `shaders/includes/weather/AtmosphereLut.glsl`. |
| `AtmosphereFogMap.hpp/.cpp` | Compact CPU-baked 64×64 RGBA32F terrain/fog-potential map built from the existing Phase 8 `ClimateField` (R terrain elevation m, G local fog potential 0..1, B relative humidity, A moisture availability). `build(field, resolution)`, `clear()`, `valid()`, bounds getters, bilinear `sample(x, z)`, `localDensityAt(worldPos, densityPerMeter, heightMeters)` and `memoryBytes()`; invalid maps leave global fog unchanged. |
| `AtmosphericSdfSurfaceMode.hpp` | `AtmosphericSdfSurfaceMode` enum (`Solid = 0`, `Water = 1`) selecting the atmospheric-SDF surface shading (scene material/lighting response or the water palette/Fresnel response). Packed into `SkyUniform.atmSdfMotion.z`. |
| `AtmosphericSdfMaskMode.hpp` | `AtmosphericSdfMaskMode` enum (`Disabled = 0`, `Perlin = 1`, `RidgedPerlin = 2`) selecting the cell-space repetition mask that gates and scales each SDF cell into blobs. Packed into `SkyUniform.atmSdfMask.x`. |
| `AtmosphereSettings.hpp` | Height/distance fog, Rayleigh/Mie scattering, cloud-shadow softness, sky model (`model`: PhysicalScattering/ArtisticGradient), physical extensions (`absorption` ozone, `multiScattering`, `skyExposure`, `sunAttenuation`, `ambientSkyLight`), terrain-aware local fog (`localFogDensity`/`localFogHeight`/`localFogRange`/`localFogWindResponse`), quality tier (`Low`/`Medium`/`High`/`Ultra`), volumetric step override (`0` = quality-profile tier budget, positive clamped 1..8), the `raysEnabled` master for the cloud-shadow ray quadrature, the nested `AtmosphericSdfSettings atmosphericSdf` block, and Phase 4 planetary fields (`scaleMode` LocalWorld/PlanetScale, `planetRadiusKm`, `atmosphereThicknessKm`, `aerosolDensity`, `visibilityKm`, `cloudAtmosphereAttenuation`). Read by the sky UBO fill, the LUT bake signature and the Atmosphere tab. |
| `VolumetricSunlightPreset.hpp` | `VolumetricSunlightPreset` enum (`Disabled`, `SubtleClearAtmosphere`, `BrightSunlight`, `ForestSunbeams`, `IndoorWindowRays`, `MistyMorning`, `DenseFog`, `CinematicGodRays`, `Count`) for the shadow-aware volumetric sunlight panel and headless selector. |
| `VolumetricDebugView.hpp` | `VolumetricDebugView` enum (`Off`, `FinalVolumetricOutput`, `Density`, `SunlightVisibility`, `ShadowVisibility`, `ScatteringContribution`, `AccumulatedTransmittance`, `Count`). |
| `VolumetricSunlightSettings.hpp/.cpp` | Plain-old-data settings for `Settings::volumetricSunlight`: master enable/crepuscular gates, intensity/scattering/max distance/density/resolution/samples/early-out, sun/shadow/shaft controls, Rayleigh/Mie/anisotropy/forward/backward/scattering colour, height/homogeneous/scale-height/reference-altitude/local density/local range, cloud-shadow gate/strength, temporal accumulation/history/depth rejection and debug view; preset application, sanitisation, stable names and settings signature. The settings persist in `.vksettings` across scenes; the weather system never writes them. |
| `AtmosphericSdfSettings.hpp/.cpp` | Atmospheric SDF weather-mode block: master `enabled`, infinite/distance-fade repetition, `sdfType` (BrushEntry ids 0..12), shape scale/rotation/rotation speed, brush primitive parameters (capsule, torus, tapered cylinder/capsule, prism), configurable positioning (`positionMode`: 0 Fibonacci golden-ratio sequence, 1 procedural blue-noise IGN, 2 Perlin FBM with a fixed domain phase and 5× full-range fBm normalization; `jitter` 0..0.25 cell-unit offset amplitude for all modes, `seed` per-mode sequence/noise offset, `fbmFrequency` 0.01..8 cell-space frequency, `fbmOctaves` 1..8), optional motion toggles (`windDrivenPositions` default off: cell centers blend toward the shared `windSVF` wind direction inside the jitter envelope; `organicRotation` default off: per-cell noise-driven 3D tumbling replaces the uniform world-Y spin), repetition mask (`maskMode` Disabled/Perlin/RidgedPerlin; `maskFrequency` 0.25 cells^-1, `maskOctaves` 4, `maskThreshold` 0.45, `maskMinScale` 0.35; cells below threshold are skipped and surviving cells scale from the edge multiplier up to 1.0), surface shading (`surfaceMode` Solid/Water, `brushIndex` 0..255 scene brush/material index; solid samples the material/brush texture arrays, water selects the water palette layer when present), spacing and distance range (`fadeStart`, `fadeEnd`, `maxDistance`, `steps`), appearance (`opacity`, `emission`, `roughness`, `color`) and the conservative `boundRadius()` used for raymarch pruning. |
| `WindSettings.hpp` | Shared ambient wind block: `enabled` master plus fBm velocity field terms and per-blade sway detail. Owned here, instanced by `VegetationRenderer` and driven by weather; a false master also zeroes the shared WindField UBO. |
| `src/world/weather/detail/WeatherSerialize.hpp` | Internal binary helpers for the scene weather block (POD value/block read-write with a byte-size guard). Not part of the public API. |
| `WeatherSystem.hpp/.cpp` | Orchestrator: per-scene legacy selection state, capture/write of the live settings, transitions, live snow and dust blocks, moon orbit plus the optional `.vkweather` climate profile, scene-owned `WeatherSimulation` clock/day duration/speed/seed, deterministic weather/aurora state, precipitation/lightning snapshot and versioned scene-bundle save/load (format 7; legacy 5/6 readable). Owns and smooths the live `PrecipitationSettings`, `SurfaceWaterSettings` and `LightningRuntime` blocks (`setPrecipitationKind`, `setAutomaticPrecipitation`, `setPrecipitationIntensityOverride`, `updateWeatherEffects`, `popThunderEvent`) and headless overrides for precipitation/lightning/surface-water tuning. `rebindTargets()` switches live blocks/light collection on scene activation without resetting authored palettes or simulation state. |
| `SolarPosition.hpp`, `SolarCalculator.hpp/.cpp` | Continuous astronomical solar calculator: day-of-year, declination, equation of time, hour angle, elevation/azimuth, refraction, sunrise/sunset, civil/nautical/astronomical twilight, polar day/night, darkness factor, time remaining and artistic daylight override. |
| `WeatherClimateSnapshot.hpp` | Derived climate/meteorology/astronomy/aurora snapshot plus computed `weather::State` look and precipitation/lightning intensities consumed by `WeatherSystem`, UI and the GPU post overlay. |
| `WeatherSimulation.hpp/.cpp` | Deterministic per-scene simulation clock (`dayDurationMinutes` default 24, independent speed, seed, civil date/time, pause/auto/manual overrides), monthly/daily interpolation, phase palette blending, seeded weather/special-event scheduler and climate-aware aurora episode scheduler. `evaluate()` builds the climate baseline (astronomy + monthly/daily meteorology + palette) first and calls `weather::applyPreset(preset, state, 0)` once at the end so the preset's sun dimming/cloud multiplier/fog scale/water tint/wind scale reach the renderer; `windAmplitude` treats the monthly wind value directly as m/s clamped to 30 (not ×2.5), with the preset `windScale` applied once by `applyPreset`; `snap.cloudCoverage` reflects the final low-coverage after preset modulation; computed moon `azimuthDeg`/`elevationDeg`/`orbitPhaseDeg` (with `autoOrbit=false`) are written to `state.moon`; `snow.freezeTempC` is clamped below `meltTempC` after the preset is applied. |
| `document/` | Standalone `.vkweather` v1 climate document format, validation, canonical JSON/content hash, full `weather::State` palette codec, scene reference/simulation config, 19-profile built-in library loader and reference resolution (`README.md`, `API.md`). |
| `detail/WeatherLerp.hpp` | Internal, header-only scalar/vector/flag/shortest-arc primitives shared by the per-type blend helpers. Not part of the public API. |

## File organisation

`src/world/weather/` is the first folder migrated to the project's one-type-per-header
rule ([`../docs/specs/coding-rules.md`](../docs/specs/coding-rules.md)):

- Every public struct, class or enum owns one `.hpp`; non-trivial behaviour
  (`lerp*`, `apply*`, the built-in palettes) lives in the matching `.cpp`.
  The directional light type moved to [`../lighting/`](../lighting/README.md)
  (`DirectionalLight`/`LightCollection`), because light ownership is now a
  scene concern; `WeatherSystem` only borrows the scene's collection.
- Blend helpers sit next to the type they blend: `lerpNight` in
  `NightSettings.hpp`, `lerpStars` in `StarSettings.hpp`, `lerpMoon` in
  `MoonSettings.hpp`, `lerpAurora` in `AuroraSettings.hpp`, `lerpSnow` in
  `SnowSettings.hpp`, `lerpDust` in `DustSettings.hpp` and `lerpState` in
  `WeatherState.hpp`.
- There is no umbrella re-export header. Include the owning header directly
  (`SkySettings.hpp`, `CloudSettings.hpp`, ... or `WeatherSystem.hpp` when the
  orchestrator is what you use). `WeatherSystem.hpp` is the composition point
  for the live model, not a convenience re-export of unrelated types.
- `detail/WeatherLerp.hpp` holds only stateless one-liners; any helper with
  real behaviour belongs in the owning type's `.cpp`.

## Model

A look is the product of three independent selections:

| Layer | Values | Drives |
|---|---|---|
| **Season** | Spring, Summer, Autumn, Winter | Base sun colour/intensity, day/night sky gradients, star/Milky-Way radiance, moon, aurora enable/type/intensity (Winter only), cloud tint/coverage, fog colour/density, water tint/caustics, wind peak/evolution, ground-snow temperature/amount, foliage tint/strength. |
| **Time of Day** | Dawn, Morning, Noon, Afternoon, Sunset, Night | Sun azimuth/elevation, sun tint and intensity multiplier, additive sky warmth, air-temperature offset. The sky shader fades stars/Milky Way and the aurora by the live sun elevation, so lowering the sun anywhere reveals them. |
| **Weather** | Clear, Partly Cloudy, Overcast, Rain, Storm, Fog, Snow | Cloud coverage/density/exposure/tint, sunlight dimming, sky desaturation/darkening, fog scale, wind scale, star and aurora visibility, water/caustic dimming, snow amount/temperature, dust density multiplier (presets never force dust on; dry climate palettes and DustStorm events own ground dust). |

The Weather tab also exposes a continuous **Season Slide**: the scroll position
0..4 blends Spring, Summer, Autumn and Winter palettes, while the season
buttons snap back to the exact authored peak. `VULKAN_SEASON_SCROLL` exposes
the same value for headless captures.

The season owns the colour identity; time of day positions and tints the sun;
weather modulates the rest. The default selection is **Summer / Partly Cloudy /
Afternoon**, which reproduces the engine's pre-weather defaults, so enabling the
system on a fresh scene changes nothing until another selection is made.

`State` is deliberately GPU-independent and groups the celestial/snow/dust
values into the same POD blocks the renderers read. `WeatherSystem::capture()` samples
the active scene's first directional light (`LightCollection`), `SkySettings`,
`CloudSettings`, `AtmosphereSettings` (only the fog/scattering fields; `atmosphericSdf` stays live/user-owned), water layer 0 and the shared
`WindSettings` into a `State`; `write()` pushes a `State` back. A selection
change captures the current look, computes the target, and blends every field
with smoothstep over `transitionSeconds` (0 = instant). Once a transition
finishes the system stops writing, so manual edits in the editor tabs stick.
Each scene owns its own system: switching tabs preserves that scene's climate
profile reference/document, simulation clock/day duration/speed/seed, phase,
preset, time of day, palettes, snow, dust and transition state. The complete
authored state is written into V9 `.scene` bundles by `WeatherSystem::save()`
and restored by `load()`; borrowed renderer targets are not serialized. The
weather-system block is format version 7 (version 7 appends the precipitation/thunderstorm/surface-water/lightning blocks; version 2 added the aurora block,
version 3 added the dust block, version 4 added `AuroraSettings::type`,
version 5 extends the moon block with Moon Illusion/refraction/halo/Moonlight
fields, and version 6 adds the climate profile reference/document, day
duration/speed/seed and deterministic simulation clock/event state; version 5
streams remain readable with default Mediterranean climate and 24-minute day)
and the enclosing `SceneEnvironment` document is format version 9 (version 2
added aurora, version 3 added the nested
`AtmosphereSettings::atmosphericSdf` block, version 4 added its positioning
fields `positionMode`, `fbmFrequency`, `fbmOctaves`, version 5 added the
wind-driven positions and organic rotation toggles, version 6 added the
atmospheric-SDF surface mode and brush index, version 7 added the repetition
mask settings, version 8 added `AuroraSettings::type` to the aurora blocks,
and version 9 appends the climate profile/simulation state through the nested
WeatherSystem format 7). Environment versions 1--8 decode with
prefix-compatible blocks and receive the default Mediterranean profile and
24-minute day; `LocalScene` bundles V1--V9 load, with V9 writing the new
climate state.

## What it writes

| Target | Fields |
|---|---|
| `DirectionalLight` (active scene's `LightCollection`) | Direction (from azimuth/elevation), colour, intensity. `MyApp` uploads `colour * intensity` as the scene UBO `lightColor`, so the sun disc and every lit surface share one authored colour. Weather writes the scene's first directional light only. |
| `SkySettings` | `horizonColor`, `zenithColor`, `warmth`, `exponent`, `sunFlare`; `night.horizon`/`night.zenith`/`night.intensity`; `stars.intensity`, `stars.mapEnabled`/`mapIntensity`/`mapTiltDeg`/`mapYawDeg`; `moon.enabled`/`azimuthDeg`/`elevationDeg`/`distanceKm`/`distanceVariationKm`/`autoOrbit`/`orbitInclinationDeg`/`orbitSpeed`/`brightness`/`earthshine`/`tint`/`illusionEnabled`/`illusionMaxMagnification`/`illusionHorizonInfluence`/`illusionCurve`/`atmosphericRefraction`/`atmosphericCompression`/`haloEnabled`/`haloIntensity`/`haloRadiusDeg`/`moonlightEnabled`/`moonlightIntensity`/`moonlightColor`/`moonlightPhaseIntensity`/`moonlightAtmosphericAttenuation`/`moonlightShadows`/`moonlightShadowSoftness`; `aurora.enabled`/`type`/`intensity`/`speed`/`coverage`/`height`/`twist`/`iterations`/`glow`/`colorLow`/`colorHigh` (sanitised on write, `type` clamped to a valid `AuroraType`). `moon.orbitPhaseDeg` stays live and is never authored. |
| `CloudSettings` | `cloudTint` (final radiance multiplier), `exposure`, `densityScale`, per-tier coverage/density, shadow strength, silver lining, ambient boost, forward-scattering `g`. |
| `AtmosphereSettings` | Fog colour, height/distance density, Rayleigh/Mie scale, sun scattering and ambient tinting. The Phase 9 fields (`model`, `absorption`, `multiScattering`, `skyExposure`, `sunAttenuation`, `ambientSkyLight`, `localFogDensity`/`height`/`range`/`windResponse`), quality/step budget, `raysEnabled` and the nested `atmosphericSdf` block stay user-owned (weather never writes them; `atmosphericSdf` persists across transitions). |
| `WaterSettings` | A tint relative to each layer's authored look: `waterColor *= waterTint`, `causticColor *= causticTint`, `reflectionStrength *= waterReflectionScale`, then the app re-uploads every layer's GPU parameters through the configured callback. |
| Snow (`SnowSettings`) | Live block uploaded in the sky UBO: temperature/lapse/melt/freeze, amount, SDF height, slope thresholds, organic noise, colour/roughness. The raymarch folds it into the field and the solid shader blends the albedo. |
| Dust (`DustSettings`) | Live block uploaded in the sky UBO (`dustMode`/`dustShape`/`dustWarp`/`dustMaterial`/`dustColor`/`dustWind`): procedural 3D noise + fBm + turbulence volume, animated domain warp, ground layer height/base altitude, shared-wind response, raymarch steps/range, brightness and colour. The post-process composites it before the atmosphere. |
| Foliage | `foliageTint` and `foliageTintStrength` are uploaded in the scene UBO. `shaders/includes/weather/Foliage.glsl` applies them to grass blades/impostors, `MaterialKind::Foliage` solid materials (grass biome layers + tree leaves) and the captured leaf mask of tree impostors, preserving the albedo luminance. |
| Wind (`WindSettings`) | `fbmAmplitude` (peak m/s) and `speed` (evolution) only; the rest of the block (`enabled`, fBm shape, per-blade sway, tornado slots) stays authored in the Wind tab. The single live instance is `VegetationRenderer::getWindSettings()` and feeds vegetation, clouds, water and fire; the Minimal graphics preset clears its `enabled` master. All tornado slots start inactive (ambient fBm wind only; funnels are opt-in), and the legacy bladed vertex shader scales sway/drag by `clamp(billboardScale/10, 0.05, 2.0)`. |

Per-tier cloud enable flags, atmosphere model/quality/physical scattering and
local-fog controls, water refraction/blur, the volumetric-sunlight block and
the wind field shape are intentionally *not* driven by weather; those are local
quality/look choices authored in their tabs (and by the Phase 9
`VULKAN_ATMOSPHERE_*` headless overrides).
The shadow-aware volumetric pass consumes the weather-authored sun colour,
direction and cloud shadow field through the shared scene/sky UBOs, while its
own medium/phase/temporal controls live in `VolumetricSunlightSettings`.

## Editing

`src/ui/widgets/weather/WeatherWidget` is a single window with tabs for Weather,
Season, Snow, Dust, Lights, Sky, Night, Stars, Moon, Aurora, Clouds, Atmosphere,
Atmospheric SDF, Water, Wind and Wind Trails. The former standalone Lights/Sky/Clouds/Atmosphere/Water/Wind
windows are no longer registered; their content lives in
`src/ui/widgets/weather/components/` and is reused inside the weather tabs.
`VolumetricLightingWidget` is a separate dedicated panel (also reachable from
Environment > Atmosphere > Volumetric Lighting) editing the persisted
`Settings::volumetricSunlight` block with eight presets and the six debug
views. The Lights
tab edits the active scene's whole `LightCollection` (list, create, delete,
duplicate, rename, enable/disable and type-specific properties). The Weather
window is rebound to each scene's own `WeatherSystem` on a tab switch. Season
palette edits preview live through `notifySeasonEdited()` and can be reset per
season.

## Moon

The physical radius is `asin(1737.4 km / distance)`, so the mean distance of
384400 km gives the real ~0.52° physical diameter; eccentricity moves it
between ~0.49° and ~0.56°. Auto orbit advances the live phase at the real
27.32-day sidereal rate scaled by `moon.orbitSpeed`, adds it to the authored
base azimuth and wobbles the elevation by the 5.145° orbital inclination. The
phase follows the live Sun-Moon geometry. Once per frame `MyApp` calls
`computeMoonRuntime()` from the active scene's `MoonSettings`, sun direction
and `AtmosphereSettings`: the physical direction stays authoritative for
Moonlight and shadows, while the refraction-lifted apparent direction, artistic
Moon Illusion magnification (separate from physical size, stars and Milky Way),
vertical compression, atmospheric transmittance, halo parameters and
Lambert-curve Moonlight radiance are published to `SkyUniform` and
`UniformObject::moonLight`. Weather writes the existing moon
position/distance/brightness/tint palette fields but preserves the live
`orbitPhaseDeg` and the user-owned Moon Illusion, refraction/compression, halo
and Moonlight controls around the copy, so a season/preset/time transition
never resets a running orbit or Moon tab style.

## Aurora

`SkySettings::aurora` is a selectable night-sky aurora. `AuroraSettings::type`
(`AuroraType`) chooses one of five patterns: **IFS Fractal** (`Ifs = 0`, the
default GPU-accumulated IFS-fractal curtain after Inigo Quilez's IFS-fractal
technique), **Ridged Noise** (`RidgedNoise = 1`, procedural ridged-fBm vertical
curtains), **Plasma Curtain** (`Plasma = 2`, layered plasma bands/curtain ribs),
**Plasma Vortex** (`PlasmaVortex = 3`, swirling plasma vortex) and **Vertical
Volumetric** (`VerticalVolumetric = 4`, ray-marched vertical volumetric
curtains). Every type shares `enabled`, `intensity`, `speed`, `coverage`,
`height`, `twist`, `glow` and the low/high colours, and is night-gated (horizon
fade and top fade via `height`); `iterations` is IFS-only. Types 1..4 are
evaluated procedurally in `shaders/includes/weather/Aurora.glsl` /
`AuroraVariants.glsl` and do not dispatch compute or sample the aurora texture
array.

Only `AuroraType::Ifs` uses the GPU-accumulated texture path. While that type
is enabled, compute passes (`shaders/computation/weather/AuroraAccumulate.comp`
and `AuroraResolve.comp`) fill an offscreen 3-layer 256×256 RGBA32F texture
array each frame before the sky passes:

- The accumulate pass launches 256×256×4 threads (4 coincident sample chains
  per bin, `AURORA_CHAINS = 4`: 262144 threads = 4096 groups of 64). Each thread runs
  one deterministic chain of `iterations` (8..48) chaos-game steps over four
  affine contractions (seed maps scaled by 0.7 so sum |det| is ~0.50 < 1),
  chosen with probabilities proportional to |det| (thresholds
  0.255277/0.524694/0.784001), applies the nonlinear twist rotation
  `angle = twist * (1.8*p.x + 0.65*sin(time*0.7 + i*0.9))`, carries a base-4
  address, skips `max(1, iterations/4)` burn-in steps and atomically accumulates
  density + quantised address into a bin SSBO.
- The resolve pass (16×16 groups, 256 groups) normalises density by
  `samples * AURORA_CHAINS` (`samples = max(iterations - burnIn, 1)`), applies
  a 3×3 separable Gaussian `[1,2,1]/4` smoothing (`0.4 * raw + 0.6 *
  smoothed`) before coverage/sqrt shaping with `(1 - coverage) * 2.5`, blends a
  5×5 separable Gaussian glow `[0.0625,0.25,0.375,0.25,0.0625]` weighted by
  `glow`, and writes R = display brightness, G = average address in one layer.
- The sky shader samples the texture array at binding 33 with
  `sky.auroraFrame` (per-frame layer 0..2, set from the app frame `% 3`), maps
  the view direction to IFS plane coordinates, mixes `colorLow` (green lower
  curtain) to `colorHigh` (violet upper address) by address and elevation,
  multiplies by density × `intensity` and fades the horizon and above
  `height`. `speed` scales the drift/twist animation clock.

`iterations` is the chaos-game steps per compute sample chain used by `Ifs`, so
higher values give finer, denser attractor detail at more GPU atomic cost.
`SkyRenderer::recordAuroraCompute()` and the `MyApp` compute gating skip the
passes for types other than `Ifs`. While any aurora type is enabled the
equirectangular sky cache is bypassed and the sky re-renders each frame
(`MyApp`'s sky cache signature includes the type and still refreshes every
frame while enabled). `enabled` defaults to **off**, so a fresh scene matches
the pre-aurora baseline exactly.

Only the **Winter** palette enables it (`enabled = true`, `intensity = 1.0`,
type defaults to `Ifs`); Spring, Summer and Autumn leave the default disabled.
Weather presets dim `intensity` by the same `starVisibility` factor as the
stars and never toggle `enabled`/`type`, and time of day keeps the authored
radiance because the sky shader fades the aurora by the live sun elevation (so
a Night look or a lowered sun reveals it). `WeatherSystem::write()` clamps the
live block: `type` to 0..`kAuroraTypeCount - 1`, `intensity` and `speed` >= 0,
`coverage`/`glow` in 0..1, `height` in 0.05..1, `twist` in 0..4, `iterations`
in 8..48 and colours >= 0, preserving `enabled`.

The **Aurora** tab is an immediate live editor: its edits are mirrored into
`WeatherSystem::activeSeasonState().aurora` and call `notifySeasonEdited()`, so
the selected type, enable state and tuning values persist across later
time-of-day/weather/season transitions. The **Season** tab also exposes an
**Aurora Type** combo in its Aurora section, and the Weather summary shows the
selected type's display name. When the weather system is enabled and the target
sun is above the horizon (`computeTarget().sunElevationDeg > 0`), the Aurora
tab shows a night-only note and a **Switch to Night** button.

## Dust

`State::dust` is a `DustSettings` block describing a **procedural volumetric
ground flying-dust layer** (no particles). The shader builds the density field
from 3D fBm/turbulence noise with animated domain warping over a ground-hugging
layer and ray marches it in the post-process before the atmosphere composite,
driven by the shared wind velocity field.

| Field | Units / default | Meaning |
|---|---|---|
| `enabled` | `false` | Master toggle; off preserves the baseline. |
| `density` | 0..2, `0.35` | Extinction multiplier. |
| `coverage` | 0..1, `0.5` | Noise threshold/density coverage. |
| `height` | m, `45` | Ground layer thickness. |
| `baseHeight` | m, `0` | Ground reference altitude / world Y. |
| `noiseScale` | 1/m, `0.018` | 3D noise frequency. |
| `octaves` | int 1..6, `3` | fBm/turbulence octaves. |
| `turbulence` | 0..1, `0.55` | Turbulence/ridged mixing. |
| `domainWarp` | 0..4, `0.65` | Animated domain-warp amplitude. |
| `windResponse` | 0..4, `1.0` | Shared-wind speed/direction gain. |
| `speed` | 0..5, `1.0` | Dust animation/warp speed multiplier. |
| `steps` | int 8..64, `20` | Raymarch steps. |
| `maxDistance` | m, `350` | Raymarch reach cap. |
| `brightness` | 0..3, `1.0` | Scattered radiance multiplier. |
| `color` | RGB `(0.72, 0.62, 0.46)` | Dust albedo/tint. |

`lerpDust()` blends fields linearly, switches `enabled` at the halfway point
and rounds `octaves` (clamped 1..6) and `steps` (clamped 8..64).
`WeatherSystem` captures/blends `State::dust` and writes the live `dust_` block
exposed through `WeatherSystem::dustSettings()` (same pattern as
`snowSettings()`). `write()` sanitises every live value while preserving
`enabled`. Built-in seasons keep dust disabled (default). Weather presets only
multiply density by `dustDensityMul` (**Storm** `1.10`, **Fog** `1.00`, other
presets `<= 1`); every preset leaves `dustEnable = false`, so temperate
Storm/Fog no longer force a 45 m ground-dust slab on lakes and forests. Ground
dust is owned by dry climate palettes (Sahara/Sahel/Indian semiarid desert
palettes) and `DustStorm`/`Sandstorm` events, or enabled explicitly in the Dust
tab / `VULKAN_DUST=1`.

## Headless selection
`WeatherSystem::applyEnvOverrides()` also reads water-overhaul overrides (`VULKAN_WATER_PROFILE`, `VULKAN_WATER_SUBPROFILE`, `VULKAN_WATER_SPECTRUM`, `VULKAN_WATER_COMPONENTS`, `VULKAN_WATER_WAVE_HEIGHT`, `VULKAN_WATER_FLOW_SPEED`) which apply/clamp profiles on every water layer, refresh the weather water base and call `onWaterChanged`. It reads `VULKAN_SEASON`, `VULKAN_WEATHER`
and `VULKAN_TIME` to select a look at boot (with a bound climate profile,
`VULKAN_WEATHER` sets the manual preset and `VULKAN_TIME` maps the named
time of day onto the simulation clock before applying the climate look, so
headless overrides still take effect after a scene’s authored
`initialEnvironment`), plus `VULKAN_SNOW`,
`VULKAN_SNOW_AMOUNT`, `VULKAN_SNOW_TEMP`, `VULKAN_SNOW_HEIGHT`,
`VULKAN_AURORA`, `VULKAN_AURORA_INTENSITY`, `VULKAN_AURORA_TYPE`,
`VULKAN_DUST` and `VULKAN_DUST_DENSITY` to force the ground-snow, aurora and
dust blocks for captures. `VULKAN_AURORA_TYPE` switches the pattern by name,
synonym or numeric id: `ifs|fractal`, `ridged|noise`, `plasma|curtain`,
`vortex|swirl`, `vertical|volumetric` (ids 0..4; invalid values are clamped).
`VULKAN_DUST=0` disables dust, any other value enables it (lifting a
non-positive density to `0.35`), and `VULKAN_DUST_DENSITY=<x>` sets the live
density (>= 0). The `[Weather]` log line reports `aurora=<0|1>`,
`auroraIntensity=<...>`, `auroraType=<display name>` (after
`auroraIntensity`), `dust=<0|1>` and `dustDensity=<...>`. With scene-owned weather the active scene is initialized at
boot and the same overrides are reasserted after every scene switch/load, so
headless captures remain deterministic.

## Physical atmosphere and quality tiers (Phase 9)

`AtmosphereSettings::model` defaults to `PhysicalScattering`, which replaces
the authored day gradient with the baked `AtmosphereLut` sky radiance and adds
LUT-derived sun disc/transmittance/ambient sky terms across the sky, solid,
water, dynamic-SDF, grass, foliage, tree-impostor, SDF and post shaders
(`AtmosphereLut.glsl`; the RADV-sensitive water-only octree shader uses the
analytic twin `AtmosphereCheap.glsl`). `ArtisticGradient` keeps the legacy
horizon/zenith path. `AtmosphereQuality` has four tiers (`Low`, `Medium`,
`High`, `Ultra`); `AtmosphereQualityProfile::forQuality` defines the
monotonic budget table (effective LUT bake resolution/integration steps,
cloud-shadow taps, local-fog taps, cloud raymarch/light-step caps,
precipitation density scale and `temporalAccumulation = false`) consumed by
the CPU LUT baker, `SkySphere` packing and the post composite. Local/valley
fog reads the `AtmosphereFogMap` 64×64 climate-derived terrain/fog-potential
map (R elevation, G fog potential, B humidity, A moisture) along a bounded
number of quality-scaled taps; without a valid map the global fog path is
unchanged. `AtmosphereLut.hpp`/`AtmosphereFogMap.hpp` are Vulkan-free and
tested by `tests/atmosphere_phase9_test.cpp` (92 checks) through
`scripts/test_atmosphere_phase9.sh`; CPU/GPU benchmarks live in
`scripts/bench_atmosphere_phase9.sh`/`scripts/bench_atmosphere_phase9_gpu.sh`
and the Maximum-mode visual sweep in `scripts/test_physical_atmosphere.sh`.

## Related documentation

- [../lighting/README.md](../lighting/README.md) — scene-owned light types and collections.
- [../widgets/weather/README.md](../widgets/weather/README.md) — the Weather widget tabs.
- [../shaders/includes/weather/README.md](../shaders/includes/weather/README.md) — the sky/cloud/snow/wind/water shader modules.
- [../widgets/README.md](../widgets/README.md) — widget index, including the shared Lights/Sky/Night/Stars/Moon/Clouds/Atmosphere/Water/Wind components.
- [../vulkan/renderer/sky/README.md](../vulkan/renderer/sky/README.md) — sky renderer and the `SkyUniform` inputs.
- [../docs/specs/weather.md](../docs/specs/weather.md) — design notes and tuning guide.
- [../docs/specs/celestial-sky.md](../docs/specs/celestial-sky.md) — Milky Way photograph and moon model.
- [../docs/specs/physical-atmosphere-sky-volumetrics.md](../docs/specs/physical-atmosphere-sky-volumetrics.md) — Phase 9 physical atmosphere, quality tiers, terrain fog and precipitation design/evidence.

## `.vkweather` climate profiles and deterministic simulation

`src/world/weather/document/` is the Vulkan-free `.vkweather` v1 format module
(see its [README](document/README.md) and `docs/specs/weather-document.md`).
The built-in 19-profile library in `assets/weather/` is loaded by
`WeatherDocumentLibrary` (sorted discovery, duplicate-ID rejection,
`VULKAN_WEATHER_LIBRARY`/staged fallbacks). Each `.vkscene` references a profile
by `weatherProfile` and carries scene-level `weatherSimulation`; missing fields
default to `mediterranean` and exactly 24 real minutes per simulated day.

`WeatherSystem` owns a copy of the selected `WeatherDocument` and a
`WeatherSimulation`. `applyWeatherProfile(document, reference, config,
resetClock, error, applyLook)` validates/attaches the profile; `resetClock=true`
initializes the civil clock from the scene config while `false` switches climate
while preserving day duration, speed, date/time, seed, pause and event state.
`WeatherSystem::update()` advances the simulation (if not paused/auto-advance
off), evaluates monthly/daily/phase meteorology, weather/special-event schedule,
solar altitude/azimuth/daylight/twilight, lunar position/phase and aurora
suitability/activity/visibility into a `WeatherClimateSnapshot`, and writes its
`state` through the existing `State` targets. `autoWeather` and `autoAstronomy`
can be toggled independently; manual preset/aurora overrides and pause keep the
manual weather tabs usable. `dayDurationMinutes` defaults to 24.0 (range 1..1440)
and is independent of `simulationSpeed`; changing either never resets the clock
or condition. `WeatherSystem::save()/load()` version 7 persists the profile, precipitation/thunderstorm/surface-water/lightning live state,
configuration and simulation state; legacy version 5 loads with Mediterranean /
24-minute defaults. `SceneEnvironment` save format is 9; `LocalScene` bundle
header is V9 while V1--V8 continue loading.

`SolarCalculator` computes continuous sun elevation/azimuth and sunrise/sunset/
twilight times from simulated date/time and profile latitude/longitude/
elevation/hemisphere (southern inversion, equator stability, polar day/night and
optional artistic daylight override). Weather profiles animate the existing
directional light, sky/night/stars/moon/aurora, clouds, fog, water, wind,
foliage, snow and dust blocks rather than a parallel renderer. Climate-aware
aurora schedules deterministic geomagnetic episodes using existing
`AuroraType` patterns, attenuated by night/cloud/atmospheric visibility.

Visible rain/snow and lightning use a GPU procedural post-composite overlay in
`PostProcessRenderer.frag` (push constants carry rain/snow/lightning flash from
the active `WeatherClimateSnapshot`); no CPU particle spawning is used. Lightning
also flashes CPU sunlight/sky values in `WeatherSystem`. The WeatherWidget adds
a **Climate & Simulation** page (profile selector/metadata/live readouts, day
duration, speed, pause/resume/reset, date/time setters, auto weather/astronomy,
manual overrides, import/export) and climate-aware readings/manual override in
the Overview and Aurora pages while preserving all existing tabs.

`WeatherSystem` also exposes headless capture hooks `VULKAN_WEATHER_LAB=<preset>` (`low`, `high`, `front`, `storm`, `convective`, `precip`, `wind`, `combined`), `VULKAN_WEATHER_LAB_LOAD=<path>` and `VULKAN_WEATHER_LAB_SAVE=<path>` for deterministic Maximum-mode lab validation in `scripts/test_weather_climate_lab.sh`.
