# Surface Water & Thunderstorms

Runtime specification for the thunderstorm/precipitation layer, GPU-driven
rains, lightning/thunder and the sparse world-space surface-water simulation.
The pre-implementation architecture contract is
[`../surface_water_thunderstorm.tex`](../surface_water_thunderstorm.tex).

## Weather data and runtime

- `weather::PrecipitationKind` (`PrecipitationKind.hpp`) has eight conditions:
  No rain, Drizzle, Light rain, Moderate rain, Heavy rain, Torrential rain,
  Thunderstorm, Severe thunderstorm. The legacy seven-value `weather::Preset`
  enum and all 19 `.vkweather` documents remain unchanged; presets map onto a
  condition automatically (`Rain -> Moderate rain`, `Storm -> Thunderstorm`,
  clear/overcast/fog -> No rain).
- `weather::PrecipitationSettings` (`PrecipitationSettings.hpp`) is the live
  block: enable, selected condition, automatic/manual flag, smoothed rain
  intensity (0..4), particle density, fall velocity, drop size, wind
  direction/strength/turbulence, cloud coverage/darkness, visibility,
  lightning frequency/intensity/duration/bolt width/thunder volume/thunder
  audio enable and optional manual intensity override.
- `weather::SurfaceWaterSettings` (`SurfaceWaterSettings.hpp`) is the live
  simulation/shading tuning block: cell size, accumulation, evaporation,
  drainage, retention, runoff, flow resistance, puddle threshold/sensitivity,
  ripple intensity/damping, wetness response/drying, max depth, wind exposure,
  tile cells and pool tiles X/Z.
- `weather::LightningRuntime` (`LightningRuntime.hpp`) holds the current
  deterministic strike (id, seed, age, duration, multi-pulse flash, distance,
  colour, sky direction), a bounded queue of up to eight delayed thunder events
  (`delay = distance / 343 m/s`) and RNG/counter state. `WeatherSystem` owns the
  live blocks and advances them in `update()`.

### Transitions and overrides

`WeatherSystem::setPrecipitationKind(kind, manual)` picks a condition baseline
while preserving user-tunable fields and manual intensity, then
`updateWeatherEffects()` applies an exponential approach toward the target
(using `transitionSeconds` as the time constant). `setAutomaticPrecipitation`
returns control to the climate snapshot (`rainIntensity`, lightning opportunity
and active thunderstorm events) or the legacy preset.
`setPrecipitationIntensityOverride(value)` pins a manual intensity (`<0` clears
it). `popThunderEvent()` returns ready thunder events for one-shot audio.

`WeatherSystem` binary scene format is version 7 (v5/v6 remain readable); it
appends `PrecipitationSettings`, its target, `SurfaceWaterSettings`,
`LightningRuntime` and effect clocks after the existing v6 block.

### Headless overrides

| Variable | Effect |
|---|---|
| `VULKAN_PRECIP` | condition name/display name (`NoRain`..`SevereThunderstorm`) |
| `VULKAN_RAIN` | manual rain intensity override 0..4 |
| `VULKAN_RAIN_DENSITY`, `VULKAN_RAIN_VELOCITY` | particle density / fall speed |
| `VULKAN_PRECIP_WIND_DIR`, `VULKAN_PRECIP_WIND_TURB` | wind direction / turbulence |
| `VULKAN_LIGHTNING_FREQ`, `VULKAN_LIGHTNING_INTENSITY`, `VULKAN_LIGHTNING_DURATION`, `VULKAN_LIGHTNING_AZIMUTH`, `VULKAN_LIGHTNING_ELEVATION`, `VULKAN_BOLT_WIDTH` | deterministic strike controls |
| `VULKAN_THUNDER_VOLUME` | thunder one-shot volume |
| `VULKAN_SURFACE_WATER=0\|1` | simulation/shading enable gate |
| `VULKAN_WATER_ACCUM`, `VULKAN_WATER_EVAP`, `VULKAN_WATER_RETENTION`, `VULKAN_WATER_RUNOFF`, `VULKAN_WATER_DRAINAGE`, `VULKAN_WATER_PUDDLE`, `VULKAN_WATER_RIPPLE`, `VULKAN_WATER_WETNESS`, `VULKAN_WATER_CELL` | surface-water tuning |
| `VULKAN_DEBUG_MODE=114` | R wetness, G standing puddle coverage, B ripple (existing `SurfaceWetness` view extended) |

## GPU data and refresh strategy

`src/render/gpu/ssbo/SurfaceWaterGpu.hpp` mirrors the GLSL layout in
`shaders/includes/weather/SurfaceWaterCommon.glsl`:

- `SurfaceWaterParams` (160 B, ten `vec4`): grid origin/cell size, dims, weather,
  physics, wetness, visual, sim time, offsets, wind and rates. `offsets.x/y`
  carry raw `uint` cell word offset/cell count; `offsets.z/w` carry region min/max
  Y.
- Main SSBO word layout: 40 header words, then `SurfaceWaterTile[poolTiles]`
  (`coordX`, `coordY`, `generation`, `flags`), then `SurfaceWaterCell[cellCount]`
  (12 words: ground height+normal, dynamic depth/wetness/ripple/phase, extra
  slope/proxy/tile tag).
- Scratch buffer mirrors the main buffer word layout (cells at the same word
  offset). Impacts are `uvec2` per cell (hit count, energy quanta 1e-5 m); rain
  particles are 32 B (`posAge`, `velSeed`).

The controller maintains a toroidal tile pool around the camera. World-space
tile coordinates are independent of octree chunks/LOD; on a window shift only
newly entered slots get a new generation and are baked dry, while surviving
slots keep their cell state. Terrain edits bump all tile generations with the
preserve flag, rebuild the flattened `OctreeGpuNode` region table through
`Scene::buildSdfRegionTable`, and the ground pass clamps depth where new terrain
rises above the old water surface without clearing wetness/ripple fields.

Compute descriptor layout: binding 0 main SSBO, 1 scratch, 2 rain particles,
3 impacts, 4..9 world-SDF octree tables (shared `WorldSdf.glsl`), 10 stats,
binding 27 shared `WindFieldBlock` UBO. Shading binds the persistent main SSBO at
octree set 2 binding 6 (dummy buffer when the controller is disabled); the former
impact sidecar at binding 7 was removed. The persistent buffer is updated on the GPU timeline
with `vkCmdUpdateBuffer` (params + tile headers), impacts are cleared with
`vkCmdFillBuffer`, and every dependent pass is separated by explicit
Synchronization2 barriers (transfer -> compute, compute -> compute, compute ->
fragment).

### Compute passes

1. `SurfaceWaterGround.comp` — on demand (new tiles / terrain edits); marches
   the world-SDF vertically, bisects the surface crossing, samples
   `sdfGradient` for the normal/slope and derives a material permeability proxy
   from the leaf brush index.
2. `RainParticles.comp` — deterministic respawn inside the active window,
   semi-implicit advection with gravity, configured fall-speed ceiling, shared
   wind `windSVF` plus manual wind bias/turbulence, substepped SDF collision with
   segment bisection, and integer `atomicAdd` into per-cell impacts.
3. `SurfaceWaterAccumulate.comp` — aggregates impacts + direct rainfall using
   the continuous slope rain factor `mix(1, 0.35, s)`, updates the independent
   wetness film, applies wind-modulated evaporation and slope drainage, builds
   ripple energy and writes the intermediate cell state to scratch.
4. `SurfaceWaterRedistribute.comp` — Jacobi 8-neighbour canonical-pair exchange
   (order independent): head difference + excess-retention downhill term, donor
   limited by `theta * donorDepth`, published into the shading buffer with
   ripple decay/phase advance. Missing neighbours beyond the active window are
   an explicit boundary outflow loss.

## Rendering integration

- `SkyUniform` grows to 1104 B with `lightningColorFlash`,
  `lightningDirectionDistance`, `lightningParams`, `precipitationFx`,
  `surfaceWaterGrid`, `surfaceWaterLayout`, `surfaceWaterVisual` and
  `surfaceWaterWeather`. `SkySphere::fillSkyUniform` packs live weather/precip
  and controller parameters every frame.
- `shaders/includes/weather/SurfaceWater.glsl` exposes
  `surfaceWaterSample()` (bilinear cell lookup with tag validation),
  `sampleSurfaceWaterShading()` (wetness/puddle coverage/ripple normal) and
  `waterLayerRainRipple()` for existing water layers.
- `SolidSurface.glsl` applies the wet material response (albedo darkening,
  roughness toward 0.06, environment reflection boost reusing the existing
  Fresnel/sky/cloud reflection block), then blends standing water toward a
  shallow reflective layer with ripple-perturbed normal and absorption tint.
  `RaymarchShadeBody.glsl` adds the same ripple/flash hooks to existing water
  layers and compact secondary hits.
- `Lightning.glsl` provides directional diffuse/specular flash, water specular
  and sky-reflection radiance; consumed by solid, water, grass and cloud
  shading. `Clouds.glsl` adds a cloud-interior glow toward the strike and a
  global flash lift. `PostProcessRenderer.frag` upgrades the rain overlay
  (density/velocity/wind tilt/turbulence) and draws a procedural branching bolt
  + halo + flash when a strike is active (bolt width in the existing
  precipitation push `.w`).
- Thunder audio: `MusicWidget::playOneShot()` reuses the existing miniaudio
  engine; `MyApp` pops distance-delayed `ThunderEvent`s and plays
  `assets/weather/thunder.wav` (skipped in deterministic offline rendering).
- UI: Weather panel `Precipitation & Thunderstorm` section exposes condition
  selection, automatic/manual control, all rain/storm/lightning/thunder and
  surface-water/grid controls; changes write live blocks directly.

## Validation, scene and performance

`tests/weather_water_test.cpp` / `scripts/test_weather_water.sh` cover the CPU
contract (conditions, parsing, transitions, deterministic lightning/thunder
delay, v7 serialization, GPU record layout, slope retention and a reference
pairwise flux solver, shader/SPIR-V/test-scene markers) and GPU acceptance
captures (dry/no-rain/light/heavy/thunderstorm/severe, debug wetness view 114,
puddle growth/evaporation, ripple/lightning/material/grid-resolution cases,
validation-error grep). `assets/scenes/surface-water-weather.vkscene` provides
flat, inclined, steep, carved bowl, V-valley channel, multiple material slots
and small tiles across several chunks/LOD depths.

`GpuProfiler` gained four timestamp pairs (slots 32..39) reported as
`water_ground`, `water_rain`, `water_accumulate`, `water_redistribute` in the
`VULKAN_BENCH_REPORT=1` summary and included in `gpuTotal()`. Performance
measurements live under `logs/surface-water-weather/bench/` and in the updated
pre-implementation report.

Known limits: the simulation window is bounded by the tile pool and refreshes
its flattened SDF region table when the window/terrain changes (rebuilding a
large terrain region can cost a frame); shallow water uses a single 2D column
per cell without vertical stratification; thunder requires an audio device and
is disabled in deterministic offline renders; the active window boundary is an
explicit outflow boundary condition.


## Water rendering overhaul (2026)

The water-layer (SDF octree) rendering path was overhauled without changing
the sparse surface-water simulation above:
- **Profiles**: `WaterEnvironmentProfile` (Custom, Coastal, Calm Lake, Windy
  Lake, Open Ocean, Calm Sea, Rough Sea, Stormy Sea, River, Mountain Stream,
  Estuary, Lagoon, Rapids, Waterfall) plus `WaterSubProfile` characteristics and
  `WaterProfiles::apply/clamp` in `src/world/weather/WaterProfiles.*`. Existing
  scene bundles load with v10 `SceneEnvironment` prefix migration into
  Custom/legacy defaults; new fields are inert by default.
- **Waves**: `Gerstner.glsl` keeps the legacy single-train path and adds a
  4-band analytic spectral Gerstner system (wavelength/amplitude weight/speed/
  steepness/direction offset/spread/phase/environment weight per band,
  Pierson-Moskowitz/JONSWAP/Phillips envelope weighting, spread side lobes,
  wave groups, deterministic phase warp, cross-swell, shoaling/refraction/
  breaking) sharing the `sky.windTime` clock and `windSVF()` field.
- **Shoreline**: `WaterShoreline.glsl` derives continuous deep/intermediate/
  shallow/surf/swash zones from measured refracted water-column depth (or the
  deep sentinel): Green's-law-like shoaling, direction refraction, breaking
  curl, secondary waves, run-up/backwash and wet-sand foam.
- **Surface geometry**: `RaymarchWaterSurface.glsl` adds bounded analytic
  displaced-surface ray re-intersection (`rmWaterSurfaceDisplaced`), returning
  displaced position + geometric/ripple normal, and steep waterfall sheet flow
  handling, without changing octree traversal or writing QEF/triangle meshes.
  `RmWaterSurface` now carries `breaking`, `foam`, `flowFoam`, `disp`.
- **Optics/foam/flow**: `WaterOptics.glsl` adds turbidity/suspended-particle
  extinction, visibility-limited Beer-Lambert, depth shallow/deep/sediment
  colour, F0 Fresnel, roughness/distance-LOD micro-normals, inverse-Jacobian
  caustics and deterministic glitter. `WaterFoam.glsl` adds offshore whitecaps,
  breaking whitewater, run-up/backwash contact and trailing wet-sand foam,
  localized flow/obstacle/waterfall foam and rain splash. `WaterEnvironment.glsl`
  samples shared wind + live `sky.precipitationFx.x` rain and adds deterministic
  rain ripple rings/chop, river/rapids longitudinal chop and waterfall sheet
  streaks; `WaterFlowMode` covers Still/River/Rapids/Waterfall and estuary/lagoon
  blend smoothly through wave/current/sediment fields.
- **GPU data**: `WaterParams` grows to 69 `vec4` (1104 B) with appended
  profile/flow/quality, wave profile + four band pairs, shoreline, surface,
  foam, optics and weather-response blocks; `WaterParamsPacking` extracts the
  packing/conversion from `WaterRenderer` and fixes `shoreWaveFade` being
  inverted as a period (it stays in metres). Legacy field offsets 0..41 and the
  music audio slots are unchanged.
- **UI**: `WaterWidget` adds Environment Profile/Sub-Profile selectors (loads
  full presets, editable afterwards, Reset to Profile) and sections
  Environment, Waves, Shoreline, Surface Detail, Foam, Optical, Flow, Weather
  Response and Quality/Performance. The former dead tessellation controls now
  drive SDF water detail LOD; simulation/reflection/refraction quality drive
  band/detail/step budgets and refraction thickness.
- **Validation scene/overrides**: `assets/scenes/water-environments.vkscene`
  (`sceneType`/`sceneKind` `water-environments`) contains nine authored
  environments and nine camera presets (`VULKAN_WATER_ENV_VIEW=0..8` or name);
  `WeatherSystem::applyEnvOverrides()` applies headless
  `VULKAN_WATER_PROFILE`, `VULKAN_WATER_SUBPROFILE`, `VULKAN_WATER_SPECTRUM`,
  `VULKAN_WATER_COMPONENTS`, `VULKAN_WATER_WAVE_HEIGHT` and
  `VULKAN_WATER_FLOW_SPEED` to every water layer.
- **Hooks and tests**: exact integration hook snippets for
  `RaymarchShadeBody.glsl`/`RaymarchHitAccept.glsl` (displaced surface +
  per-layer water params, roughness reflection/refraction rays and quality
  budgets, caustic bed overload, measured-depth foam update, glitter, optional
  vertical waterfall faces) live in `shaders/includes/octree/API.md` and
  `docs/water_rendering_overhaul.tex`. `tests/water_environment_test.cpp` /
  `scripts/test_water_environment.sh` cover profiles, migration, layout/packing,
  wave/shore/flow/foam/LOD reference checks and source/scene contracts; GPU
  captures remain for the integrating Maximum-mode validation run.


## Dry scenes and headed/serialized settings

Scene documents and animation recipes may carry an optional
`initialEnvironment.surfaceWater` object (`enabled` plus the clamped
`SurfaceWaterSettings` fields), applied by `SceneInitialEnvironmentApplicator`
and `AnimationAppSceneHost::hostReset()`. When `enabled` is false (for example
the dry `assets/scenes/brush-showcase.vkscene` valley),
`SurfaceWaterController::prepare()` publishes a zero-grid disabled shade gate
and returns without allocating/rebuilding the sparse tile window or SDF region
table, avoiding per-frame sparse-water work in offline renders whose scenes
author no precipitation or surface water.
