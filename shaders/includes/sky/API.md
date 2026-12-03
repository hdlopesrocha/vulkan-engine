# `shaders/includes/sky/` API

Shared analytic sky model: atmosphere/fog, three-tier SDF clouds, direction-space stars and the celestial star map/moon.

## Entry points / bindings

No stage entry point. `SkyView.glsl` only pulls the `SkyUniform` type; the `sky` block itself must already be declared (set 0 binding 6 in the scene set, binding 21 in the post-process set). `CelestialSphere.glsl` additionally declares:

```glsl
layout(set = 0, binding = 29) uniform sampler2D skyStarMap;
```

Include order: `SkyView.glsl` after the block declaration; `Clouds.glsl` needs `ubo` declared (unless `CLOUDS_NO_SCENE_UBO` is defined), plus Perlin noise, the shared wind field and the generic SDF framework, which it includes itself.

## Functions

### `Atmosphere.glsl`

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

### `Stars.glsl`

- `float starHash(ivec3 c, int salt)` — direction-cell hash.
- `vec3 starField(vec3 dir, float mask)` — direction-space star field; `mask` gates the whole field.

### `CelestialSphere.glsl`

- `float celestialAirmass(float elevationRadians)` — Kasten & Young relative airmass, clamped to [1,40].
- `vec3 celestialTransmittance(vec3 dir)` — per-channel extinction for a celestial direction.
- `vec3 celestialMapDirection(vec3 dir)` — world direction → galactic photo frame (`sky.starMapTilt`, `sky.starMapYaw`).
- `vec3 celestialStarMap(vec3 dir, float mask)` — equirectangular star photo, falling back to `starField()`.
- `vec3 celestialMoon(vec3 dir, vec3 moonDir, vec3 sunDir)` — lit moon disc with phase from the scene sun. `moonDir` is the CPU-composed base position plus the live orbit phase/inclination from `SkySphere::fillSkyUniform`; `moonAngularRadius` is derived from the physical distance. When `sky.moonTexturesEnabled != 0`, it samples the lunar albedo at binding 30, the tangent-space normal at 31 and the packed roughness/AO/height at 32, mapping the near-side normal to the lunar equirectangular frame; otherwise it uses the procedural surface.

## Types

No structs. Shared constants:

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

## Contracts

- All sky parameters arrive in `SkyUniform sky`; the type is canonical and mirrored by `vulkan/ubo/SkyUniform.hpp`. Do not redeclare the block in more than one include of a module.
- `Atmosphere.glsl` deliberately does not depend on `ubo`; it takes the sun direction and ray origin explicitly. It clamps optical depth so transmittance stays finite in [0,1].
- Cloud functions read `sky`; the tier order is 0 low, 1 mid, 2 high. `Clouds.glsl` owns the shared wind sampling (`windSVF`) and the SDF puff field.
- Stars and the celestial map are functions of the **view direction**, never screen-space positions, so the sky dome and the equirectangular probe agree. `CelestialSphere.glsl` needs `skyStarMap` at binding 29 and the lunar albedo/normal/packed-surface maps at bindings 30/31/32.
- Related API: [`../../ubo/API.md`](../../ubo/API.md), [`../vegetation/API.md`](../vegetation/API.md), [`../sdf/API.md`](../sdf/API.md), [`../../../docs/atmosphere.tex`](../../../docs/atmosphere.tex), [`../../../docs/celestial-sky.md`](../../../docs/celestial-sky.md), [`../../../docs/foliage_variations.md`](../../../docs/foliage_variations.md).
