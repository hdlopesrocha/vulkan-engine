# Physical Atmosphere, Sky and Volumetric Weather (Phase 9)

Status: live implementation (28 December 2026). This specification is the
signature/contract reference for the Phase 9 atmosphere changes; the dated
implementation evidence is in
[`../reports/physical_atmosphere_sky_volumetrics.tex`](../reports/physical_atmosphere_sky_volumetrics.tex)
and the handbook chapter `chapters/world/19-weather-sky-atmosphere-lighting.tex`.

## Architecture

- CPU-baked tables in `src/world/weather/AtmosphereLut.{hpp,cpp}`:
  - `AtmosphereLut::bake(const AtmosphereSettings&, AtmosphereQuality)` builds
    a fixed-capacity 64x32 RGBA32F transmittance table and a 32x24x24 RGBA32F
    sky-view table from Rayleigh/Mie/ozone single scattering plus a bounded
    isotropic multiple-scattering approximation.
  - Effective bake resolution and integration steps follow
    `AtmosphereQualityProfile` (`Low/Medium/High/Ultra`); storage dimensions
    remain fixed so GPU views/descriptors never need rewriting on a quality
    edit. `sampleTransmittance`, `sunTransmittance`, `sampleSkyRaw` and
    `sampleSky` mirror the GLSL sampling.
- `src/world/weather/AtmosphereFogMap.{hpp,cpp}` bakes a 64x64 RGBA32F map
  from the existing Phase 8 `ClimateField`:
  `R = elevation (m)`, `G = local fog potential [0,1]`,
  `B = relative humidity [0,1]`, `A = moisture availability [0,1]`.
  `build(field)` is deterministic; `localDensityAt(worldPos, density, height)`
  is the CPU mirror of the exponential terrain layer.
- `AtmosphereModel` selects `ArtisticGradient` (legacy authored gradient) or
  `PhysicalScattering` (default). `AtmosphereSettings` adds `model`,
  `absorption`, `multiScattering`, `skyExposure`, `sunAttenuation`,
  `ambientSkyLight`, `localFogDensity`, `localFogHeight`, `localFogRange`,
  `localFogWindResponse`; `volumetricSteps = 0` means "use the tier profile".
- `SkyUniform` grows from 1168 to 1280 B at the same set-0 binding 6. Appended
  fields: `atmosphereModel` @1168, `atmosphereLighting` @1184,
  `atmosphereQualityParams` @1200, `atmosphereFog` @1216,
  `atmosphereFogMap` @1232, `atmosphereFogMapRect` @1248,
  `precipitationParams` @1264. The CPU/GLSL twins and static asserts stay in
  sync.

## GPU resources and bindings

- Scene set 0 binding 49: `sampler2D atmosphereTransmittanceLut` (64x32
  RGBA32F, `SHADER_READ_ONLY_OPTIMAL`).
- Scene set 0 binding 50: `sampler3D atmosphereSkyLut` (32x24x24 RGBA32F,
  `SHADER_READ_ONLY_OPTIMAL`; U repeats around azimuth, V/W clamp).
- Post set 0 binding 44: `sampler2D atmosphereFogMapTex` (64x64 RGBA32F; zero
  constant fallback before a climate field is applied).
- `SkyRenderer` owns and uploads all three textures; `createAtmosphereLutResources`,
  `uploadAtmosphereLutTextures`, `uploadFogMapTexture` and
  `destroyAtmosphereLutResources` maintain explicit Synchronization2
  transfer/sample barriers. `SkyRenderer::update` checks an
  `AtmosphereSettings` signature and re-bakes in place only on change;
  `setAtmosphereFogMap` copies the map and uploads on the next update.
- Scene descriptor layout, descriptor-buffer query offsets and writes, static
  descriptor writes, `Set0DescriptorBuffers::kMaxBinding` (50), SceneView copy
  list and PostProcessRenderer descriptor layout/cache all include the new
  bindings. No new compute pass, render pass, per-frame buffer or binding in
  the main UBO is introduced.

## Shaders

- `shaders/includes/weather/AtmosphereLut.glsl`:
  `atmosphereLutTransmittance`, `atmosphereLutSkyRaw`,
  `atmospherePhysicalSky`, `atmosphereLutSunTransmittance`,
  `atmosphereSunAttenuation`, `atmosphereAmbientTint`,
  `atmosphereSkyEnvironment`, `atmosphereSunDisc`.
- `shaders/includes/weather/AtmosphereCheap.glsl`: coefficient-identical
  analytic twin used by the RADV-sensitive water-only octree split shader
  (same public function names `atmosphereSunAttenuation`,
  `atmosphereAmbientTint`, `atmosphereSkyEnvironment`; no sampler3D call graph).
- `shaders/includes/weather/TerrainFog.glsl`: post-set binding 44,
  `terrainFogSampleWorld`, `terrainFogOpticalDepth`,
  `applyTerrainFog`; bounded 1..6 taps (quality), local terrain-height
  exponential layer, shared-wind drift, precipitation/visibility and
  cold-weather modulation.
- `SkyRenderer.frag` and `SkyRendererEquirect.frag` use physical sky LUT
  radiance/day color and `atmosphereSunDisc` when physical mode is active,
  keeping authored night/stars/Moon/aurora/cloud behavior.
- `Atmosphere.glsl` adds ozone/Chappuis absorption in sun and view optical
  depth; `Clouds.glsl` includes mid/high tiers in cheap cloud-shadow
  quadrature for Medium/High/Ultra (`sky.atmosphereQuality >= 1`) and preserves
  the Low fast path.
- `SolidSurface.glsl`, `RaymarchShadeBody.glsl`, `RaymarchDynamicShade.glsl`,
  `GrassShading.glsl`, `Foliage.frag`, `TreeImpostor.frag`, `SdfRenderer.frag`
  and water lobe helpers consume LUT/analytic sun attenuation, ambient tint
  and cloud/Moon cloud shadow consistently. Primary water cloud shadow and
  Moon cloud visibility were added and the previous whole-colour shadow
  multiply was removed.
- `PostProcessRenderer.frag` step 8.25 applies terrain-aware local fog; step
  8.5 replaces the fixed rain/snow overlay with bounded depth-layered
  perspective-correct rain/snow sampled from `SkyUniform.precipitationFx` and
  `precipitationParams` (drop size, wind strength, visibility, manual wind
  direction), quality layer/density scaling, depth occlusion and fog fade.
  Lightning remains the existing procedural post path.

## Quality profiles

`AtmosphereQualityProfile::forQuality` is the single budget table:

| Tier | Effective transmittance | Effective sky LUT (az x el x sun) | Sky steps | Shadow taps | Fog taps | Cloud scale | Light max | Precip scale |
|---|---|---|---|---|---|---|---|---|
| Low | 32x16 | 12x8x8 | 4 | 1 | 1 | 0.5x | 1 | 0.5 |
| Medium | 48x24 | 16x12x12 | 8 | 2 | 2 | 1.0x | 2 | 0.75 |
| High | 64x32 | 24x16x16 | 12 | 4 | 4 | 1.5x | 3 | 1.0 |
| Ultra | 64x32 | 32x24x24 | 16 | 6 | 6 | 2.0x | 4 | 1.25 |

Temporal accumulation is disabled on all tiers. Resident GPU memory is
384 KiB total (320 KiB LUTs + 64 KiB fog map).

## Weather / Open World integration

- `AtmosphereWidget` exposes model, quality (4 tiers), absorption,
  multi-scattering, sky exposure, sun attenuation, ambient sky light and
  terrain-fog controls; `OpenWorldTerrainWidget` adds a live Phase 9 controls
  section (model/quality/sun/time/observer altitude/atmosphere/scattering/
  clouds/fog/visibility/weather preset/shared wind/debug view selector).
- `PrecipitationSettings` condition defaults include visibility scales; cloud
  coverage/darkness and visibility are packed into SkyUniform. `MyApp` maps
  `ClimateWeatherModifiers::visibilityScale` into the live precipitation
  visibility and re-asserts Open World climate weather presets when a profile
  attachment/manual edit drifts. `WeatherSimulation` uses final preset-adjusted
  visibility for fog scaling. `SceneDocumentScene` forwards climate/environment/
  hydrology/erosion/vegetation/linear fields from the active component.
- Open World climate builds `AtmosphereFogMap` only when the applied climate
  field changes and passes it to `SkyRenderer`.
- Headless overrides added: `VULKAN_ATMOSPHERE_MODEL=physical|artistic`,
  `VULKAN_ABSORPTION`, `VULKAN_MULTI_SCATTER`, `VULKAN_SKY_EXPOSURE`,
  `VULKAN_SUN_ATTENUATION`, `VULKAN_AMBIENT_SKY`, `VULKAN_LOCAL_FOG_DENSITY`,
  `VULKAN_LOCAL_FOG_HEIGHT`, `VULKAN_LOCAL_FOG_RANGE`,
  `VULKAN_ATMOSPHERE_QUALITY=ultra`. Debug modes 168
  `AtmosphereScattering`, 169 `AtmosphereFogDensity`, 170
  `AtmosphereExtinction`, 171 `PrecipitationDensity` are appended; existing
  cloud debug modes 40-49 remain the cloud density/shadow views.

## Tests and tools

- `scripts/test_atmosphere_phase9.sh` / `tests/atmosphere_phase9_test.cpp`:
  92 CPU checks (LUT physics/determinism/quality/sweep/fog map).
- `scripts/test_atmosphere_math.sh` (297 checks), `scripts/test_weather_water.sh`
  CPU suite (260 checks) remain green.
- `scripts/test_physical_atmosphere.sh`: Maximum-quality representative visual
  scenes, debug views, validation checks and pixel A/B assertions.
- `scripts/bench_atmosphere_phase9.sh` (CPU LUT/fog benchmark) and
  `scripts/bench_atmosphere_phase9_gpu.sh` (quality/resolution/OpenWorld GPU
  timing matrix).
- Evidence lives under `logs/physical-atmosphere-sky-volumetrics/`.

## Explicit non-goals

No planetary/fluid meteorological simulation, no replacement lighting/shadow/
water renderer, no mandatory ray tracing, no external weather APIs, no
unbounded volumetric marching, no temporal cloud history, and no Phase 7
geological material implementation.
