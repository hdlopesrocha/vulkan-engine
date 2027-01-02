# `shaders/includes/weather/`

The complete weather and environment shader library: the shared sky/atmosphere
model, clouds, stars and celestial sphere, the switchable IFS/procedural aurora
curtains, the wind field that drives clouds, vegetation and water, the Gerstner
water surface, the procedural ground flying-dust volume, the dynamic
ground-snow layer, and the atmospheric Moon appearance/halo helpers. The CPU authoring blocks live in
[`src/world/weather/`](../../../weather/) and are uploaded through the canonical
`SkyUniform` block (set 0 binding 6) and the shared `WindFieldBlock` (set 0
binding 27).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SkyView.glsl` | Pulls the canonical `SkyUniform` type for stages that read the sky block (set 0 binding 6). Include `SceneBindings.glsl` (and the matching `shaders/ubo/` block) first. |
| `MoonAtmosphere.glsl` | Moon atmospheric helpers: Kasten–Young airmass, per-channel celestial transmittance reusing the scene atmosphere/haze block, atmospheric haze metric and the analytic forward-scattering `celestialMoonHalo()` around the apparent Moon (no bindings/render pass; requires `sky`). |
| `Atmosphere.glsl` | Exponential height fog, aerial perspective, Rayleigh/Mie in-scatter (plus Phase 9 ozone/Chappuis absorption in `atmosphereSunTransmittance`/`atmosphereViewOpticalDepth`), sun transmittance, `atmosphereLunarScatter()` Moon single-scatter term and the `applyAtmosphere()` entry used by the composite and shading paths. |
| `PlanetaryAtmosphere.glsl` | Phase 4 planet-scale geometry/space helpers: camera-local spherical frame, ray-sphere intersections against ground and top shell, six-sample exponential density column, view transmittance/presence, horizon dip, planet surface colour and debug views (boundary, transmittance, horizon geometry, space blend). Requires `sky`, `Atmosphere.glsl` and `AtmosphereLut.glsl`; used by the sky and equirect shaders. |
| `EarthAtmosphere.glsl` | TASK 04 spherical Earth atmosphere for the planetary globe pass: double-single sphere intersection/helpers, exponential Rayleigh/Mie/ozone/haze density, curved-shell optical depth/transmittance, quadratic-spaced sun transmittance, closest-approach adaptive view scattering, Rayleigh/Mie phase functions and bounded multiple-scattering lift; pure functions with explicit parameters, CPU twin `EarthAtmosphereModel`. |
| `EarthClouds.glsl` | TASK 04 spherical layered procedural clouds for the planetary globe pass: shell interval helper, planet-fixed 3D fBm noise with camera-closeness/graze LOD, weather dynamics modulation, analytic/optional-sample self-shadow, atmospheric sun transmittance, multiple-scattering/ambient lighting, deterministic interleaved jitter and early termination; no textures/caches, CPU twin `EarthCloudModel`. |
| `AtmosphereLut.glsl` | Phase 9/4 physical sky/sun/LUT helpers (scene set bindings 49/50; dynamic top altitude from `sky.atmospherePlanet.z`): `atmosphereLutTransmittance`, `atmospherePhysicalSky`, `atmosphereLutSunTransmittance`, `atmosphereSunAttenuation`, `atmosphereAmbientTint`, `atmosphereSkyEnvironment` and `atmosphereSunDisc`. Returns unit/legacy gradient when atmosphere is off or `atmosphereModel.x < 0.5`; CPU twin `src/world/weather/AtmosphereLut`. Requires the canonical `sky` block. |
| `AtmosphereCheap.glsl` | RADV-sensitive water-only analytic twin of the `AtmosphereLut.glsl` entry points (`atmosphereSunAttenuation`, `atmosphereAmbientTint`, `atmosphereSkyEnvironment`) with identical function names/contracts, same Rayleigh/Mie/ozone coefficients and day/night behaviour but no `sampler3D` LUT; used by the `OCTREE_WATER_ONLY_SHADE` water reflection/refraction/shading paths. |
| `TerrainFog.glsl` | Phase 9 terrain-aware local/valley fog for the post composite (binding 44 `atmosphereFogMapTex`): 64×64 RGBA map sample by world XZ, bounded quality-scaled (1..6 taps) optical-depth integration through an exponential layer above sampled terrain height, shared-wind pattern drift, precipitation/cold/humidity modulation and `applyTerrainFog()` reusing `atmosphereInscatter()`. No-op without a valid map. |
| `MediumIntegration.glsl` | Adaptive bounded-medium integration for the post composite (unified ray transport bit 1): splits the view segment at equal analytic optical-depth quantiles (bounded by the runtime segment budget 2..16), integrates existing `Atmosphere.glsl` extinction + `atmosphereInscatter()` front-to-back with per-segment patchiness/cloud-shadow transmittance, and early-terminates on remaining transmittance. Pure reuse of existing weather fields; no new bindings or terrain traversal. |
| `AtmosphericSdf.glsl` | "Atmospheric SDF" weather mode: raymarches repetitions of any brush SDF primitive with configurable positioning (Fibonacci golden-ratio, procedural blue-noise IGN, or normalized/phase-offset Perlin FBM), optional cell-space repetition mask (Disabled / Perlin FBM / Ridged Perlin) that gates and scales cells into blobs, optional wind-driven position motion (shared `windSVF`) and per-cell organic tumbling rotation, using the shared `../brush/BrushSdfPrimitives.glsl`, `../noise/Perlin.glsl`, `WindField.glsl` and `Gerstner.glsl`; shades each hit as a scene material (Solid, selected by brush index) or a water surface (Water, selected water-palette layer), receiving the derived Moonlight alongside scene lights, with infinite repetition or deterministic distance fading; `raymarchAtmosphericSdf()` returns rgb + alpha for the post-process composite. Driven by the `sky.atmSdf*` fields; requires the post-process surface bindings 34..41. |
| `Clouds.glsl` | Three-tier SDF volumetric clouds (low cumulus/towering cumulus/cumulonimbus/stratus, mid stratocumulus/altocumulus, high cirrus): per-tier morphology profiles (`SkyUniform` `*Morphology`/`*MorphologyDetail`), hierarchical conservative SDF clusters (clipped base mass, profile growth lobes/towers, anchored secondary protrusions, cumulonimbus wind-aligned anvil) using a cloud-local world-metre smooth union and conservative `(length(q/r)-1)*min(r)` ellipsoid bound, squared-distance cell culling, inward-only edge erosion, core/periphery density hierarchy with profile vertical profiles, conservative SDF empty-space skipping (no forced minimum jump), slab density, cheap shadow field and `cloudShadowAt()` queries. Receives directional Moonlight (`sky.moonLightColor`/phase) plus a lunar reflection approximation; final radiance uses `sky.cloudTint`. Phase 9 cheap cloud-shadow path includes mid/high tiers for `atmosphereQuality >= 1`. Debug modes 1–10 preserved; modes 11–15 add morphology components, profile identity, continuous SDF distance, density structure and SDF/density consistency. Phase 2: energy-conserving optical-depth integration with shared `CLOUD_EXTINCTION = 0.012`, slab-exit bounded directional light march with SDF empty-space skips/early termination, `CloudLightSample` shared lighting helper, HG phase with profile scaling, two-exponential multiple-scattering diffusion, height/sky ambient with atmosphere tint, structural silver lining from SDF thinness and sunlight transmittance, Moonlight via the same framework, localized density-aware lightning, LUT-guarded atmospheric sun transmittance; debug modes 16–23 expose optical depth, direct, multiple scatter, ambient, phase, silver, Moon/lightning and combined light source. Phase 3: `cloudWeatherMods(xz, tier)` evaluates a world-space-km weather field (wind-advected regional noise, moving front band + clearing behind, Gaussian storm cell) from `sky.cloudDynamicsA..F` and modulates effective coverage, vertical growth, anvil development, density and erosion consistently in SDF, density, cheap density and shadow fields. |
| `Stars.glsl` | Direction-space star field (`starField`), so stars stay pinned to the celestial sphere while the camera moves. |
| `CelestialSphere.glsl` | Real Milky Way panorama plus a physically lit Moon: galactic-to-world rotation, physical view direction for stars/Milky Way, refraction-lifted apparent Moon direction and artistic magnification/vertical compression from `SkyUniform`, airmass/transmittance, real lunar albedo/normal/packed-surface maps (bindings 30/31/32) with a procedural fallback, and `celestialMoonBoundaryDebug()` for physical-vs-apparent rings. |
| `AuroraIfs.glsl` | Shared IFS description for the aurora compute passes and sky sampler after Inigo Quilez's IFS-fractal article: domain constants (`AURORA_EXTENT`, `AURORA_AZ_SPAN`, `AURORA_EL_SPAN`, `AURORA_EL_CENTER`, `AURORA_LAYERS`, `AURORA_MAX_ITERATIONS`, `AURORA_CHAINS = 4`; duplicated in `SkyRenderer.cpp`), four affine contractions scaled so `sum |det A| ≈ 0.4991 < 1`, `auroraIfsMap`, determinant-weighted `auroraIfsPick`, `auroraIfsTwist`, base-4 `auroraIfsAddress` and `auroraIfsRand`. Pulls `noise/Perlin.glsl` for the PCG hash. |
| `Aurora.glsl` | Switchable aurora dispatcher (`auroraRadiance()`), selected by numeric `sky.auroraType`: type 0 samples the 3-layer `RGBA32F` aurora texture array at set 0 binding 33 (`skyAuroraTex`, layer `sky.auroraFrame`) and turns its density/address texels into radiance; types 1..4 dispatch to the procedural functions in `AuroraVariants.glsl`. Shared early-outs, horizon/top fades, intensity and night mask apply to every type; invalid types fall back to 0 (IFS). The texture is written each frame by the compute passes in [`../../computation/weather/`](../../computation/weather/README.md). |
| `AuroraVariants.glsl` | Procedural aurora variants 1..4 called by `Aurora.glsl`: `auroraRidgedNoise()` (ridged-fBm vertical curtains/rays with sharp crests), `auroraPlasmaCurtain()` (layered sine plasma ribbons with vertical curtain ribs and colour banding), `auroraPlasmaVortex()` (swirling spiral arms + ring around the upper sky), and `auroraVerticalVolumetric()` (12-step ray-marched vertical-curtain volume accumulating emission with transmittance). Pure sky-fragment direction/time functions with no bindings or textures; all consume the shared `sky.aurora*` controls (`auroraIterations` is IFS-only). |
| `Snow.glsl` | Dynamic ground snow: altitude/lapse temperature, organic temperature noise, slope gating, SDF height, base/field normal correction, coverage for albedo, and `snowWetness()` melt-crust shading response (derived from the same temperature/slope/noise model; geometry and Lipschitz bounds unchanged). |
| `Foliage.glsl` | Seasonal foliage tint shared by grass blades/impostors, solid `MaterialKind::Foliage` surfaces and tree impostors. |
| `WindField.glsl` | Shared wind-field sampling contract (set 0 binding 27): `windFbm3`, `windAmbient`, `tornadoVelocity`, `windSVF`. Declares the `WindFieldBlock`; requires `Perlin.glsl` first. Consumed by the vegetation vertex shader, clouds, SDF smoke, octree water composition, post-process and the wind particle/isosurface passes. |
| `SurfaceWaterCommon.glsl` | std430 word-layout contract for the sparse surface-water SSBO (params/tiles/cells), compute bindings 0..3/10 and fragment set-2 binding 6, tile/cell lookup, rain count and deterministic hash helpers. |
| `SurfaceWater.glsl` | Fragment helpers: `surfaceWaterSample()` bilinear tagged cell lookup, `sampleSurfaceWaterShading()` wetness/puddle coverage/ripple normal and `waterLayerRainRipple()` for existing water layers. |
| `Lightning.glsl` | Shared lightning environment helpers: `lightningFlashAmount/Color/Direction`, `lightningSkyRadiance`, `lightningSurfaceLighting`, `lightningWaterSpecular`. |
| `Dust.glsl` | Procedural ground flying-dust volumetric raymarch (no particle simulation): animated domain warp (`dustDomainWarp`) plus combined 3D value-noise FBM/turbulence in a ground slab, driven by the shared `windSVF` velocity and host-integrated `sky.dustWind` drift and lit by the derived physical Moonlight. `raymarchGroundDust()` returns premultiplied radiance + opacity for the post-process composite. Fragment-only (uses `gl_FragCoord` for dither). Requires `sky` and `windField` (set 0 binding 27). |
| `Gerstner.glsl` | Water wave field: legacy single Gerstner train plus the multi-band analytic spectral system (up to 4 independent `WaterWaveBand`s, Pierson-Moskowitz/JONSWAP/Phillips envelope weighting, directional-spread side lobes, wave groups, deterministic phase warp, cross-swell, shoreline shoaling/refraction/breaking). Returns `WaterWaveField` (height, exact inverse-transpose Jacobian gradient, horizontal displacement, crest/slope, breaking/steepness/foam probability) plus the updated `waterRippleNormal()` (FBM + finest band, ripple scale/intensity/quality octaves). |
| `WaterShoreline.glsl` | Shoreline physics helpers: `WaterShoreState`, continuous depth zones, Green's-law-like shoaling, refraction toward the shore direction (optional depth gradient), breaking/curl, swash run-up/backwash phase with secondary-wave irregularity. |
| `WaterOptics.glsl` | Optics helpers: effective absorption + turbidity/suspended-particle extinction, visibility-limited Beer-Lambert transmittance, depth-dependent shallow/deep/sediment column shade, F0 Fresnel/reflection mix, roughness/Distance-LOD micro-normals, inverse-Jacobian caustic focusing/irradiance and deterministic sun glitter. |
| `WaterEnvironment.glsl` | Shared environment sample: `windSVF` wind speed/direction, live `sky.precipitationFx.x` rain, storm/whitecap response, flow/terrain-derived current direction, deterministic rain-ring/rain-chop gradient, localized flow/obstacle chop gradient and waterfall sheet foam. No independent clock. |
| `WaterFoam.glsl` | Water realism/foam helpers: flow-advected breakup noise, open-water wind whitecaps, breaking/curling crest whitewater, shoreline run-up/backwash contact and trailing wet-sand foam, localized flow/rapids/waterfall/obstacle turbulence foam, rain splash foam, foam radiance, HG phase and single-scattering volumetric in-scatter. Consumes `WaterShoreline.glsl` and `sky.precipitationFx` (rain); legacy Custom defaults reproduce the previous crest/contact foam. |

## Sky and atmosphere model

The same analytic functions drive the on-screen sky, the equirectangular
reflection probe, the post-process composite and the fog/scattering applied by
terrain, vegetation and water, so the horizon always agrees between geometry,
sky and reflections.

Consumers: [`renderer/sky/SkyRenderer.frag`](../../renderer/sky/SkyRenderer.frag),
[`renderer/sky/SkyRendererEquirect.frag`](../../renderer/sky/SkyRendererEquirect.frag),
[`renderer/post/PostProcessRenderer.frag`](../../renderer/post/PostProcessRenderer.frag)
and the solid/vegetation/octree shading paths. The aurora is sampled only by
the two sky shaders, from [`Aurora.glsl`](Aurora.glsl); type 0's IFS density
field is generated by [`computation/weather/`](../../computation/weather/README.md),
while types 1..4 are evaluated procedurally in
[`AuroraVariants.glsl`](AuroraVariants.glsl).

`Stars.glsl` and `CelestialSphere.glsl` exist so the sky dome and the reflection
probe place a star at the same direction; do not hash screen-space positions for
celestial features. All sky parameters arrive in the shared `SkyUniform` block;
the type is declared in [`../../ubo/SkyUniform.glsl`](../../ubo/SkyUniform.glsl)
and mirrored by `src/render/gpu/ubo/SkyUniform.hpp`. Model and parameter details:
[`docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex`](../../../docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex) and
[`docs/specs/celestial-sky.md`](../../../docs/specs/celestial-sky.md).

## Physical atmosphere LUTs and terrain fog (Phase 9)

`AtmosphereLut.glsl` is the shader half of the CPU-baked LUTs (`AtmosphereLut`):
64×32 RGBA32F transmittance at scene set binding 49 and 32×24×24 RGBA32F
sky-view LUT at binding 50. The physical model (`sky.atmosphereModel.x >= 0.5`
with `atmosphereEnabled`) uses `atmospherePhysicalSky()` for the sky radiance,
`atmosphereSunDisc()` for the limb-darkened sun disc with LUT extinction,
`atmosphereSunAttenuation()` for direct-sun extinction on lighting
(`atmosphereLighting.x` strength) and `atmosphereAmbientTint()` for the
analytic ambient sky tint (`atmosphereLighting.y` strength); `atmosphereSkyEnvironment()`
returns the shared sky/reflection environment (physical LUT or legacy
horizon/zenith gradient). The RADV-sensitive water-only octree pipeline
(`OCTREE_WATER_ONLY_SHADE`) includes `AtmosphereCheap.glsl` instead, which
provides the same three function names with analytic Rayleigh/Mie/ozone
coefficients and no `sampler3D` call graph. `TerrainFog.glsl` (post binding 44)
samples the 64×64 climate-derived terrain/fog-potential map and adds a bounded
terrain-hugging fog layer on top of global fog; `atmosphereFogMap.x < 0.5` or a
zero density leaves the legacy path unchanged.

## Atmospheric SDF weather mode

`AtmosphericSdf.glsl` renders a field of repeated brush SDF shapes in the final
post composite (before atmosphere/fog). It includes
[`../brush/BrushSdfPrimitives.glsl`](../brush/BrushSdfPrimitives.glsl) directly
so the shapes are the same definitions used by the brush preview and
octree/brush field, without pulling the brush UBO descriptor set, and includes
[`../noise/Perlin.glsl`](../noise/Perlin.glsl) for the Perlin FBM positioning
mode. Placement is a world-space cell lattice with configurable positioning:
lattice cells of size `spacing` each place one repetition center at
`(vec3(c) + cellOffset(c) * jitter) * spacing`, where `cellOffset(c)` is in
`[-1, 1]^3` and is selected by `positionMode`:

- `0` (default) Fibonacci/golden-ratio sequence:
  `fract(fi * (0.61803398875, 0.75487766625, 0.56984029099)) * 2 - 1`, with
  `fi = c.x + 57*c.y + 113*c.z + seed`.
- `1` procedural blue-noise offsets from interleaved gradient noise (IGN)
  projections of the cell lattice: three rotated/projected 2D IGN planes (one
  per axis), offset by `seed` and channel; no texture lookup. IGN is
  `fract(52.9829189 * fract(dot(uv, vec2(0.06711056, 0.00583715))))`.
- `2` Perlin FBM 3D offsets: three decorrelated scalar `fbm(q, fbmOctaves,
  0.5, 2.0)` fields sampled at `q = vec3(c) * fbmFrequency + phase + seedOffsets`,
  normalized by 5× and clamped to `[-1, 1]^3`; `fbmFrequency` is the cell-space
  frequency (clamped 0.01..8). The fixed non-integer phase avoids sampling the
  Perlin lattice exactly when the frequency is an integer and seed is 0 (where
  the noise is zero), and the 5× normalization maps the roughly [-0.2, 0.2]
  fBm output onto the full jitter range so shapes spread across cells instead
  of clustering near their lattice anchors. The phase also fixes the
  corresponding phase in `atmosphericSdfFbmOffset`.

All modes produce offsets in `[-1, 1]^3 * jitter`; `jitter` is the offset
amplitude in cell units for every mode, clamped to `<= 0.25`, so centers stay
within ±0.25 cell and the 2x2x2 cells around the floor cell are the candidate
neighborhood for the ray point. `seed` is the per-mode sequence/noise offset.

### Atmospheric SDF mask

`sky.atmSdfMask` / `sky.atmSdfMaskParams` add an optional cell-space repetition
mask. Mode `0` is disabled (all cells at full scale, one uniform compare); mode
`1` is Perlin FBM coverage and mode `2` is ridged Perlin coverage
(`(1 - |perlin|)^2` folded octaves). Coverage is evaluated once per candidate
cell from `vec3(cell) * maskFrequency + phase + domainOffset + seedOffset`,
remapped to `[0, 1]`, and gates/scales that repetition:

- cells with coverage below `maskThreshold` are skipped;
- surviving cells multiply the shape scale by `mix(maskMinScale, 1.0,
  smoothstep(maskThreshold, 1.0, coverage))`, so shapes shrink to the edge
  multiplier at the blob boundary and reach full scale in the core.

Because the mask only shrinks shapes, the conservative `boundRadius` pruning is
unchanged. Enabling a mask adds one scalar mask noise evaluation per candidate
cell per ray-march step; disabled mode adds no noise work.

Two optional motion toggles (`sky.atmSdfMotion`, both disabled by default) add
time-varying cell motion without breaking that coverage:

- **Wind-driven positions** (`atmSdfMotion.x`): each candidate cell samples
  the shared wind field `windSVF(vec3(cell) * spacing, time)` (ambient
  vector-valued 3D Perlin fBm plus active Rankine tornadoes; no authored mean
  flow, so the local vector is the wind direction) and blends its offset:
  `offset' = offset * (1 - 0.5 * windMix) + normalize(wind) * jitter * 0.5 *
  windMix`, with `windMix = clamp(length(wind) / 8, 0, 1)`. Per-axis magnitude
  stays `<= jitter <= 0.25`, so cell centers drift with the evolving wind while
  remaining inside the 2x2x2 neighborhood.
- **Organic rotation** (`atmSdfMotion.y`): instead of the uniform world-Y spin,
  each repetition composes the authored base rotation with a per-cell
  smooth-tumbling quaternion from `atmosphericSdfOrganicQuat`: three
  single-octave `perlinNoise3D` axis taps at the cell coordinate drifting with
  `time * 0.15`, a deterministic per-cell phase and rate from `hash33`, and
  angular speed `rotationSpeed` when non-zero (otherwise an intrinsic
  0.5 rad/s). Both toggles are off by default and add cost only when enabled:
  one `windSVF` sample or three Perlin taps per candidate cell per ray-march
  step.

Infinite mode keeps every cell; distance-fade mode fades each cell by camera
distance between `fadeStart` and `fadeEnd`, skipping it when a cheap
deterministic per-cell priority hash exceeds the density. The marcher uses
the conservative 0.7 SDF step factor, a four-tap tetrahedral gradient normal
and a surface shading pass selected by `sky.atmSdfMotion.z`:

- **Solid** (`0`) uses the scene material/brush index `sky.atmSdfMotion.w` to
  sample the triplanar albedo/normal/roughness/AO arrays (the resource copies
  the post pass binds at set 0 bindings 34..41), applies the material ambient/
  specular/roughness/AO factors and the scene's directional/point lights from
  `UniformObject`, adds the procedural sky reflection and an emission/rim
  term. No SDF shadow/displacement march is performed (the atmospheric field
  has no octree acceleration structure).
- **Water** (`1`) selects `waterParams[brushIndex]` when that water-palette
  layer exists (else layer 0), applies its reflection strength/Fresnel/tint/
  absorption to the procedural sky and the already-composited background
  colour, perturbs the normal with the wind-driven `waterRippleNormal()` and
  adds the water specular highlight.

The entry returns alpha 0 when disabled (`sky.atmSdfMode.x < 0.5`) or on a
miss; consumers composite `mix(finalColor, rgb, a)`.

Field controls (`SkyUniform`, set 0 binding 6 / post binding 21;
`src/world/weather/AtmosphericSdfSettings`): `atmSdfMode` (enabled, infiniteRepetition,
sdfType 0..12, steps 16..128), `atmSdfLayout` (spacing, jitter, maxDistance,
fadeStart), `atmSdfMaterial` (fadeEnd, opacity, emission, roughness),
`atmSdfColor` (colour, boundRadius), `atmSdfScale` (shapeScale, rotationSpeed
rad/s world-Y spin / organic per-cell tumble rate), `atmSdfRotation` (xyzw
quaternion from authored yaw/pitch/roll), `atmSdfPrimitive0/1` (brush params
packed per `sdfType` like `BrushSdfRenderer::updateParams`), `atmSdfExtras`
(x seed, y positionMode 0 Fibonacci / 1 blue noise / 2 Perlin FBM,
z fbmFrequency 0.01..8, w fbmOctaves 1..8) and `atmSdfMotion` (x
windDrivenPositions, y organicRotation, z surfaceMode 0 solid / 1 water,
w brushIndex 0..255), `atmSdfMask` (x maskMode 0 disabled / 1 Perlin FBM /
2 ridged Perlin, y maskFrequency cell units, z maskOctaves, w maskThreshold
0..1) and `atmSdfMaskParams` (x maskMinScale 0.05..1, yzw reserved 0).

Documented approximations and limitations:

- `sdfType` 10 (SVG extrusion) is CPU-only; like the brush preview this mode
  renders the tapered-capsule fallback from the packed primitive parameters.
- The sphere bound (`boundRadius`) is a conservative world bound of one
  transformed primitive used to prune cell evaluation; a radius smaller than
  the true shape can clip shapes. Because the field only visits the 2x2x2
  candidate cells, a shape whose bound radius exceeds about half the spacing
  can spill outside that neighborhood and be clipped there; keep `spacing`
  comfortably larger than the shape bound radius.
- Jitter `<= 0.25` is what keeps the offset centers covered by the 2x2x2 cell
  neighborhood for all three positioning modes; the shader clamps it to that
  range.
- Perlin FBM positioning is expensive: it evaluates 3 scalar fBm fields per
  candidate cell per ray-march step, and octaves scale the cost. Lower
  `steps`/octaves if the frame budget is tight; Fibonacci and blue-noise modes
  are pure arithmetic. Wind-driven positions add one `windSVF` sample and
  organic rotation three single-octave Perlin taps per candidate cell per step
  when those toggles are enabled; both are off by default.
- Blue-noise mode is a procedural blue-noise-like IGN hash, not a precomputed
  blue-noise texture.
- The 0.7 step factor and fixed step budget trade some thin-shape accuracy for
  bounded cost.

## Ground flying dust

`Dust.glsl` adds a procedural flying-dust volumetric layer above the ground,
composited by the post-process pass as step 7.7 between the tree-emitter halo
(step 7.6) and the atmosphere/fog step 8, so fog applies to the dust too. It
simulates no particles: every sample is a pure function of world position and
the shared clocks, evaluated along the view ray.

- **Shape:** a horizontal slab `[baseHeight, baseHeight + height]` with
  `base = sky.dustMode.w` and `height = max(sky.dustShape.x, 0.1)` metres. The
  ray/slab intersection handles horizontal rays inside the slab, clamps the
  entry to `t >= 0` and the exit to `min(maxT, sky.dustMode.z)`, and returns
  zero on a miss or empty interval.
- **Shared wind:** the shared wind field is sampled once per ray at a probe
  inside the slab (`t0 + min(t1 - t0, height) * 0.25`, y clamped inside the
  layer) with `windSVF(probe, windTime)` (m/s). `windSpeed` and
  `sky.dustWarp.z` (windResponse, clamped 0..4) modulate lift/density through
  `windGain = mix(0.2, 1.0, smoothstep(0, 1, clamp(windSpeed * windResponse *
  0.12, 0, 1)))`: calm air keeps faint ground dust, strong wind and tornadoes
  lift more. The local direction (`windDir`, fallback `(1, 0, 0.15)`) stretches
  the noise domain along the flow into wind-aligned streaks.
- **Advection and warp:** `sky.dustWind.xy` is the host-integrated shared-wind
  drift in metres; the noise domain is `q = (p.x - drift.x, p.y - base,
  p.z - drift.y) * noiseScale` (`noiseScale = sky.dustShape.z`, 1/m), stretched
  along `windDir`, then warped by `dustDomainWarp(q, windTime * max(speed, 0),
  sky.dustWarp.x)`. `dustDomainWarp` uses three decorrelated, time-scrolled
  `sdfNoise` samples (zero samples when the warp amount is 0).
- **Noise:** one octave loop evaluates a single `sdfNoise` per octave (budget
  `octaves = clamp(int(sky.dustShape.w + 0.5), 1, 6)`) and accumulates both
  signed FBM (`n * amp`) and turbulence (`abs(n) * amp`), normalized and mixed
  by `sky.dustWarp.y`. Coverage is `smoothstep(1 - coverage * 0.9, 1 -
  coverage * 0.9 + 0.35, field)` with `coverage = clamp(sky.dustShape.y, 0, 1)`.
  The vertical profile `smoothstep(0, 0.08, h) * pow(max(1 - h, 0), 1.35)`
  keeps density near the ground with a soft ground fade and a top fade to 0 at
  `h = 1`.
- **March and budget:** front-to-back over `steps = clamp(int(sky.dustMode.y +
  0.5), 8, 64)` with a `gl_FragCoord` hash dither on the start offset, a
  transmittance early-out at 0.02, and `dt = (t1 - t0) / steps`. Extinction is
  `sigma = shape * heightProfile * windGain * density * 0.6` (1/m; default
  density 0.35 gives up to 0.21 1/m) and `sigma * dt` is integrated as
  `a = 1 - exp(-sigma * dt)`. The returned `vec4(accum, 1 - trans)` is
  premultiplied, composited as `finalColor = finalColor * (1 - dust.a) +
  dust.rgb`. Disabled mode costs one `sky.dustMode.x` compare in the consumer
  plus an early-out.
- **Lighting:** ambient mixes the sampled sky colour with a neutral dark
  ambient and keeps a floor scaled by `dayFactor` so dust stays readable at
  night; a sun forward-scattering lobe (`0.45 + 0.55 * pow(max(dot(dir, sun),
  0), 4)`) scales with day. `sky.dustColor.rgb` and `sky.dustMaterial.y`
  (brightness) tint and scale the result.
- **Limitations:** fragment-stage only (`gl_FragCoord` dither); the cost per
  pixel is `steps * (3 * warpSamples + octaves)` `sdfNoise` evaluations plus
  one `windSVF` call per ray, default `steps = 20` and `octaves = 3-4`; lower
  the budgets when the frame time is tight. The single wind probe per ray means
  wind variation across the ray is represented by one local direction/speed
  rather than integrated per step.

## Wind field

The wind field is the single wind source for clouds, vegetation, SDF smoke,
water and the wind passes. It is a pure function of position and the caller's
clock; nothing authors a separate direction. `Clouds.glsl` includes
`WindField.glsl` itself and samples `windSVF()` for its drift, and `Gerstner.glsl`
evaluates caller-supplied, wind-blended wave direction/amplitude. The block
layout is documented in [`../../ubo/WindField.glsl`](../../ubo/WindField.glsl)
and mirrored by `src/render/gpu/ubo/WindField.hpp`.

## Water surface

`Gerstner.glsl` is the analytic wave field used by the water surface: the
wind-driven directional swell with crest sharpening, the horizontal pinch, the
exact analytic normal of the displaced surface, the shore swell profile and a
per-pixel fBm ripple normal. The shared wind field supplies direction and
amplitude; this file evaluates the resulting geometry only.

- Consumer: [`octree/RaymarchPrelude.glsl`](../octree/RaymarchPrelude.glsl) for the water surface composed by the octree raymarcher; the result type is [`../../types/WaterWaveField.glsl`](../../types/WaterWaveField.glsl).
- The train generates no foam: `foam` and `contact` are returned as 0 and the comment states that wind/pressure growth is the caller's responsibility. Do not document or use them as produced here.
- Parameters are read through the named view of the packed water material ([`../../types/WaterParamsNamed.glsl`](../../types/WaterParamsNamed.glsl), CPU twin `src/render/gpu/ssbo/WaterParams.hpp`); fields ending in `Scale` are 1/period and are converted at the upload boundary.
- The normal comes from the inverse-transpose Jacobian of the Gerstner sum, not finite differences, and `waterRippleNormal()` builds its tangent frame from the undisplaced base normal so the raster and raymarched water paths match.
- `WaterFoam.glsl` combines legacy Custom near-shore crest/contact foam with profile-driven open-water whitecaps (`foamWhitecap*`, wind response), breaking whitewater (`foamBreakingStrength` + `WaterShoreState.breaking`), run-up/backwash contact and wet-sand foam (`shoreRunupHeight`/`shoreBackwashStrength`/`shoreWetSandFoam`), flow/turbulence/obstacle foam (`flowMode`/`flowTurbulence`/`flowObstacleInteraction`/`foamTurbulenceStrength`/`foamSplashStrength`) and rain splash (`sky.precipitationFx.x`, `rainSplashStrength`). Depth still comes from the refracted water-column depth; no extra depth ray is launched. Existing debug IDs 33 (`WaterContact`), 35 (`WaterFoamMask`) and 37 (`ShoreDirection`) are dispatched by the water shading body. `WaterEnvironment.glsl`, `WaterShoreline.glsl` and `WaterOptics.glsl` require `SceneBindings.glsl`/`sky` to be included first (the water raymarch prelude does this); `Gerstner.glsl`/`WaterShoreline.glsl`/`WaterOptics.glsl` alone only need `WaterParamsNamed.glsl` (+ `Perlin`/`Perlin2D`).

## Aurora

The aurora supports selectable pattern types via `sky.auroraType`, dispatched
in [`Aurora.glsl`](Aurora.glsl) by numeric `int(sky.auroraType + 0.5)` with any
invalid value falling back to 0 (IFS):

- `0` **Ifs** ("IFS Fractal"): Inigo Quilez's IFS-fractal technique as a real
  accumulated density field. [`computation/weather/AuroraAccumulate.comp`](../../computation/weather/AuroraAccumulate.comp)
  runs a deterministic chaos game over four affine contractions with 4
  coincident sample chains per bin (262144 threads at 256x256) and bins every
  orbit point into a density/address grid;
  [`computation/weather/AuroraResolve.comp`](../../computation/weather/AuroraResolve.comp)
  normalises the bins by `samples * AURORA_CHAINS` (where `samples =
  max(iterations - burnIn, 1)`), blends a 3x3 separable Gaussian `[1, 2, 1] /
  4` density smoothing (`0.4 * rawCenter + 0.6 * smoothed`) before
  coverage/sqrt shaping, applies a 5x5 separable Gaussian glow `[0.0625, 0.25,
  0.375, 0.25, 0.0625]` and writes a 256x256 3-layer `RGBA32F` texture array.
  `Aurora.glsl` maps view direction to the texture patch and samples that array.
- `1` **RidgedNoise** ("Ridged Noise"): procedural elongated vertical
  ridged-fBm curtains/rays with sharp bright crests (4-octave curtain sheet +
  2-octave high-horizontal-frequency ray field, two Perlin domain-warp taps
  widened by twist), coloured low/green to high/violet by crest address and
  elevation.
- `2` **Plasma** ("Plasma Curtain"): layered sine plasma ribbons from a
  domain-warped pair of cross-flowing sine fields, sharpened smoothstep
  ribbons, visible vertical curtain ribs (`pow(sin, 3)` striations) and
  ribbon/elevation colour banding.
- `3` **PlasmaVortex** ("Plasma Vortex"): world-anchored forward/upper-sky
  vortex projected onto a tangent plane around `normalize(0, 0.42, -1)`: a
  2-arm outward spiral plus a 4-arm counter-wound swirl and a faint outer ring,
  with twist-warped arms and radial falloff. The projection uses world-space
  direction vectors only (no azimuth angle), so the equirect seam stays
  continuous.
- `4` **VerticalVolumetric** ("Vertical Volumetric"): constant-bound 12-step
  front-to-back ray march along `dir` through `t ∈ [0.26, 1.75]` of an
  anisotropic 3D vertical-curtain field (one `perlinNoise3D` ridged folded
  sheet stretched along Y plus analytic vertical pillar striations per step),
  accumulating emission with transmittance (`sigma = density * 3.0`, `a = 1 -
  exp(-sigma * dt)`, emission weight 0.38, early-out at `trans < 0.02`).

Types 1..4 live in [`AuroraVariants.glsl`](AuroraVariants.glsl) and are pure
sky-fragment functions of direction and the shared clock (`time = auroraTime *
max(auroraSpeed, 0)`) with no extra bindings, textures or compute passes, so
the on-screen sky and equirect probe agree for the same direction. All types
share the horizon fade `smoothstep(0, 0.08, dir.y)`, top fade ending at
`max(auroraHeight, 0.05)` (`1 - smoothstep(top*0.72, top, dir.y)`),
`auroraIntensity` and `nightMask`, and every procedural direction domain avoids
screen-space inputs and equirect azimuth seams.

- Shared IFS description: [`AuroraIfs.glsl`](AuroraIfs.glsl) holds the domain
  constants (including `AURORA_CHAINS = 4`), maps, selection, twist, address
  recurrence and RNG step used by both compute passes and (for the constants)
  the sky sampler. The domain constants are duplicated in `SkyRenderer.cpp`
  when it sizes the 256x256 texture and fills the 48 B push constants; keep both
  copies equal.
- The four affine maps are the old seed maps scaled by 0.7, so `|det A|` sums to
  ~0.4991 < 1 and the chaos game contracts to a proper fractal attractor.
  Transform selection is proportional to `|det A|` (`auroraIfsPick`,
  thresholds `0.255277`, `0.524694`, `0.784001`).
- Compute pass outputs: `AuroraAccumulate.comp` launches
  `width * height * AURORA_CHAINS` threads (4096 groups of 64; 262144 threads at
  256x256) and atomically adds `1` to `bins[idx].density` and
  `round(address * 255)` to `bins[idx].address` for every post-burn-in orbit
  point in the unit uv square; `AuroraResolve.comp` (256 groups of 16x16 at
  256x256) normalises raw density by `max(iterations - burnIn, 1) * 4`, forms
  the shaped centre from `d = 0.4 * raw(px) + 0.6 * smoothed3x3` (weights
  `[1, 2, 1] / 4` per axis), blurs the shaped unsmoothed raw density with the
  5x5 separable Gaussian `[0.0625, 0.25, 0.375, 0.25, 0.0625]` and derives
  `r = 0.22 * (centerVal + 0.5 * glow * blurred)` and `g = mean address`
  (`address / (density * 255)`, 0 when empty).
- Sampler: [`Aurora.glsl`](Aurora.glsl) declares
  `layout(set = 0, binding = 33) uniform sampler2DArray skyAuroraTex` and for
  type 0 reads layer `clamp(round(sky.auroraFrame), 0, AURORA_LAYERS - 1)`.
  `Aurora.glsl` includes `AuroraIfs.glsl` (constants) and
  `AuroraVariants.glsl` (procedural variants); types 1..4 need no other
  bindings. Shared early-outs return `vec3(0)` when `auroraEnabled == 0`,
  `auroraIntensity <= 0`, `nightMask <= 0.001` or `dir.y <= 0`.
- Consumer: [`renderer/sky/SkyRenderer.frag`](../../renderer/sky/SkyRenderer.frag)
  and [`renderer/sky/SkyRendererEquirect.frag`](../../renderer/sky/SkyRendererEquirect.frag)
  both call `auroraRadiance(dir, 1.0 - dayFactor)` and add the result to the sky
  background before the cloud march, so the probe and the on-screen dome agree.
- Type 0 direction mapping: `el = asin(dir.y)`, `az = atan(dir.z, dir.x) -
  time*0.06 + 0.03*sin(el*5 + time*0.4)`, `p = (az / AURORA_AZ_SPAN, (el -
  AURORA_EL_CENTER) / AURORA_EL_SPAN)`, `uv = p / (2 * AURORA_EXTENT) + 0.5`.
  Views outside the `[0,1]²` uv patch return zero; the texture wraps the +Z/-Z
  azimuth seam away from the patch rather than duplicating it.
- Type 0 colour: `mix(auroraColorLow, auroraColorHigh, clamp(0.15 + 0.55*address
  + 0.35*el, 0, 1))`, scaled by `density * auroraIntensity`, then the shared
  horizon/top fades and `nightMask`. Procedural variants each compute their own
  `auroraColorLow`/`auroraColorHigh` blend from crest/address, ribbon phase or
  elevation, then apply the same fades, intensity and night mask.
- Controls: `auroraCoverage`, `auroraTwist`, `auroraIterations` and `auroraGlow`
  feed the IFS compute passes through push constants when type 0 is active;
  types 1..4 consume `auroraCoverage` (density threshold), `auroraTwist` (warp/
  turbulence), `auroraGlow` (soft halo), `auroraColorLow/High`, `auroraIntensity`
  and `auroraHeight` directly in the sky shader. `auroraTime` and `auroraSpeed`
  drive the shared clock for every type (`time = auroraTime * max(auroraSpeed,
  0)`); `auroraIterations` is IFS-only and `auroraFrame`/`skyAuroraTex` are
  unused by types 1..4. All values are CPU-sanitised by
  `SkySphere::fillSkyUniform`.
- Limitations: type 0's density grid is fixed at 256x256 over a single azimuth /
  elevation patch (curtains clip at the patch boundary); the per-bin address is
  an 8-bit quantised mean, so colour bands are per-cell rather than continuous
  sub-cell gradients; the 3-layer array is a frame-in-flight ring, not temporal
  accumulation, so each frame replays the same deterministic orbits and only the
  twist phase (`pc.time`) animates the pattern. Procedural types have no texture
  patch or quantisation limits; costs are two Perlin warp taps + 4- and 2-octave
  ridged fBm for RidgedNoise, sine-only fields for Plasma/PlasmaVortex, and 12
  constant-bound `perlinNoise3D` samples per pixel plus per-step gates for
  VerticalVolumetric.
- Disabled (`auroraEnabled == 0`), below the horizon, `auroraIntensity <= 0` or
  by day the function returns zero for every type; type 0 also returns zero
  outside the texture patch or when the sampled density is zero, so the sky is
  unchanged when no aurora is authored.

## Snow model

Snow is **not** stored in the octree, but its visible surface is textured with
the authored `assets/textures/Snow_001` material. The raymarch folds a procedural
depth offset into the field:

```
F_snow(p) = F_terrain(p) - snowHeight(p, n_base)
```

so the isosurface, depth and SDF occlusion all sit on the snow surface.
`SolidSurface.glsl` samples the Snow_001 COLOR/NORMAL/ROUGH/OCC maps with a
fixed world-space triplanar scale (layer `SNOW_MATERIAL_INDEX = 9`), keeps
`sky.snowColor` as the tint, and uses a smoothstep coverage so thin snow still
reads as snow. The fixed scale is deliberately independent of the per-node
terrain mapping scale (`fragUV`), whose seams would tile the snow texture per
octree cell. Coverage is evaluated from the smooth screen-space geometric
normal (flipped to face the shading normal) for both the raster and raymarch
paths, so the slope gate cannot produce cell-shaped bare patches. The
snow-height gradient bends the shading normal.

The SDF shadow march skips the snow shell and traces the base terrain; the
first shadow cell is skipped after a near-origin negative sample, which removes
the cell-shaped false self-shadows that the offset shell produced at coarse
inherited LODs.

- Air temperature is `snowTemperatureC - lapseRateCPerKm * altitude`, plus a
  noise term that makes the mountain snow line organic.
- Coverage fades from 0 at `snowMeltTempC` to 1 at `snowFreezeTempC` and is
  multiplied by an upward-normal slope gate (`slopeStart`..`slopeFull`), so
  steep faces stay bare.
- Snow depth is `snowMaxHeight * amount * coverage * noise * flatness`; the
  marched field sees it as a real outward offset.
- Water roots never carry snow.

## Related documentation

- [../../../weather/README.md](../../../weather/README.md) — season/weather authors, the live sky block and the wind field data.
- [../../../docs/specs/weather.md](../../../docs/specs/weather.md) — design notes.
- [../../../docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex](../../../docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex) and [../../../docs/specs/celestial-sky.md](../../../docs/specs/celestial-sky.md) — sky model details.
- [../octree/README.md](../octree/README.md) — the raymarch field snow offsets and the water surface composition.
- [../solid/README.md](../solid/README.md) — the shared surface shading.
- [../vegetation/README.md](../vegetation/README.md) — blade/grass helpers that consume the wind field and cloud shadows.
- [../../ubo/README.md](../../ubo/README.md) — `SkyUniform` and `WindField` block layouts.

- **Snow Lipschitz bound (`Snow.glsl`):** `snowHeightBound()` bounds `|h| <= 1.35*amount*maxHeight`; `snowHeightLipschitzWorld(normalLip)` bounds `||grad_p snowHeight(p,n(p))||` analytically from the noise, temperature/lapse/jitter, slope smoothstep, sastrugi, flatness and compaction factors (product rule with max factors `coverage<=1, f2<=1.25, flatness<=1, compaction<=1.06`). `snowLayerShellSdf`/`snowCombinedField` preserve the outer zero set while exposing the shell volume; the march applies the bound on every primary/secondary ray; validation is in `SnowValidation.comp`/`tests/sdf_lipschitz_gpu_test.cpp`.

`Clouds.glsl` keeps the strict inward-only SDF support contract; camera-march density (`cloudSlabDensityFromSdfLod`) uses a shallow support ramp (`smoothstep(0.0, 0.35, core)`) together with the structural core ramp so the thin hierarchical ellipsoids produce visible coverage without changing the octree shadow/reflection SPIR-V (unused density functions are dead-code stripped there).
