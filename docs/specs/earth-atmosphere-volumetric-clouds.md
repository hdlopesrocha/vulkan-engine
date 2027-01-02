# Earth spherical atmosphere, volumetric clouds and continuous atmospheric entry

TASK 04 adds physically motivated Earth atmosphere and volumetric procedural
cloud rendering on top of the reusable planetary body, global Earth
representation, WeatherSystem/`.vkweather`, Animation Lab and solid-scope
renderer established by Tasks 01–03. Everything is evaluated procedurally
from scalar parameters; no global cloud volume, baked atmosphere cache or
generated Cloud/GPU asset is serialized or stored on disk.

## Ownership and reused systems

- **Earth domain** (`src/world/planetary/`):
  - `EarthWeatherState` (8 deterministic states: clear, thin, dense, storm,
    rain-bearing, haze, sunrise/sunset, night), `EarthWeatherProfile` (pure
    continuous modulation derived from one state or a fractional blend),
    `EarthAtmosphereOverrides` (Animation Lab/headless scalar parameters),
    `EarthCloudLayerParameters`, `EarthAtmosphereFrame` (renderer-ready POD
    built from live settings) and `EarthAtmosphereFrame::build...`
    (`buildEarthAtmosphereFrame`).
  - `EarthAtmosphereModel`: double-precision CPU spherical atmosphere model
    (Rayleigh, Mie, ozone absorption, visibility haze, exponential density by
    altitude, curved shells, view/sun optical depth, transmittance, single
    scattering and bounded multiple scattering). It is a test/diagnostic twin
    of `shaders/includes/weather/EarthAtmosphere.glsl`.
  - `EarthCloudModel`: deterministic CPU spherical cloud layer model (3D
    continuous noise on the sphere, layer profiles, weather modulation, Earth
    rotation transform, bounded optical depth/sun transmittance). Twin of
    `shaders/includes/weather/EarthClouds.glsl`.
- **Weather reuse**: the live `WeatherSystem` still owns season, preset,
  time-of-day, `.vkweather` climate profiles, deterministic simulation and
  `CloudSettings::dynamics`; `buildEarthAtmosphereFrame` reads those live
  `AtmosphereSettings`/`CloudSettings` values (including Rayleigh/Mie/ozone,
  visibility haze, quality, morphology and wind/time scaling) and applies
  `EarthWeatherProfile` + `EarthAtmosphereOverrides`. No second weather engine
  exists.
- **Rendering** (`src/render/passes/earth/`, `shaders/renderer/earth/`,
  `shaders/includes/weather/`): the existing `EarthGlobeRenderer` full-screen
  solid-scope pass is extended in place with sphere-shell atmosphere
  scattering, spherical volumetric cloud layers, coherent surface lighting and
  a procedural star/Moon space background. `EarthGlobeUniform` grows from
  432 B to 960 B (the original 432 B prefix is layout-identical); the map
  texture upload path, pipeline, solid depth scope and depth test remain.
- **Earth scene**: `EarthGlobalScene` keeps the Level-A global representation
  and zero chunk requirement; `VULKAN_EARTH_ZERO_TERRAIN=1` is an explicit
  capture/isolation option that suppresses octree refinement at every altitude
  to prove atmosphere/cloud independence from detailed chunk residency.
- **Animation Lab**: `EarthBodyReference` accepts an optional `atmosphere`
  block only when non-default; the registry/controller expose deterministic
  `earth.*` properties (atmosphere density, visibility, sun direction, cloud
  coverage/altitude/density, weather state, camera altitude).

## Spherical atmosphere model

Planet-centred radius `R = 6,371,000 m` (Earth body radius, overridable by the
frame builder), top altitude from `AtmosphereSettings::atmosphereThicknessKm`
(default 100 km). Planet-fixed ray geometry uses double-single (`hi/lo`)
camera-relative positions in the shader and double precision on the CPU so
orbital/near-surface path lengths stay stable; no astronomical coordinate is
sent to the GPU in float32.

Per-species density by altitude `h`:

- Rayleigh: `exp(-h / H_R)`, `H_R = AtmosphereSettings::atmosphereHeight`
  (default 8 km), coefficient `rayleigh * scatteringScale * densityScale`.
- Mie/aerosol: `exp(-h / H_M)`, `H_M = max(1200 m, 0.15 H_R)`, coefficient
  `mie * scatteringScale * aerosolDensity * densityScale`.
- Visibility haze: additional spectrally neutral aerosol extinction
  `0.09 * 3.912 / (visibilityKm * 1000) * densityScale * hazeScale`.
- Ozone absorption: Gaussian in altitude centred at 25 km with 15 km
  half-width; coefficient `(0.65, 1.0, 0.30) * 1.4e-6 * absorption *
  densityScale`.
- Extinction `sigma(h)` is the sum of the above; transmittance is
  `exp(-integral sigma ds)` evaluated along the clipped spherical-shell
  segment (clipped at the actual radial-graph Earth surface). View and sun
  transmittance use bounded deterministic samples with quadratic spacing
  near the densest end (sun) and closest-approach split sampling (view), which
  removes grazing-limb ring aliasing at fixed step budgets.
- Single scattering integrates the Rayleigh phase `(3/16pi)(1+mu^2)` and
  Henyey-Greenstein Mie phase with `mieAnisotropy`; multiple scattering is a
  bounded isotropic two-stream lift tied to view optical depth, sun elevation
  at the first atmosphere sample and `multiScattering`, multiplied by sun
  colour/intensity and `skyExposure`.
- Sun transmittance toward the sun is blocked by the solid planet (night side
  scattering vanishes); wavelength dependence produces blue zenith/limb and
  reddened low-sun transmittance. The model handles exterior orbital views
  (chord spectra/limb halo), interior views (sky scattering) and continuous
  camera crossing of the top shell.

## Volumetric procedural cloud system

Three concentric spherical shells at Earth body altitudes based on
`CloudSettings` low/mid/high base heights and thicknesses (defaults 2 km,
4.5 km, 9 km). For each layer along a view ray the exact shell interval is
resolved with double-single sphere roots (handling cameras outside, inside and
below the shell), clipped to the atmosphere/surface.

- **Planet-fixed spherical coordinates:** noise is sampled in 3D on the
  planet-fixed direction scaled by layer frequency, so there is no flat-plane
  projection, pole singularity or longitude seam. Earth rotation moves cloud
  fields because the field is anchored in planet-fixed space and the camera/
  sun frames rotate through the body orientation; wind/time advection is a
  deterministic rotation of the sample direction around the planet-fixed spin
  axis.
- **Layers and weather:** coverage/density/scale/wind multipliers come from
  `CloudSettings`; local modulation uses `CloudSettings::dynamics` (humidity,
  development, storm cell radius/centre, front line/strength, storminess) and
  `EarthWeatherProfile`. Low/mid/high morphology contributes vertical profile,
  edge erosion and internal density variation. Extinction is per-layer
  `extinctionPerMeter * layer.density` normalised density (`0.010/0.007/0.004`
  1/m base at sea-level density).
- **Progressive refinement:** `AtmosphereQuality` selects fixed step budgets
  and octave caps; camera closeness blends the noise frequency from large
  planetary weather systems (orbit) to finer meshes in the lower atmosphere.
  Primary cloud marching uses deterministic interleaved-gradient per-pixel
  jitter (fixed for a frame/pixel, no temporal history) and early termination
  at transmittance < 0.01. Light probes use a cheaper octave-capped density
  and fixed light steps.
- **Lighting:** cloud samples receive atmospheric sun transmittance,
  bounded layer self-shadow optical depth (`internalLightAttenuation`,
  `shadowStrength`), isotropic core + Henyey-Greenstein forward scattering
  (`sunForwardG`, `silverLining`), multiple-scattering/sky fill
  (`multipleScattering`, `ambientBoost`, `ambientSkyContribution`), cloud
  tint/exposure and a night fill. Surface shading is multiplied by cloud
  sun-shadow transmittance; clouds composite front-to-back over atmosphere and
  surface (`cloudColor + cloudT * (atmScatter + atmTrans * background)`).
- **Resources:** no 3D/volume textures, no baked cloud buffers/caches, no
  generated data; GPU memory is the existing 512x256 RGBA32F global map
  (2 MiB) plus three 960 B UBO slots (~2.8 KiB).

## Continuous entry, camera precision and view coherence

All transitions are functions of the physical camera position relative to the
Earth body (converted in double precision to camera-relative planet-fixed
coordinates; shader hi/lo split preserves sub-millimetre near-surface and
orbital precision). There is no scene-switch trigger, planet fade or camera
teleport. `EarthGlobe.frag` writes a far depth sentinel (just below 1.0 and
above the post-process sky threshold) so closer local octree terrain remains on
top, the legacy flat post atmosphere does not double-fog the sphere, and
complete Earth/atmosphere/cloud/space background is always produced even with
zero detailed terrain chunks.

Sun direction is transformed once from the scene light UBO to planet-fixed
space and shared by surface shading, atmospheric scattering, cloud lighting
and the apparent lunar disc; night-side atmosphere scattering and cloud
lighting vanish, while a faint night fill and star/Moon background remain.
Existing shadow maps/raymarched shadows are reused for local octree terrain; no
cascaded shadow maps are introduced.

## Animation Lab parameters and `.vkanim` compatibility

Registered deterministic properties:

| Property | Range | Meaning |
|---|---|---|
| `earth.atmosphere.density` | 0..4 | multiplier on spherical atmosphere extinction |
| `earth.atmosphere.visibilityKm` | 0.5..300 | visibility haze control |
| `earth.atmosphere.sunDirection` | unit vec3 | direction toward sun (applied to active directional light) |
| `earth.clouds.coverage` | 0..4 | coverage multiplier for the three cloud layers |
| `earth.clouds.altitudeMeters` | 0..30000 | low-layer base altitude above reference sphere |
| `earth.clouds.density` | 0..4 | cloud extinction multiplier |
| `earth.weather.state` | 0..7 | continuous state coordinate across the 8 Earth weather profiles |
| `earth.camera.altitudeMeters` | 0..40,000,000 | radial camera altitude above Earth radius |

`EarthBodyReference` optionally persists `atmosphere.{density, visibilityKm,
cloudCoverageScale, cloudAltitudeOffsetMeters, cloudDensityScale,
weatherState}` only when non-default; older documents without the block remain
readable and default documents serialize byte-identically. Generated cloud
volumes/caches/GPU buffers (`cloudVolume`, `cloudCache`, `atmosphereCache`,
`atmosphereLut`, `cloudBuffer`) are rejected on read. Same timestamp yields
the same parameters/frame hash/cloud field; direct seek equals sequential
fixed-step playback because no cloud/atmosphere state is accumulated.

## Performance budgets and limits

The pass is a single full-resolution analytic fragment pass with bounded fixed
steps; `AtmosphereQuality` selects budgets (Low/Medium/High/Ultra) and the
existing `AtmosphereSettings::quality` controls them. Medium defaults:
12 atmosphere view / 6 sun steps, cloud 8/6/5 steps (low/mid/high), 1 cloud
light step, 2-3 cloud noise octaves. Deterministic fixed-step marching is used
instead of temporal reprojection so seeking to any frame is exact; no
reduced-resolution cloud target is allocated (measured single-pass cost is
reported in the implementation report and evidence logs). Limits: the Earth
global map is a 512x256 procedural geography rather than measured data;
near-surface local octree terrain is still shaded by the existing octree pass
before the Earth pass (depth-tested, not composited into the Earth shaders),
so local chunks do not receive the spherical atmosphere fog; cloud lighting is
a bounded approximation (single scattering + two-stream multiple-scattering
fill), not full radiative transfer; cloud shapes are procedural noise rather
than physically simulated convection; the complete cinematic journey and final
botanical destination remain TASK 05/out of scope.

## Validation

- `scripts/test_earth_atmosphere_clouds.sh` builds/runs
  `tests/earth_atmosphere_clouds_test.cpp` (CPU; density by altitude,
  Rayleigh/Mie phase/coefficients, optical depth/transmittance/curvature,
  exterior/interior scattering, multiple scattering, boundary continuity,
  spherical cloud coordinates/layers/Earth rotation/wind determinism,
  8 weather states + WeatherSystem + `.vkweather` determinism, camera-relative
  precision/origin rebasing/1 cm preservation/zero-jump boundary, Animation Lab
  property registry, `.vkanim` round-trip/rejection/seek-vs-playback) and
  compiles/validates `EarthGlobe.frag` with `glslc`/`spirv-val`.
- `scripts/capture_earth_atmosphere_clouds.sh` records Maximum-quality
  (`VULKAN_GRAPHICS_QUALITY=maximum`) 1280x720 journey stages (`orbit`, `space`,
  `limb`, `upper`, `entry`, `clouds`, `descent`, `surface`) and weather states
  (`clear`, `thin`, `dense`, `storm`, `rain`, `haze`, `sunrise`, `night`) under
  `logs/earth-atmosphere-volumetric-clouds/`, rejecting validation errors,
  checking resolution and asserting zero terrain chunks for orbit/space.
- Regression suites: `scripts/test_earth_global.sh`,
  `scripts/test_planetary_atmosphere.sh`, cloud lighting/morphology/evolution
  scripts and Animation/Weather tests.
- Implementation report:
  `docs/reports/earth_atmosphere_volumetric_clouds_implementation.tex`; PDF in
  `logs/reports/earth-atmosphere-volumetric-clouds/`.
