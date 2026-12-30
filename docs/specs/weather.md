# Weather, seasons and time of day

The weather system (`src/world/weather/`) turns a single authored look into every sky,
light, cloud, fog, water, wind, ground-snow, flying-dust and aurora parameter.
It never renders anything itself: it writes the active scene's first
`DirectionalLight`, `SkySettings`, `CloudSettings`,
`AtmosphereSettings`, per-layer `WaterSettings`, the shared `WindSettings`
block and the live `SnowSettings`/`DustSettings` blocks that the existing
renderers consume.
This keeps the weather path validation-identical to the hand-authored path.
All of those settings structs are declared in `src/world/weather/`, one type per header
(`SkySettings.hpp` with its `night`/`stars`/`moon`/`aurora` blocks from
`NightSettings.hpp`, `StarSettings.hpp`, `MoonSettings.hpp`,
`AuroraType.hpp` and `AuroraSettings.hpp`, `CloudSettings.hpp`, `AtmosphereSettings.hpp` plus
`AtmosphereModel.hpp`, `AtmosphereQuality.hpp`, `AtmosphereQualityProfile.hpp`,
`AtmosphereLut.hpp`, `AtmosphereFogMap.hpp`, `AtmosphericSdfSettings.hpp`,
`AtmosphericSdfSurfaceMode.hpp` and `AtmosphericSdfMaskMode.hpp`, `WindSettings.hpp`,
`SnowSettings.hpp`, `DustSettings.hpp`). The
season/preset/time-of-day types and
their profiles live in `WeatherSeason.hpp`, `WeatherPreset.hpp` and
`WeatherTimeOfDay.hpp`; `WeatherState.hpp` holds the `State` POD. See
[`coding-rules.md`](coding-rules.md) for the project-wide file split rule.

## Look = season × time of day × weather

| Layer | What it changes |
|---|---|
| **Season** | The colour identity: sun tint/intensity, horizon/zenith day and night colours, star and Milky-Way radiance, moon brightness/distance, aurora enable/type/intensity (Winter only), cloud tint, fog tint/density, water tint/caustics, wind strength, base snow temperature/amount. |
| **Time of day** | Sun azimuth/elevation, sun tint and intensity multiplier, additive sky warmth, air-temperature offset. The shader reveals stars and the Milky Way from the live sun elevation, so lowering the sun (Lights tab or `VULKAN_SUN`) also shows the night sky. |
| **Weather** | Cloud coverage/density/exposure/tint, sunlight dimming, sky desaturation/darkening, fog scale, wind scale, star and aurora visibility, water/caustic dimming, snow accumulation/temperature, dust density multiplier (presets never force dust on; dry climate palettes and DustStorm events own ground dust). |

The default selection (Summer / Partly Cloudy / Afternoon) reproduces the
engine's original values exactly, so a scene does not change until the user
picks something else. The editable season palettes live in
`WeatherSystem::seasonState()`; built-in values are in
`builtInSeasonState()` (`WeatherSeason.cpp`) and `resetSeason()` restores them.
Phase 8 (`climate-weather-seasonal-systems.md`) adds an optional scene-local
`ClimateField` Open World overlay that maps its seasonal/weather configuration
onto these existing season/preset/precipitation controls and scalar
`WeatherClimateOverrides` (cloud coverage, wind scale, temperature offset);
it also extends `SkyUniform` with a compact climate snow/wetness tail used by
the existing `Snow.glsl`/`SolidSurface.glsl` shading and SDF snow path. The
weather document/simulation and Weather widget remain the authoritative weather
runtime outside that scene-local overlay; no second weather renderer is added.

## Transitions

The Weather tab's **Season Slide** is a single 0–4 scroll: integer positions
are the Spring/Summer/Autumn/Winter peaks and intermediate values blend the two
adjacent season palettes immediately. The season buttons above still snap to an
exact peak, so authoring and headless captures keep their named looks.
`VULKAN_SEASON_SCROLL` exposes the same continuous position for captures.

Changing season, weather or time of day captures the current live values,
computes the new `State`, and blends every field with smoothstep over
`transitionSeconds` (default 1.5 s, 0 = instant). Once the transition ends the
system stops writing, so hand edits in the Lights/Sky/Night/Stars/Moon/Aurora/
Clouds/Atmosphere/Water/Wind/Snow/Dust tabs persist until the next weather selection.
The Aurora tab's live edits are also mirrored into the active season palette and call
`notifySeasonEdited()`, so the selected type, enable state and tuning values persist
across later time-of-day/weather/season transitions. Water, snow, dust and
the moon phase are the exceptions that remain live: water/snow/dust read their live
blocks every frame, and the moon phase advances continuously.

`State` is a GPU-independent POD; the day-sky values are flat, while `night`,
`stars`, `moon` and `aurora` reuse the authored blocks and `snow`/`dust` keep
their `SnowSettings`/`DustSettings`. `capture()` samples the live values,
`lerpState()` blends two states (with `lerpNight`/`lerpStars`/`lerpMoon`/
`lerpAurora`/`lerpSnow`/`lerpDust` declared next to
their blocks in `NightSettings.hpp`/`StarSettings.hpp`/`MoonSettings.hpp`/
`AuroraSettings.hpp`/`SnowSettings.hpp`/`DustSettings.hpp`) and `write()` pushes
the result back. Water is global but multi-layer: the system records each
layer's authored look at configure time and applies
`waterTint`/`causticTint`/`waterReflectionScale` as multipliers, so
demo/special layers keep their colour identity while the whole sea changes with
the season. Every layer's GPU block is re-uploaded through the application-owned
callback.

## Sun colour

`fillLightingUniform()` uploads the active scene's first enabled directional
light's colour × intensity as `UniformObject::lightColor`. That single value is
the direct-light colour for terrain, water, vegetation, video and SDF volumes,
and the sky passes use it for the sun disc, so the disc and the lit scene can
never disagree. Seasons author the base colour, time of day tints it (warm at
dawn/sunset, cold at night) and weather dims it. The Lights tab edits the same
scene-owned values directly.

The `lighting::DirectionalLight` class (`src/world/lighting/DirectionalLight.hpp`) stores the direction *from* the light toward the scene, so a
sun above the horizon has a negative direction-space elevation. The weather
model and the Lights tab both use the intuitive "elevation above the horizon"
and negate at the boundary; the headless `VULKAN_SUN` override keeps the
direction-space convention used by the test scripts.

## Cloud morphology (Phase 1)

Each cloud tier carries a `CloudMorphologySettings` block (`src/world/weather/CloudMorphologySettings.hpp`)
appended to `CloudSettings` and packed into `SkyUniform` (`low/mid/highMorphology`,
`*MorphologyDetail`). `CloudMorphologyProfile` selects Cumulus, Towering Cumulus,
Cumulonimbus, Stratocumulus, Stratus or Cirrus; the scalar controls adjust formation
scale, vertical development, lobe scale, structural complexity, anvil development,
edge erosion and internal density variation. `CloudWidget` edits all three tiers and
offers per-profile default reset; scene JSON accepts nested `lowMorphology` /
`midMorphology` / `highMorphology` objects; `SceneEnvironment` format 11 appends the
blocks and loads older prefixes onto default-initialised values.

`Clouds.glsl` forms each occupied formation cell as a hierarchical conservative SDF
cluster: base ellipsoid clipped by the slab, profile growth lobes/towers, anchored
secondary protrusions and (cumulonimbus) wind-aligned overlapping anvil volumes.
Lobes use a cloud-local world-metre smooth union (not the generic 0..2 clamped
`opSmoothUnion`) and a conservative anisotropic ellipsoid bound
`(length(q/r) - 1) * min(r)`. Cells are culled by squared distance plus the blend
width with a conservative proof; density is supported strictly inside the SDF
envelope (inward-only erosion, returns 0 when `sdfW >= 0`) and combines profile
vertical profiles with core/periphery density variation. Empty-space skipping advances
only by the conservative bound (`sdfW * 0.9 + 1e-3`, no forced `dtSmall` floor).
Debug modes 11–15 expose morphology components, profile identity, continuous SDF
distance, density structure and SDF/density consistency. Full design and proof are in
[`../../cloud_morphology_upgrade.tex`](../../cloud_morphology_upgrade.tex).

## Weather & Climate Laboratory (Phase 7)

`WeatherLabModel` (owned by scene `WeatherSystem`, `weatherLab()`) stores up
to 16 editable `WeatherRegion` systems in world-space kilometres: high/low
pressure, cold/warm/stationary/occluded fronts (with up to 8 map polyline
points and curvature), storm cells, convective cells, precipitation regions and
wind zones; multi-point fronts derive their centre and normal from the
polyline and drive polyline-aware map influence. `applyForcing()` runs before
the fixed-step evolution and sums
region deltas into a new external-forcing block on `WeatherEvolutionState`
(consumed by temperature/pressure/humidity/vertical/convection/wind/
precipitation target equations); the strongest enabled front configures the
shared front line/strength/speed and the strongest storm cell drives the
shared storm centre/radius/strength, so map changes affect the actual cloud
weather field/renderer. Fronts advance along their normal in simulation time (scaled by time
scale) and storm cells advect with wind; when the last enabled front/storm
region is removed or disabled, the shadowed authored scalar baseline settings
and state are restored. DirectOverride accelerates relaxation toward the
forced atmosphere targets for controlled experiments. `sampleAtmosphere()`/`sampleCrossSection()` compose live
state + spatial region influence + altitude lapse into diagnostic fields with
real units; checkpoints capture/restore settings, full state (RNG/wetness) and
regions; A/B experiments capture/apply/compare configurations; versioned JSON
`.vkweatherlab` save/load serializes settings/state/regions/checkpoints and
rejects unsupported versions. `WeatherSystem` bundle format is 10 (older v8/v9
evolution states read prefix-compatibly) and appends the lab JSON.
`WeatherWidget` exposes the lab as the `Lab` page (`drawWeatherLabTab`):
interactive map heatmaps/wind vectors/region selection/drag/extent/front
drawing, atmospheric/timeline controls, system property editor, checkpoints,
A/B numeric comparison, scenario path save/load and a 0–12 km cross-section
plot, all bound to the active scene's live model. Headless validation hooks `VULKAN_WEATHER_LAB` (preset), `VULKAN_WEATHER_LAB_LOAD` and `VULKAN_WEATHER_LAB_SAVE` apply lab regions/scenarios through the same model before deterministic warm-up for Maximum GPU captures. Tests:
[`../tests/weather_lab_test.cpp`](../tests/weather_lab_test.cpp),
[`../scripts/test_weather_climate_lab.sh`](../scripts/test_weather_climate_lab.sh);
design: [`../weather_climate_laboratory.tex`](../weather_climate_laboratory.tex).

## Cloud and world environmental interaction (Phase 6)

`CloudSettings` appends `cloudShadowOpticalDepth` (1.0) and
`cloudShadowOverlapFloor` (0.10), packed into `SkyUniform::cloudShadowParams`
@1568 (SceneEnvironment format 16). `cloudSunTransmittanceEx` now accumulates
optical depth across enabled tiers using shadow coverage/density, slab
thickness, a sun-slant path factor, altitude/thickness-derived penumbra and a
minimum transmittance floor; terrain, water, vegetation, foliage, tree
impostors, grass, octree/SDF shading and post fog all keep consuming this one
shared term. `cloudWeatherMods` also returns a local precipitation factor
used by the post rain/snow overlay at the low-cloud view-ray intersection.
`WeatherEvolution` tracks aggregated `surfaceWetness`/`evaporationPotential`
(WeatherSystem bundle format 9, v8 prefix-compatible), feeds humidity/mist and
visibility; `Atmosphere.glsl` adds bounded low mist from wetness/humidity/front/
storm; `SolidSurface.glsl` applies material-specific wet darkening/roughness
(porous soil/grass vs dense rock/stone) plus puddles. The sparse surface-water
simulation extends `SurfaceWaterParams` to 208 B (header 52 words) with
precipA/B/C spatial weather fields; Accumulate computes cell-local rainfall and
RainParticles rejection-samples spawns by the same field, while the existing
surface-water debug mode 114 and new sky debug IDs 193 (shadow optical depth)
and 194 (spatial precipitation) inspect the coupling. Tests:
[`../tests/cloud_world_interaction_test.cpp`](../tests/cloud_world_interaction_test.cpp),
[`../scripts/test_cloud_world_interaction.sh`](../scripts/test_cloud_world_interaction.sh);
design: [`../cloud_world_environmental_interaction.tex`](../cloud_world_environmental_interaction.tex).

## Multi-scale cloud LOD (Phase 5)

`CloudSettings` appends `lodFeaturePixels` (2.0 px), `lodTransitionWidth`
(0.6), `lodCloseDetail` (1.0), `lodMediumDetail` (1.0), `lodDistantQuality`
(0.85) and `shadowDetail` (0.8), packed into `SkyUniform::cloudLodA/B`
@1536/1552 (SceneEnvironment format 15). `Clouds.glsl` computes continuous
screen-space LOD per tier/sample from the view-direction derivative pixel
angle (resolution fallback in block/raycast modes), sample distance, formation
scale and slab thickness. Meso growth lobes and micro protrusions
(`cloudPuffSDFLod`) collapse smoothly toward their parent volumes, while base
masses and cumulonimbus anvils stay (macro identity preserved); fBm octaves
are band-limited by projected footprint (`cloudFbmLod`), detail/erosion/
internal variation fade smoothly by LOD factor, and shadows use a stable
camera-independent `cloudShadowLod` driven by `shadowDetail`. Probe/equirect
renders derive their own pixel angle from their resolution, and warm/evaluated
LOD never changes seeds, positions or wind drift. Sky debug IDs 189–192 expose
LOD factors, projected pixels, transition bands and hierarchy components;
CloudWidget has a Scale LOD section. Tests: [`../tests/cloud_multiscale_lod_test.cpp`](../tests/cloud_multiscale_lod_test.cpp),
[`../scripts/test_cloud_multiscale_lod.sh`](../scripts/test_cloud_multiscale_lod.sh);
design: [`../cloud_multiscale_lod.tex`](../cloud_multiscale_lod.tex).

## Planetary atmosphere and sky geometry (Phase 4)

`AtmosphereSettings` appends `scaleMode` (`AtmosphereScaleMode::LocalWorld`
default / `PlanetScale`), `planetRadiusKm` (6360), `atmosphereThicknessKm`
(100), `aerosolDensity` (1), `visibilityKm` (25) and
`cloudAtmosphereAttenuation` (1); `SceneEnvironment` format 14 carries them.
`AtmosphereLut::bake` uses the configured spherical shell radius/thickness and
applies aerosol density to the Mie coefficient; the GLSL LUT twin maps
altitude with the packed `sky.atmospherePlanet.z` top altitude. `SkyUniform`
appends `atmospherePlanet` @1504 and `atmosphereOptics` @1520 (1536 B).

`PlanetaryAtmosphere.glsl` evaluates curvature-aware geometry in a
camera-local spherical frame (planet centre at radius + camera altitude along
nadir): ray–ground and ray–top-shell intersections, six-sample exponential
density column, scatter presence, spectral view transmittance (Rayleigh/Mie,
planet-mode visibility haze and compact ozone), horizon dip, planet surface
colour and debug views (sky modes 185–188). In `PlanetScale` the sky and
equirect shaders scale the physical LUT sky by presence, occlude celestial
objects behind the planet disc, reveal stars in space even with the sun up,
and blend grounds/limb/space continuously from the column geometry; local
mode keeps the existing flat path. Planet-mode visibility haze is also added
to `atmosphereViewOpticalDepth` so terrain/water/fog aerial perspective agrees;
cloud sun/ambient LUT transmittance is scaled by `cloudAtmosphereAttenuation`.
`AtmosphereWidget` exposes the mode and shell/aerosol/visibility/cloud controls.
Static contracts/tests: [`../tests/planetary_atmosphere_test.cpp`](../tests/planetary_atmosphere_test.cpp),
[`../scripts/test_planetary_atmosphere.sh`](../scripts/test_planetary_atmosphere.sh);
design: [`../planetary_atmosphere_sky_rendering.tex`](../planetary_atmosphere_sky_rendering.tex).

## Dynamic weather and cloud evolution (Phase 3)

`WeatherEvolution` (owned by scene `WeatherSystem`, format 8 in the weather
bundle; `SceneEnvironment` format 13 carries `CloudSettings::dynamics`) is a
deterministic fixed-step low-order atmospheric model. Authored
`WeatherEvolutionSettings` cover interaction mode (Disabled/Natural/Assisted/
DirectOverride), time scale, fixed step, seed, auto precipitation, humidity,
temperature/pressure offsets, stability, vertical motion, convective activity,
wind shear, formation/growth/dissipation rates, precipitation potential, storm
development and an optional moving front + storm cell. The state evolves
temperature, pressure, humidity, stability, vertical motion, convection, cloud
water/development, precipitation potential/rate, storm intensity, wind vector/
shear, front position/strength, storm centre/radius, visibility and classified
stage; forcing uses the existing climate snapshot/wind/sun day factor. Fixed
steps are accumulator-driven with a bounded catch-up budget and pause support.

`WeatherSystem::update()` updates the evolution layer, writes
`CloudDynamicsSettings` into the target `CloudSettings` (packed into
`SkyUniform::cloudDynamicsA..F`), and drives the existing automatic
precipitation/lightning targets when enabled. `Clouds.glsl` evaluates
`cloudWeatherMods(xz, tier)` in world kilometres: wind-advected regional noise,
a moving front band with clearing behind it and a Gaussian storm cell modulate
effective coverage, vertical growth, anvil development, density and erosion
consistently in SDF occupancy, density, cheap density and shadow fields; the
Phase 1 conservative SDF and Phase 2 lighting contracts are unchanged.
`CloudWidget` exposes the Weather Evolution controls, nine evolving scenarios
(Clear, Fair Cumulus, Overcast, Incoming Cold Front, Warm and Humid, Developing
Thunderstorms, Mature Thunderstorm, Widespread Rain, Clearing After Rain) and
live readouts. Headless env overrides (`VULKAN_WEATHER_SCENARIO`,
`VULKAN_WEATHER_EVOLUTION`, humidity/temperature/pressure/stability/updraft/
convection/formation/growth/dissipation/precip/storm/shear/speed/seed/warmup)
drive deterministic captures. Tests: [`../tests/cloud_weather_evolution_test.cpp`](../tests/cloud_weather_evolution_test.cpp),
[`../scripts/test_cloud_weather_evolution.sh`](../scripts/test_cloud_weather_evolution.sh);
design: [`../dynamic_weather_cloud_evolution.tex`](../dynamic_weather_cloud_evolution.tex).

## Cloud lighting and light transport (Phase 2)

`Clouds.glsl` uses one density-to-extinction constant
`CLOUD_EXTINCTION = 0.012` shared by camera integration, the directional
sun/Moon light march and debug probes. Camera march integration is
energy-conserving front-to-back (`tauStep = dens * dt * CLOUD_EXTINCTION`,
`stepT = exp(-tauStep)`, `accum += source * (1 - stepT) * transmittance`,
`transmittance *= stepT`); the scattering source is independent of camera step
size. The directional march is bounded by slab exit (capped at 4H), uses the
existing `lightSteps` as the maximum number of density samples, skips empty
space with the conservative SDF limited by slab boundaries, early-terminates at
high optical depth, and does not count skips against the density budget.
`cloudEvaluateSampleLighting()` (shared with debug modes 16–23) evaluates:
direct sunlight with `directLightIntensity` and atmospheric LUT transmittance
(when compiled into the sky shader), HG phase with profile-dependent anisotropy
scale, `multipleScattering` two-exponential diffusion driven by directional
optical depth, height-dependent ambient sky with `ambientSkyContribution` and
atmosphere ambient tint, structural silver lining from SDF thinness and
transmittance, Moonlight via the same framework with `moonlightContribution`,
and localized density-aware lightning around the reconstructed strike position
gated by `lightningIllumination` and active flash. The new controls are
user-owned (not in `WeatherSystem::State`), appended to `CloudSettings`
(SceneEnvironment format 12) and packed in `cloudLightingA/B` @1376/1392.
Static contracts and CPU reference checks live in
[`../tests/cloud_lighting_test.cpp`](../tests/cloud_lighting_test.cpp) and
[`../scripts/test_cloud_lighting.sh`](../scripts/test_cloud_lighting.sh); full
design is in [`../cloud_lighting_upgrade.tex`](../cloud_lighting_upgrade.tex).

## Cloud colour

`CloudSettings::cloudTint` multiplies the final cloud radiance (sun-lit plus
ambient) in `raymarchClouds()`, and the reflection approximation applies it too.
It is the single artist "what colour are the clouds" control: warm white for a
sunny summer, grey-blue for rain/storm, cold blue for winter. Weather presets
multiply it; the Clouds tab and the Season tab expose it directly.

`raymarchClouds()` computes `cloudPuffSDF(pos, tier)` once for its empty-space
skip and passes it to `cloudSlabDensityFromSdf(pos, tier, cheap, sdfW)`, so the
density sample no longer evaluates the same puff SDF a second time; the
standalone `cloudSlabDensity()` wrapper remains for light/shadow/reflection
queries.

## Moon illusion, atmosphere and Moonlight

`MoonSettings` (nested in `SkySettings`, per scene) keeps the physical Moon
controls (position/distance/eccentricity/orbit/brightness/earthshine/tint) and
adds independent **Moon Illusion** (enable, max magnification 1.0–1.6, horizon
influence, curve), **atmospheric** refraction enable + vertical compression +
halo enable/intensity/radius, and **Moonlight** (enable, intensity multiplier,
subtle cool-white colour, phase-based radiometric curve vs linear fraction,
atmospheric attenuation, shadows enable/softness). Each frame `MyApp` derives
one `weather::MoonRuntime` from the active scene's MoonSettings, live sun
direction and AtmosphereSettings. The physical direction is authoritative for
Moonlight and shadows; the refraction-lifted apparent direction/magnification
drive only the sky disc and halo. Stars, the Milky Way photo and the Sun are
never magnified by the Moon Illusion.

Moonlight radiance is `kMoonlightCalibration(0.55) * moon.brightness *
moon.moonlightIntensity * P(alpha) * (384400/d)^2 * atmosphericTransmittance *
moon.moonlightColor * horizonGate`, where `P(alpha)` is the Lambert-sphere
phase function `(sin α + (π-α) cos α)/π` (Full 1, quarter ~0.318, New 0) or
the illuminated fraction when `moonlightPhaseIntensity` is off. Earthshine is
excluded. The derived `DirectionalLightUniform moonLight` is appended to
`UniformObject`; solid/compact shading loops, grass, foliage, tree impostors,
water specular/volume/foam, clouds, atmospheric SDF, dust and the atmosphere
lunar single-scatter consume it. Moon shadows reuse the existing LOD-locked SDF
shadow march with a per-light softness override and are active at night/twilight
(while the Sun is high its shadows dominate and no second shadow march is
added). Cloud illumination uses the existing shared cloud transmittance along
the physical Moon direction; ambient terms remain unshadowed.

Weather transitions blend the Moon fields through `lerpMoon()` and sanitize
them with `sanitizeMoon()`, but `WeatherSystem::write()` preserves the live
orbit phase and user-owned Illusion/refraction/halo/Moonlight style fields so
season/preset/time changes never reset them. The Moon tab (`MoonWidget`) keeps
all existing controls, adds the Moon Illusion/Atmosphere/Moonlight sections,
Realistic/Cinematic/Exaggerated presets, and live calculated readouts
(physical/apparent diameter, magnification, elevation, refraction/compression,
transmittance, illuminated fraction/phase name, Moonlight intensity). Headless
overrides are documented in [`celestial-sky.md`](celestial-sky.md), and
`scripts/test_moon_system.sh` / `scripts/bench_moon.sh` cover captures and
performance.

## Sky, Milky Way, moon and aurora

All celestial parameters stay in `SkySettings` — the nested `night`, `stars`,
`moon` and `aurora` blocks — and are driven by the season and time of day:

- Day/night gradients and the sunset warmth (`SkySettings` day colours,
  `warmth`, `exponent`, `sunFlare`; `night.horizon`, `night.zenith`,
  `night.intensity`). `night.intensity` scales the authored night gradient:
  `1` shows the full `night.horizon`/`night.zenith` colour, `0` makes the
  night dome black.
- The real Milky Way panorama: `stars.mapEnabled`, `stars.mapIntensity`,
  `stars.mapTiltDeg` and `stars.mapYawDeg`, plus the procedural
  `stars.intensity`.
- The physically lit Moon: `moon.enabled`, base azimuth/elevation, distance,
  eccentricity, orbit speed/phase/inclination, brightness, earthshine and tint,
  plus the separate Moon Illusion/atmosphere/halo/Moonlight blocks described
  above.
  Real LROC albedo, normal and packed surface maps drive the disc (bindings
  30/31/32); the phase still follows the light direction, so moving the sun
  through time of day changes the phase.
- The aurora: `aurora.enabled`, `aurora.type` (`AuroraType`), intensity,
  speed, coverage, height, twist, glow and low/high colours (see *Aurora*).

Weather desaturates/darkens the day gradient, dims stars and the moon and can
hide the night sky behind an overcast deck.

The physical Moon radius is `asin(1737.4 km / distance)`: the default 384400 km
mean gives the real 0.52° diameter, and the optional eccentricity moves it
between ~0.49° and ~0.56°. Auto orbit advances the live phase at the real
27.32-day sidereal rate scaled by `moon.orbitSpeed`; the phase is added to the
authored base azimuth and the 5.145° inclination wobbles the elevation, so the
Moon actually crosses the sky instead of staying pinned. See *Moon illusion,
atmosphere and Moonlight* above for the derived `MoonRuntime`, artistic
apparent magnification/refraction, halo and physical Moonlight; Weather writes
the existing moon position/distance/brightness/tint palette fields but
preserves the live `orbitPhaseDeg` and the user-owned Illusion/refraction/halo/
Moonlight settings around the copy so a look change never restarts the orbit or
resets Moon styling.

## Aurora

The northern lights are a selectable night-sky aurora nested in
`SkySettings::aurora` (`AuroraSettings.hpp`, type enum in `AuroraType.hpp`).
`AuroraSettings::type` chooses one of five patterns: **IFS Fractal** (`Ifs = 0`,
default; built with Inigo Quilez's IFS-fractal technique
<https://iquilezles.org/articles/ifsfractals/>), **Ridged Noise** (`RidgedNoise =
1`, procedural ridged-fBm vertical curtains), **Plasma Curtain** (`Plasma = 2`,
layered plasma bands/curtain ribs), **Plasma Vortex** (`PlasmaVortex = 3`,
swirling plasma vortex) and **Vertical Volumetric** (`VerticalVolumetric = 4`,
ray-marched vertical volumetric curtains). Every type shares `enabled`,
`intensity`, `speed`, `coverage`, `height`, `twist`, `glow` and `colorLow`/
`colorHigh`, and remains night-gated (horizon fade, top fade via `height` and
the sun-elevation gate); `iterations` is IFS-only. Only `AuroraType::Ifs`
accumulates the GPU attractor and reads the texture array; types 1..4 are
evaluated procedurally in `shaders/includes/weather/Aurora.glsl` /
`AuroraVariants.glsl`.

For `Ifs`, two compute passes fill an offscreen 3-layer 256×256 RGBA32F aurora
texture array:

- **Accumulate (IFS only)** (`shaders/computation/weather/AuroraAccumulate.comp`):
  launches width × height × `AURORA_CHAINS` threads at 256×256 (`AURORA_CHAINS`
  = 4 coincident sample chains per bin: 262144 accumulate threads = 4096
  groups of 64). Four affine contractions (the seed maps scaled by 0.7 so the
  deterministic sum |det| is ~0.50 < 1) are selected with probabilities
  proportional to |det| (thresholds 0.255277/0.524694/0.784001). Each thread
  runs one deterministic chain of `iterations` (8..48) chaos-game steps,
  applies the nonlinear twist rotation
  `angle = twist * (1.8*p.x + 0.65*sin(time*0.7 + i*0.9))`, carries a base-4
  address and skips `burnIn = max(1, iterations/4)` burn-in steps, then
  atomically accumulates density and quantised address into a bin SSBO.
- **Resolve (IFS only)** (`shaders/computation/weather/AuroraResolve.comp`): dispatches
  16×16 groups (256 groups at 256×256), normalises raw density by
  `samples * AURORA_CHAINS` where `samples = max(iterations - burnIn, 1)`,
  applies a 3×3 separable Gaussian `[1,2,1]/4` density smoothing
  (`0.4 * rawCenter + 0.6 * smoothed`) before coverage/sqrt shaping with
  `(1 - coverage) * 2.5`, blends a 5×5 separable Gaussian glow
  `[0.0625,0.25,0.375,0.25,0.0625]` weighted by `glow` (default 0.35) and
  stores R = display brightness, G = average address in one RGBA32F layer.
- **Sky** (`shaders/includes/weather/Aurora.glsl`, variants in
  `AuroraVariants.glsl`): for `Ifs` it samples the texture array at binding 33
  using `sky.auroraFrame` (the per-frame layer 0..2, set from
  `app->getCurrentFrame() % 3`), maps the view direction to IFS plane
  coordinates (`az / 2.4`, `(el - 0.5) / 0.45`, domain ±1.2), mixes `colorLow`
  (green lower curtain) to `colorHigh` (violet upper address) with
  `0.15 + 0.55*address + 0.35*el`, multiplies by density × `intensity` and
  fades the horizon and everything above `height`. Types 1..4 evaluate their
  procedural pattern in the sky shader over the same view coordinates and
  shared controls (ridged-fBm curtains, layered plasma bands, swirling plasma
  vortex, ray-marched vertical volumetric curtains), with the same horizon,
  `height` and night fades.

`speed` scales the drift/twist animation clock and `twist` shapes the IFS fold
or plasma/vortex warp. While `Ifs` is enabled the compute dispatch
(262144 threads = 4096 groups of 64 × `iterations` steps, plus the
16×16-group resolve with 3×3 smoothing and 5×5 glow) runs every frame before
the sky passes; `SkyRenderer::recordAuroraCompute()` and the `MyApp` compute
gating skip it for types 1..4. The equirectangular sky-probe cache signature
is an FNV-1a hash of the actual `SkyUniform` bytes (zeroing `invScreenSize` and
`auroraFrame`) plus camera position, light direction/elevation/colour and debug
mode. An enabled IFS aurora layer still forces a probe render every frame
because its compute texture layer/frame index animates; procedural aurora types
are covered by the hashed `SkyUniform` inputs (time/settings), and live clouds
or a moving camera change the signature each frame. With a frozen clock and
static camera the cached volumetric-cloud probe is reused instead of being
re-rendered unconditionally. IFS cost rises with `iterations` (more GPU
atomics). With `enabled` off the compute passes are skipped and the sky is the
pre-aurora baseline.

`enabled` defaults to **off**, so the default look is the pre-aurora baseline.
The Winter palette turns it on (`enabled = true`, `intensity = 1.0`, type
defaults to `Ifs`); Spring, Summer and Autumn keep it disabled. Weather presets
dim `intensity` with the same `starVisibility` factor as the stars and never
toggle `enabled`/`type`, and time of day leaves the radiance authored because
the sky shader fades the curtain by the live sun elevation (a Night look or a
lowered sun reveals it). The live write sanitises the block (`type` clamped to
0..`kAuroraTypeCount - 1`, `intensity`/`speed` >= 0, `coverage`/`glow` in
0..1, `height` in 0.05..1, `twist` in 0..4, `iterations` in 8..48, colours >=
0) while preserving `enabled`.

The **Aurora** tab is an immediate live editor whose edits are mirrored into
`WeatherSystem::activeSeasonState().aurora` and call `notifySeasonEdited()`, so
the chosen type/enable/values survive later time-of-day/weather/season
transitions; the **Season** tab's Aurora section also has an **Aurora Type**
combo, and the Weather summary shows the type's display name. When the weather
system is enabled and the target sun is above the horizon
(`computeTarget().sunElevationDeg > 0`), the tab shows a night-only note and a
**Switch to Night** button.

For headless captures, `VULKAN_AURORA=0|1` toggles the live block (enabling with
non-positive intensity lifts it to 1.0), `VULKAN_AURORA_INTENSITY=<x>` sets
the radiance multiplier (clamped >= 0) and `VULKAN_AURORA_TYPE=<...>` selects
the pattern (`ifs|fractal`, `ridged|noise`, `plasma|curtain`, `vortex|swirl`,
`vertical|volumetric` or numeric id 0..4, clamped); all are re-asserted on
scene switches like the other weather overrides.

## Atmospheric SDF

`AtmosphereSettings::atmosphericSdf` (`AtmosphericSdfSettings.hpp`) is an
optional weather-mode layer of repeated brush-style signed distance fields,
ray marched in the post-process pass **before** the atmosphere composite so the
fog, height haze and aerial perspective apply to every marched shape. It uses
the shared brush SDF definitions and primitive parameter conventions (the same
`sdfType` ids 0..12 and `params0`/`params1` packing as `BrushSdf.glsl` /
`BrushEntry`), so it adds no separate primitive library.

The block is an independent toggle: `enabled` defaults to **off**, preserving
the baseline renderer, and it renders even when `AtmosphereSettings::enabled`
is false. `SkySphere::fillSkyUniform` packs the twelve `atmSdf*` `vec4` fields
into the 1584-byte `SkyUniform` (`atmSdfMode` 560, `atmSdfLayout` 576,
`atmSdfMaterial` 592, `atmSdfColor` 608, `atmSdfScale` 624, `atmSdfRotation`
640, `atmSdfPrimitive0` 656, `atmSdfPrimitive1` 672, `atmSdfExtras` 688:
x seed, y `positionMode`, z `fbmFrequency`, w `fbmOctaves`; `atmSdfMotion`
800: x `windDrivenPositions`, y `organicRotation`, z `surfaceMode` (0 solid,
1 water), w `brushIndex` 0..255; `atmSdfMask` 816: x `maskMode` 0 disabled /
1 Perlin FBM / 2 ridged Perlin, y `maskFrequency` cell units, z `maskOctaves`,
w `maskThreshold` 0..1; `atmSdfMaskParams` 832: x `maskMinScale`, yzw reserved
0) whenever `AtmosphereSettings` are attached, clamping every range
(`positionMode` 0..2, `fbmFrequency` 0.01..8, `fbmOctaves` 1..8,
`brushIndex` 0..255, `maskFrequency` 0.001..4, `maskOctaves` 1..8,
`maskThreshold` 0..1, `maskMinScale` 0.05..1), packing the two motion toggles
as 0/1 and computing the conservative `boundRadius()` for raymarch pruning.

Positioning is a configurable world-space cell lattice: `spacing` is the cell
size in metres; every cell places one repetition center at
`(vec3(cell) + offset(cell) * jitter) * spacing`. `positionMode` selects the
offset source: **0** is the default 3D Fibonacci/golden-ratio sequence, **1**
is procedural blue-noise offsets from interleaved gradient noise (IGN)
projections of the cell lattice (no texture lookup; a procedural
blue-noise-like hash, not a precomputed blue-noise texture), and **2** is
Perlin FBM: three decorrelated 3D `fbm` fields sampled at the cell coordinate
plus a fixed non-integer domain phase and seed offset, using `fbmFrequency`
(cell-space frequency, clamp 0.01..8, default 0.35) and `fbmOctaves` (clamp
1..8, default 4), normalized by 5× and clamped to `[-1, 1]^3`. The fixed phase
avoids sampling the Perlin lattice exactly (where integer frequencies plus seed
0 yield zero noise); the 5× normalization maps the roughly [-0.2, 0.2] fBm
output onto the full jitter range so shapes spread across cells instead of
staying parked near their lattice anchors. In all modes `jitter` is the offset
amplitude in cell units (clamped 0..0.25) and `seed` is the per-mode
sequence/noise offset. Because every offset is `[-1, 1]^3 * jitter`, the 2×2×2
candidate cells around the ray point remain valid. Perlin FBM positioning is
the expensive mode: it evaluates three scalar fBm fields per candidate cell per
ray-march step (octaves scale the cost), so lower `steps`/`fbmOctaves` when the
frame budget is tight; Fibonacci and blue-noise modes are pure arithmetic.

Repetition masking is an optional cell-space noise field (`maskMode`, default
**Disabled**) that turns the repetition field into sparse blobs:

- `Perlin` (1) samples smooth 3D fBm coverage (`clamp(fbm * 1.5 + 0.5, 0, 1)`)
  at each lattice cell; `RidgedPerlin` (2) uses a ridged multifractal
  (`(1 - |perlin|)^2` folded octaves, mapped as
  `clamp((ridge - 0.45) * 2, 0, 1)`) for sharper, ridge-defined blobs. Both
  are evaluated at `vec3(cell) * maskFrequency + phase + seed` with
  `maskFrequency` in cell units (clamp 0.001..4, default 0.25; lower = larger
  blobs), `maskOctaves` (1..8, default 4) and the same `seed` with a
  decorrelated domain offset.
- Cells whose coverage is below `maskThreshold` (0..1, default 0.45) are
  skipped entirely. Surviving cells scale their shape smoothly from
  `maskMinScale` (0.05..1, default 0.35) at the threshold boundary up to `1.0`
  in the blob core. The mask only shrinks shapes, so the conservative
  `boundRadius` pruning remains valid. Disabled mode costs one uniform compare
  per cell and leaves the original field unchanged; enabled modes add one
  scalar mask noise evaluation per candidate cell per ray-march step
  (octaves scale the cost).

Two optional motion toggles, both **off by default**, extend the repetitions
without changing baseline output:

- `windDrivenPositions`: each candidate cell samples the shared wind velocity
  field `windSVF(cellCenter, windTime)` — the same ambient vector-valued 3D
  Perlin fBm + Rankine tornado field used by vegetation, clouds, dust and wind
  trails. There is no mean flow; the local vector is the wind direction. The
  cell offset blends toward `normalize(wind) * jitter` by
  `windMix = clamp(|wind| / 8, 0, 1)`:
  `offset' = offset * (1 - 0.5*windMix) + normalize(wind) * jitter * 0.5 * windMix`.
  Per-axis magnitude stays `<= jitter <= 0.25`, so the 2x2x2 candidate
  neighborhood remains valid while centers drift with the evolving wind.
- `organicRotation`: replaces the uniform world-Y spin with a per-cell smoothly
  tumbling quaternion built from three single-octave Perlin-noise axis taps at
  the cell coordinate (drifting with `time * 0.15`), a deterministic per-cell
  phase/rate from `hash33`, angular speed `rotationSpeed` (non-zero) or an
  intrinsic 0.5 rad/s at 0, composed on the authored base rotation.

Both add cost only when enabled: one `windSVF` sample or three Perlin taps per
candidate cell per ray-march step. `infiniteRepetition` true keeps every
repetition out to `maxDistance`; false fades the density from `fadeStart` to
`fadeEnd` (and stops at `maxDistance`). Each repetition uses the same authored
shape, `shapeScale`, yaw/pitch/roll `rotation` and constant `rotationSpeed`
(rad/s around world Y; with `organicRotation` on, the per-cell tumble rate
instead). Per-`sdfType` primitive fields mirror `BrushEntry`:
capsule endpoints/radius, torus radii, tapered cylinder/capsule radii, and
prism sides/radius/half-depth; SVG extrusion falls back to the GPU
tapered-capsule packing. `steps` (clamped 16..128) is the ray-march budget, and
`opacity`, `emission`, `roughness` and `color` control the shaded appearance.

`surfaceMode` and `brushIndex` select how a hit is shaded. **Solid** (default)
samples the scene brush/material at `brushIndex` through the same material
arrays the solid terrain shader uses: triplanar albedo/normal/roughness/AO from
`brushMap[brushIndex]`, the material's ambient/specular/roughness/AO factors,
the scene's directional and point lights from `UniformObject`, the procedural
sky reflection term, and an emission/rim contribution from `color`/`emission`.
**Water** selects `waterParams[brushIndex]` when that water-palette layer
exists (otherwise the default layer 0), applies its Fresnel reflection strength
and tint/absorption to the sky/background colour, perturbs the surface normal
with the wind-driven `waterRippleNormal()` field, and adds the water specular
highlight. The post-process pass owns copies of the scene UBO, material/brush/
water buffers and the albedo/normal/roughness/AO arrays at set 0 bindings
34..41, so the composite keeps one descriptor path in both the classic and
descriptor-buffer variants. Solid shading intentionally has no SDF shadow or
displacement march (the atmospheric field has no octree acceleration structure);
water reflection/refraction use the procedural sky and the already-composited
background rather than secondary rays.

`WeatherSystem` capture/write never reads or writes `atmosphericSdf`: it is
user-owned/live and persists across season, weather and time-of-day
transitions. Edit it in the **Atmospheric SDF** tab of
`src/ui/widgets/weather/WeatherWidget`. It is saved with the scene-environment
document, which is format version **9**: version 2 added aurora, version 3
added this nested `AtmosphericSdfSettings` block, version 4 added its
positioning fields (`positionMode`, `fbmFrequency`, `fbmOctaves`), version 5
added its `windDrivenPositions` and `organicRotation` motion toggles, version
6 added `surfaceMode` and `brushIndex`, version 7 added the repetition
mask settings, version 8 added `AuroraSettings::type` to the aurora blocks,
and version 9 adds the climate-profile reference/document, scene day duration/
simulation speed/seed and deterministic climate clock/event state through the
nested `WeatherSystem` block (format version **6**). Legacy version 5 weather
blocks and version 1--8 environment blocks remain readable with
prefix-compatible decoding and default Mediterranean/24-minute climate fields.

## Physical atmosphere, quality tiers and terrain fog (Phase 9)

`AtmosphereSettings` adds the master sky model (`AtmosphereModel::model`,
default `PhysicalScattering`; `ArtisticGradient` keeps the legacy authored
horizon/zenith gradient), physical lighting terms (`absorption` ozone
multiplier 0..4, `multiScattering`, `skyExposure`, `sunAttenuation`,
`ambientSkyLight`), terrain-aware local fog (`localFogDensity`,
`localFogHeight`, `localFogRange`, `localFogWindResponse`) and a four-tier
`AtmosphereQuality` (`Low`/`Medium`/`High`/`Ultra`). `volumetricSteps`
defaults to `0`, meaning "use the quality-profile tier budget"; a positive
value is clamped 1..8 and combined with the tier minimum. These fields are
user-owned: `WeatherSystem` capture/write still touches only the legacy
fog/scattering fields, and `AtmosphereQualityProfile` in
`AtmosphereQualityProfile.hpp` is the single deterministic tier table.

| Tier | Resident/effective LUT bake (transmittance / sky-view) | Sky integration | Cloud-shadow taps | Local-fog taps | Cloud raymarch scale / light cap | Mid+high cheap cloud shadow | Precip density scale |
|---|---|---|---|---|---|---|---|
| Low | 64×32 cap / 32×16; 32×24×24 cap / 12×8×8 | 4 | 1 | 1 | 0.5 / 1 | no | 0.5 |
| Medium | 48×24; 16×12×12 | 8 | 2 | 2 | 1.0 / 2 | yes | 0.75 |
| High | 64×32; 24×16×16 | 12 | 4 | 4 | 1.5 / 3 | yes | 1.0 |
| Ultra | 64×32; 32×24×24 | 16 | 6 | 6 | 2.0 / 4 | yes | 1.25 |

`temporalAccumulation` is always false (no view-independent history buffer);
all tiers are bounded single-frame budgets. The resident GPU LUT textures stay
fixed capacity (`AtmosphereLut::kTransmittanceStorage* = 64×32`,
`kSkyStorage* = 32×24×24`, RGBA32F) so image views/descriptors never need
rewriting when quality changes; only the effective bake region and integration
step count follow the tier. `AtmosphereLut` (`AtmosphereLut.hpp/.cpp`) is a
deterministic, Vulkan-free CPU baker producing the transmittance LUT (view
zenith × altitude through Rayleigh + Mie + ozone, planet radius 6360 km, top
100 km) and sky-view LUT (relative sun azimuth × view elevation × sun
elevation, single scattering + multiple-scattering approximation), with CPU
sample mirrors used by tests. `SkyRenderer` owns the GPU images/samplers/views
and uploads them in place (scene bindings 49 transmittance `sampler2D`, 50
sky-view `sampler3D`); `update()` re-bakes/uploads when
`atmosphereLutSignature(AtmosphereSettings)` changes (model, quality,
absorption, multiScattering, skyExposure, scatteringScale, Rayleigh, Mie,
mieAnisotropy, atmosphereHeight) and logs `[Atmosphere] LUT baked ...`.

`AtmosphereFogMap` (`AtmosphereFogMap.hpp/.cpp`) is a compact 64×64 RGBA32F
CPU map built from the existing Phase 8 `ClimateField` (R terrain elevation
m, G local fog potential [0,1], B relative humidity, A moisture availability).
`MyApp::syncActiveClimate()` builds it when the applied `ClimateField` changes
and hand it to `SkyRenderer::setAtmosphereFogMap()`, which uploads it to post
binding 44 and forwards map origin/inverse size and climate coverage/mean
temperature through the `SkyUniform.atmosphereFogMap`/`atmosphereFogMapRect`
tail. `TerrainFog.glsl` integrates a bounded quality-scaled number of taps
(1..6) through an exponential layer above sampled terrain height, modulates
by precipitation visibility/cold/humidity and drifts the map with the shared
wind; without a valid map the global fog path is unchanged.

Shader integration: `AtmosphereLut.glsl` (`atmospherePhysicalSky`,
`atmosphereSunDisc`, `atmosphereSunAttenuation`, `atmosphereAmbientTint`,
`atmosphereSkyEnvironment`) drives the physical sky/sun disc and LUT-derived
sun/ambient terms in `SkyRenderer.frag`/`SkyRendererEquirect.frag`,
`SolidSurface`, octree `RaymarchShadeBody` (water cloud shadow/Moon and
removal of the whole-colour surface-shadow multiply), `RaymarchDynamicShade`,
`RaymarchWaterReflection`/`RaymarchWaterRefraction`, `GrassShading`,
`Foliage.frag`, `TreeImpostor.frag`, `SdfRenderer.frag` and
`AtmosphericSdf.glsl`. The RADV-sensitive water-only octree shader
(`OCTREE_WATER_ONLY_SHADE`) includes `AtmosphereCheap.glsl`, an analytic twin
with the same function names/coefficients (no 3D LUT fetches). `Atmosphere.glsl`
adds ozone/Chappuis absorption to sun transmittance and view optical depth;
`Clouds.glsl` includes the mid/high tiers in the cheap cloud-shadow field for
`atmosphereQuality >= 1` (Medium/High/Ultra) while Low remains low-tier-only.
`SkyUniform` appends `atmosphereModel` @1168, `atmosphereLighting` @1184,
`atmosphereQualityParams` @1200, `atmosphereFog` @1216, `atmosphereFogMap`
@1232, `atmosphereFogMapRect` @1248 and `precipitationParams` @1264 (1168 →
1584 B after the Phase 1/2/3/4/5/6 tails). `SkySphere::fillSkyUniform` scales cloud raymarch/light steps by the
quality profile, multiplies cloud-tier coverages by
`PrecipitationSettings::cloudCoverage` and darkens `cloudTint` by
`cloudDarkness`.

Post composite: step 8.25 applies terrain-aware local/valley fog from
`TerrainFog.glsl` (binding 44) for finite-depth pixels on top of global
atmosphere when the map is valid; step 8.5 replaces the fixed 3–4 layer
screen-space precipitation with 2–8 perspective-correct depth-layered
rain/snow (quality-scaled layer count/density, depth occlusion, wind tilt,
drop/flake size, atmospheric visibility fade, shared global/local fog
attenuation) plus the branching lightning bolt. Debug views 168–171 are added:
`AtmosphereScattering`, `AtmosphereFogDensity` (global vs terrain fog),
`AtmosphereExtinction` and `PrecipitationDensity`.

Weather/UI: `AtmosphereWidget` exposes the four quality tiers, model combo,
physical controls and local-fog controls; `OpenWorldTerrainWidget` adds live
Phase 9 atmosphere/sky/cloud/wind/weather/debug controls wired by
`MyApp::syncOpenWorldTerrainWidget()`. `SceneDocumentScene` forwards its
active component's world fields so document-loaded Open World scenes expose
the same climate field to the fog-map bridge and widgets. `PrecipitationSettings`
defaults now author `visibilityScale` per condition (1.0 clear down to 0.42
severe thunderstorm) alongside `cloudCoverage`/`cloudDarkness`;
`WeatherSimulation::evaluate()` derives fog density from the final
preset-modulated visibility (clamped 0.15..24). `MyApp` uses the legacy Snow
preset/snow-ground amount as the post snow-overlay fallback when no
`.vkweather` profile supplies snow intensity. Headless overrides:
`VULKAN_ATMOSPHERE_MODEL=physical|artistic`, `VULKAN_ABSORPTION`,
`VULKAN_MULTI_SCATTER`, `VULKAN_SKY_EXPOSURE`, `VULKAN_SUN_ATTENUATION`,
`VULKAN_AMBIENT_SKY`, `VULKAN_LOCAL_FOG_DENSITY`/`HEIGHT`/`RANGE` and
`VULKAN_ATMOSPHERE_QUALITY=ultra` (see the list below). CPU tests:
`tests/atmosphere_phase9_test.cpp` (92 checks, `scripts/test_atmosphere_phase9.sh`)
and `tests/atmosphere_phase9_benchmark.cpp`
(`scripts/bench_atmosphere_phase9.sh`); Maximum-mode visual/GPU benchmarks:
`scripts/test_physical_atmosphere.sh` and
`scripts/bench_atmosphere_phase9_gpu.sh`. Full design and evidence:
[`physical-atmosphere-sky-volumetrics.md`](physical-atmosphere-sky-volumetrics.md).

## Ground snow

Snow is a **procedural weather layer**: the depth/coverage field is generated
from altitude, slope and noise, never baked into the octree. The terrain
raymarch adds a signed field offset on top of the rendered shape:

```
F(p) = F_terrain(p) - snowHeight(p, baseNormal)
```

so depth, silhouette, shadows and SDF occlusion all sit on the snow surface.
The visible surface samples the authored `assets/textures/Snow_001` material
(`SNOW_MATERIAL_INDEX = 9`, scene texture-array layer 9) with a **fixed
world-space triplanar scale**: COLOR supplies albedo detail, NORMAL breaks up
the shading normal, ROUGH/OCC drive the snow roughness and ambient lift, and
`sky.snowColor` remains the user tint. The fixed scale is deliberately
independent of the per-node terrain mapping scale (`fragUV`), whose octree-cell
seams would otherwise tile the snow texture brightness per cell. A smoothstep
on the coverage blends the snow material over the whole 0..1 range, and the
coverage ramp is anti-aliased by its screen-space derivative, so partial snow
does not dither into the dark base texture. Coverage is evaluated from the
analytic shading normal rather than the screen-space derivative: the
derivative jitters on the marched snow shell, while the shading normal is
stable across cells. The temperature jitter uses one low-frequency noise
octave; high-frequency variation belongs to the authored Snow_001 texture.
The default slope gate is cos 0.35..0.60 (bare above ~69°, full snow below
~53°), so ordinary mountain faces stay covered and only steep cliffs break
the field. The raster fallback gets the same treatment without the offset.

The shadow march evaluates the **base terrain field without the snow shell**;
snow is a thin positive offset, and tracing it from the snow surface produced
cell-shaped false self-shadows at coarse inherited LODs. The first shadow cell
is skipped after a negative sample, and the coarse-cell bias keeps the base
terrain's large-scale shadows while removing the blocky snowfield acne.

- Air temperature is `temperatureC - lapseRateCPerKm * altitude`; the real
  troposphere is ~6.5 °C/km, so high peaks are cold even in a warm season.
- A 3D Perlin sample jitters the temperature and the accumulation depth, which
  gives the organic snow line around 0 °C.
- Coverage fades from 1 at `freezeTempC` to 0 at `meltTempC` and is gated by
  the upward base normal (`slopeStart`..`slopeFull`), so steep mountain faces
  stay bare.
- Depth is `maxHeight * amount * coverage * noise * flatness`; the user can
  author up to 10 m in the Snow tab.

The Snow weather preset forces the layer on and lowers the air temperature, so
snow works even in a warm season; Rain warms the air and melts most of it.
Near the melt boundary (`snowWetness()`), snow shading darkens/cools the albedo,
lowers roughness and adds a water-like Fresnel reflection boost for a wet melt
crust; the same expression is used by the compact water-secondary solid path.
The `SnowWetness` debug view shows R=wetness and G=coverage, and
`SurfaceWetness` shows R=snow melt wetness, G=procedural wet film and B=standing
puddle. The SDF water path now consumes the existing `WaterSettings` foam and
volumetric fields (`WaterFoam.glsl`): near-shore depth-gated whitecaps from the Gerstner profile,
shoreline contact foam from the refracted water-column depth, and single
scattering volume in-scatter; existing debug IDs 33/35/37 are dispatched by
the water shading pass. `VULKAN_WATER_FOAM=0|1` toggles `enableFoam` for
headless A/B runs, and `VULKAN_REFLECTIONS=0|1`/`VULKAN_REFRACTIONS=0|1` expose
the existing global gates for per-feature benchmarks.

## Ground flying dust

Dust is a **procedural volumetric layer** (`DustSettings.hpp`,
`SkySettings`-independent live block `WeatherSystem::dust_`, exposed via
`dustSettings()`), not a particle system. The post-process ray marches a
ground-hugging volume **before** the atmosphere composite so fog, height haze
and aerial perspective apply to it:

- **Density field**: 3D noise combined with fBm (`octaves` 1..6) and
  turbulence/ridged mixing (`turbulence` 0..1), sampled at `noiseScale` (1/m)
  in a layer of `height` metres above `baseHeight` (world Y). `coverage`
  (0..1) thresholds the noise into patchy dust and `density` (0..2) scales
  extinction; `steps` (8..64) and `maxDistance` (m) bound the raymarch.
- **Animated domain warp**: `domainWarp` (0..4) warps the noise domain and
  `speed` (0..5) scales the dust animation/warp clock.
- **Shared wind**: the layer is driven by the shared wind velocity field
  (`WindSettings`/`WindField`), with `windResponse` (0..4) scaling the
  wind-driven density/animation; the host integrates the shared-wind drift at
  a probe inside the live ground layer (world metres, scaled by `windResponse`)
  and uploads it in `SkyUniform::dustWind.xy` (packed through
  `SkySphere::setDustWindDrift` / `SkyRenderer::setDustWindDrift`).
- **Appearance**: `brightness` (0..3) scales scattered radiance and `color`
  tints the dust albedo.
- **SkyUniform packing**: the post-process reads the six appended `vec4`
  fields `dustMode` @704 (x enabled, y steps, z maxDistance, w baseHeight),
  `dustShape` @720 (x height, y coverage, z noiseScale, w octaves), `dustWarp`
  @736 (x domainWarp, y turbulence, z windResponse, w speed), `dustMaterial`
  @752 (x density, y brightness, zw reserved), `dustColor` @768 (rgb colour, w
  reserved) and `dustWind` @784 (xy host-integrated shared-wind drift, zw
  reserved), plus the Phase 1 morphology tail `lowMorphology` 1280, `lowMorphologyDetail` 1296, `midMorphology` 1312, `midMorphologyDetail` 1328, `highMorphology` 1344, `highMorphologyDetail` 1360 (per tier: profile id, formationScale, verticalDevelopment, lobeScale / complexity, anvilDevelopment, edgeErosion, internalDensityVariation), plus the Phase 2 lighting tail `cloudLightingA` 1376 (direct, multipleScattering, internalAttenuation, densityResponse) and `cloudLightingB` 1392 (ambientSky, moonlight, lightning, reserved), plus the Phase 3 weather-evolution tail `cloudDynamicsA` 1408, `cloudDynamicsB` 1424, `cloudDynamicsC` 1440, `cloudDynamicsD` 1456, `cloudDynamicsE` 1472, `cloudDynamicsF` 1488 (enabled/time/humidity/temperature; pressure/stability/verticalMotion/convection; cloudDevelopment/precipPotential/stormIntensity/windShear; frontDirX/Z/frontPositionKm/frontWidthKm; frontStrength/stormCenterX/ZKm/stormRadiusKm; windX/Z/cloudWater/visibilityKm), plus the Phase 4 tail `atmospherePlanet` 1504 (scaleMode, planetRadiusMeters, topAltitudeMeters, cloudAtmosphereAttenuation) and `atmosphereOptics` 1520 (aerosolDensity, visibilityKm, reserved). plus the Phase 5 LOD tail `cloudLodA` 1536 (lodFeaturePixels, lodTransitionWidth, lodCloseDetail, lodMediumDetail) and `cloudLodB` 1552 (lodDistantQuality, shadowDetail, reserved). plus the Phase 6 tail `cloudShadowParams` 1568 (cloudShadowOpticalDepth, cloudShadowOverlapFloor, reserved); reserved `atmosphereOptics.zw` pack surface wetness/evaporation potential. Total `SkyUniform` size is 1584 bytes (99 × `vec4`; the atmospheric
  SDF `atmSdfMotion` @800, `atmSdfMask` @816 and `atmSdfMaskParams` @832
  fields follow the dust block, then the Moon appearance block 848..960,
  thunderstorm/surface-water tail 976..1088, spatial-climate tail 1104..1152
  and Phase 9 atmosphere/fog/precipitation tail 1168..1264).

`enabled` defaults **off**, so the baseline renderer is preserved. Every built-in
season leaves dust disabled; edit it live in the **Dust** tab of the Weather
widget (or via the Season palette). `lerpDust()` blends fields linearly,
switches `enabled` at the halfway point and rounds `octaves` (1..6) and `steps`
(8..64); `WeatherSystem::write()` sanitises the same ranges while preserving
`enabled`. Weather presets multiply density by `dustDensityMul`: **Storm**
(`1.10`) and **Fog** (`1.00`) and the other presets use multipliers `<= 1`;
`dustEnable` is `false` for every preset, so temperate Storm/Fog never force a
ground-dust slab. Dry climate palettes (desert/Sahel/Indian semiarid profiles)
and `DustStorm`/`Sandstorm` events own dust; explicit Dust tab edits and
`VULKAN_DUST=1` remain overrides.

The weather-system save format is version **6**: version 2 added the aurora
block, version 3 added the dust block (the live `dust_` block is written after
`snow_`), version 4 added `AuroraSettings::type`, version 5 extended the moon
block with Moon Illusion/refraction/halo/Moonlight fields, and version 7
appends the climate profile reference/document, day duration/simulation
speed/seed and deterministic simulation clock/event state. Version 5 blocks
remain accepted and default to the Mediterranean climate and a 24-minute
simulated day. The enclosing `SceneEnvironment` document is format version
**9** (see *Scene ownership*). For headless captures,
`VULKAN_DUST=0|1` disables/enables the live block (enabling with non-positive
density lifts it to `0.35`), `VULKAN_DUST_DENSITY=<x>` sets the live density
(>= 0), and the `[Weather]` log line reports `dust=<0|1>` /
`dustDensity=<...>`.

## Foliage seasons

Grass blades, grass/leaf solid materials and tree impostors share one
seasonal foliage tint, uploaded in the scene UBO:

- `foliageTint` is a target colour (spring green, autumn amber, winter
  brown-grey) and `foliageTintStrength` controls how strongly it replaces the
  authored albedo hue.
- `shaders/includes/weather/Foliage.glsl` preserves the source texture's
  luminance so the grass/leaf detail survives the hue change.
- Grass blades and impostors always receive it; solid surfaces use the blended
  `MaterialKind::Foliage` weight (the two grass biome layers and their seam);
  tree impostors apply it only to their captured leaf mask, so billboard bark
  keeps its authored colour like the SDF trunks. Tree trunks and rocks are
  untouched.
- The Summer palette uses strength 0, so the default look is unchanged. Spring
  is a subtle fresh green, Autumn a strong amber, Winter a muted brown-grey.
  Edit the target/strength in the Season tab's Foliage section.

## Editor

`src/ui/widgets/weather/WeatherWidget` is one window with tabs:

| Tab | Contents |
|---|---|
| Weather | enabled toggle, season / time-of-day / weather buttons, continuous Season Slide scrubber, transition time, progress, re-apply, summary (including the aurora type display name). |
| Season | editable palette for the selected season (sun, day/night sky, Milky Way, moon, aurora incl. the **Aurora Type** combo, clouds, fog, water, wind, foliage, snow, dust). |
| Snow | dynamic snow: enable/amount, temperature/lapse/reference, melt/freeze, max SDF height, slope thresholds, organic noise, colour/roughness and altitude preview. |
| Dust | live editor for `DustSettings`: master enable, density/coverage, layer height/base altitude, 3D noise scale/octaves/turbulence/domain warp, wind response/speed, raymarch steps/max distance, brightness and albedo colour. |
| Lights | Active scene's light collection. The weather system authors the first directional light; the tab manages every directional/point light (list, create, delete, duplicate, type properties). |
| Sky | day gradient, warmth/exponent/flare. |
| Night | night horizon/zenith colours and intensity. |
| Stars | procedural star intensity and the Milky Way photo controls. |
| Moon | physical controls (enable, base position, distance/eccentricity, orbit phase/speed/inclination, brightness, earthshine, tint), Moon Illusion section, atmospheric refraction/compression/halo, Moonlight section, Realistic/Cinematic/Exaggerated presets and calculated readouts. |
| Aurora | live editor for `SkySettings::aurora`: **Type** combo before tuning (IFS Fractal, Ridged Noise, Plasma Curtain, Plasma Vortex, Vertical Volumetric), master enable toggle, intensity, animation speed, coverage density threshold, height fade, nonlinear twist/warp, IFS iterations (8–48 chaos-game steps per compute sample chain, disabled for procedural types), glow and low/high ribbon colours. Edits are mirrored into the active season palette with `notifySeasonEdited()` so type/enable/values survive transitions; when weather is enabled and the target sun is above the horizon it shows a night-only note and a **Switch to Night** button. Season palettes keep their own aurora block (with an Aurora Type combo) in the Season tab. |
| Clouds | all three tiers, wind response, detail, cloud tint and lighting. |
| Atmosphere | fog, scattering, physical model (Artistic Gradient/Physical Scattering), ozone absorption, multi-scattering, sky exposure, sun attenuation, ambient sky light, terrain-aware local fog density/height/range/wind response, four-tier quality (Low/Medium/High/Ultra), volumetric-step override (0 = tier budget) and the atmospheric-rays toggle. |
| Atmospheric SDF | live editor for `AtmosphereSettings::atmosphericSdf`: enable, infinite/fade repetition, configurable positioning mode (Fibonacci / Blue Noise / Perlin FBM) with seed/spacing/jitter, Wind-Driven Positions toggle and FBM Frequency/Octaves controls, Mask section (Disabled / Perlin FBM / Ridged Perlin, Frequency 0.001..4, Octaves 1..8, Threshold 0..1, Min Scale 0.05..1), primitive type and parameters, shape scale/rotation/spin with Organic Rotation toggle, surface mode (Solid/Water) and brush index (0..255 scene material/water-palette index), distance fade/march range/steps, opacity/emission/roughness/colour. Weather transitions never overwrite it. |
| Water | per-layer water look, waves, foam, refraction, reflection and caustics. |
| Wind | shared fBm field, opt-in tornado slots (all inactive by default), per-blade sway scaled by tuft billboard scale, and optional wind isosurface. The `enabled` master also zeroes the shared field for clouds, water and fire. |
| Wind Trails | trail count/duration/width/opacity/spawn volume for the GPU wind visualisation. |

The former standalone Lights/Sky/Clouds/Atmosphere/Water/Vegetation-Wind windows
are no longer registered; their content is composed in these tabs.

## Scene ownership

Each scene tab owns a `SceneEnvironment` (`src/world/scenes/SceneEnvironment.hpp`) with
its own `WeatherSystem` and its own sky/cloud/atmosphere/water/wind blocks.
Switching tabs mirrors the live renderer blocks into the outgoing scene, copies
the incoming scene's blocks back, then rebinds that scene's weather system to
the live blocks and the active light collection. Inactive scenes keep their
climate profile reference/document, phase, simulated date/time, day duration,
simulation speed, seed, pause state, weather/aurora event progress, season,
preset, time of day, palettes, snow, dust and edited environment; no weather
state, simulation state or light collection is shared between tabs.

`.scene` bundles (now header V9) save and restore the complete document: the
four authored blocks (including `SkySettings::aurora` and
`AtmosphereSettings::atmosphericSdf`), per-layer water, wind, the `initialized`
flag and the scene's WeatherSystem state (selection, palettes with their aurora
and dust blocks, transition settings, snow, dust, foliage tint, climate profile
reference/document, day duration, simulation speed, seed, deterministic clock/
event progress, pause and override flags). The scene-environment block is
format version 9, adding the climate profile/simulation state through the
nested WeatherSystem format 7 after the V8 aurora-type fields. V1--V8 bundle
headers remain readable; V5--V8 environments load with prefix-compatible block
reads and receive default Mediterranean climate / 24-minute day while keeping
all stored environment settings. The document is parsed on the content thread
into a pending buffer and moved into the scene on the main thread after the
build join, so an active frame never reads a half-replaced WeatherSystem.
Borrowed renderer pointers are not saved.

## Climate simulation evaluation

`WeatherSimulation::evaluate()` computes the climate/astronomy baseline first
(monthly/daily meteorology, phase palette, solar/lunar/aurora state) and calls
`weather::applyPreset(preset, state, 0)` once at the end, so preset sun
dimming, cloud coverage/density multipliers, fog scale, water tint and wind
scale survive into the written look instead of being overwritten by palette
resets. Monthly wind is interpreted directly in realistic m/s (clamped to
`[0, 30]` for `state.windAmplitude`), the preset's `windScale` is applied once
by `applyPreset()`, and `snap.cloudCoverage` reports the final post-preset low
coverage. Computed Moon azimuth/elevation/orbit phase are written to
`state.moon` (with `autoOrbit = false`), and `snow.freezeTempC` is clamped below
`meltTempC` after the preset is applied.

## Headless overrides

The weather system applies its default look before the UI exists. `MyApp`
re-asserts the `VULKAN_SUN` (optional third component sets directional
intensity; `0` disables the residual night sun for Moonlight isolation),
`VULKAN_CLOUDS`/`VULKAN_CLOUD_*`,
`VULKAN_ATMOSPHERE`/`VULKAN_ATMOSPHERE_RAYS`/`VULKAN_FOG_*`,
`VULKAN_ATMOSPHERE_MODEL`, `VULKAN_ATMOSPHERE_QUALITY`,
`VULKAN_ABSORPTION`/`VULKAN_MULTI_SCATTER`/`VULKAN_SKY_EXPOSURE`/
`VULKAN_SUN_ATTENUATION`/`VULKAN_AMBIENT_SKY`,
`VULKAN_LOCAL_FOG_DENSITY`/`HEIGHT`/`RANGE` and `VULKAN_SKY_MAP`/`VULKAN_MOON` overrides
afterwards, so existing capture scripts keep their exact framing and time of
day. `VULKAN_CLOUD_TIME=<seconds>` freezes the shared environment clock used by
clouds, water waves, dust and vegetation/foliage sway for reproducible captures.
`VULKAN_GRAPHICS_QUALITY=maximum|minimal` selects the boot graphics preset
(default Minimal; re-applied after scene loads); explicit `Settings` gate
overrides such as `VULKAN_CLOUDS` are applied after the preset.

The optional unified ray transport adaptive-medium mode
(`VULKAN_RAY_TRANSPORT=c` or `f`, or `Settings::rayTransportMode` bit 1)
replaces the post composite's single analytic atmosphere step with the bounded
adaptive segment integrator in `shaders/includes/weather/MediumIntegration.glsl`
(O(N) cumulative-optical-depth segmentation with cached scattering terms and an
O(1) analytic fast path when fog noise and cloud-shadow quadrature are inactive)
(segment budget `VULKAN_RAY_TRANSPORT_MEDIUM_STEPS`, 2..16, default 8; optional
contribution cutoff `VULKAN_RAY_TRANSPORT_EPSILON` when E is also enabled). It
reuses the same Atmosphere/Clouds fields and adds no new weather binding; the
default reference path keeps the analytic `applyAtmosphere()` pass. See the
handbook chapter
[`12-ray-visibility-and-transport.tex`](../handbook/chapters/geometry/12-ray-visibility-and-transport.tex).

The weather selection itself has headless controls:

```
VULKAN_SEASON=spring|summer|autumn|winter
VULKAN_SEASON_SCROLL=0.0..4.0   # 0 Spring, 1 Summer, 2 Autumn, 3 Winter
VULKAN_WEATHER=clear|partly|overcast|rain|storm|fog|snow
VULKAN_TIME=dawn|morning|noon|afternoon|sunset|night
VULKAN_SNOW=0|1
VULKAN_SNOW_AMOUNT=<x>
VULKAN_SNOW_TEMP=<C>
VULKAN_SNOW_HEIGHT=<m>
VULKAN_AURORA=0|1
VULKAN_AURORA_INTENSITY=<x>
VULKAN_AURORA_TYPE=ifs|ridged|plasma|vortex|vertical|0..4
VULKAN_DUST=0|1
VULKAN_DUST_DENSITY=<x>
VULKAN_ATM_SDF=0|1
VULKAN_ATM_SDF_SURFACE=solid|water
VULKAN_ATM_SDF_BRUSH=<0..255>
VULKAN_ATM_SDF_POSITION=0|1|2
VULKAN_ATM_SDF_FBM_FREQ=<x>
VULKAN_ATM_SDF_FBM_OCTAVES=<1..8>
VULKAN_ATM_SDF_MASK=disabled|perlin|ridged
VULKAN_ATM_SDF_MASK_FREQ=<x>
VULKAN_ATM_SDF_MASK_OCTAVES=<1..8>
VULKAN_ATM_SDF_MASK_THRESHOLD=<0..1>
VULKAN_ATM_SDF_MASK_SCALE=<0.05..1>
VULKAN_WATER_FOAM=0|1
VULKAN_REFLECTIONS=0|1
VULKAN_REFRACTIONS=0|1
VULKAN_ATMOSPHERE_MODEL=physical|artistic
VULKAN_ABSORPTION=<0..4>
VULKAN_MULTI_SCATTER=<0..2>
VULKAN_SKY_EXPOSURE=<x>
VULKAN_SUN_ATTENUATION=<0..1>
VULKAN_AMBIENT_SKY=<0..1>
VULKAN_LOCAL_FOG_DENSITY=<1/m>
VULKAN_LOCAL_FOG_HEIGHT=<m>
VULKAN_LOCAL_FOG_RANGE=<m>
VULKAN_ATMOSPHERE_QUALITY=low|medium|high|ultra
```

`WeatherSystem::applyEnvOverrides()` applies the weather selection; `MyApp`'s
atmosphere override pass applies `VULKAN_ATM_SDF*` to the live
`AtmosphericSdfSettings` block. The snow,
aurora and dust overrides write the live blocks directly, so a capture can
exercise the SDF snow layer, the aurora (including its selectable type via
`VULKAN_AURORA_TYPE` synonyms/names `ifs|fractal`, `ridged|noise`,
`plasma|curtain`, `vortex|swirl`, `vertical|volumetric` or numeric id) or the
dust volume without opening the UI. The final `[Weather]` log line reports
`aurora=<0|1>`, `auroraIntensity=<...>`, `auroraType=<display name>` (after
`auroraIntensity`), `dust=<0|1>` and `dustDensity=<...>`.


## Scene-authored initial environment

`.vkscene` documents and `.vkanim` scene recipes may carry an
`initialEnvironment` object (weather preset/season/time-of-day plus optional
`sky`, `clouds`, `atmosphere`/`fog`, `wind`, `water`, `sun`, `moon`, `snow`
and directional `lights` blocks). `SceneInitialEnvironmentApplicator::apply()`
and `AnimationAppSceneHost::hostReset()` apply the weather preset first (so
its season palette seeds the look) and then overlay the explicit blocks so
authored colours survive palette rewrites. The cloud block accepts the usual
coverage/density/time/wind/exposure/shadow/tint fields plus per-tier
`lowBaseHeight`, `lowThickness`, `midBaseHeight`, `midThickness`,
`highBaseHeight`, `highThickness` and the sky-pass `raymarchSteps`/`lightSteps`
budgets. The built-in `football-stadium` document (nine categorized
`stadium/*.vkmodel` model programs executed generically by
`SceneProgramScene`; no dedicated C++ loader) uses a low 600 m spring cloud
deck (240 m thick) with 24 raymarch / 5 light steps so soft clouds appear in
the shallow sky band above the stadium, and disables snow explicitly. Its
program `graphicsPolicy` turns off droplets, wind particles/wind debug
overlays, generic grass/vegetation, displacement and legacy tessellation while
keeping the authored wind block, sky/atmosphere/clouds and the Maximum
shadow/reflection/refraction/GI/procedural-shading gates active.

## Deterministic fixed-step animation simulation

Animation projects own an `AnimationSimulationConfig` (fixed timestep, seed,
deterministic/checkpoint flags and weather/wind/water/cloud/fog/snow/day-night
JSON blocks) and an `AnimationSimulationRuntime`
(`src/core/animation/`). The runtime is a pure function of the exact fixed-step
index and recorded seed — never wall-clock time or render frame delta:
`seekTo(t)` computes `floor((t + eps)/dt)` steps from zero and
`advanceTo(t)` steps forward; repeated runs, backward/forward seeks and
different render frame rates with the same fixed timestep produce identical
`AnimationSimulationState` (`simulationTime`, `stepCount`, seeded
rain/snow/fog/cloud/wind/water/temperature/daylight/sun channels). Weather
preset/season/time-of-day changes are discrete animation commands that update
both the host and the simulation state; climate property tracks remain
continuous tracks.

`AnimationAppSceneHost::hostApplySimulation()` applies the deterministic state
to the live `WeatherSystem`-owned sky/cloud/atmosphere/wind/water/snow blocks
and directional sun (preset/season/time selections, cloud coverage, fog
density, wind speed/amplitude, water wave amplitude, snow amount and sun
horizon angles). Offline rendering advances the runtime at exact frame
timestamps and applies this state before track evaluation, so repeated renders
of the same project produce equivalent state/pixels within documented numeric
tolerance. `tests/animation_weather_test.cpp` additionally verifies the
existing `WeatherSystem` transition blend advances deterministically from fixed
step counts and agrees across step slicing within explicit tolerance.


## `.vkweather` climate documents, simulation clock and astronomy

`src/world/weather/document/` defines the reusable Vulkan-free `.vkweather` v1
climate document format (schema, validation, exact canonical JSON, FNV-1a
content hash, atomic save, full `weather::State` palette codec and sorted
`WeatherDocumentLibrary`). The built-in 19-profile library lives in
`assets/weather/` and is staged to `bin/assets/weather/`; see
[`weather-document.md`](weather-document.md) and
[`assets/weather/README.md`](../../assets/weather/README.md).

Each `.vkscene` has `weatherProfile` (path, profile ID, enabled, autoAdvance;
default `../weather/mediterranean.vkweather` / `mediterranean`) and
`weatherSimulation` (day duration, speed, seed, optional start date/time).
Every built-in scene defaults to the Mediterranean profile and exactly
`dayDurationMinutes = 24.0`. More than one scene can select different profiles;
state lives in each scene's `WeatherSystem`/`SceneEnvironment` and never leaks
across tabs. Legacy `.vkscene` files without the fields receive the defaults;
portable scene export copies the referenced `.vkweather` into the package and
rewrites the path.

`WeatherSimulation` (`src/world/weather/WeatherSimulation.hpp`) advances the
simulated civil clock with
`simulatedSeconds += realDeltaSeconds * (86400 / (dayDurationMinutes * 60)) *
simulationSpeed`. It handles midnight/month/year/leap-year rollover,
pause/resume, reset, date/time selection and independent duration/speed/seed.
Changing day duration or selecting another climate preserves date, time,
elapsed clock, seed, condition, event progress and day duration. Monthly
climatology interpolates cyclically with smoothstep across month boundaries;
named phases blend palettes near their transition windows; the ordered daily
cycle interpolates cyclically with temperature peaking in the afternoon and
cooling overnight. A seeded per-year event schedule generates weather episodes
using each phase's preset probabilities/duration bounds and special events with
bounded durations and smooth fades. The same profile, seed, date/time and
simulation parameters reproduce identical weather/aurora sequences regardless
of frame rate or delta-time slicing.

`SolarCalculator` computes continuous solar declination, equation of time,
hour angle, elevation, azimuth, refraction lift, sunrise/sunset, twilight
thresholds, polar day/night and time until the next sun event from simulated
date/time and profile latitude/longitude/elevation/hemisphere; optional
artistic override supplies custom daylight hours. Climate evaluation drives the
existing directional light, sun colour/intensity, sky gradient, stars/Milky
Way, moon azimuth/elevation/illumination, MoonRuntime inputs, shadows and
aurora night gate.

Climate-aware aurora uses the existing five GPU aurora types. Suitability
combines profile propensity and geomagnetic latitude; deterministic seeded
episodes choose activity/intensity/duration; visibility is gated by
`minimumSunElevationDeg`/minimum darkness, cloud coverage and atmospheric
visibility, with smooth fade-in/out. Manual Aurora Override in the Aurora tab
preserves user edits without mutating the profile.

`WeatherWidget` (WeatherPage `Climate & Simulation` plus Overview/Aurora
summaries) shows profile metadata/classification/region/phase/date/time/weather/
temperature/humidity/wind/precipitation/cloud/visibility/daylight/sunrise/
sunset/time-remaining/aurora suitability/activity/visibility; provides day
duration (default 24 min/day), simulation speed, pause/resume/reset, set date/
time, automatic weather/astronomy/advance toggles, manual preset/aurora
override, return-to-automatic, profile import and explicit export of the
current climate under a new ID/path (refusing to overwrite built-in library
filenames). Headless overrides include `VULKAN_WEATHER_LIBRARY`,
`VULKAN_WEATHER_PROFILE`, `VULKAN_DAY_DURATION_MINUTES`, `VULKAN_SIM_SPEED`,
`VULKAN_SIM_DATE`, `VULKAN_SIM_TIME` and `VULKAN_SIM_PAUSED` in addition to the
existing weather overrides.

Visible precipitation is rendered by a lightweight GPU procedural overlay in
`PostProcessRenderer.frag` using the existing post-composite push-constant block
(`rainIntensity`, `snowIntensity`, `lightningFlash` from the active climate
snapshot) plus the Phase 9 `SkyUniform` precipitation/quality/fog parameters.
Phase 9 draws perspective-correct depth-layered rain/snow occluded against the
composed scene with visibility/fog fade and wind tilt; there is no CPU particle
simulation or duplicate GPU buffer. `PrecipitationSettings::visibilityScale`
defaults per condition (1.0 clear to 0.42 severe thunderstorm), `cloudCoverage`
scales cloud-tier coverage and `cloudDarkness` darkens `cloudTint` in
`SkySphere::fillSkyUniform()`, and `WeatherSimulation::evaluate()` uses the final
visibility for fog density (factor clamped 0.15..24). Lightning events
additionally modulate CPU sunlight/sky flash values in `WeatherSystem`. The full
climate and solar/aurora contract is tested by `scripts/test_weather_documents.sh`
and `scripts/test_climate_simulation.sh`; Phase 9 is covered by
`scripts/test_atmosphere_phase9.sh` (92 checks) and
`scripts/test_physical_atmosphere.sh`.


Application directories and defaults for `.vkweather` discovery come from the active `.vksettings` document (`docs/specs/settings-document.md`); `VULKAN_WEATHER_LIBRARY` still overrides the configured directory.

## Volumetric sunlight integration

`VolumetricSunlightSettings` (declared in `src/world/weather/`, stored as
`Settings::volumetricSunlight` and serialized in `.vksettings`) configures the
shadow-aware volumetric sunlight/crepuscular-ray pass. It consumes the
weather-authored directional sun colour/direction and the shared cloud
transmittance/wind field but is deliberately not weather-owned: weather
capture/write never modifies it, and its eight presets and per-field controls
are edited in the dedicated Volumetric Lighting panel (or headless
`VULKAN_VOLUMETRIC*` overrides). See `docs/volumetric_sunlight.tex` and
`shaders/renderer/volumetric/README.md`.

## Thunderstorms, lightning and dynamic surface water (2026 extension)

`WeatherSystem` also owns live `weather::PrecipitationSettings`, `weather::SurfaceWaterSettings` and a deterministic `weather::LightningRuntime` (format v7 serialization; v5/v6 readable). `PrecipitationKind` adds eight conditions while the legacy `Preset`/`.vkweather` contract stays compatible. Continuous fields approach their condition/climate targets exponentially; manual selection holds until automatic weather is restored. Lightning strikes are deterministic (seed/RNG, multi-pulse envelope) and enqueue a bounded speed-of-sound-delayed thunder queue consumed by `MyApp` for `MusicWidget::playOneShot()` (`assets/weather/thunder.wav`). The sparse world-space surface-water GPU simulation, slope-aware retention/flux model, octree set-2 binding 6, SkyUniform tail and shader integration are specified in [`surface_water_thunderstorm.md`](surface_water_thunderstorm.md).


## Water rendering overhaul (water section)

`WeatherSystem::applyEnvOverrides()` (water-related overrides only) reads
`VULKAN_WATER_PROFILE`, `VULKAN_WATER_SUBPROFILE`, `VULKAN_WATER_SPECTRUM`,
`VULKAN_WATER_COMPONENTS`, `VULKAN_WATER_WAVE_HEIGHT` and
`VULKAN_WATER_FLOW_SPEED`, applying/clamping `WaterProfiles` to every water
layer, refreshing the seasonal water-tint base and calling `onWaterChanged`.
`SceneEnvironment` block format is now **version 10** (appended water profile
fields in `WaterSettings`); older v1..v9 documents decode prefix-compatibly into
default-initialized Custom/legacy water layers. Water-layer profiles, spectral
waves, shoreline physics, optics, foam, flow environments, the validation scene
and the headless water overrides are specified in
[`surface_water_thunderstorm.md`](surface_water_thunderstorm.md#water-rendering-overhaul-2026)
and `docs/water_rendering_overhaul.tex`.

## Weather capture overrides and cloud density support (validation fixes)

`WeatherSystem::write()` keeps the headless `VULKAN_CLOUD_COVERAGE` multiplier
authoritative after automatic climate/profile writes (the climate calendar
otherwise overwrites the scene's cloud coverage every frame with the monthly
profile value, making deterministic cloud captures nearly cloudless). In
`Clouds.glsl`, `cloudSlabDensityFromSdfLod()` combines the structural core-depth
ramp with a shallow support ramp (`smoothstep(0.0, 0.35, core)`) so the thin
Phase 1 hierarchical ellipsoids (vertical radii are a fraction of the slab
thickness) pass the coverage threshold across their occupied interiors while
retaining the core/periphery density variation and the strict inward-only SDF
support contract. The change is confined to camera-march density functions, so
the octree shading SPIR-V/Pipeline Cache remains byte-identical to the safe
RADV baseline.

GPU capture validation uses the flat `surface-water-weather.vkscene` with `VULKAN_NO_VEG/VULKAN_NO_TREES/VULKAN_NO_PLANTS/VULKAN_NO_VIDEO`; lab replay captures add `VULKAN_SIM_PAUSED=1` and `VULKAN_PRECIP=NoRain` for pixel-deterministic save/load comparisons. All Phase 1–7 scripts and `test_weather_water.sh` pass under Maximum with zero validation errors.
