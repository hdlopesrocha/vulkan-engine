# `shaders/includes/weather/` API

The complete weather/environment shader library: atmosphere and fog, three-tier
SDF clouds, direction-space stars and the celestial star map/moon, switchable
IFS/procedural aurora curtains, the shared wind field, the Gerstner water
surface, procedural ground flying dust and dynamic ground snow.

## Entry points / bindings

No stage entry point. `SkyView.glsl` only pulls the `SkyUniform` type; the `sky`
block itself must already be declared (set 0 binding 6 in the scene set, binding
21 in the post-process set). `CelestialSphere.glsl` additionally declares:

```glsl
layout(set = 0, binding = 29) uniform sampler2D skyStarMap;
layout(set = 0, binding = 30) uniform sampler2D moonAlbedoMap;
layout(set = 0, binding = 31) uniform sampler2D moonNormalMap;
layout(set = 0, binding = 32) uniform sampler2D moonSurfaceMap;
```

`Aurora.glsl` declares the 3-layer aurora density/address array written by the
compute passes:

```glsl
layout(set = 0, binding = 33) uniform sampler2DArray skyAuroraTex;
```

`AtmosphereLut.glsl` declares the Phase 9 physical LUT samplers (scene set):

```glsl
layout(set = 0, binding = 49) uniform sampler2D atmosphereTransmittanceLut;
layout(set = 0, binding = 50) uniform sampler3D atmosphereSkyLut;
```

`TerrainFog.glsl` declares the post-process terrain/fog-potential map:

```glsl
layout(set = 0, binding = 44) uniform sampler2D atmosphereFogMapTex;
```

`WindField.glsl` declares the shared wind block:

```glsl
layout(set = 0, binding = 27) uniform WindFieldBlock {
    WindField windField;
};
```

`Gerstner.glsl` is a pure function include with no descriptor bindings. Snow
requires the canonical `SkyUniform` block as `sky` (set 0 binding 6).
`Dust.glsl` requires the canonical `sky` block and the shared `windField`
block (set 0 binding 27, declared by `WindField.glsl`, which `Dust.glsl`
includes); it also includes `../noise/Perlin.glsl` and `../sdf/SdfNoise.glsl`
itself and is fragment-stage only because its march dithers with `gl_FragCoord`.
`Aurora.glsl` requires `sky` and `skyAuroraTex` (binding 33, used only by
type 0 IFS), and includes `AuroraIfs.glsl` and `AuroraVariants.glsl` itself
(`AuroraIfs.glsl` pulls `noise/Perlin.glsl`); `AuroraIfs.glsl` and
`AuroraVariants.glsl` have no descriptor bindings.
`AuroraVariants.glsl` requires `sky` and includes `AuroraIfs.glsl` itself in
its guard. `AtmosphericSdf.glsl`
requires `sky` and includes `../brush/BrushSdfPrimitives.glsl`,
`../noise/Perlin.glsl`, `WindField.glsl` and `Gerstner.glsl` itself; it also
declares the post-process surface bindings 34..41 (scene UBO, four material
texture arrays, materials/brush-map/water-params SSBOs).

Include order: `SkyView.glsl` after the block declaration; `Clouds.glsl` needs
`ubo` declared (unless `CLOUDS_NO_SCENE_UBO` is defined), plus Perlin noise, the
shared wind field and the generic SDF framework, which it includes itself.
`Perlin.glsl` must precede `WindField.glsl` (`perlinNoise3D`). `Gerstner.glsl`
includes `WaterParamsNamed.glsl`, `WaterWaveField.glsl` and `Perlin.glsl`; the
caller supplies the wind-blended wave direction and amplitude, normally from
`WindField.glsl`.

## Functions

### `MoonAtmosphere.glsl`

Requires the canonical `sky` block; no additional bindings and no render pass.

- `float celestialAirmass(float elevationRadians)` — Kasten–Young (1989) relative optical airmass, clamped to [1, 40] (1 zenith, ~38 horizon).
- `vec3 celestialTransmittance(vec3 dir)` — per-channel atmosphere transmittance using the existing Rayleigh/Mie coefficients, scale height and homogeneous distance-haze density; unit when atmosphere is disabled.
- `float celestialHaze()` — authored haze metric in [0,1] from the existing fog-density/distance-haze fields.
- `vec3 celestialMoonHalo(vec3 dir)` — analytic subtle forward-scattering halo around the apparent Moon (`moonHaloParams`, brightness/transmittance/haze/elevation dependent); evaluated before clouds, zero when Moon/halo disabled.

### `Atmosphere.glsl`

The cloud-shadowed ray quadrature lives in `PostProcessRenderer.frag`; a zero
`sky.volumetricShadowSteps` (Minimal graphics preset) makes it return unit
transmittance without marching.

- `vec3 atmosphereLunarScatter(vec3 rayDir)` — small lunar single-scatter contribution using the existing Rayleigh/Mie phase mixture and `sky.moonLightColor`; zero at New Moon, below the horizon or when Moonlight is disabled; adds to fog/aerial-perspective in-scatter rather than a constant night-sky lift.

- `float atmosphereDecayShape(float x)` — `(1 - exp(-x)) / x`, Taylor-stable near 0.
- `float atmosphereRayIntegral(float originY, float dirY, float length, float refAlt, float falloff)` — closed-form integral of the exponential height profile along a ray.
- `vec3 atmosphereSunTransmittance(vec3 pos, vec3 sunDir)` — sun transmittance through the same atmosphere, including the Phase 9 ozone/Chappuis absorbing layer (25 km centre, 15 km e-folding; coefficient `(0.65, 1.0, 0.30) * 1.4e-6 * max(sky.atmosphereModel.y, 0)`).
- `vec3 atmosphereViewOpticalDepth(vec3 origin, vec3 dir, float distance)` — per-channel view optical depth, also including the ozone layer term.

### `AtmosphereLut.glsl`

Requires the canonical `sky` block and declares bindings 49/50. Constants:
`ATMOSPHERE_LUT_PI`, `ATMOSPHERE_LUT_TOP = 100000.0` (metres, matches
`AtmosphereLut.hpp`), `ATMOSPHERE_SUN_ANGULAR_RADIUS = 0.00465` (~0.266°).
The LUTs are regenerated only when `AtmosphereSettings` scattering/quality
change (`SkyRenderer::update`); per-pixel evaluation is a few texture fetches
plus analytic altitude scaling, never a ray-march.

- `float atmosphereLutSaturate(float v)` — clamp to [0,1].
- `vec3 atmosphereLutTransmittance(float altitudeMeters, float cosZenith)` — bilinear transmittance lookup (`uv = (acos(cosZenith)/π, sqrt(clamp(altitude/100000,0,1)))`).
- `vec3 atmosphereLutSkyRaw(vec3 dir, vec3 sunDir)` — sky-view LUT lookup without altitude correction: relative azimuth `u`, `sqrt((1 + view.y)/2)` elevation, `sqrt((1 + sun.y)/2)` sun elevation.
- `vec3 atmospherePhysicalSky(vec3 dir, vec3 sunDir, float cameraAltitudeMeters)` — physical sky radiance with altitude density scaling and relative-blue transmittance correction; mirrors `AtmosphereLut::sampleSky`.
- `vec3 atmosphereLutSunTransmittance(vec3 sunDir, float cameraAltitudeMeters)` — LUT transmittance along the sun direction.
- `vec3 atmosphereSunAttenuation(vec3 sunDir, float altitudeMeters)` — direct-sun extinction for lighting consumers; returns unit when atmosphere is off, the physical model is inactive (`sky.atmosphereModel.x < 0.5`) or `atmosphereLighting.x <= 0.001`.
- `vec3 atmosphereAmbientTint(vec3 sunDir, float altitudeMeters)` — analytic altitude/ambient sky tint (cool blue by day, warm at low sun, dim cool blue at night); unit when disabled or `atmosphereLighting.y <= 0.001`.
- `vec3 atmosphereSkyEnvironment(vec3 dir, vec3 sunDir, float altitudeMeters)` — shared reflection/environment sky radiance (physical LUT with below-horizon fade and night blend, or legacy horizon/zenith gradient).
- `vec3 atmosphereSunDisc(vec3 viewDir, vec3 sunDir, vec3 lightColor, float altitudeMeters)` — limb-darkened physical sun disc radiance with LUT extinction; returns 0 when atmosphere is off or physical model inactive.

### `AtmosphereCheap.glsl`

Analytic twin for the RADV-sensitive water-only octree shader
(`OCTREE_WATER_ONLY_SHADE`); same entry-point names/contracts as the
`AtmosphereLut.glsl` lighting/environment helpers, no LUT samplers:

- `vec3 atmosphereSunAttenuation(vec3 sunDir, float altitudeMeters)` — analytic airmass + altitude-scaled Rayleigh/Mie/ozone extinction blended by `atmosphereLighting.x`.
- `vec3 atmosphereAmbientTint(vec3 sunDir, float altitudeMeters)` — same analytic ambient tint as `AtmosphereLut.glsl`.
- `vec3 atmosphereSkyEnvironment(vec3 dir, vec3 sunDir, float altitudeMeters)` — analytic Rayleigh/Mie phase sky with low-sun horizon warm tint and night blend (legacy gradient fallback).

### `TerrainFog.glsl`

Requires `sky`, `Atmosphere.glsl`'s `atmosphereInscatter()`, and binding 44
`atmosphereFogMapTex` (64×64 RGBA32F: R terrain elevation m, G local fog
potential [0,1], B relative humidity, A moisture availability; origin/inv size
in `sky.atmosphereFogMap`/`atmosphereFogMapRect`).

- `float terrainFogHash(vec3 p)` — deterministic per-pixel dither hash (no temporal noise).
- `vec4 terrainFogSampleWorld(vec3 p)` — clamped map lookup at world XZ; zero when `atmosphereFogMap.x < 0.5`.
- `float terrainFogOpticalDepth(vec3 origin, vec3 dir, float L, float jitter)` — bounded local fog optical depth over `min(L, atmosphereFog.z)` using `taps = clamp(atmosphereQualityParams.y, 1, 6)`: samples the map at jittered stratifications, applies exponential height falloff above sampled terrain (`atmosphereFog.y`), fog potential, precipitation visibility boost, cold-fog boost and shared-wind pattern drift (`cloudWindDrift * atmosphereFog.w * 0.25`), plus humidity boost from `climateSnowMelt.w` when `climateSnow.x > 0.5`.
- `vec3 applyTerrainFog(vec3 color, vec3 origin, vec3 dir, float L, vec3 skyRadiance, vec3 sunDir, float cloudTrans, float dayFactor)` — composites the extra local optical depth with the global `atmosphereInscatter()` model (channel-weighted transmittance `(0.96,1.0,1.04)`); returns `color` unchanged when disabled or optical depth is negligible.
- `float atmosphereRayleighPhase(float mu)` — `(1 + mu²)` Rayleigh phase.
- `float atmosphereMiePhase(float mu, float g)` — Henyey-Greenstein Mie phase.
- `vec3 atmosphereScatterChromaticity(vec3 rayDir, vec3 sunDir, vec3 origin)` — normalized in-scatter colour.
- `vec3 atmosphereInscatter(vec3 rayDir, vec3 sunDir, vec3 origin, vec3 skyRadiance, float cloudTransmittance, float dayFactor)` — in-scattered radiance.
- `vec3 applyAtmosphere(vec3 color, vec3 origin, vec3 dir, float distance, vec3 skyRadiance, vec3 sunDir, float cloudTrans, float dayFactor, float noiseFactor)` — surface colour → fogged/aerial-perspective colour.
- `vec3 atmosphereTransmittance(vec3 origin, vec3 dir, float distance)` — per-channel transmittance in [0,1].
- `float atmosphereDensityAt(vec3 p)` — density at a world position (height fog × optional noise).

### `MediumIntegration.glsl`

Requires `sky`, the canonical `Atmosphere.glsl` helpers and `cloudSunTransmittanceLite()` from `Clouds.glsl` (included after those files in the post composite).

- `const uint RM_MEDIUM_ADAPTIVE_FLAG = 2u` — bit 1 of `UniformObject::rayTransport.x` selecting the adaptive medium path.
- `vec3 rmMediumCumulativeTau(vec3 origin, vec3 dir, float t)` — closed-form cumulative optical depth on `[0, t]` using the same height-fog, homogeneous-distance and Rayleigh/Mie profiles as `atmosphereViewOpticalDepth` (finite-guarded, clamped to `fogMaxDistance`).
- `vec3 rmMediumSegmentTau(vec3 origin, vec3 dir, float ta, float tb)` — per-channel optical depth of one sub-interval (cumulative difference), clamped to `ATMOSPHERE_MAX_OPTICAL_DEPTH`.
- `float rmMediumCumulativeTauScalar(vec3 origin, vec3 dir, float t)` — luminance-weighted cumulative optical depth; also the scalar quantile target for equal-optical-depth boundaries.
- `float rmMediumDensityScalar(vec3 origin, vec3 dir, float t)` — analytic local extinction derivative used for the single Newton correction in boundary placement.
- `float rmMediumBoundaryT(vec3 origin, vec3 dir, float targetScalar, float tPrev, float L, float totalScalar)` — places one equal-optical-depth boundary using the height-fog closed-form inverse plus one Newton correction (no bisection loop), clamped to `[tPrev, L]`.
- `vec3 rmIntegrateAtmosphereAdaptive(vec3 color, vec3 origin, vec3 dir, float distance, vec3 skyRadiance, vec3 sunDir, float dayFactor, float budget, float contributionEps, out float usedStepsOut, out float transScalarOut)` — front-to-back adaptive atmosphere composite over `[0, distance]`; segment count derives from optical depth and `sky.volumetricShadowSteps`, bounded by `budget` (clamped 2..16). Chromaticity/sun-transmittance/ambient/lunar terms are evaluated once per pixel, each segment reuses cumulative optical-depth endpoints (O(N) total instead of O(N^2) bisection) and samples existing world-space fog patchiness + `cloudSunTransmittanceLite(pMid, sunDir)` at its midpoint, composites `accum += T * (1 - exp(-tauSeg)) * inScatter`, updates `T *= exp(-tauSeg)`, and stops when max channel transmittance `<= contributionEps` (or at `distance`). A homogeneous medium (no fog noise and no cloud-shadow quadrature) takes an O(1) analytic fast path identical to `applyAtmosphere`. Returns `color * T + accum`, finite-guarded; `usedStepsOut`/`transScalarOut` feed debug view 136.

### `AtmosphericSdf.glsl`

- `atmosphericSdfShadeSolid()`/`atmosphericSdfShadeWater()` consume the derived `ubo.moonLight` in their scene lighting loops (including lunar water specular), in addition to the scene directional/point lights.

Reads the `sky.atmSdf*` fields (`SkyUniform`, set 0 binding 6 / post binding 21)
and includes `../brush/BrushSdfPrimitives.glsl` for the shared shape SDFs,
`../noise/Perlin.glsl` for the Perlin FBM positioning mode and organic rotation,
`WindField.glsl` for the shared `windSVF` wind samples (set 0 binding 27, so
the consumer must also declare/bind the shared wind block), `Gerstner.glsl` for
the water ripple normal, and the `Material`/`WaterParams`/`UniformObject` type
headers. The post-process surface shading bindings are declared by this file at
set 0: 34 scene `UniformObject`, 35 albedo array, 36 normal array, 37
roughness array, 38 AO array, 39 materials SSBO, 40 brush-map SSBO and 41
water-params SSBO. All texture fetches use explicit `textureLod(..., 0.0)` so
they are safe inside the divergent march.

- `int atmosphericSdfMaxBrushIndex()` / `int atmosphericSdfBrushLayer(int brush)` — clamp a scene brush/material index to the bound materials/brush-map runtime lengths (fallback 63 when either descriptor exposes no length) and resolve its texture-array layer (Video brushes fall back to layer 0, then clamp to the albedo-array depth).
- `vec2 atmosphericSdfMappingUV(int axis, vec3 pos, vec3 n, vec2 scale)` / `vec3 atmosphericSdfTriWeights(vec3 n)` — triplanar projection UVs and threshold/exponent blend weights (same conventions as `TextureMapping.glsl`, using `sceneUbo.triplanarThreshold`/`Exponent`).
- `vec3 atmosphericSdfNormalTexel(vec2 uv, int layer, vec4 normalParams)` / `vec3 atmosphericSdfTransformNormal(vec3 nSample, vec3 surfaceN)` — explicit-LOD normal-map fetch with the material flip/swap convention and tangent-frame transform.
- `vec3 atmosphericSdfSkyGradient(vec3 dir, float exponent)` — the local horizon/zenith gradient used for solid reflections and water sky reflection (no `Common.glsl` dependency).
- `vec3 atmosphericSdfShadeSolid(int brush, vec3 p, vec3 geomN, vec3 V, vec3 skyRadiance, vec3 sunDir, float dayFactor, float roughnessSetting, float emission, vec3 tint, vec3 shapeScale)` — single-material solid shading: triplanar albedo/normal/roughness/AO for `brush`, material ambient/specular/roughness/AO factors, all scene directional/point lights from `sceneUbo` (no shadow march), optional sky reflection, emission/rim. Returns rgb.
- `vec4 atmosphericSdfShadeWater(int brush, vec3 p, vec3 geomN, vec3 V, float hitT, vec3 background, vec3 skyRadiance, vec3 sunDir, float dayFactor, float time, float opacity, float emission, vec3 tint, vec3 shapeScale)` — water shading: selects `waterParams[brush]` when present (else layer 0), builds the wind-driven `waterRippleNormal()`, mixes Fresnel sky reflection with the absorption/tint-modulated `background`, adds the water specular and emission, and returns rgb + transparency/Fresnel alpha times `opacity`.
- `vec4 atmosphericSdfQuatMul(vec4 a, vec4 b)` — xyzw quaternion product (`a` applied after `b`).
- `bool atmosphericSdfFinite3(vec3 v)` / `bool atmosphericSdfFinite4(vec4 v)` / `bool atmosphericSdfFiniteSettings()` — finite guards (`!(any(isnan(v)) || any(isinf(v)))`) and the combined check over all `sky.atmSdf*` fields including `atmSdfMotion`, `atmSdfMask` and `atmSdfMaskParams`.
- `float atmosphericSdfIgn(vec2 uv)` — interleaved gradient noise `fract(52.9829189 * fract(dot(uv, vec2(0.06711056, 0.00583715))))`, a procedural blue-noise-like dither in `[0, 1)`.
- `float atmosphericSdfBlueNoise(ivec3 cell, int channel, float seed)` — blue-noise positioning value in `[0, 1)`: projects the 3D cell lattice plus seed offsets (`seed*(0.137, 0.293, 0.419)`) onto three rotated 2D IGN planes (channel 0 `xy`, channel 1 `yz + (17.31, 41.17)`, channel 2 `zx + (-29.53, 11.71)`), with an additional per-channel shift `channel * (73.1, 41.7)`. No texture lookup.
- `vec3 atmosphericSdfFbmOffset(ivec3 cell, float seed, float frequency, int octaves)` — Perlin FBM positioning offset: `s = mod(seed, 4096)`, `q = vec3(cell) * frequency + vec3(0.31, 0.57, 0.73) + vec3(s*0.137, s*0.293, s*0.419)`, three decorrelated scalar `fbm(..., octaves, 0.5, 2.0)` fields (`q`, `q + (17.31, 5.73, 41.17)`, `q + (-29.53, 43.19, 11.71)`) normalized by 5× and clamped to `[-1, 1]^3`. The fixed phase avoids zero noise on integer frequency/seed-zero lattice samples; the 5× normalization maps the measured ~[-0.2, 0.2] fBm range onto the full jitter range.
- `float atmosphericSdfRidgedFbm(vec3 p, int octaves)` — ridged multifractal: each octave `ridge = (1 - abs(perlinNoise3D(p * frequency)))^2`, summed with amplitude 0.5 and normalized to [0,1].
- `float atmosphericSdfMaskCoverage(ivec3 cell, float seed, float frequency, int octaves, int mode)` — cell-space mask coverage in [0,1]. Uses `vec3(cell) * frequency + (37.1, 17.7, 53.3) + (0.31, 0.57, 0.73) + seed*(0.137, 0.293, 0.419)`; mode 2 maps ridged fBm `(ridge - 0.45) * 2`, otherwise fBm `n * 1.5 + 0.5`, both clamped to [0,1].
- `vec3 atmosphericSdfCellOffset(ivec3 cell, int positionMode, float jitter, float seed, float fbmFrequency, int fbmOctaves)` — per-cell offset in `[-jitter, jitter]^3`. `positionMode == 1` uses `vec3(atmosphericSdfBlueNoise(cell, 0/1/2, seed)) * 2 - 1`; `positionMode == 2` uses `atmosphericSdfFbmOffset(cell, seed, fbmFrequency, fbmOctaves)`; otherwise (mode 0 and fallback) the Fibonacci/golden-ratio sequence `fract(fi * vec3(0.61803398875, 0.75487766625, 0.56984029099)) * 2 - 1` with `fi = cell.x + 57*cell.y + 113*cell.z + seed`. The selected offset is multiplied by `jitter`.
- `vec3 atmosphericSdfWindOffset(ivec3 cell, vec3 offset, float spacing, float jitter, float time)` — optional wind-driven position adjustment. Samples `wind = windSVF(vec3(cell) * spacing, time)` (non-finite or zero wind returns `offset` unchanged), computes `windMix = clamp(length(wind) / 8, 0, 1)` and returns `offset * (1 - 0.5 * windMix) + normalize(wind) * (jitter * 0.5 * windMix)`. Per-axis magnitude stays `<= jitter <= 0.25`, preserving the 2x2x2 cell coverage.
- `vec4 atmosphericSdfOrganicQuat(ivec3 cell, float seed, float time, float spin)` — optional per-cell tumbling quaternion. Three `perlinNoise3D` axis taps at `vec3(cell) * 0.23 + seed*(0.137, 0.293, 0.419)` with slow time drift `time * 0.15` (fallback +Y when degenerate) are normalized; `hash33` at the seeded cell gives a phase and rate (`0.65 + 0.7 * (h.y*0.5 + 0.5)`), and the quaternion is `(axis * sin(halfAngle), cos(halfAngle))` with `halfAngle = 0.5 * (phase + time * spin * rate)`.
- `float atmosphericSdfField(vec3 p, vec3 ro, float spacing, float jitter, int positionMode, float fbmFrequency, int fbmOctaves, bool windDrivenPositions, bool organicRotation, float organicSpin, bool infinite, float fadeStart, float fadeEnd, float boundRadius, vec3 scale, vec4 rot, uint type, vec4 params0, vec4 params1, float seed, float time, vec4 maskSettings, float maskMinScale)` — minimum over the 2x2x2 lattice cells around `p` (`base = ivec3(floor(p / spacing))`, cells `base + ivec3(dx,dy,dz)` for `dx,dy,dz` in `{0,1}`). When `maskSettings.x` is enabled (1 Perlin, 2 ridged), each cell first evaluates `atmosphericSdfMaskCoverage(cell, seed, maskSettings.y, int(maskSettings.z), mode)`; coverage below `maskSettings.w` skips the cell, otherwise `cellMaskScale = mix(clamp(maskMinScale, 0.05, 1), 1, smoothstep(maskSettings.w, 1, coverage))` and the primitive is evaluated with `scale * cellMaskScale`. Each cell center is `(vec3(cell) + atmosphericSdfCellOffset(...)) * spacing`, with the offset optionally replaced by `atmosphericSdfWindOffset(cell, offset, spacing, jitter, time)` when `windDrivenPositions` is set; `jitter` is clamped to `[0, 0.25]` in the caller so the 2x2x2 neighborhood covers the offset centers for all modes. The per-cell priority hash uses `fi = cell.x + 57*cell.y + 113*cell.z + seed`. With `!infinite`, a cell is skipped when `fract(fi * 0.41421356237 + 0.5) > density`, where `density = clamp(1 - (length(center - ro) - fadeStart) / (fadeEnd - fadeStart), 0, 1)`. Each surviving cell prunes with `length(p - center) - boundRadius >= best`, then evaluates `brushPrimitiveAt(p, center, cellScale, cellRot, type, params0, params1, 0.0)`, where `cellRot` is `rot` optionally multiplied by `atmosphericSdfOrganicQuat(cell, seed, time, organicSpin)` and renormalized. Configuration is passed explicitly because GLSL has no module globals.
- `vec3 atmosphericSdfGradient(vec3 p, vec3 ro, float h, float spacing, float jitter, int positionMode, float fbmFrequency, int fbmOctaves, bool windDrivenPositions, bool organicRotation, float organicSpin, bool infinite, float fadeStart, float fadeEnd, float boundRadius, vec3 scale, vec4 rot, uint type, vec4 params0, vec4 params1, float seed, float time, vec4 maskSettings, float maskMinScale)` — four tetrahedral `atmosphericSdfField()` taps (`k = (±1, ±1, ±1)`) normalized robustly; returns `vec3(0)` when degenerate so the caller can fall back to `-rd`.
- `vec4 raymarchAtmosphericSdf(vec3 ro, vec3 rd, float maxT, vec3 skyRadiance, vec3 background, vec3 sunDir, float dayFactor, float time)` — atmospheric SDF entry. Early-outs with `vec4(0)` when `sky.atmSdfMode.x < 0.5`, `opacity <= 0`, `maxT <= 0` or any `sky.atmSdf*` field is non-finite. Sanitizes `spacing = max(layout.x, 0.01)`, `jitter = clamp(layout.y, 0, 0.25)`, `maxDist = min(maxT, max(layout.z, 0))`, `fadeStart = max(layout.w, 0)`, `fadeEnd = max(material.x, fadeStart + 0.01)`, `steps = clamp(int(mode.w), 16, 128)`, `type = uint(clamp(mode.z, 0, 12))`, `infinite = mode.y > 0.5`, `boundRadius = max(color.w, 0.01)`, `scale = atmSdfScale.xyz`, `seed = extras.x`, `positionMode = int(clamp(extras.y + 0.5, 0, 2))`, `fbmFrequency = clamp(extras.z, 0.01, 8)`, `fbmOctaves = int(clamp(extras.w + 0.5, 1, 8))`, `windDrivenPositions = atmSdfMotion.x > 0.5`, `organicRotation = atmSdfMotion.y > 0.5`, `surfaceMode = int(clamp(atmSdfMotion.z + 0.5, 0, 1))`, `brushIndex = int(clamp(atmSdfMotion.w, 0, 255))`, `maskSettings = atmSdfMask` (sanitized in the field: mode 0..2, frequency 0.001..4, octaves 1..8, threshold 0..1) and `maskMinScale = clamp(atmSdfMaskParams.x, 0.05, 1)`. Composes the authored `atmSdfRotation` (xyzw, normalized, identity fallback) with a world-Y spin by `time * atmSdfScale.w` via `qSpin * base` unless `organicRotation` is set (in which case the spin rate becomes `organicSpin = abs(rotationSpeed) > 1e-4 ? rotationSpeed : 0.5` and the per-cell quaternion is applied inside the field). Marches with `eps = max(0.02, spacing * 0.001)`, advances `t += max(d * 0.7, eps)`, and on hit computes the normal with `eps2 = max(eps, spacing * 0.002)` (fallback `n = -rd`). Shading dispatches on `surfaceMode`: Solid calls `atmosphericSdfShadeSolid()` (material-mode triplanar albedo/normal/roughness/AO for `brushIndex`, scene directional/point lights from the bound `sceneUbo`, material ambient/specular/roughness/AO, procedural sky reflection, emission/rim); Water calls `atmosphericSdfShadeWater()` (water palette layer `brushIndex` when present else 0, `waterRippleNormal()`, Fresnel sky reflection, tint/absorption of `background`, specular highlight, transparency-based alpha). Both return rgb with the configured opacity. Returns `vec4(max(rgb, 0), alpha)`; `background` is only read by Water.

`SkyUniform` fields read by `AtmosphericSdf.glsl` (see
[`../../ubo/API.md`](../../ubo/API.md)): `atmSdfMode` (x enabled, y
infiniteRepetition, z sdfType 0..12, w steps 16..128), `atmSdfLayout` (x
spacing, y jitter, z maxDistance, w fadeStart), `atmSdfMaterial` (x fadeEnd, y
opacity, z emission, w roughness), `atmSdfColor` (rgb colour, w boundRadius),
`atmSdfScale` (xyz shapeScale, w rotationSpeed rad/s around world Y or organic
per-cell tumble rate), `atmSdfRotation` (xyzw quaternion from authored
yaw/pitch/roll), `atmSdfPrimitive0/1` (brush params packed per `sdfType` like
`BrushSdfRenderer::updateParams`), `atmSdfExtras` (x seed, y positionMode
0 Fibonacci / 1 blue noise / 2 Perlin FBM, z fbmFrequency 0.01..8, w
fbmOctaves 1..8), `atmSdfMotion` (x windDrivenPositions, y organicRotation,
z surfaceMode 0 solid / 1 water, w brushIndex 0..255), `atmSdfMask`
(x maskMode 0 disabled / 1 Perlin FBM / 2 ridged Perlin, y maskFrequency cell
units, z maskOctaves, w maskThreshold 0..1) and `atmSdfMaskParams` (x
maskMinScale 0.05..1, yzw reserved 0).

### `Dust.glsl`

Procedural ground flying-dust volume raymarched in the post-process composite
(step 7.7, before atmosphere). No particle simulation: a world-space slab of
animation-warped 3D value noise driven by the shared wind field. Includes
`../noise/Perlin.glsl`, `../sdf/SdfNoise.glsl` and `WindField.glsl` itself
(guard `DUST_GLSL`).

- `bool dustFiniteScalar(float v)` / `bool dustFinite3(vec3 v)` /
  `bool dustFinite4(vec4 v)` / `bool dustFiniteSettings()` — finite guards
  (`!(isnan || isinf)`); `dustFiniteSettings()` checks `sky.dustMode`,
  `dustShape`, `dustWarp`, `dustMaterial`, `dustColor` and `dustWind`.
- `vec3 dustDomainWarp(vec3 q, float time, float amount)` — animated domain
  warp: three decorrelated, time-scrolled `sdfNoise` samples at offsets
  `(0, 0, time*0.11)`, `(17.3, 5.7, 41.1 + time*0.09)` and
  `(-29.5, 43.2, 11.7 - time*0.07)` form `warp = vec3(n0, n1, n2) * 2 - 1` in
  `[-1, 1]^3`; returns `q + warp * amount` (returns `q` without samples when
  `amount <= 0`). `amount` is in noise-cell units.
- `vec4 raymarchGroundDust(vec3 origin, vec3 dir, float maxT, vec3 skyRadiance,
  vec3 sunDir, float dayFactor, float windTime)` — entry point. Returns
  premultiplied scattered radiance (rgb) and opacity (a):
  `finalColor = finalColor * (1.0 - dust.a) + dust.rgb`. Early-outs with
  `vec4(0)` when `sky.dustMode.x < 0.5`, `max(sky.dustMaterial.x, 0) <= 0`,
  `maxT <= 0`, any input/setting is non-finite, or the ray misses the slab.

Slab intersection uses `base = sky.dustMode.w` and `height =
max(sky.dustShape.x, 0.1)` (metres); horizontal rays inside the slab start at
`t0 = 0`, otherwise the ray/slab interval is clamped to `t0 >= 0` and
`t1 <= min(maxT, max(sky.dustMode.z, 0))`. The shared wind field is sampled
once per ray at `probe = origin + rd * (t0 + min(t1 - t0, height) * 0.25)`
(clamped into the slab) via `windSVF(probe, windTime)` (m/s):
`windResponse = clamp(sky.dustWarp.z, 0, 4)`, `windGain = mix(0.2, 1.0,
smoothstep(0, 1, clamp(windSpeed * windResponse * 0.12, 0, 1)))`, streak
direction `windDir = windSpeed > 1e-4 ? localWind / windSpeed : (1, 0, 0.15)`.

Domain and noise: `q = (p.x - sky.dustWind.x, p.y - base, p.z -
sky.dustWind.y) * max(sky.dustShape.z, 1e-4)`, then `q -= windDir * (dot(q,
windDir) * 0.45 * clamp(windSpeed * windResponse * 0.1, 0, 1))`, then
`dustDomainWarp(q, windTime * max(sky.dustWarp.w, 0), clamp(sky.dustWarp.x, 0,
4))`. One octave loop (`octaves = clamp(int(sky.dustShape.w + 0.5), 1, 6)`,
one `sdfNoise` per octave) accumulates signed FBM `n * amp` and turbulence
`abs(n) * amp` (n = `sdfNoise(q * frequency) * 2 - 1`), normalized:
`fbm01 = clamp(fbmSigned * invNorm * 1.5 + 0.5, 0, 1)`, `turb01 =
clamp(turbulence * invNorm * 1.6, 0, 1)`, `field = mix(fbm01, turb01,
clamp(sky.dustWarp.y, 0, 1))`. Coverage `coverage = clamp(sky.dustShape.y, 0,
1)` shapes `shape = smoothstep(1 - coverage * 0.9, 1 - coverage * 0.9 + 0.35,
field)`. Vertical profile with `h = clamp((p.y - base) / height, 0, 1)`:
`smoothstep(0, 0.08, h) * pow(max(1 - h, 0), 1.35)`.

March: `steps = clamp(int(sky.dustMode.y + 0.5), 8, 64)`, `dt = (t1 - t0) /
steps`, start dither `clamp(sdfHash(vec3(gl_FragCoord.xy * 0.61, 13.7)), 0,
0.999)`, front-to-back with break at `trans < 0.02`. Extinction
`sigma = shape * heightProfile * windGain * density * 0.6` (1/m, `density =
max(sky.dustMaterial.x, 0)`; base coefficient 0.6 1/m per unit density, so the
default 0.35 gives up to 0.21 1/m), `a = 1 - exp(-sigma * dt)`, `accum +=
scatterColor * (a * trans)`, `trans *= 1 - a`. Lighting: `ambient =
mix(vec3(0.055, 0.06, 0.075), max(skyRadiance, 0), 0.65) * (0.35 + 0.65 *
dayFactor)`, forward lobe `0.45 + 0.55 * pow(max(dot(dir, sun), 0), 4)`,
`scatterColor = sky.dustColor.rgb * max(sky.dustMaterial.y, 0) * (ambient +
vec3(1, 0.96, 0.88) * forward * day * 1.1)`; the ambient floor keeps dust
readable at night. Returns `vec4(accum, clamp(1 - trans, 0, 1))`.

Units contract: world positions in metres, directions normalized internally,
`maxT` and `dustMode.z`/`dustMode.w`/`dustShape.x` in metres, `dustShape.z`
(noiseScale) in 1/m, `dustWind.xy` host-integrated drift in metres,
`dustMaterial.x` density dimensionless (extinction coefficient scale 0.6 1/m),
`dustMaterial.y` brightness dimensionless, `dustColor.rgb` linear tint,
`dustWarp.w` speed scales `windTime` (dimensionless), `dustWarp.x`/`.y`/`.z`
dimensionless. Performance: per pixel cost is one `windSVF` call plus
`steps * (3 * warpSamples + octaves)` `sdfNoise` evaluations (warp skipped at
amount 0); default budget 20 steps and 3-4 octaves, clamp 8..64 steps and 1..6
octaves. Disabled mode (`sky.dustMode.x < 0.5`) costs one uniform compare in
the post-process consumer. Fragment-stage only (`gl_FragCoord`).

### `PlanetaryAtmosphere.glsl`

- `bool planetaryModeActive()` — true when atmosphere enabled, model PhysicalScattering and `sky.atmospherePlanet.x >= 0.5`.
- `float planetaryRadiusMeters()`, `float planetaryTopAltitudeMeters()`, `float planetaryScaleHeight()` — active shell parameters from `sky` (`atmospherePlanet.y/z`, `atmosphereHeight`).
- `float planetaryHorizonDipRadians(float altitudeMeters)` — analytic geometric horizon dip `acos(R/(R+h))`.
- `vec2 planetaryRaySphere(float altitudeMeters, vec3 dir, float radius)` — camera-local ray—sphere roots `(near, far)` or `(-1,-1)`.
- `struct PlanetRayInfo` — `groundT`, `enterT`, `exitT`, `pathLength`, `column`, `presence`, `transmittance`, `hitsGround`, `hitsAtmosphere`.
- `PlanetRayInfo planetaryRayInfo(float altitudeMeters, vec3 dir)` — sphere intersections, six-sample exponential density column, scatter presence `1-exp(-column/(0.18H))` and spectral transmittance (Rayleigh + Mie + planet-mode visibility haze + compact ozone); guards/clamps for surface, limb and space.
- `vec3 planetarySurfaceColor(vec3 sunDir, float dayFactor)` — dark planet disc/surface colour derived from authored sky/fog colours for rays that hit ground from altitude/space.
- `vec3 planetaryDebugView(float altitudeMeters, vec3 viewDir, int mode)` — modes 0 boundary, 1 transmittance, 2 horizon geometry, 3 space blend (sky debug IDs 185–188).

### `Clouds.glsl`

- Moonlight terms: cloud lighting adds the derived physical Moonlight
  (`sky.moonLightColor`/`moonPhaseParams`) with a lunar cloud-reflection
  approximation, and `cloudLightTransmittance()` aliases the existing
  cloud-shadow transmittance used by Moonlight cloud shadows. No extra
  descriptors.
- Morphology constants/enums: `CLOUD_PROFILE_CUMULUS = 0`,
  `CLOUD_PROFILE_TOWERING_CUMULUS = 1`, `CLOUD_PROFILE_CUMULONIMBUS = 2`,
  `CLOUD_PROFILE_STRATOCUMULUS = 3`, `CLOUD_PROFILE_STRATUS = 4`,
  `CLOUD_PROFILE_CIRRUS = 5`, `CLOUD_PROFILE_COUNT = 6`.
- `struct CloudMorphParams` — unpacked per-tier morphology
  (`profile`, `formationScale`, `verticalDevelopment`, `lobeScale`,
  `complexity`, `anvil`, `edgeErosion`, `internalVar`).
- `vec2 cloudWindDir()` / `vec2 cloudWindVec(float speedMul)` — prevailing
  drift direction/vector from `sky.cloudWindDrift`.
- `vec2 cloudWindShear(vec3 p, float tierScale, float speedMul)` — bounded
  gust/tornado shear in cloud-domain units (noise domain only).
- `void cloudTierParams(int tier, out vec4 t, out vec2 geom, out bool enabled)`
  — tier parameter block.
- `CloudMorphParams cloudTierMorphology(int tier)` — sanitised morphology
  parameters from `sky.lowMorphology`/`lowMorphologyDetail` (and mid/high).
- `vec2 cloudTierDomain(vec2 xz, int tier, vec4 t)` — tier wind/time domain.
- `struct CloudWeatherMod` / `CloudWeatherMod cloudWeatherMods(vec2 xz, int tier)`
  — Phase 3 world-space weather field from `sky.cloudDynamicsA..F`: regional
  wind-advected noise, moving front band/behind-front clearing and storm cell
  produce `coverage`, `growth`, `anvilAdd`, `density`, `erosion` modulators
  (neutral when `cloudDynamicsA.x < 0.5`); Phase 6 adds `precip` (local
  precipitation distribution factor shared with the post rain overlay).
  Consumed by `cloudPuffSDFCore`, `cloudSlabDensityFromSdf`,
  `cloudShadowFieldEx` and debug probes;
  `cloudVerticalProfileForProfileG(h01, profile, growth)` opens the upper
  density plateau smoothly with growth.
- `float cloudSmoothUnion(float a, float b, float k)` — cloud-local
  polynomial smooth union in world metres (k not clamped to 2), always
  `<= min(a,b)` and exact outside `|a-b| < k`.
- `vec2 cloudRotateXZ(vec2 q, vec2 cs)` — yaw transform.
- `float cloudEllipsoidBound(vec3 p, vec3 center, vec3 radii, vec2 cs)` —
  conservative anisotropic ellipsoid lower bound
  `(length(q/r) - 1) * min(r)` (1-Lipschitz in world metres).
- `float cloudVerticalProfileForProfile(float h01, int profile)` and
  `float cloudVerticalProfile(float h01, int tier)` — profile-aware slab
  density profiles (fast flat convective base, higher top for towers).
- `float cloudShadowProbeHeight(float thickness, int profile)` — projected
  shadow probe height.
- `float cloudCoreBand(float thickness, float verticalDevelopment, float scaleEff)`
  — core-depth band used by the density hierarchy and shadow field.
- `float cloudCellCluster(vec3 p, vec2 cid, float sb, vec2 windDom, float invScaleEff, float scaleEff, float thickness, float slabBase, vec2 geom, vec4 t, CloudMorphParams m, float region, float structMod, vec2 warp, bool debugComp, out vec3 comp)`
  — one formation cell's hierarchical cluster (base mass, up to three growth
  lobes/towers, two anchored protrusions, cumulonimbus anvil).
- `float cloudPuffSDFCore(vec3 p, int tier, bool debugComp, out vec3 comp)` —
  conservative cluster SDF with centre-first squared-distance cell culling.
- `float cloudPuffSDF(vec3 p, int tier)` — tier SDF wrapper.
- `struct CloudLod` / `CloudLod cloudFullLod()` / `CloudLod cloudShadowLod()` —
  Phase 5 continuous LOD factors (`meso`, `micro`, `fine`, `pixelDomain`,
  `featurePixels`); full LOD for shadows-independent callers, stable shadow LOD
  from `shadowDetail` (macro + meso silhouette, no micro/fine).
- `float cloudLodPixelAngle(vec3 viewDir)` — screen-space pixel angle from
  view-dir derivatives with resolution fallback.
- `CloudLod cloudComputeLod(int tier, float distance, float pixelAngle, float thickness)`
  — projected-pixel LOD from formation/feature sizes and `sky.cloudLodA/B`
  controls; continuous smoothstep bands with no seed/identity changes.
- `float cloudFbmLod(vec3 p, int octaves, float pixelDomain)` — band-limited
  value-noise fBm attenuating octaves whose wavelength falls below the pixel
  footprint (normalised; 0.5 fallback when all weights vanish).
- `float cloudPuffSDFLod(vec3 p, int tier, CloudLod lod)` — LOD-aware
  conservative SDF (extra growth lobes/protrusions collapse toward parent
  volumes; anvil/macro preserved; contains no LOD offset/seeds).
- `float cloudSlabDensityFromSdfLod(vec3 pos, int tier, bool cheap, float sdfW, CloudLod lod)`
  / `float cloudSlabDensityLod(vec3 pos, int tier, bool cheap, CloudLod lod)` —
  LOD-aware density using filtered fBm, faded detail/erosion/internal variation
  while preserving the inward-only support contract.
- `float cloudCheapDensityAndSdf(vec3 pos, CloudLod lod, out float skipDist)` /
  `cloudLightOpticalDepth(..., CloudLod lod)` / `cloudEvaluateSampleLighting(...,
  CloudLod lod)` — LOD propagated through light march and lighting.
- `vec2 cloudWarpOffset(vec2 sp, int tier)` — animated density-domain warp.
- `float cloudShapeCoverage(float n, float coverage)` — coverage remap.
- `float cloudSlabDensityFromSdf(vec3 pos, int tier, bool cheap, float sdfW)`
  — hierarchical density (base noise, core/periphery variation, inward-only
  erosion, profile vertical profile); returns 0 whenever `sdfW >= 0` so density
  support is strictly inside the SDF envelope. Cheap path removes warp/detail/
  erosion for the light march.
- `float cloudSlabDensity(vec3 pos, int tier, bool cheap)` — standalone
  density wrapper computing `cloudPuffSDF`.
- `float cloudDensityCheapAt(vec3 pos)` — sum of cheap tier densities times
  `densityScale`.
- `float cloudPhaseHG(float cosTheta, float g)` — Henyey-Greenstein phase.
- `bool cloudSlabIntersect(vec3 origin, vec3 dir, float base, float thickness, out float t0, out float t1)`
  — slab interval.
- `vec4 raymarchClouds(vec3 camPos, vec3 viewDir, vec3 sunDir, vec3 sunColor, vec3 skyBackground, float dayFactor, int maxSteps)`
  — full volumetric march; conservative skip advances by
  `sdfW * 0.9 + 1e-3` (no forced `dtSmall` floor), adaptive steps inside,
  returns premultiplied colour/alpha scaled by `sky.exposure`/`sky.cloudTint`.
- `float cloudShadowTierContribution(vec3 worldPos, vec3 sunDirTo, float invY, int tier, float baseHeight, float thickness, float density, float weight, bool cheap)` — Phase 6 per-tier projected shadow optical-depth contribution with altitude/thickness penumbra and slab thickness weighting.
- `float cloudShadowFieldEx(vec2 xz, int tier, float softness01, bool cheap)`
  — per-tier shadow field gated by SDF occupancy, profile probe height and
  vertical profile; detail mix preserved; Phase 5 shadow LOD used.
- `float cloudShadowField(vec2 xz, int tier)` — default-softness wrapper.
- `float cloudSunTransmittanceEx(vec3 worldPos, vec3 sunDirTo, bool cheap)` /
  `cloudSunTransmittance()` / `cloudSunTransmittanceLite()` /
  `cloudLightTransmittance()` — shared sun/lunar cloud-shadow transmittance; Phase 6 accumulates optical depth across tiers with sun-slant factor and applies `cloudShadowParams.x/y` optical-depth scale/floor.
- `float cloudShadowAt(vec3 worldPos)` — combined cloud shadow.
- `vec3 cloudApproxForReflection(vec3 reflDir, vec3 sunDir, float dayFactor)`
  — single-sample cloud colour for reflections.
- `vec3 cloudDebugView(vec3 camPos, vec3 viewDir, vec3 sunDir, int mode)` —
  modes 1–10 preserved; Phase 5 modes 24–27 add LOD factors (R meso, G micro,
  B fine), projected formation pixel heat, LOD transition bands and hierarchy
  components weighted by LOD; Phase 6 modes 28–29 add cloud shadow optical
  depth and local spatial precipitation heat; existing modes 1–27 preserved; 11 morphology components (R base, G lobes/protrusions,
  B anvil), 12 profile identity, 13 continuous SDF distance/contours,
  14 core/shell density structure, 15 SDF/density consistency (red must stay
  absent; green full density, blue cheap density).

### `AuroraIfs.glsl`

Shared IFS (iterated function system) description after Inigo Quilez's
IFS-fractal article, included by both aurora compute passes and `Aurora.glsl`.
The four affine contractions (`k0` axis squash, `k1` rotated squash, `k2`/`k3`
sheared folds) are the previous seed maps scaled by 0.7, so `|det A|` =
0.1274, 0.134456, 0.129409, 0.1078 and the sum is ~0.4991 < 1 (a proper fractal
attractor).

- `vec2 auroraIfsMap(uint k, vec2 p)` — apply affine map `k` (`k == 0`: `x' =
  0.35x - 0.55`, `y' = 0.364y - 0.35`; `k == 1`: `x' = 0.35x + 0.084y + 0.55`,
  `y' = -0.084x + 0.364y - 0.35`; `k == 2`: `x' = 0.294x - 0.175y - 0.10`,
  `y' = 0.175x + 0.336y + 0.55`; `k == 3`: `x' = 0.28x + 0.154y + 0.12`,
  `y' = -0.14x + 0.308y - 0.65`); `k` must be in 0..3.
- `uint auroraIfsPick(float u)` — transform selection proportional to `|det A|`;
  cumulative thresholds `0.255277`, `0.524694`, `0.784001`, else `3`.
- `vec2 auroraIfsTwist(vec2 p, float twist, float sinPhase)` — rotation by
  `twist * (1.8 * p.x + 0.65 * sinPhase)` via `mat2(ct, st, -st, ct)`.
- `float auroraIfsAddress(float address, uint k)` — base-4 recurrence
  `fract((address + float(k)) * 0.25)`, stays in `[0, 1)`.
- `float auroraIfsRand(inout uint state)` — `state = pcgHash(state)` and return
  `uintToUnitFloat(state)`.

Constants: `AURORA_EXTENT` (`1.2`, p-space half extent), `AURORA_AZ_SPAN`
(`2.4` rad), `AURORA_EL_SPAN` (`0.45` rad), `AURORA_EL_CENTER` (`0.5` rad),
`AURORA_LAYERS` (`3`), `AURORA_MAX_ITERATIONS` (`48`), `AURORA_CHAINS` (`4`,
coincident chaos-game sample chains per bin). The domain constants
(`AURORA_EXTENT`, `AURORA_AZ_SPAN`, `AURORA_EL_SPAN`, `AURORA_EL_CENTER`,
`AURORA_LAYERS`, `AURORA_MAX_ITERATIONS`, `AURORA_CHAINS`) are duplicated in
`SkyRenderer.cpp`; keep both copies equal. Requires `../noise/Perlin.glsl`
(`pcgHash`, `uintToUnitFloat`), included by this file.

### `AuroraVariants.glsl`

Procedural aurora variants (types 1..4) dispatched by `Aurora.glsl`, included
by it after `AuroraIfs.glsl`. Requires the canonical `SkyUniform sky` block
declared first, pulls `AuroraIfs.glsl` (and `noise/Perlin.glsl`) through its
include guard and adds no descriptor bindings, textures, compute passes or
screen-space inputs, so the on-screen sky and equirect reflection probe agree
for the same view direction. Every variant consumes `sky.auroraColorLow/High`,
`sky.auroraIntensity`, `sky.auroraCoverage`, `sky.auroraHeight`,
`sky.auroraTwist` and `sky.auroraGlow` (plus the caller-provided `time =
sky.auroraTime * max(sky.auroraSpeed, 0)` and `nightMask`); `auroraIterations`
is IFS-only and not read here. All variants apply the shared horizon fade
`smoothstep(0, 0.08, dir.y)`, top fade `1 - smoothstep(top*0.72, top, dir.y)`
with `top = max(sky.auroraHeight, 0.05)`, scale by `auroraIntensity` and
multiply by `nightMask`, returning additive linear RGB radiance. Directional
domains use `dir.x/dir.y/dir.z` directly (the vortex uses a world-space
tangent-plane projection instead of an azimuth angle) so the equirect azimuth
seam stays continuous.

- `float auroraShapeFade(float dirY)` — shared horizon/top fade product.
- `float auroraCoverageCore(float field, float coverage)` — density threshold
  on a `[0, 1]` field: `threshold = 1 - 0.92 * clamp(coverage, 0, 1)`, returns
  `smoothstep(threshold, threshold + 0.18, field)`. Coverage 0 gives 0 for the
  whole field range; coverage 1 gives threshold 0.08.
- `float auroraCoverageHalo(float field, float coverage)` — wider
  `smoothstep(threshold, threshold + 0.42, field)` halo at the same threshold,
  gated by `smoothstep(0, 0.08, coverage)` so coverage 0 produces no halo.
- `float auroraGlowBlend(float core, float halo, float glow)` — `core + 0.55 *
  clamp(glow, 0, 1) * max(halo - core, 0)`: glow 0 keeps the core, glow 1 adds
  up to 55% of the surrounding halo.
- `float auroraRidgedFbm(vec3 p, int octaves)` — fixed 4-octave-bound ridged
  fBm in `[0, 1]`: each octave `(1 - |perlinNoise3D(p * frequency)|)^2`,
  amplitude 0.5, frequency 2×, normalised by the amplitude sum; called with
  literal octave counts 1..4.
- `vec3 auroraRidgedNoise(vec3 dir, float time, float nightMask)` — type 1
  ("Ridged Noise"). Two `perlinNoise3D` domain-warp taps (`warpGain = 0.35 +
  0.28 * twist`) plus a `sin` elevation fold with twist; a 4-octave ridged
  curtain sheet sampled at `(q.x*1.35, q.y*0.42 + time*0.05, q.z*1.35)` and a
  2-octave high-horizontal-frequency ray field at `(q.x*5.8, q.y*0.55 -
  time*0.17, q.z*5.8)`; field `clamp(sheet^2 * mix(0.38, 1, rays^2.5) * 1.45,
  0, 1)`; core/halo/glow density; colour mix by `clamp(0.12 + 0.5*address +
  0.38*relElev, 0, 1)` with `address = clamp(0.55*sheet + 0.45*rayCrest, 0,
  1)`; output `colour * density * 0.48 * intensity * fade * nightMask`.
- `vec3 auroraPlasmaCurtain(vec3 dir, float time, float nightMask)` — type 2
  ("Plasma Curtain"). Layered sine domain warp (`p = dir.xz + w * (0.06 +
  0.085*twist) + flow drift`, `flow = time*0.13`), two cross-flowing ribbon
  fields `bandA`/`bandB`, `plasma = smoothstep(0.18, 0.88, 0.5 + 0.5*(0.62*bandA
  + 0.38*bandB))`, sharp vertical curtain ribs `pow(0.5 + 0.5*sin(ribPhase),
  3)` with `ribPhase = p.x*27 + p.y*15 + 2.4*sin(p.y*9 + flow*1.4) + twist*1.25
  * sin(p.x*4 + p.y*6 + flow*0.7) + elev*2`, field `clamp(plasma * mix(0.34, 1,
  ribs) * 1.4, 0, 1)`, colour banding with `0.1 + 0.42*plasma + 0.34*relElev +
  0.12*bandA + 0.12*ribs`; output scale 0.55.
- `vec3 auroraPlasmaVortex(vec3 dir, float time, float nightMask)` — type 3
  ("Plasma Vortex"). World-anchored forward/upper-sky axis
  `normalize(0, 0.42, -1)` with tangent basis `right`/`up`; planar projection
  `q = (dot(dir,right), dot(dir,up)) / max(dot(dir,axis), 0.18)`, `r =
  length(q)`, `theta = atan(q.y, q.x + 1e-5)`, `spin = time*1.15`, localized
  fade `smoothstep(0.10, 0.52, toward) * exp(-r*r*0.55)`; 2-arm outward spiral
  `pow(0.5 + 0.5*sin(2*theta + 5.5*r - spin + warp), 2.4)` with twist warp, a
  4-arm counter-wound swirl `pow(0.5 + 0.5*sin(4*theta - 3.2*r + 0.65*spin -
  0.7*warp), 3.0)` and a faint outer ring at `r = 0.95`; field `clamp(fade *
  (0.72*arms + 0.34*arms2 + 0.16*ring) * 1.35, 0, 1)`; colour mix with
  arms/arms2/elevation; output scale 0.55. The projection uses world-space
  direction vectors only (no azimuth angle), so the equirect seam is continuous.
- `vec3 auroraVerticalVolumetric(vec3 dir, float time, float nightMask)` —
  type 4 ("Vertical Volumetric"). Constant-bound 12-step front-to-back ray
  march along `dir` over `t ∈ [0.26, 1.75]` (`dt = 1.49 / 12`) taking midpoint
  samples `p = dir * t`; per step one `perlinNoise3D` ridged folded sheet
  stretched along Y (`q = (p.x*2.8 + sway + 0.45*p.z, p.y*0.48 + 0.04*time,
  p.z*2.8 - 0.6*sway + 0.35*p.x)` with twist-scaled `sway`) raised to `2.2`,
  analytic vertical pillar striations `pow(0.5 + 0.5*sin(pillarPhase), 4)` with
  `pillarPhase = p.x*24 + p.z*17 + ...`, a vertical profile
  `smoothstep(0, 0.12, alt) * (1 - smoothstep(0.55, 1, alt))` with `alt =
  clamp(p.y / top, 0, 1)`, field `clamp(crest * mix(0.22, 1, pillars) *
  verticalProfile * 1.55, 0, 1)`, core/halo/glow density, per-step colour mix
  by crest/alt/pillars, extinction `sigma = density*3.0`, `a = 1 -
  exp(-sigma*dt)`, emission `trans * colour * a * 0.38`, transmittance
  `trans *= 1 - a` with early break at `trans < 0.02`; returns `accum *
  intensity * fade * nightMask`. Cost: 12 `perlinNoise3D` samples plus gating
  per pixel.

### `Aurora.glsl`

Switchable aurora sampler: type 0 samples the 3-layer `RGBA32F` aurora texture
array at binding 33 (written each frame by
[`computation/weather/`](../../computation/weather/API.md)) and converts its
`r = density`, `g = mean address` texels into radiance; types 1..4 dispatch to
the procedural `AuroraVariants.glsl` functions.

- `vec3 auroraRadiance(vec3 dir, float nightMask)` — aurora radiance along a
  normalized view direction; `nightMask` is `1 - dayFactor`. Returns `vec3(0)`
  when `sky.auroraEnabled == 0u`, `sky.auroraIntensity <= 0`, `nightMask <=
  0.001` or `dir.y <= 0`; the type 0 path also returns `vec3(0)` when the
  mapped uv leaves `[0, 1]²` or the sampled density is 0, so an aurora-free sky
  is unchanged. Reads `sky.auroraEnabled`, `sky.auroraType`,
  `sky.auroraIntensity`, `sky.auroraColorLow/High`, `sky.auroraHeight`,
  `sky.auroraCoverage`, `sky.auroraSpeed`, `sky.auroraTwist`, `sky.auroraGlow`,
  `sky.auroraTime` and (type 0) `sky.auroraFrame`.

Dispatch: numeric type `int(sky.auroraType + 0.5)`; values outside
`[-0.5, 4.5)` and non-finite values fall back to 0 (the pre-dispatch range
test avoids `int(NaN/Inf)` while matching the numeric mapping).

| Value | Type | Path | Look |
|-------|------|------|------|
| 0 | Ifs ("IFS Fractal") | texture array binding 33 | existing IFS curtains |
| 1 | RidgedNoise ("Ridged Noise") | `auroraRidgedNoise` | ridged-fBm vertical curtains/rays, sharp crests |
| 2 | Plasma ("Plasma Curtain") | `auroraPlasmaCurtain` | flowing sine plasma ribbons + vertical ribs |
| 3 | PlasmaVortex ("Plasma Vortex") | `auroraPlasmaVortex` | swirling spiral/ring vortex around upper sky |
| 4 | VerticalVolumetric ("Vertical Volumetric") | `auroraVerticalVolumetric` | 12-step ray-marched vertical volumetric curtains |
| other | fallback | IFS (0) | existing IFS curtains |

All types share `time = sky.auroraTime * max(sky.auroraSpeed, 0)` and the
shared early-outs above; invalid values fall back to 0.

Type 0 mapping and shading (unchanged): `el = asin(clamp(dir.y, -1, 1))`, `az
= atan(dir.z, dir.x) - time*0.06 + 0.03*sin(el*5 + time*0.4)`, `p =
(az/AURORA_AZ_SPAN, (el - AURORA_EL_CENTER) / AURORA_EL_SPAN)`, `uv = p / (2 *
AURORA_EXTENT) + 0.5`, layer = `clamp(int(sky.auroraFrame + 0.5), 0,
AURORA_LAYERS - 1)`. Colour = `mix(auroraColorLow, auroraColorHigh,
clamp(0.15 + 0.55*address + 0.35*el, 0, 1))`, radiance = `colour * density *
auroraIntensity`, multiplied by `smoothstep(0, 0.08, dir.y)`, `1 -
smoothstep(top*0.72, top, dir.y)` with `top = max(sky.auroraHeight, 0.05)` and
`nightMask`. For type 0, `auroraCoverage`, `auroraTwist`, `auroraIterations`
and `auroraGlow` are consumed by the IFS compute passes, not by this sampler;
for types 1..4 the sampler passes `time`/`nightMask` to the variant functions,
which consume all shared `sky.aurora*` controls directly (`auroraIterations`
stays IFS-only; `auroraFrame`/`skyAuroraTex` are unused by types 1..4).

### `Stars.glsl`

- `float starHash(ivec3 c, int salt)` — direction-cell hash.
- `vec3 starField(vec3 dir, float mask)` — direction-space star field; `mask` gates the whole field.

### `CelestialSphere.glsl`

`celestialAirmass()`, `celestialTransmittance()` and `celestialHaze()` live in `MoonAtmosphere.glsl` (included above) and are shared by the stars and Moon.

- `vec3 celestialMapDirection(vec3 dir)` — world direction → galactic photo frame (`sky.starMapTilt`, `sky.starMapYaw`).
- `vec3 celestialStarMap(vec3 dir, float mask)` — equirectangular star photo, falling back to `starField()`; physical view direction only, never scaled by Moon Illusion.
- `vec3 celestialMoon(vec3 dir, vec3 moonDir, vec3 sunDir)` — lit Moon disc with phase from the physical scene sun. `moonDir`/`moonDirection` is the authoritative physical direction; the disc is centred on the refraction-lifted `sky.moonApparentDirection`, uses `sky.moonAngularRadius * sky.moonApparentMagnification` and vertical compression `sky.moonAtmosphereParams.z`. When `sky.moonTexturesEnabled != 0`, it samples the lunar albedo at binding 30, the tangent-space normal at 31 and the packed roughness/AO/height at 32, mapping the near-side normal to the lunar equirectangular frame; otherwise it uses the procedural surface. Haze only affects transmittance/halo, never magnification.
- `vec3 celestialMoonBoundaryDebug(vec3 dir)` — debug overlay drawing the physical angular radius (red) and apparent magnified radius (green) rings around the physical and apparent directions (view 128).

### `WindField.glsl`

- `vec3 windFbm3(vec3 p, float time)` — raw vector-valued fBm velocity; `|v| ≤ 1`.
- `vec3 windAmbient(vec3 p, float time)` — fBm gust velocity in m/s.
- `vec2 windTornadoCenter(WindTornado t, float time)` — world XZ funnel center including wander/drift.
- `vec3 tornadoVelocity(WindTornado t, vec3 p, float time)` — one Rankine funnel's velocity.
- `vec3 windSVF(vec3 p, float time)` — ambient + all active tornadoes, the shared space-velocity field.

### `Gerstner.glsl`

- `WaterWaveField waterWaveField(vec3 xyz, float time, float depth, float amp, vec2 waveDirIn, WaterParamsNamed wp, bool withFoam, int octBudget, vec2 dPosdx, vec2 dPosdy)` — legacy single Gerstner train when `wp.waveSpectrumModel == 0` (bit-compatible, corrected shore fade metres) or the multi-band spectral sum (up to `min(wp.waveComponentCount, 4, octBudget)` bands with wavelength/amp weight/speed/steepness/direction offset/spread/phase/weight, spectral envelope model, spread side lobes, wave-group envelope, deterministic phase warp with analytic gradient, cross-swell, shoaling/refraction/breaking). Populates `height`, analytic `grad` (J^-T gParam), `disp`, `swell`/`swellSlope` (dominant crest/curl), `breaking`, `steepness`, and (with `withFoam`) `foam`/`contact` probability. Early-outs zero when `!wp.enableWaves`, `amp <= 0` or `octBudget <= 0`.
- `float waterSpectrumBandWeight(int model, float wavelength, float peakWavelength)` — analytic PM/JONSWAP/Phillips envelope weight.
- `vec3 waterRippleNormal(vec3 normal, vec3 baseN, vec3 basePos, vec2 waveDir, float time, WaterParamsNamed wp, float detail)` — FBM + finest spectral-band normal perturbation in the tangent frame of the undisplaced base normal; scales with `surfaceRippleScale`, `surfaceRippleIntensity`, `smallWaveDetail` and quality-scaled octaves.

### `WaterShoreline.glsl` (new)

- `WaterShoreState waterShoreState(WaterParamsNamed wp, float depth, vec2 waveDir, float crest, float slope, float time, vec3 p)` — depth (measured or `<0` deep sentinel), shoaling influence, bounded Green's-law-like `shoalGain`, continuous breaking/surf zone, deterministic swash phase with spatial hash variation, run-up/backwash weights and shore direction.
- `vec2 waterShoreRefractDir(WaterParamsNamed wp, vec2 waveDirIn, float shoaling01)` / `(..., vec2 depthGrad)` — blend wave propagation toward the authored shore direction (or supplied depth gradient).
- `float waterShoreHeightScale(WaterShoreState s, WaterParamsNamed wp)`, `float waterBreakingCurl(float crest, float slope, float breaking)`, `float waterShoreRunupOffset(WaterShoreState s, WaterParamsNamed wp)`.

### `WaterOptics.glsl` (new)

- `vec3 waterEffectiveExtinction(WaterParamsNamed wp)`, `float waterColumnDepthFade(...)`, `vec3 waterColumnTransmittance(...)`, `vec3 waterColumnShade(WaterParamsNamed wp, vec3 bedColor, float thickness, float tintShoreFade)` — turbidity/suspended-particle absorption + visibility-limited column with depth-dependent shallow/deep/sediment colour (legacy parity when new fields are zero).
- `float waterFresnelReflectance(WaterParamsNamed wp, vec3 N, vec3 V, float roughness, float distance)`, `float waterReflectionMix(WaterParamsNamed wp, vec3 N, vec3 V, float roughness, float distance)` — F0 Schlick Fresnel + roughness/distance stability, preserving `fresnelPower`/`reflectionStrength`/`uniformReflection`.
- `float waterReflectionRoughness(WaterParamsNamed wp, float distance, float windSpeed)`, `float waterRefractionRoughness(...)`, `vec3 waterRoughNormal(vec3 N, vec3 p, float time, float roughness)` — deterministic micro-normal roughness/LOD.
- `float waterCausticFocus(WaterParamsNamed wp, vec3 p, float time, float depth)`, `vec3 waterCausticIrradiance(WaterParamsNamed wp, vec3 p, float time, float depth, vec3 sunColor)` — inverse-Jacobian wave-curvature focusing with softness clamp, depth scale, shared clock, transmittance.
- `vec3 waterGlitterSpecular(WaterParamsNamed wp, vec3 Nw, vec3 V, vec3 toSun, vec3 p, float time, vec3 sunColor, float detail)` — deterministic micro-facet sun glitter in `glitterIntensity`.

### `WaterEnvironment.glsl` (new)

Requires `SceneBindings.glsl` (`sky`) and `WindField.glsl` (`windSVF`) included/available (water prelude provides them). `struct WaterEnvironment` fields: `windSpeed`, `windNorm`, `windDir`, `rain`, `storm`, `waveAmpScale`, `roughness`, `whitecapBoost`, `waveDir`, `flowDir`, `flowSpeed`, `flowMix`.
- `WaterEnvironment waterEnvironmentSample(WaterParamsNamed wp, vec3 p, float time)` — shared wind/rain/storm response, wind-vs-authored wave direction, flow/terrain-derived current.
- `vec2 waterRainRippleGradient(WaterParamsNamed wp, vec3 p, float time)` — deterministic expanding rain rings + chop scaled by `rainResponse` and live `sky.precipitationFx.x`.
- `vec2 waterFlowChopGradient(WaterParamsNamed wp, vec3 p, vec3 N, float time, WaterEnvironment env)` — river/rapids longitudinal chop + localized turbulence + waterfall steep-sheet streaks.
- `float waterFlowSheetFoam(WaterParamsNamed wp, vec3 p, vec3 N, float time, WaterEnvironment env)` — steep waterfall/rapids whitewater.

### `Foliage.glsl`

- `vec3 applyFoliageTint(vec3 albedo, float weight)` — blends the authored
  albedo toward `ubo.foliageTint * (0.35 + 1.25*luma)` by
  `ubo.foliageTintStrength * weight`. The luminance term keeps the source
  texture's light/dark detail while the season colour replaces its hue.

Call it with weight 1 for grass blades/impostors, with the captured leaf mask
for tree impostors (their trunks stay authored), and with the material-blend
weight for `MaterialKind::Foliage` (3) in `SolidSurface`. Zero strength is the
authored look.

### `Snow.glsl`

- `bool snowActive()` — true when `sky.snowEnabled != 0`, `snowAmount > 0` and `snowMaxHeight > 0`.
- `float snowNoise01(vec3 p)` — one smooth low-frequency organic 0..1 sample at `sky.snowNoiseScale`; fine detail comes from the Snow_001 texture instead of a second noise octave.
- `void snowSample(vec3 p, vec3 n, out float presence, out float height, out float noise01)` — one full sample; `n` is the base terrain normal.
- `float snowPresence(vec3 p, vec3 n)` — albedo coverage in [0,1] (amount applied).
- `float snowWetness(vec3 p, vec3 n)` — melt-crust wetness factor in [0,1] derived from the same altitude temperature, noise, melt/freeze span and slope gate as `snowSample()`; 0 below freezing, peaks near the melt transition while coverage exists and fades at full melt. Shading-only (no geometry/Lipschitz change).
- `float snowHeight(vec3 p, vec3 n)` — outward geometric offset in metres.
- `vec3 snowHeightGradient(vec3 p, vec3 baseN)` — world-space gradient of the height field (tetrahedron stencil).
- `vec3 snowSurfaceNormal(vec3 p, vec3 baseN)` — `normalize(baseN - grad(snow))`, for the raster/bump path.
- `vec3 snowAdjustNormal(vec3 p, vec3 baseN, vec3 fieldN)` — adds the snow gradient to an existing field normal (raymarch path).
- `float snowHeightBound()` — conservative maximum offset, used by the root AABB and march band.
- `float snowFeatureWavelength()` — `0.5 / snowNoiseScale`, the march feature band.

`Snow.glsl` also declares `const int SNOW_MATERIAL_INDEX = 9`, the authored
`assets/textures/Snow_001` material. `SolidSurface.glsl` samples its COLOR/NORMAL/
ROUGH/OCC maps with triplanar mapping for the visible snow surface; the dynamic
layer still owns the procedural depth field.

### `WaterFoam.glsl`

- `float waterFoamNoise(vec3 p, float time, WaterParamsNamed wp)` — advected two-octave `perlin2()` breakup noise in [0,1] at `foamNoisePeriodScale` and `foamNoiseSpeed`.
- `float waterShoreFoamMask(float depth, WaterParamsNamed wp)` — shared near-shore depth mask: returns 0 for unavailable depth (`depth < 0`), otherwise a squared falloff over the edge-derived `foamContactWidth` band (`waterline -> bandEdge`). Reused by both crest and contact foam so the calibrated width/edge controls the whole near-shore foam belt.
- `float waterWhitecapFoam(float crest, float slope, float depth, vec3 p, float time, WaterParamsNamed wp)` — open-water wind whitecaps from `foamWhitecapThreshold`/`foamWhitecapStrength`/`windWhitecapResponse`/`foamSpread`.
- `float waterCrestFoam(float crest, float slope, vec3 p, float time, float depth, WaterParamsNamed wp)` — legacy near-shore crest foam plus profile whitecap, breaking/curling whitewater (`WaterShoreState.breaking`), flow/turbulence/obstacle foam and rain splash; honors edge/coverage/trail/decay/noise/colour-amount.
- `float waterContactFoam(float depth, float crest, vec3 p, float time, WaterParamsNamed wp)` — legacy crest-pulsed shoreline line or (when swash fields are enabled) depth-shifted run-up/backwash band + wet-sand trailing foam; returns 0 when `depth < 0`.
- `float waterFlowSheetFoam`/flow foam is consumed inside `waterCrestFoam` via `flowMode`/`flowTurbulence`/`flowObstacleInteraction`/`foamTurbulenceStrength`/`foamSplashStrength`.
- `vec3 waterFoamRadiance(WaterParamsNamed wp, vec3 sunColor, float sunVisibility)` — white foam diffuse + ambient floor from `foamColor`, `foamDiffuseFloor` and `foamAmbient`.
- `float waterVolumetricPhase(float cosTheta, float g)` — normalised Henyey-Greenstein phase.
- `vec3 waterVolumetricInscatter(WaterParamsNamed wp, vec3 viewDir, vec3 sunDir, float depth, vec3 sunColor)` — single-scattering water-column in-scatter using `volumetricStrength`, `volumetricDensity`, `volumetricPhaseG`, `volumetricColor`; folded into the refracted side before Fresnel composition.
- `vec2 waterFallbackWaveDir(WaterParamsNamed wp)` — normalized authored wave direction fallback for the water shore-direction debug view.

## Types

| Type | Definition / fields | Contract |
|------|---------------------|----------|
| `WindTornado` | `vec4 a` baseX/baseZ/groundY/radius; `vec4 b` height/strength/direction/phase; `vec4 c` delta_time/active/wander radius/wander speed; `vec4 d` driftVelX/driftVelZ/swing amplitude/swing frequency | From [`../../ubo/WindField.glsl`](../../ubo/WindField.glsl); std140, 64 B stride. |
| `WindField` | `ambientA`, `ambientB`, `ambientC`, `tornadoes[4]`, `counts` | Canonical block at set 0 binding 27; 320 B. |
| `WaterWaveField` | `float height`, `vec3 grad` (y = 0), `float foam`, `float contact`, `float calmMask`, `float swell`, `float swellSlope`, `float breaking`, `float steepness`, `vec2 disp` | Returned by `waterWaveField()` (struct definition unchanged for compatibility). Overhaul populates `breaking`, `steepness`, `foam` and `contact`; `swell` carries the breaking-curled dominant crest. |

Shared constants:

| Constant | Value | Meaning |
|----------|-------|---------|
| `ATMOSPHERE_LUMA` | `vec3(0.2126, 0.7152, 0.0722)` | luminance weights |
| `ATMOSPHERE_MAX_OPTICAL_DEPTH` | `40.0` | `exp(-tau)` clamp |
| `STAR_CELLS` | `120.0` | direction cells per unit vector |
| `STAR_RADIUS_FRACTION` | `0.20` | star disc radius as a fraction of a cell |
| `STAR_OCCUPANCY` | `0.014` | fraction of cells hosting a star |
| `CLOUD_WIND_SHEAR_SECONDS` | `90.0` | gust → domain gain |
| `CLOUD_WIND_SHEAR_MAX` | `3.0` | soft saturation in domain units |
| `CELESTIAL_PI` | `3.14159265358979323846` | local pi |
| `AURORA_EXTENT` | `1.2` | IFS p-space half extent (duplicated in `SkyRenderer.cpp`) |
| `AURORA_AZ_SPAN` | `2.4` | aurora azimuth span (rad) |
| `AURORA_EL_SPAN` | `0.45` | aurora elevation span (rad) |
| `AURORA_EL_CENTER` | `0.5` | aurora centre elevation (rad) |
| `AURORA_LAYERS` | `3` | aurora texture array layers (frames in flight) |
| `AURORA_MAX_ITERATIONS` | `48` | chaos-game hard loop bound |
| `AURORA_CHAINS` | `4` | coincident chaos-game sample chains per bin |
| `WAVE_BANDS` / `WAVE_MAX_BANDS` | `1` / `4` | legacy compatibility constant / maximum spectral band slots (active count = `wp.waveComponentCount` clamped to 1..4 and detail budget) |
| `WAVE_BAND_K`, `WAVE_BAND_AMP`, `WAVE_BAND_STEEP`, `WAVE_BAND_PHASE` | single-band arrays | per-band wavenumber, amplitude, steepness and phase offset |

## Contracts

- Binding contracts: `SkyUniform sky` is set 0 binding 6 (binding 21 in the post-process set); `skyStarMap` is binding 29; the lunar albedo/normal/packed-surface maps are bindings 30/31/32; `skyAuroraTex` is a `sampler2DArray` at binding 33; `WindField windField` is binding 27; `atmosphereTransmittanceLut` is binding 49 and `atmosphereSkyLut` (`sampler3D`) is binding 50 (scene set); `atmosphereFogMapTex` is post-process set 0 binding 44. All are declared by this folder; do not redeclare them in consumers.
- All sky parameters arrive in `SkyUniform sky`; the type is canonical and mirrored by `src/render/gpu/ubo/SkyUniform.hpp`. Do not redeclare the block in more than one include of a module.
- `MoonAtmosphere.glsl` itself declares no bindings and is included by `CelestialSphere.glsl` and `Atmosphere.glsl`; it reads only `sky`.
- `Atmosphere.glsl` deliberately does not depend on `ubo`; it takes the sun direction and ray origin explicitly. It clamps optical depth so transmittance stays finite in [0,1].
- `AtmosphereLut.glsl` returns the legacy/unit path whenever the atmosphere is disabled or `sky.atmosphereModel.x < 0.5`, so `AtmosphereSettings::model = ArtisticGradient` preserves the pre-Phase 9 look; `AtmosphereCheap.glsl` is included only by `OCTREE_WATER_ONLY_SHADE` water paths and exposes the same names so shared water call sites compile unchanged. `TerrainFog.glsl` is a no-op unless `sky.atmosphereEnabled != 0u`, `sky.atmosphereFogMap.x > 0.5` and `sky.atmosphereFog.x > 0.0`; host fog-map packing supplies origin/inv size and climate coverage/mean temperature in `SkyUniform`.
- Cloud functions read `sky`; the tier order is 0 low, 1 mid, 2 high. `Clouds.glsl` owns the shared wind sampling (`windSVF`) and the hierarchical conservative puff SDF. Morphology parameters are packed as `sky.low/mid/highMorphology` (profile id, formationScale, verticalDevelopment, lobeScale) and `*MorphologyDetail` (complexity, anvil, edgeErosion, internalDensityVariation).
- Stars and the celestial map are functions of the **view direction**, never screen-space positions, so the sky dome and the equirectangular probe agree. Stars, constellations and the Milky Way use the physical view direction only and are unaffected by Moon Illusion; only the Moon disc and halo use `sky.moonApparentDirection`/`moonApparentMagnification`/`moonAtmosphereParams`. `CelestialSphere.glsl` needs `skyStarMap` at binding 29 and the lunar albedo/normal/packed-surface maps at bindings 30/31/32.
- `Aurora.glsl` is a pure function of `dir`, the `sky.aurora*` fields and the global sky clock (`sky.auroraTime`, scaled by `auroraSpeed`); type 0 additionally reads the frame's layer of `skyAuroraTex` (binding 33, layer `sky.auroraFrame`). The texture is produced before the sky pass by [`computation/weather/`](../../computation/weather/API.md); the 3-layer array is a frame-in-flight ring, not temporal accumulation, and each frame replays deterministic per-thread orbits, so the density is stable and only the twist phase animates it. Both sky shaders call `auroraRadiance(dir, 1 - dayFactor)` and add it before the cloud march. Shared early-outs return zero when `auroraEnabled == 0u`, by day (`nightMask <= 0.001`), below the horizon (`dir.y <= 0`) or with `auroraIntensity <= 0`, so an aurora-free sky is unchanged; the type 0 sampler also returns zero outside the texture patch or when the sampled density is 0. Types 1..4 (`AuroraVariants.glsl`) are procedural sky-fragment functions with no extra bindings or textures and consume all shared controls directly in the sampler (`auroraCoverage`, `auroraTwist`, `auroraGlow`, `auroraHeight`, colours, intensity, speed/time), while `auroraIterations` remains IFS-only. Type dispatch is numeric `int(sky.auroraType + 0.5)` with 0 Ifs, 1 RidgedNoise, 2 Plasma, 3 PlasmaVortex, 4 VerticalVolumetric; invalid/out-of-range/non-finite values fall back to 0. All variants produce additive linear RGB radiance with the shared horizon fade `smoothstep(0, 0.08, dir.y)` and top fade `1 - smoothstep(top*0.72, top, dir.y)` (`top = max(sky.auroraHeight, 0.05)`) multiplied by `nightMask`; procedural direction domains avoid the equirect azimuth seam (the vortex uses a world-space tangent projection rather than an azimuth angle). Values are sanitised by `SkySphere::fillSkyUniform` (`src/world/weather/AuroraSettings.hpp`); the IFS domain constants are duplicated in `SkyRenderer.cpp` and must match `AuroraIfs.glsl`. Type 0 limitations: fixed 256x256 single azimuth/elevation patch, 8-bit quantised per-bin mean address (colour bands are per cell), and compute cost scales with `iterations` per thread (262144 accumulate threads at 256x256). Procedural limitations/costs: RidgedNoise evaluates two domain-warp Perlin taps plus 4- and 2-octave ridged fBm; Plasma and PlasmaVortex are sine-only; VerticalVolumetric evaluates 12 constant-bound `perlinNoise3D` samples per pixel (one per step) plus per-step coverage/glow gates. Types 1..4 have no texture-patch restriction and are plain direction/time functions safe in both the on-screen sky and equirect shaders.
- `Dust.glsl` is a pure procedural volume (no particle simulation, no
  per-frame CPU state beyond the dust fields of `SkyUniform`). It requires the
  canonical `sky` block and the shared `windField` block (set 0 binding 27,
  declared by `WindField.glsl`), includes `Perlin.glsl` and `SdfNoise.glsl`
  itself, is fragment-stage only (uses `gl_FragCoord` for the march dither),
  and returns premultiplied radiance/opacity `(rgb, 1 - trans)` composited as
  `finalColor = finalColor * (1 - a) + rgb`. Disabled mode
  (`sky.dustMode.x < 0.5`) costs one uniform compare in the consumer. The
  per-pixel cost scales with `steps * (3 + octaves)` noise evaluations
  (defaults 20 steps, 3-4 octaves; clamps 8..64 steps, 1..6 octaves); the
  single shared-wind probe per ray samples `windSVF` once.
- `AtmosphericSdf.glsl` reuses `BrushSdfPrimitives.glsl` (no shape copies), includes `noise/Perlin.glsl` for the Perlin FBM positioning mode and organic rotation, includes `WindField.glsl` for the shared wind velocity samples, requires the canonical `sky` block, the consumer's binding-27 `windField` block and the post-process surface bindings 34..41 (scene UBO, four material texture arrays, materials/brush-map/water-params SSBOs), and declares those bindings itself. Surface shading is selected by `sky.atmSdfMotion.z` / `.w`: Solid samples the selected brush/material (triplanar textures + scene lights), Water uses the selected water-palette layer with the wind/ripple normal and Fresnel sky reflection. Positioning is configurable via `positionMode` (0 Fibonacci golden-ratio sequence, 1 procedural blue-noise IGN projections — a procedural blue-noise-like hash, not a precomputed texture, 2 Perlin FBM with a fixed domain phase and 5× full-range fBm normalization); every mode produces offsets in `[-1, 1]^3 * jitter`, with jitter clamped to `<= 0.25` so the offset centers stay within the 2x2x2 cell neighborhood. The optional cell-space mask (`atmSdfMask`/`atmSdfMaskParams`) skips cells below its coverage threshold and scales surviving cells from `maskMinScale` at the blob edge to 1.0 in the core using Perlin fBm or ridged Perlin noise; disabled mode costs one compare and enabled mode adds one scalar mask eval per candidate cell per step. Two default-off motion toggles in `sky.atmSdfMotion` extend behavior: `x` (`windDrivenPositions`) samples `windSVF` at each cell center on the shared wind clock and blends the cell offset toward the local wind direction inside the same jitter envelope; `y` (`organicRotation`) replaces the uniform world-Y spin with a per-cell Perlin-noise tumbling quaternion driven by `rotationSpeed` (0.5 rad/s at 0). Perlin FBM is expensive (three scalar fBm evaluations per candidate cell per ray-march step, with octaves scaling the cost); wind motion adds one `windSVF` sample per cell per step and organic rotation three single-octave Perlin taps per cell per step only when enabled. Shape `sdfType` 10 (SVG extrusion) renders the tapered-capsule fallback from the packed params exactly like the brush preview, `boundRadius` is assumed conservative for cell pruning, and a shape whose bound radius exceeds about half the spacing can spill outside the 2x2x2 candidate cells and be clipped (keep spacing comfortably larger than the bound radius). Disabled mode (`atmSdfMode.x < 0.5`) returns alpha 0; the post composite gates on the same field so disabled costs one uniform compare.
- The wind field is a pure function of position and the caller's clock; there is no authored direction. Vegetation, clouds, SDF smoke, water and the wind passes must sample `windSVF()` rather than inventing a wind vector.
- `windFbm3()` clamps frequencies and octave count (`WIND_FBM_MAX_OCTAVES`); keep the caller's octaves within the compile-time bound.
- Wave direction and amplitude are caller-supplied and already wind-blended; the train adds no direction of its own. The normal is the inverse-transpose Jacobian of the Gerstner sum (not finite differences), so the raster and raymarched paths agree. `waterRippleNormal()` uses the undisplaced base normal for its tangent frame. Do not treat `WaterWaveField.foam`/`contact` as produced by `waterWaveField()`; `WaterFoam.glsl` derives both from the returned crest profile/slope and column depth.
- `snowSample()`/`snowHeight()` take the **base** terrain normal for the procedural depth field; the raymarch coverage uses the final snow-gradient-perturbed normal so the slope gate does not jump at octree cell seams. `snowWetness()` is evaluated with the same base normal at the shading hit and only modulates albedo/roughness/reflection.
- `snowHeight()` is the only geometric term. The raymarch subtracts it from the field; the shading path samples Snow_001 for albedo/normal/roughness/AO and uses the snow gradient for the normal correction.
- The SDF shadow march evaluates `rmFieldEx` with `rmShadowFieldPass`, which skips the snow shell and traces the base terrain; the near-origin cell skip removes false cell-shaped self-shadows.
- All snow thresholds are sanitised on the CPU (`SnowSettings` in `src/world/weather/`); the GLSL still uses defined `smoothstep`/division forms for edited live values.
- Related API: [`../API.md`](../API.md), [`../../ubo/API.md`](../../ubo/API.md), [`../../ssbo/API.md`](../../ssbo/API.md), [`../../types/API.md`](../../types/API.md), [`../noise/API.md`](../noise/API.md), [`../sdf/API.md`](../sdf/API.md), [`../vegetation/API.md`](../vegetation/API.md), [`../../renderer/sky/API.md`](../../renderer/sky/API.md), [`../../renderer/wind/API.md`](../../renderer/wind/API.md), [`../../../docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex`](../../../docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex), [`../../../docs/specs/celestial-sky.md`](../../../docs/specs/celestial-sky.md), [`../../../docs/specs/foliage_variations.md`](../../../docs/specs/foliage_variations.md).

- `float snowHeightLipschitzWorld(float normalLip)` — conservative world-space Lipschitz bound of `snowHeight(p, n(p))` with `normalLip >= ||Dn||_2`: includes Temperature lapse/jitter, `perlinNoise3D` octave (`0.5*21.25*noiseScale`), `tempCoverage` and slope smoothstep slopes, wind sastrugi, flatness and compaction product rule. Used by `rmFieldExLip()` for conservative snow-layer stepping.

## SurfaceWaterCommon.glsl / SurfaceWater.glsl / Lightning.glsl

- `SurfaceWaterCommon.glsl` — word-layout contract (header words 40, tile words 4, cell words 12); compute vs fragment binding blocks (`SurfaceWaterBlock`, `SurfaceWaterScratch`, `SurfaceWaterRain`, `SurfaceWaterImpacts`, `SurfaceWaterStats`); helpers `swParam*()`, `swCellsWordOffset()`, `swTileSlot()`, `swTileFromWorldCell()`, `swCellIndex()`, `swReadCellFrom()`, `swReadCellScratch()`, `swActiveRainCount()`, `swHash()/swRand()`.
- `SurfaceWater.glsl` — `SurfaceWaterSample surfaceWaterSample(vec3 worldPos)`, `SurfaceWaterShading sampleSurfaceWaterShading(vec3 worldPos)` (fields depth/wetness/puddle/ripple/depthScale/rippleXZ), `vec2 surfaceWaterRippleNormal(vec2 xz, float energy, float phase, float rainAmount)`, `vec2 waterLayerRainRipple(vec2 xz, float detail)`.
- `Lightning.glsl` — `float lightningFlashAmount()`, `vec3 lightningFlashColor()`, `vec3 lightningDirection()`, `vec3 lightningSkyRadiance(vec3 dir)`, `vec3 lightningSurfaceLighting(vec3 N, vec3 V, vec3 albedo, float specPower)`, `vec3 lightningWaterSpecular(vec3 N, vec3 V, float roughness)`.


## `EarthAtmosphere.glsl` / `EarthClouds.glsl` (TASK 04)

`EarthAtmosphere.glsl` declares no uniforms/bindings and depends only on its
argument block (`EarthDS`, `EarthAtmoMedium` built by `earthAtmoMedium(vec4 shape,
vec4 shape2, vec4 betaR, vec4 betaM, vec4 betaO, vec4 haze, vec4 density)`):

- `earthRaySphereDS(oHi, oLo, dir, radius, out tNear, out tFar)` — stable
  double-single sphere roots for camera-relative planet-fixed rays.
- `earthApplyRadialResidual(p, residual, out radius)` — radial residual
  correction preserving double-derived altitude.
- `earthAtmoRayleighDensity/MieDensity/OzoneDensity`,
  `earthAtmoExtinctionAt(altitude, medium)` — exponential/Rayleigh/Mie/Gaussian
  ozone/visibility-haze extinction.
- `earthAtmoSunTransmittance(point, sunDir, medium, steps)` — quadratic-spaced
  sun path optical depth/transmittance with solid-planet shadow blocking.
- `earthAtmoTransmittanceSegment(oHi, oLo, dir, tStart, tEnd, medium, steps)` —
  coarse front transmittance for atmospheric haze of distant clouds.
- `earthAtmoScatter(oHi, oLo, dir, sunDir, sunColor, sunIntensity, medium,
  tStart, tEnd, viewSteps, sunSteps, out transmittanceOut)` — single
  scattering (Rayleigh + HG Mie) with closest-approach split sampling and
  bounded multiple-scattering lift; returns display-exposed radiance.
- `earthAtmoRayleighPhase(cosTheta)`, `earthAtmoMiePhase(cosTheta, g)`.

`EarthClouds.glsl` includes `../noise/Perlin.glsl` and
`EarthAtmosphere.glsl`; it declares no uniforms/bindings and takes
`EarthGlobeUniform eg` by value plus explicit layer vectors:

- `earthCloudWeatherMod(dir, eg)` — WeatherSystem dynamics/front/storm
  modulation.
- `earthCloudShellInterval(oHi, oLo, dir, innerR, outerR, cameraRadius,
  out enter, out exit)` — shell interval for outside/inside/below cameras.
- `earthCloudLayerExtinctionLod(point, layerA, layerB, layerIndex, eg,
  localWeatherMod, octaveCap)` and `earthCloudLayerExtinction(...)` — returns
  per-metre extinction (3D 2-4 octave fBm + one fine octave, altitude profile,
  coverage threshold, weather mod, edge erosion, internal variation).
- `earthCloudPhaseHG(cosTheta, g)`.
- `earthCloudMarchLayer(oHi, oLo, dir, sunDir, sunColor, sunIntensity, medium,
  tStart, tEnd, steps, layerA, layerB, layerIndex, eg, localWeatherMod,
  layerAtmSun, graze, lightSteps, out transmittance)` — front-to-back layer
  integral with fixed steps, deterministic interleaved jitter, sunlight
  absorption, multiple scattering/ambient and early-out.
- `earthCloudSunShadow(surfacePoint, sunDir, eg)` — bounded per-layer cloud
  shadow transmittance for surface sunlight.
