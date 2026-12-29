# Climate, weather and seasonal landscape systems (Phase 8)

This specification defines the optional, scene-local, deterministic Phase 8
spatial climate, weather and seasonal landscape layer for Open World scenes.
Dated evidence and measurements are in
[`../reports/climate_weather_seasonal_systems.tex`](../reports/climate_weather_seasonal_systems.tex);
source, tests, scripts, this specification and the handbook are authoritative
for live behaviour.

## Prerequisite verification and missing dependencies

Verified present and implemented:

- Phase 1/2 environmental and geological formation reports and source
  (`geological_environmental_fields.tex`,
  `geological_environmental_fields_implementation.tex`,
  `geological_terrain_formation.tex`, `src/world/environment/`).
- Phase 3 vegetation density (`vegetation_density_fields.tex`,
  `src/world/vegetation/VegetationDensity*`).
- Phase 4 terrain-aware linear features (`terrain_aware_linear_features.tex`,
  `src/world/linear/`).
- Phase 5 terrain-aware hydrology (`terrain_aware_hydrology.tex`,
  `src/world/hydrology/`).
- Existing weather/climate documents and runtime: `.vkweather` schema/library
  and simulation (`src/world/weather/`, `assets/weather/`), dynamic snow
  (`SnowSettings`/`Snow.glsl`), GPU precipitation/lightning/surface water,
  sky/fog/cloud/wind/water/foliage coupling, and the existing material mixer,
  LandBrush, procedural SDF materials, surface mapping and Surface Effects.

Missing historical dependencies:

- `docs/reports/landscape_evolution_erosion.tex` (and any erosion/landscape
  evolution module) did not exist when Phase 8 was implemented; the repository
  only had static erosion influence/potential proxies in `GeologicalFormation`
  and `HydrologyField`. Phase 6 is now implemented separately
  (`landscape-evolution-erosion.md`); Phase 8 remains independent and does not
  consume erosion history.
- `docs/reports/geological_material_formation.tex` (Phase 7) does not exist;
  no geological-material classification/stratification runtime was
  implemented after the missing erosion prerequisite.

Phase 8 therefore did not invent erosion or geological-material interfaces and
integrates independently with the existing terrain, environmental/geological
field, hydrology, vegetation, weather system and material/shader seams; Phase 6
is now present separately, while Phase 7 remains missing and recorded in the
report and handbook.

## Scope and explicit exclusions

Implemented:

- a reusable, one-public-type-per-header CPU module under
  `src/world/climate/` with a deterministic world-space `ClimateField` baked
  from the selected Classic fBM, Fibonacci Curves or optional geological/road
  surface;
- spatial mean/seasonal/current temperature (base temperature, configurable
  latitude/hemisphere seasonal phase, lapse rate, aspect/solar warmth, weather
  offsets), precipitation potential and current intensity, rain-shadow and
  windward factors, humidity, moisture/soil-moisture/surface wetness, wind
  direction/exposure/speed/gusts, solar exposure, snow probability,
  snowline elevation, snow accumulation/melt/coverage, hydrology runoff inputs
  and seasonal vegetation response;
- terrain-aware orographic precipitation computed from upwind transects along
  the configurable prevailing-wind direction (windward enhancement, leeward
  rain shadow, elevation gradient, seasonal precipitation cycle) with efficient
  precomputed grid factors and no per-frame terrain queries;
- continuous four-season state (`Spring`, `Summer`, `Autumn`, `Winter`) with a
  configurable `seasonTransition` blend and support for both hemisphere
  seasonal phases via signed latitude;
- snow accumulation/melting model using temperature, elevation, slope,
  orientation/solar exposure, wind exposure/redistribution, precipitation and
  weather state; variable snowline and deterministic spatial factors;
- nine configurable weather states (`Clear`, `Cloudy`, `Overcast`, `Rain`,
  `HeavyRain`, `Fog`, `Snow`, `Windy`, `Storm`) mapped deterministically onto
  the existing `WeatherSystem` presets, precipitation kinds, fog/visibility,
  wind, wetness, snow and lightning; controlled transitions use the existing
  WeatherSystem transition path;
- hydrology integration via an optional `HydrologyRunoffInput` grid (rainfall
  runoff, snowmelt runoff, soil moisture) consumed by `HydrologyField` to
  modulate existing runoff/channel/erosion influence fields; no duplicate
  hydrology system and no uncontrolled climate-hydrology-erosion feedback;
- vegetation integration: `EnvironmentProperty` bits 25..31,
  `ClimateSample` + `climateAvailable` in `EnvironmentFieldSample`,
  `EnvironmentalField::attachClimateField()` cache invalidation and zero extra
  terrain height calls; `VegetationDensityField` climate/seasonal suitability,
  species-preference profiles, snow suppression and seasonal density modifiers
  exposed as diagnostics; existing placement/render/LOD/impostor architecture
  unchanged;
- material/shader integration: compact `ClimateRenderSettings` packed into the
  existing `SkyUniform` (1168 B / 73 vec4s after Phase 8, now 1280 B / 80 vec4s after Phase 9 ADR-54), extending the existing
  dynamic snow material path in `Snow.glsl` (windward/rain-shadow/orientation/
  melt/accumulation/snowline modulation within conservative SDF bounds) and
  the existing solid wet-material response in `SolidSurface.glsl` (temporary
  environmental wetness; geological composition/material weights unchanged).
  No replacement material renderer or new descriptor binding is added;
- Open World integration: `OpenWorldTerrainSettings::climate` serialized as
  `terrainConfiguration.climate`; `SceneContentBuilder::climateField()`; load
  order, logs and `OpenWorldTerrainWidget` controls/presets/10-channel CPU
  debug preview/readout; `MyApp` bridge applies the config to the active scene
  WeatherSystem once per applied field and publishes per-frame climate shader
  parameters from the live season/weather state;
- disabled-by-default parity: no field/attachment/overrides/shader climate
  modulation and no hydrology/vegetation climate inputs when disabled.

Explicitly excluded: full meteorological or Navier-Stokes atmospheric
simulation, real-time external weather APIs, planetary climate, ocean currents/
tides, full ecosystem growth/mortality/succession (Phase 10 now provides an
optional, deterministic CPU ecosystem layer over these climate/Hydrology/
environmental inputs; its contract is
[`advanced-ecosystems-emergent-biomes.md`](advanced-ecosystems-emergent-biomes.md)),
replacement material/
hydrology/terrain renderers, new volumetric cloud simulation, erosion or
geological-material simulation (missing prerequisites), and high-resolution
weather textures/SSBOs.

## Module and ownership

| File | Public type / role |
|---|---|
| `ClimateSeason.hpp/.cpp` | `ClimateSeason` (`Spring`, `Summer`, `Autumn`, `Winter`), names/parser, `wrapClimateSeasonPosition`. |
| `ClimatePreset.hpp/.cpp` | `ClimatePreset` (`Mediterranean`, `Temperate`, `Continental`, `Alpine`, `Arid`, `Humid`), names/parser, `applyClimatePreset`. |
| `ClimateWeatherState.hpp/.cpp` | `ClimateWeatherState` (nine states), names/parser. |
| `ClimateWeatherModifiers.hpp/.cpp` | `ClimateWeatherModifiers` POD + deterministic weather-state modifiers. |
| `ClimateConfig.hpp/.cpp` | Scene-local configuration, clamping/sanitize, season position and JSON codec. |
| `ClimateQueryState.hpp` | Runtime season/weather/temporary override query POD (no rebake). |
| `ClimateSample.hpp` | World-space climate sample POD (temperature/precip/moisture/wind/solar/snow/runoff/vegetation fields). |
| `ClimateRenderSettings.hpp` | Compact per-frame snow/wetness shading/SDF overlay POD. |
| `ClimateField.hpp/.cpp` | CPU-baked grid, O(1) world-space sampling, hydrology runoff grid writer, render settings, summary readouts, memory accounting. |

Integration files: `EnvironmentProperty` bits 25..31 (`Temperature`,
`Precipitation`, `ClimateMoisture`, `Wind`, `SolarExposure`, `Snow`,
`RainShadow`; `All` now 0xFFFFFFFF), `EnvironmentFieldSample` nested
`ClimateSample climate` + `bool climateAvailable`,
`EnvironmentalField::attachClimateField()`/`climateField()` and cache
invalidation, `HydrologyRunoffInput.hpp` + optional hydrology constructor input,
`VegetationProfile` climate fields + `VegetationDensityField`/
`VegetationDensitySample` response, `OpenWorldTerrainSettings` climate block,
`SceneContentBuilder::climateField()`, `OpenWorldTerrain` load order/logs,
`WeatherClimateOverrides`/`WeatherSystem::setClimateOverrides()` for
cloud/wind/temperature scalar overlay, `SkyUniform`/`SkySphere`/`SkyRenderer`
climate render settings, `Snow.glsl`/`SolidSurface.glsl` shading/SDF
modulation, `OpenWorldTerrainWidget` controls/debug preview and `MyApp` climate
runtime bridge/WeatherSystem mapping.

## Configuration defaults and sanitized ranges

`ClimateConfig::sanitize()` is idempotent:

| Field | Default (Temperate preset) | Range / rule |
|---|---|---|
| `enabled` | `false` | gate for field build/attach/hydrology/vegetation/weather/shader integration |
| `seed` | `0x434C494D` | any uint32; deterministic gust/spatial variation |
| `preset` | `Temperate` | invalid -> Temperate |
| `resolutionMeters` | `64` m | `[8, 512]` m world-space grid step |
| `latitudeDegrees` | `45` | `[-90, 90]`; signed hemisphere/season phase and solar geometry |
| `baseTemperatureC` | `12` °C | `[-80, 80]` annual sea-level reference |
| `seasonalTemperatureAmplitudeC` | `10` °C | `[0, 45]` |
| `temperatureOffsetC` | `0` °C | `[-30, 30]` |
| `lapseRateCPerKm` | `6.5` °C/km | `[0, 20]` |
| `precipitationMmPerYear` | `950` mm/yr | `[0, 10000]` |
| `precipitationIntensity` | `1.0` | `[0, 4]` |
| `orographicStrength` | `1.0` | `[0, 3]` |
| `rainShadowStrength` | `0.75` | `[0, 2]` |
| `elevationPrecipitationGain` | `0.25` | `[-0.5, 2]` fractional per km above water |
| `regionalMoisture` | `0.58` | `[0, 1]` |
| `humidityBaseline` | `0.65` | `[0, 1]` |
| `seasonalPrecipitationAmplitude` | `0.20` | `[0, 0.9]` fraction of mean |
| `prevailingWindDirectionDeg` | `250` | normalized `[0, 360)`; direction air travels toward, 0 = +Z, 90 = +X |
| `windIntensity` | `6` m/s | `[0, 60]` exposed-terrain mean |
| `gustStrength` | `0.35` | `[0, 2]` |
| `windShelterStrength` | `0.65` | `[0, 1]` |
| `cloudCoverage` | `0.45` | `[0, 1]` |
| `solarExposureStrength` | `0.60` | `[0, 1.5]` |
| `waterMoistureInfluence` | `0.35` | `[0, 1]` |
| `snowAccumulation` | `1.0` | `[0, 3]` |
| `snowMelt` | `1.0` | `[0, 4]` |
| `snowlineOffsetMeters` | `0` m | `[-4000, 4000]`; positive raises snowline |
| `hydrologyInfluence` | `0.65` | `[0, 1]` runoff input blend strength |
| `season` | `Summer` | invalid -> Summer |
| `seasonTransition` | `0.0` | `[0, 1]` toward next season |
| `weatherState` | `Clear` | invalid -> Clear |
| `weatherTransitionSeconds` | `2.5` s | `[0, 60]` WeatherSystem transition time |

Six procedural presets adjust the climate parameter bundle: Mediterranean,
Temperate, Continental, Alpine, Arid and Humid. They are configuration presets,
not claims of geographically accurate climate simulation. The `.vkscene`
codec reads optional `terrainConfiguration.climate` members over defaults,
sanitizes and writes all keys deterministically; absent blocks keep disabled
defaults and other algorithm blocks untouched.

## Spatial field mathematics and terrain-dependent preprocessing

`ClimateField` builds a regular world-space grid
`cols = max(2, ceil(width/step)+1)`, `rows = max(2, ceil(depth/step)+1)` over
the map bounds, sampling terrain heights once (finite fallback to water level).
From the height grid it derives slope and upward normals by central
differences, then bakes:

- **Wind transects and orography.** Along the prevailing-wind unit vector
  `w = (sin θ, cos θ)` in world XZ, five upwind transect samples at fractions
  `{0.04, 0.09, 0.16, 0.25, 0.36}` of map extent estimate upwind terrain
  height and a maximum barrier. Weighted upwind ascent relative to map relief
  yields `windwardFactor` in `[0,1]` (0.5 neutral, high on windward slopes) and
  `rainShadow` in `[0,1]` (lee of higher barrier with descending lee slope).
  Query precipitation uses
  `orographic = 1 + orographicStrength * 0.9 * clamp((windward-0.5)*2,0,1)`,
  `shadow = clamp(1 - rainShadowStrength * 0.8 * rainShadow, 0.10, 1)`,
  `elevationFactor = clamp(1 + elevationPrecipitationGain * max(0,H-waterLevel)/1000, 0.2, 4)`,
  and a hemisphere-aware seasonal precipitation cycle; the annual potential is
  `precipitationMmPerYear * precipitationIntensity * queryIntensity *
  orographic * shadow * elevationFactor * seasonalFactor`.
- **Wind exposure/shelter.** Surrounding terrain samples at ±10% map extent
  plus windward/rain-shadow factors give continuous `windExposure` in
  `[0.05,1]`; exposed peaks/ridges exceed sheltered valleys/basins. Query wind
  speed uses `windIntensity * weatherWindScale * mix(1, 0.35 + 0.65*exposure,
  windShelterStrength)`, with a deterministic value-noise gust above the mean.
- **Water proximity.** Height above water level gives an exponential proximity
  (250 m scale, 1 at/below water) and, when constructed with a valid
  `HydrologyField`, `max(heightProximity, hydrology.waterProximity)`.
- **Solar geometry.** Season maps to a day-of-year midpoint interpolation;
  solar declination uses 23.44° axial tilt; signed latitude gives noon
  altitude, hemisphere season phase and morning/noon/afternoon weighted
  orientation exposure. Solar exposure drives aspect temperature
  (`(solar - zonal) * solarExposureStrength * 6 °C`), snow melt and no other
  synthetic weather effect.

Sampling is O(1) bilinear on continuous arrays (normal renormalized); outside
the bounds clamps to boundary values; non-finite inputs return false. Season,
weather, temporary temperature/precipitation/wind/snow overrides and
`renderSettings(query)` evaluate analytically without a field rebake.

## Seasons, weather mapping and snow model

`seasonPosition()` is `0 Spring, 1 Summer, 2 Autumn, 3 Winter` plus a `[0,1)`
transition toward the next season. Seasonal temperature offset is
`hemisphereSign * amplitude * cos((pos - 1) * π/2)` (peak Summer, minimum
Winter; southern latitudes invert the phase). Weather states add a temperature
offset and modify precipitation/cloud/wind/visibility/snow/wetness through
`ClimateWeatherModifiers`. `MyApp` maps the nine states onto existing weather
`Preset` and `PrecipitationKind` controls (Rain/HeavyRain/Storm use
ModerateRain/HeavyRain/Thunderstorm with intensity overrides; Snow uses the
existing Snow preset; Fog/Foggy visibility; Windy boosts wind), applies
scalar cloud/wind/temperature overlays through `WeatherSystem`, and uses the
existing transition timer for controlled changes.

Snow query:

- `snowProbability = 1 - smoothstep(-1, 2 °C, temperatureC)` and
  `freezingFraction = 1 - smoothstep(-2, 2 °C, temperatureC)`.
- Zonal `snowlineElevationMeters = waterLevel + (seaLevelZonalTemp /
  max(lapseRate,0.1)) * 1000 + snowlineOffsetMeters`; positive offset raises
  the snowline. Snow probability uses local temperature (elevation + aspect
  warmth) consistent with that line.
- Potential snow depth combines precipitation water equivalent, cold
  probability, slope gate (`smoothstep(0.30,0.62, normal.y)`), wind
  redistribution (`clamp(1.15 - 0.35*windExposure,0.55,1.15)`), solar melt
  reduction, accumulation multiplier and `config.snowMelt * query.snowMelt`
  temperature/solar/cloud melt rate. `snowCoverage` accumulates cold
  probability with depth coverage and melt loss; `snowmeltRunoff` and
  `rainfallRunoff` are normalized deterministic inputs for hydrology.

This is an equilibrium/procedural approximation, not a multi-layer snow
physics or water-balance simulation; visual dynamic snow remains the existing
procedural SDF shell (`SnowSettings` + `Snow.glsl`), not cached terrain
geometry.

## Hydrological, vegetation and material integration

- **Hydrology.** `ClimateField::buildHydrologyRunoffInput()` samples the
  hydrology grid and writes normalized `rainRunoff`, `snowmeltRunoff` and
  `soilMoisture` arrays with `HydrologyRunoffInput`. `HydrologyField` accepts
  an optional const input grid in its constructor/build; when dimensions/step/
  origin match it blends
  `climateRunoff = clamp(0.65*rain + 0.35*snowmelt)` into existing
  `runoff_` with
  `modulated = clamp(base*(0.45+0.55*climateRunoff) + 0.35*climateRunoff +
  0.10*soilMoisture)` at `input.strength`. This feeds existing channel
  initiation, relative-flow proxy, erosion/sediment influence and logs; no
  feedback into climate is performed. Rebuilding hydrology/climate is explicit
  and deterministic.
- **EnvironmentalField.** Bits 25..31 expose temperature, precipitation,
  climate moisture, wind, solar exposure, snow and rain shadow; climate
  sampling reads O(1) grid fields, adds zero terrain height queries and
  returns neutral zero defaults when detached. `attachClimateField()` clears
  the exact-point cache; detaching restores neutral defaults.
- **Vegetation.** `VegetationProfile` adds temperature/precipitation/wind/
  snow/climate-influence preferences (built-in catalog assigns species values;
  defaults are broad and only used when climate is attached).
  `VegetationDensityField` adds climate moisture/precipitation/wind/temperature
  suitability (geometric mean), snow suppression and grass vs woody seasonal
  density factors, blending them into environmental suitability; diagnostics
  are exposed in `VegetationDensitySample` (`climateSuitability`,
  temperature/precipitation/moisture/wind suitability, snow suppression,
  seasonal factor, temperature/precip/snow/moisture inputs, `climateActive`).
  Without an attached climate field all legacy calculations are identical;
  placement/render/LOD/impostor paths are not replaced. Seasonal foliage
  appearance continues through the existing WeatherSystem `foliageTint`/
  `Foliage.glsl` pipeline driven by the season state.
- **Materials and shaders.** Existing material mix/LandBrush/procedural SDF/
  surface mapping/Surface Effects are reused unchanged. `ClimateRenderSettings`
  (computed via 9x9 aggregate sampling, cached not guaranteed) describes
  enabled wind vector, accumulation/melt scales, snowline offset, zonal snow
  temperature/reference altitude, orographic/rain-shadow/solar strengths,
  sun direction, wetness/humidity/moisture/cloud aggregates and means.
  `SkySphere::fillSkyUniform()` packs four appended `SkyUniform` vec4 fields
  (`climateSnow`, `climateAtmosphere`, `climateSnowMelt`, `climateSolar`,
  1168 B at Phase 8, 1280 B after Phase 9, still set 0 binding 6) and overrides snow temperature/
  reference altitude when enabled. `Snow.glsl` multiplies snow presence/height
  by a bounded spatial factor (windward/leeward, solar aspect, melt retention,
  accumulation scale) and adds conservative Lipschitz terms so validation
  remains safe; `snowHeightBound()` accounts for climate accumulation scale.
  `SolidSurface.glsl` applies the existing wet-material response (darker/
  glossier, same geological material weights) to climate ambient wetness.
  Disabled climate leaves packing/paths exact.

## Open World load order, controls and debug tools

`OpenWorldTerrain::loadScene()` load order with climate enabled:

1. selected Classic/Fibonacci surface; optional geological surface;
2. optional pre-road environmental field; when climate is enabled build a
   pre-road `ClimateField`, attach it to the route field and (when hydrology
   enabled) build a pre-road `HydrologyRunoffInput` for pre-road hydrology
   before linear route resolution; build linear network/road wrapper;
3. build final mutable `EnvironmentalField` (forced if vegetation, linear,
   hydrology or climate enabled; cache 8192 when zero); build initial
   `ClimateField`, attach to field; when hydrology is enabled build its runoff
   grid from climate and pass it to `HydrologyField`, attach hydrology; if
   both climate and hydrology are enabled rebuild the final climate field with
   hydrology water proximity and reattach (cache cleared); log climate cells/
   step/means/memory/time and hydrology climate runoff input;
4. build `VegetationDensityField` from final field; stamp terrain/road/rivers/
   lakes/forest as before.

Disabled climate builds no climate field, attaches nothing, adds no hydrology
runoff input and leaves climate render settings off. `MyApp` syncs the widget
climate field pointer, applies the active applied config to the active scene
WeatherSystem once per applied field, and updates `SkyRenderer` climate render
settings per frame using live season/weather; scene switches clear overrides
for the outgoing Open World tab only.

`OpenWorldTerrainWidget` exposes a **Climate, Weather and Seasonal Landscape
(Phase 8)** section: enabled; six presets; season selector; seasonal transition
progress; nine weather states; weather transition seconds; temperature offset;
precipitation intensity; prevailing wind direction; wind intensity; cloud
coverage; snow accumulation; snow melting; deterministic weather seed; grid
step, latitude, base temperature, seasonal amplitude, lapse rate, annual
precipitation, orographic/rain-shadow/elevation-gain strengths, regional
moisture, humidity, wind shelter/gust, solar strength, snowline offset and
hydrology influence. The 10-mode cached CPU debug preview covers temperature,
precipitation, wind direction, wind intensity, moisture, snow accumulation,
snowline, rain shadow, seasonal vegetation response and solar exposure, with
world X/Z sample readout and applied-field summary. Offline
`scripts/generate_climate_maps.sh` writes 10 maps for both generators plus
summaries under `logs/climate-weather-seasonal/debug-maps/`; the widget never
regenerates per frame.

## Determinism, chunk/LOD and rebuild behavior

The baked grid and all query state are world-space and independent of chunk/
LOD/render traversal; bilinear sampling preserves continuity across 512 m chunk
seams. Tests verify rebuild determinism, query-order independence, translation
invariance of spatial fields under shifted terrain/bounds (negative
`-10,000,-8,000` m and large `120,000,160,000` m frames), finite clamped
out-of-map queries, non-finite rejection, deterministic gust seed behavior,
cache invalidation, hydrology input consistency and vegetation coupling.
Season/weather/temporary changes require no rebake; terrain/config changes
rebuild the field through the existing Open World rebuild path. No per-frame
climate grid regeneration, no new GPU texture/SSBO/descriptor, and no GPU
synchronization are added. Memory is approximately `4*(cols*rows)` bytes per
stored float array (9 arrays: height, slope, 3 normal components, windward,
rain shadow, wind exposure, water proximity).

## Diagnostics, tests, benchmarks and measurements

- `scripts/test_climate_field.sh` builds/runs `tests/climate_field_test.cpp`
  (157 checks): config/preset/sanitize/JSON/scene isolation and Open World
  terrainConfiguration round-trip; disabled parity/EnvironmentalField attach/
  cache/zero extra height calls/selective mask; determinism/query order/chunk
  seam/negative-large coordinates/non-finite rejection; flat/isolated mountain/
  mountain range/deep valley/sheltered basin/coastal-like fixtures; elevation/
  season/hemisphere/offset/aspect solar temperature; orographic windward/
  leeward/rain shadow/wind reversal/elevation gain/strength controls; wind
  direction/exposure/shelter/overrides/gusts; weather modifiers and
  reproducibility; snowline/offset/consistency/accumulation/melt/slope/solar;
  moisture/coastal/weather wetness; hydrology runoff input grid (rain vs clear,
  snowmelt, invalid/disabled, hydrology field response/determinism); vegetation
  climate suitability/species response/seasonal density; climate
  renderSettings/packing/sun direction; missing-prerequisite boundary.
- `scripts/bench_climate.sh` (`tests/climate_benchmark.cpp`) measures synthetic
  16/32/64/128 m sweeps, sample/seasonal/render/runoff latency, hydrology and
  vegetation overhead and both 8.192 km Open World generators at 64 m;
  writes `logs/climate-weather-seasonal/measurement/climate_benchmark.json`.
- `scripts/generate_climate_maps.sh` (`tests/climate_debug_maps.cpp`) writes
  10 map fixtures + `summary.json` for both generators.
- Maximum-mode runtime scene copies under
  `logs/climate-weather-seasonal/runtime/` exercise Classic/Fibonacci disabled
  parity and enabled climate+vegetation+hydrology; logs/screenshots are copied
  into the task folder when runs complete.

### Fresh measured summary (AMD Ryzen 9 6900HX, g++ `-O2`, 28 December 2026; host-dependent)

- Synthetic field sweep 16/32/64/128 m: 16,641/4,225/1,089/289 cells in
  2.12/0.63/0.15/0.05 ms, memory 599,508/152,532/39,636/10,836 B; query 201.0 ns
  config sample, 214.8 ns seasonal/weather sample (no rebake); render settings
  16.55 µs per 9x9 aggregate query; runoff grid 33x33 = 0.22 ms.
- Hydrology input overhead on 1024 m rolling terrain at 32 m: base hydrology
  0.714 ms vs climate-informed 0.712 ms (noise-level, no extra hydrology
  algorithm), average runoff sample 0.728 -> 0.553 (climate modulation active);
  vegetation climate query 731 -> 964 ns (233 ns overhead/profile query).
- Open World 8.192 km at 64 m (uncontended final benchmark): both build 16,641
  cells in 5.31 ms Classic / 3.53 ms Fibonacci (with surface held) and 599,508 B;
  Classic vs Fibonacci means: temperature -9.22/-9.81 °C, precipitation
  1,306/1,669 mm/yr, rain shadow 0.277/0.398, sample query 576/383 ns,
  seasonal query 667/414 ns, runoff grid 11.1/8.6 ms (concurrent-host run;
  prior uncontended run 208/212 ns / 3.47/3.50 ms), deterministic repeat true.
  Runtime enabled Classic/Fibonacci climate logs: 16,641 cells/64 m in 96.8 ms
  Classic (mean temp 1.77 °C, precip 1,053 mm/yr, rain shadow 0.342, snowline
  307.7 m, 599,508 B) and 39.3 ms Fibonacci (mean temp 1.18 °C, precip 1,273
  mm/yr, rain shadow 0.383, snowline 307.7 m, 599,508 B); peak benchmark RSS
  9,504 KiB. No GPU climate
  resources; shader evaluation adds a few bounded scalar/multiply operations
  and existing dynamic snow/wetness shader paths (GPU cost not separately
  profiled in this environment; report as unmeasured).

## Limitations

- Procedural approximations only: no meteorological data assimilation,
  fluid/Navier-Stokes atmosphere, cloud microphysics, ocean/tides, real
  climate forecasts, soil chemistry or biological growth/mortality. Values are
  deterministic heuristic fields for landscape appearance/behaviour.
- Missing Phase 6 landscape evolution/erosion and Phase 7 geological material
  formation reports/implementations; only existing static erosion and material
  proxies are used. No new erosion, sediment, or material stratification system
  was invented.
- Climate grid is 2D + analytic vertical lapse/solar/snow model; no vertical
  atmospheric layers, terrain-self-shadow ray tracing, moisture advection
  solver, seasonal snow history/accumulation persistence across frames beyond
  the equilibrium query, or groundwater. Orographic transects use 5 upwind
  samples per grid cell at fixed map-extent fractions, so fine-scale ridges
  and valley orientation below grid resolution are smoothed.
- Weather states are mapped onto existing presets/precipitation kinds/
  overrides; the full interactive Weather widget remains authoritative for
  manual weather edits and `.vkweather` simulations after the one-time Open
  World config application. Snow visual geometry is the existing procedural
  SDF shell with bounded climate modulation, not cached/carved terrain; visual
  snowline uses the climate zonal temperature via `SkyUniform` but snow
  height/enable/slope thresholds still come from `SnowSettings` palette/
  preset. No climate-specific GPU field texture; shader uses compact scalar
  climate context and local normal, while richer spatial fields are CPU-only.
- `ClimateRenderSettings` performs a 9x9 aggregate sampling per call (~16 µs);
  `MyApp` calls it per frame. No incremental climate grid update; config/
  terrain changes trigger full rebake. No GPU-side climate sampling; no
  measured GPU A/B beyond compile/validation.
- Biome/season vegetation response is heuristic density/suitability and
  existing global seasonal foliage tint; no per-species phenology, leaf-on/
  off geometry, growth or mortality simulation.
- Hydrology coupling is one-way seasonal/weather input modulation at hydrology
  build time; no live dynamic runoff routing or snowmelt time integration and
  no erosion feedback.

## Recommended next phase

Restore the missing Phase 6 landscape-evolution/erosion system (deterministic
terrain-change/erosion/sediment model and report) and then Phase 7 geological
material formation, feeding real exposed/weathered/sediment history into the
existing material mix and Phase 8 climate fields; meanwhile add a compact
GPU-side climate lookup (or pre-baked material/snow masks) only if profiling
shows shader spatial fidelity needs it, and extend `.vkweather` documents with
optional spatial-climate overrides rather than duplicating the weather system.

## Phase 11 integration

Phase 11 orchestrates this system as a named dependency-graph stage in the unified world-generation coordinator; see [`integrated-world-generation.md`](integrated-world-generation.md).
