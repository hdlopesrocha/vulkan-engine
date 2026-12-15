# `shaders/includes/weather/` API

The complete weather/environment shader library: atmosphere and fog, three-tier
SDF clouds, direction-space stars and the celestial star map/moon, IFS aurora
curtains, the shared wind field, the Gerstner water surface and dynamic ground
snow.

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

`WindField.glsl` declares the shared wind block:

```glsl
layout(set = 0, binding = 27) uniform WindFieldBlock {
    WindField windField;
};
```

`Gerstner.glsl` is a pure function include with no descriptor bindings. Snow
requires the canonical `SkyUniform` block as `sky` (set 0 binding 6).
`Aurora.glsl` also requires `sky`, and includes `noise/Perlin.glsl` itself for
its PCG hash; it needs no descriptor bindings of its own. `AtmosphericSdf.glsl`
requires `sky` and includes `../brush/BrushSdfPrimitives.glsl` itself; it has no
descriptor bindings of its own.

Include order: `SkyView.glsl` after the block declaration; `Clouds.glsl` needs
`ubo` declared (unless `CLOUDS_NO_SCENE_UBO` is defined), plus Perlin noise, the
shared wind field and the generic SDF framework, which it includes itself.
`Perlin.glsl` must precede `WindField.glsl` (`perlinNoise3D`). `Gerstner.glsl`
includes `WaterParamsNamed.glsl`, `WaterWaveField.glsl` and `Perlin.glsl`; the
caller supplies the wind-blended wave direction and amplitude, normally from
`WindField.glsl`.

## Functions

### `Atmosphere.glsl`

The cloud-shadowed ray quadrature lives in `PostProcessRenderer.frag`; a zero
`sky.volumetricShadowSteps` (Minimal graphics preset) makes it return unit
transmittance without marching.

- `float atmosphereDecayShape(float x)` — `(1 - exp(-x)) / x`, Taylor-stable near 0.
- `float atmosphereRayIntegral(float originY, float dirY, float length, float refAlt, float falloff)` — closed-form integral of the exponential height profile along a ray.
- `vec3 atmosphereSunTransmittance(vec3 pos, vec3 sunDir)` — sun transmittance through the same atmosphere.
- `vec3 atmosphereViewOpticalDepth(vec3 origin, vec3 dir, float distance)` — per-channel view optical depth.
- `float atmosphereRayleighPhase(float mu)` — `(1 + mu²)` Rayleigh phase.
- `float atmosphereMiePhase(float mu, float g)` — Henyey-Greenstein Mie phase.
- `vec3 atmosphereScatterChromaticity(vec3 rayDir, vec3 sunDir, vec3 origin)` — normalized in-scatter colour.
- `vec3 atmosphereInscatter(vec3 rayDir, vec3 sunDir, vec3 origin, vec3 skyRadiance, float cloudTransmittance, float dayFactor)` — in-scattered radiance.
- `vec3 applyAtmosphere(vec3 color, vec3 origin, vec3 dir, float distance, vec3 skyRadiance, vec3 sunDir, float cloudTrans, float dayFactor, float noiseFactor)` — surface colour → fogged/aerial-perspective colour.
- `vec3 atmosphereTransmittance(vec3 origin, vec3 dir, float distance)` — per-channel transmittance in [0,1].
- `float atmosphereDensityAt(vec3 p)` — density at a world position (height fog × optional noise).

### `AtmosphericSdf.glsl`

Reads the `sky.atmSdf*` fields (`SkyUniform`, set 0 binding 6 / post binding 21)
and includes `../brush/BrushSdfPrimitives.glsl` for the shared shape SDFs.

- `vec4 atmosphericSdfQuatMul(vec4 a, vec4 b)` — xyzw quaternion product (`a` applied after `b`).
- `bool atmosphericSdfFinite4(vec4 v)` / `bool atmosphericSdfFiniteSettings()` — finite guard (`!(any(isnan(v)) || any(isinf(v)))`) and the combined check over all `sky.atmSdf*` fields.
- `float atmosphericSdfField(vec3 p, vec3 ro, float spacing, float jitter, bool infinite, float fadeStart, float fadeEnd, float boundRadius, vec3 scale, vec4 rot, uint type, vec4 params0, vec4 params1, float seed)` — minimum over the 2x2x2 lattice cells around `p` (`base = ivec3(floor(p / spacing))`, cells `base + ivec3(dx,dy,dz)` for `dx,dy,dz` in `{0,1}`). Each cell center is `(vec3(cell) + fibOffset(fi) * jitter) * spacing`, where `fi = cell.x + 57*cell.y + 113*cell.z + seed` and `fibOffset = fract(fi * vec3(0.61803398875, 0.75487766625, 0.56984029099)) * 2 - 1`; `jitter` is clamped to `[0, 0.25]` so the 2x2x2 neighborhood covers the offset centers. With `!infinite`, a cell is skipped when `fract(fi * 0.41421356237 + 0.5) > density`, where `density = clamp(1 - (length(center - ro) - fadeStart) / (fadeEnd - fadeStart), 0, 1)`. Each surviving cell prunes with `length(p - center) - boundRadius >= best`, then evaluates `brushPrimitiveAt(p, center, scale, rot, type, params0, params1, 0.0)`. Configuration is passed explicitly because GLSL has no module globals.
- `vec3 atmosphericSdfGradient(vec3 p, vec3 ro, float h, ...)` — four tetrahedral `atmosphericSdfField()` taps (`k = (±1, ±1, ±1)`) normalized robustly; returns `vec3(0)` when degenerate so the caller can fall back to `-rd`.
- `vec4 raymarchAtmosphericSdf(vec3 ro, vec3 rd, float maxT, vec3 skyRadiance, vec3 sunDir, float dayFactor, float time)` — atmospheric SDF entry. Early-outs with `vec4(0)` when `sky.atmSdfMode.x < 0.5`, `opacity <= 0`, `maxT <= 0` or any `sky.atmSdf*` field is non-finite. Sanitizes `spacing = max(layout.x, 0.01)`, `jitter = clamp(layout.y, 0, 0.25)`, `maxDist = min(maxT, max(layout.z, 0))`, `fadeStart = max(layout.w, 0)`, `fadeEnd = max(material.x, fadeStart + 0.01)`, `steps = clamp(int(mode.w), 16, 128)`, `type = uint(clamp(mode.z, 0, 12))`, `infinite = mode.y > 0.5`, `boundRadius = max(color.w, 0.01)`, `scale = atmSdfScale.xyz`. Composes the authored `atmSdfRotation` (xyzw, normalized, identity fallback) with a world-Y spin by `time * atmSdfScale.w` via `qSpin * base`. Marches with `eps = max(0.02, spacing * 0.001)`, advances `t += max(d * 0.7, eps)`, and on hit computes the normal with `eps2 = max(eps, spacing * 0.002)` (fallback `n = -rd`). Shading: `albedo = max(color.rgb, 0)`, `diffuse = max(dot(n, sun), 0) * dayFactor`, `ambientSky = mix(vec3(0.16, 0.19, 0.25), max(skyRadiance, 0), 0.65) * (0.45 + 0.25 * clamp(n.y, 0, 1))`, Blinn-Phong `h = normalize(sun - rd)` with power `mix(64, 4, roughness)` and strength `(1 - roughness) * 0.35 * dayFactor * clamp(dot(n, sun), 0, 1)`, rim `pow(1 - abs(dot(n, rd)), 3) * emission * 0.8`, `lit = albedo * (ambientSky + vec3(1.0, 0.96, 0.88) * diffuse * 0.85 + emission) + vec3(spec) + albedo * rim`. Returns `vec4(max(lit, 0), clamp(opacity, 0, 1))`.

`SkyUniform` fields read by `AtmosphericSdf.glsl` (see
[`../../ubo/API.md`](../../ubo/API.md)): `atmSdfMode` (x enabled, y
infiniteRepetition, z sdfType 0..12, w steps 16..128), `atmSdfLayout` (x
spacing, y jitter, z maxDistance, w fadeStart), `atmSdfMaterial` (x fadeEnd, y
opacity, z emission, w roughness), `atmSdfColor` (rgb colour, w boundRadius),
`atmSdfScale` (xyz shapeScale, w rotationSpeed rad/s around world Y),
`atmSdfRotation` (xyzw quaternion from authored yaw/pitch/roll),
`atmSdfPrimitive0/1` (brush params packed per `sdfType` like
`BrushSdfRenderer::updateParams`), `atmSdfExtras.x` (seed).

### `Clouds.glsl`

- `vec2 cloudWindDir()` / `vec2 cloudWindVec(float speedMul)` — prevailing drift direction/vector from `sky.cloudWindDrift`.
- `vec2 cloudWindShear(vec3 p, float tierScale, float speedMul)` — bounded gust/tornado shear in cloud-domain units.
- `void cloudTierParams(int tier, out vec4 t, out vec2 geom, out bool enabled)` — tier parameter block.
- `vec2 cloudTierDomain(vec2 xz, int tier, vec4 t)` — tier wind/time domain offset.
- `float cloudPuffLayer(vec3 p, vec2 sp, vec2 wind, float scaleEff, int tier, vec4 t, vec2 geom, float seedOff, float rMul, float region)` — one puff layer's SDF contribution.
- `float cloudPuffSDF(vec3 p, int tier)` — smooth-unioned puff SDF for a tier.
- `vec2 cloudWarpOffset(vec2 sp, int tier)` — animated domain warp.
- `float cloudShapeCoverage(float n, float coverage)` — coverage remap.
- `float cloudVerticalProfile(float h01, int tier)` — slab height profile.
- `float cloudSlabDensity(vec3 pos, int tier, bool cheap)` — base/detail/fine density for a tier.
- `float cloudDensityCheapAt(vec3 pos)` — cheap density sample (shadow field).
- `float cloudPhaseHG(float cosTheta, float g)` — Henyey-Greenstein phase.
- `bool cloudSlabIntersect(vec3 origin, vec3 dir, float base, float thickness, out float t0, out float t1)` — slab interval.
- `vec4 raymarchClouds(vec3 camPos, vec3 viewDir, vec3 sunDir, vec3 sunColor, vec3 skyBackground, float dayFactor, int maxSteps)` — full volumetric march; returns premultiplied colour/alpha. The result is scaled by `sky.exposure` and `sky.cloudTint`.
- `float cloudShadowFieldEx(vec2 xz, int tier, float softness01, bool cheap)` — per-tier shadow field.
- `float cloudShadowField(vec2 xz, int tier)` — default-softness shadow field.
- `float cloudSunTransmittanceEx(vec3 worldPos, vec3 sunDirTo, bool cheap)` — sun transmittance from a point.
- `float cloudSunTransmittance(vec3 worldPos, vec3 sunDirTo)` — full-quality sun transmittance.
- `float cloudSunTransmittanceLite(vec3 worldPos, vec3 sunDirTo)` — cheap sun transmittance.
- `float cloudShadowAt(vec3 worldPos)` — combined cloud shadow used by terrain/vegetation/water.
- `vec3 cloudApproxForReflection(vec3 reflDir, vec3 sunDir, float dayFactor)` — single-sample cloud colour for the sky reflection term.
- `vec3 cloudDebugView(vec3 camPos, vec3 viewDir, vec3 sunDir, int mode)` — debug visualisation.

### `Aurora.glsl`

`auroraRadiance` implements an IFS (iterated function system) "flame" after
Inigo Quilez's IFS-fractal article: four affine contractions
(`k0` axis squash, `k1` rotated squash, `k2`/`k3` sheared folds), selected by a
per-iteration hash so the sequence is identical for every pixel, then a twist
rotation before the orbit point is splatted in azimuth/elevation space.

- `vec3 auroraRadiance(vec3 dir, float nightMask)` — aurora radiance along a
  normalized view direction; `nightMask` is `1 - dayFactor`. Returns `vec3(0)`
  when `sky.auroraEnabled == 0u`, `sky.auroraIntensity <= 0`, `nightMask <=
  0.001` or `dir.y <= 0`, so an aurora-free sky is identical to the previous
  shading. Reads the `sky.aurora*` fields only.

Internal constants: `AURORA_MAX_ITERATIONS` (`48`, the loop bound; the live
count is `sky.auroraIterations` clamped to 8..48), `AURORA_BURN_IN` (`4`),
`AURORA_PI`/`AURORA_TWO_PI` (local pi, used for the azimuth wrap).

Kernel and normalisation details: the delta is wrapped to `(-π, π]`; the splat
is `core = exp(-dx² - dy²)` with `dx = du / 0.055` (narrow across) and
`dy = dv / 0.45` (tall along), plus a wide halo
`auroraGlow / (1 + 0.35·dx² + 0.15·dy²)`. The orbit is renormalised by
`28 / (count - 4)`, gated by `density = max(weight - (1 - coverage)·0.6, 0) /
max(coverage, 0.05)`, scaled by the display-referred `0.25` radiance gain, then
faded by the horizon `smoothstep(0, 0.08, dir.y)`, a top fade ending at
`sky.auroraHeight` (`dir.y`) and `nightMask`.

### `Stars.glsl`

- `float starHash(ivec3 c, int salt)` — direction-cell hash.
- `vec3 starField(vec3 dir, float mask)` — direction-space star field; `mask` gates the whole field.

### `CelestialSphere.glsl`

- `float celestialAirmass(float elevationRadians)` — Kasten & Young relative airmass, clamped to [1,40].
- `vec3 celestialTransmittance(vec3 dir)` — per-channel extinction for a celestial direction.
- `float celestialHaze()` — authored fog density/distance haze in [0,1]; disables with the atmosphere gate.
- `float celestialMagnification(vec3 dir)` — airmass × haze magnification for near-horizon celestial features (1 = none).
- `vec3 celestialMagnifiedDirection(vec3 dir)` — samples the celestial sphere at a smaller altitude to enlarge the Milky Way/star photo near the horizon.
- `vec3 celestialMapDirection(vec3 dir)` — world direction → galactic photo frame (`sky.starMapTilt`, `sky.starMapYaw`).
- `vec3 celestialStarMap(vec3 dir, float mask)` — equirectangular star photo, falling back to `starField()`.
- `vec3 celestialMoon(vec3 dir, vec3 moonDir, vec3 sunDir)` — lit moon disc with phase from the scene sun. `moonDir` is the CPU-composed base position plus the live orbit phase/inclination from `SkySphere::fillSkyUniform`; `moonAngularRadius` is derived from the physical distance and is scaled by `celestialMagnification(moonDir)`, so a low moon in haze appears larger/closer. When `sky.moonTexturesEnabled != 0`, it samples the lunar albedo at binding 30, the tangent-space normal at 31 and the packed roughness/AO/height at 32, mapping the near-side normal to the lunar equirectangular frame; otherwise it uses the procedural surface.

### `WindField.glsl`

- `vec3 windFbm3(vec3 p, float time)` — raw vector-valued fBm velocity; `|v| ≤ 1`.
- `vec3 windAmbient(vec3 p, float time)` — fBm gust velocity in m/s.
- `vec2 windTornadoCenter(WindTornado t, float time)` — world XZ funnel center including wander/drift.
- `vec3 tornadoVelocity(WindTornado t, vec3 p, float time)` — one Rankine funnel's velocity.
- `vec3 windSVF(vec3 p, float time)` — ambient + all active tornadoes, the shared space-velocity field.

### `Gerstner.glsl`

- `WaterWaveField waterWaveField(vec3 xyz, float time, float depth, float amp, vec2 waveDirIn, WaterParamsNamed wp, bool withFoam, int octBudget, vec2 dPosdx, vec2 dPosdy)` — one wind-driven Gerstner swell: height, analytic gradient, horizontal displacement and shore-swell profile. Early-outs with a zero field when `!wp.enableWaves`, `amp <= 0` or `octBudget <= 0`.
- `vec3 waterRippleNormal(vec3 normal, vec3 baseN, vec3 basePos, vec2 waveDir, float time, WaterParamsNamed wp, float detail)` — fBm normal perturbation for the fragment stage, built in the tangent frame of the undisplaced base normal.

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

## Types

| Type | Definition / fields | Contract |
|------|---------------------|----------|
| `WindTornado` | `vec4 a` baseX/baseZ/groundY/radius; `vec4 b` height/strength/direction/phase; `vec4 c` delta_time/active/wander radius/wander speed; `vec4 d` driftVelX/driftVelZ/swing amplitude/swing frequency | From [`../../ubo/WindField.glsl`](../../ubo/WindField.glsl); std140, 64 B stride. |
| `WindField` | `ambientA`, `ambientB`, `ambientC`, `tornadoes[4]`, `counts` | Canonical block at set 0 binding 27; 320 B. |
| `WaterWaveField` | `float height`, `vec3 grad` (y = 0), `float foam`, `float contact`, `float calmMask`, `float swell`, `float swellSlope`, `float breaking`, `float steepness`, `vec2 disp` | Returned by `waterWaveField()`, declared in [`../../types/WaterWaveField.glsl`](../../types/WaterWaveField.glsl). `foam`/`contact` are 0 from this train; `breaking`/`steepness` are unused diagnostics. |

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
| `WAVE_BANDS` | `1` | number of Gerstner bands |
| `WAVE_BAND_K`, `WAVE_BAND_AMP`, `WAVE_BAND_STEEP`, `WAVE_BAND_PHASE` | single-band arrays | per-band wavenumber, amplitude, steepness and phase offset |

## Contracts

- Binding contracts: `SkyUniform sky` is set 0 binding 6 (binding 21 in the post-process set); `skyStarMap` is binding 29; the lunar albedo/normal/packed-surface maps are bindings 30/31/32; `WindField windField` is binding 27. All are declared by this folder; do not redeclare them in consumers.
- All sky parameters arrive in `SkyUniform sky`; the type is canonical and mirrored by `vulkan/ubo/SkyUniform.hpp`. Do not redeclare the block in more than one include of a module.
- `Atmosphere.glsl` deliberately does not depend on `ubo`; it takes the sun direction and ray origin explicitly. It clamps optical depth so transmittance stays finite in [0,1].
- Cloud functions read `sky`; the tier order is 0 low, 1 mid, 2 high. `Clouds.glsl` owns the shared wind sampling (`windSVF`) and the SDF puff field.
- Stars and the celestial map are functions of the **view direction**, never screen-space positions, so the sky dome and the equirectangular probe agree. `CelestialSphere.glsl` needs `skyStarMap` at binding 29 and the lunar albedo/normal/packed-surface maps at bindings 30/31/32.
- `Aurora.glsl` is a pure function of `dir`, the `sky.aurora*` fields and the global sky clock (`sky.auroraTime`, scaled by `auroraSpeed`). It samples no texture and no per-pixel randomness: the IFS transform sequence is hashed from the iteration index only, so every pixel sees the same attractor (a per-pixel sequence would turn the curtains into noise). Both sky shaders call it with `nightMask = 1 - dayFactor` and add it before the cloud march. Zero is returned when `auroraEnabled == 0u`, by day or below the horizon, so an aurora-free sky is unchanged. Values are sanitised by `SkySphere::fillSkyUniform` (`weather/AuroraSettings.hpp`).
- `AtmosphericSdf.glsl` reuses `BrushSdfPrimitives.glsl` (no shape copies), requires the canonical `sky` block, and pulls no Perlin/effect/composite dependency. Fibonacci placement is not a grid; jitter is clamped to `<= 0.25` so the offset centers stay within the 2x2x2 cell neighborhood. Shape `sdfType` 10 (SVG extrusion) renders the tapered-capsule fallback from the packed params exactly like the brush preview, `boundRadius` is assumed conservative for cell pruning, and a shape whose bound radius exceeds about half the spacing can spill outside the 2x2x2 candidate cells and be clipped (keep spacing comfortably larger than the bound radius). Disabled mode (`atmSdfMode.x < 0.5`) returns alpha 0; the post composite gates on the same field so disabled costs one uniform compare.
- The wind field is a pure function of position and the caller's clock; there is no authored direction. Vegetation, clouds, SDF smoke, water and the wind passes must sample `windSVF()` rather than inventing a wind vector.
- `windFbm3()` clamps frequencies and octave count (`WIND_FBM_MAX_OCTAVES`); keep the caller's octaves within the compile-time bound.
- Wave direction and amplitude are caller-supplied and already wind-blended; the train adds no direction of its own. The normal is the inverse-transpose Jacobian of the Gerstner sum (not finite differences), so the raster and raymarched paths agree. `waterRippleNormal()` uses the undisplaced base normal for its tangent frame. Do not treat `foam`/`contact` as produced here; wind/pressure growth is the caller's responsibility.
- `snowSample()`/`snowHeight()` take the **base** terrain normal for the procedural depth field; the raymarch coverage uses the final snow-gradient-perturbed normal so the slope gate does not jump at octree cell seams.
- `snowHeight()` is the only geometric term. The raymarch subtracts it from the field; the shading path samples Snow_001 for albedo/normal/roughness/AO and uses the snow gradient for the normal correction.
- The SDF shadow march evaluates `rmFieldEx` with `rmShadowFieldPass`, which skips the snow shell and traces the base terrain; the near-origin cell skip removes false cell-shaped self-shadows.
- All snow thresholds are sanitised on the CPU (`SnowSettings` in `weather/`); the GLSL still uses defined `smoothstep`/division forms for edited live values.
- Related API: [`../API.md`](../API.md), [`../../ubo/API.md`](../../ubo/API.md), [`../../ssbo/API.md`](../../ssbo/API.md), [`../../types/API.md`](../../types/API.md), [`../noise/API.md`](../noise/API.md), [`../sdf/API.md`](../sdf/API.md), [`../vegetation/API.md`](../vegetation/API.md), [`../../renderer/sky/API.md`](../../renderer/sky/API.md), [`../../renderer/wind/API.md`](../../renderer/wind/API.md), [`../../../docs/atmosphere.tex`](../../../docs/atmosphere.tex), [`../../../docs/celestial-sky.md`](../../../docs/celestial-sky.md), [`../../../docs/foliage_variations.md`](../../../docs/foliage_variations.md).
