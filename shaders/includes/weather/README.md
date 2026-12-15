# `shaders/includes/weather/`

The complete weather and environment shader library: the shared sky/atmosphere
model, clouds, stars and celestial sphere, the IFS aurora curtains, the wind
field that drives clouds, vegetation and water, the Gerstner water surface, and
the dynamic ground-snow layer. The CPU authoring blocks live in
[`weather/`](../../../weather/) and are uploaded through the canonical
`SkyUniform` block (set 0 binding 6) and the shared `WindFieldBlock` (set 0
binding 27).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SkyView.glsl` | Pulls the canonical `SkyUniform` type for stages that read the sky block (set 0 binding 6). Include `SceneBindings.glsl` (and the matching `shaders/ubo/` block) first. |
| `Atmosphere.glsl` | Exponential height fog, aerial perspective, Rayleigh/Mie in-scatter, sun transmittance and the `applyAtmosphere()` entry used by the composite and shading paths. |
| `AtmosphericSdf.glsl` | "Atmospheric SDF" weather mode: raymarches Fibonacci-placed repetitions of any brush SDF primitive (shared `../brush/BrushSdfPrimitives.glsl`), with infinite repetition or deterministic distance fading; `raymarchAtmosphericSdf()` returns rgb + alpha for the post-process composite. Driven by the `sky.atmSdf*` fields. |
| `Clouds.glsl` | Three-tier SDF volumetric clouds (low stratus/cumulus, mid altocumulus, high cirrus): tier parameters, puff SDF, slab density, cheap shadow field and the `cloudShadowAt()` query used by grass and terrain. The final cloud radiance is multiplied by `sky.cloudTint` (weather/season cloud colour). |
| `Stars.glsl` | Direction-space star field (`starField`), so stars stay pinned to the celestial sphere while the camera moves. |
| `CelestialSphere.glsl` | Real Milky Way panorama plus a physically lit moon: galactic-to-world rotation, airmass/transmittance and the atmospheric lens magnification, and the real lunar albedo/normal/packed-surface maps (bindings 30/31/32) with a procedural fallback. |
| `Aurora.glsl` | IFS "flame" aurora curtains (`auroraRadiance`) after Inigo Quilez's IFS-fractal article: a deterministic chaos game over four affine contractions, a nonlinear twist, address-based colouring and anisotropic vertical-streak splats in azimuth/elevation space. Night-only, driven by the `sky.aurora*` fields. |
| `Snow.glsl` | Dynamic ground snow: altitude/lapse temperature, organic temperature noise, slope gating, SDF height, base/field normal correction, coverage for albedo. |
| `Foliage.glsl` | Seasonal foliage tint shared by grass blades/impostors, solid `MaterialKind::Foliage` surfaces and tree impostors. |
| `WindField.glsl` | Shared wind-field sampling contract (set 0 binding 27): `windFbm3`, `windAmbient`, `tornadoVelocity`, `windSVF`. Declares the `WindFieldBlock`; requires `Perlin.glsl` first. Consumed by the vegetation vertex shader, clouds, SDF smoke, octree water composition, post-process and the wind particle/isosurface passes. |
| `Gerstner.glsl` | Gerstner sum returning a `WaterWaveField` (height, exact gradient, horizontal displacement, swell profile/slope, calm mask) plus `waterRippleNormal()` for the sub-tessellation shading normal. Wave direction and amplitude are caller-supplied, already wind-blended. |

## Sky and atmosphere model

The same analytic functions drive the on-screen sky, the equirectangular
reflection probe, the post-process composite and the fog/scattering applied by
terrain, vegetation and water, so the horizon always agrees between geometry,
sky and reflections.

Consumers: [`renderer/sky/SkyRenderer.frag`](../../renderer/sky/SkyRenderer.frag),
[`renderer/sky/SkyRendererEquirect.frag`](../../renderer/sky/SkyRendererEquirect.frag),
[`renderer/post/PostProcessRenderer.frag`](../../renderer/post/PostProcessRenderer.frag)
and the solid/vegetation/octree shading paths. The aurora is drawn only by the
two sky shaders, from [`Aurora.glsl`](Aurora.glsl).

`Stars.glsl` and `CelestialSphere.glsl` exist so the sky dome and the reflection
probe place a star at the same direction; do not hash screen-space positions for
celestial features. All sky parameters arrive in the shared `SkyUniform` block;
the type is declared in [`../../ubo/SkyUniform.glsl`](../../ubo/SkyUniform.glsl)
and mirrored by `vulkan/ubo/SkyUniform.hpp`. Model and parameter details:
[`docs/atmosphere.tex`](../../../docs/atmosphere.tex) and
[`docs/celestial-sky.md`](../../../docs/celestial-sky.md).

## Atmospheric SDF weather mode

`AtmosphericSdf.glsl` renders a field of repeated brush SDF shapes in the final
post composite (before atmosphere/fog). It includes
[`../brush/BrushSdfPrimitives.glsl`](../brush/BrushSdfPrimitives.glsl) directly
so the shapes are the same definitions used by the brush preview and
octree/brush field, without pulling the brush UBO descriptor set. Placement is
a 3D Fibonacci/golden-ratio sequence, not a grid: lattice cells of size
`spacing` each place one repetition center at
`(vec3(c) + fibOffset(c) * jitter) * spacing`, with `fibOffset` in `[-1, 1]^3`
from `fract(fi * (0.61803398875, 0.75487766625, 0.56984029099)) * 2 - 1`.
Because `jitter` is clamped to `<= 0.25`, centers stay within ±0.25 cell and
the 2x2x2 cells around the floor cell are the candidate neighborhood for the
ray point. Infinite mode keeps every cell; distance-fade mode fades each cell
by camera distance between `fadeStart` and `fadeEnd`, skipping it when a cheap
deterministic per-cell priority hash exceeds the density. The marcher uses
the conservative 0.7 SDF step factor, a four-tap tetrahedral gradient normal
and ambient + sun diffuse + Blinn-Phong specular + emission/rim shading
(ambient and emission keep shapes readable at night). The entry returns alpha
0 when disabled (`sky.atmSdfMode.x < 0.5`) or on a miss; consumers composite
`mix(finalColor, rgb, a)`.

Field controls (`SkyUniform`, set 0 binding 6 / post binding 21;
`weather/AtmosphericSdfSettings`): `atmSdfMode` (enabled, infiniteRepetition,
sdfType 0..12, steps 16..128), `atmSdfLayout` (spacing, jitter, maxDistance,
fadeStart), `atmSdfMaterial` (fadeEnd, opacity, emission, roughness),
`atmSdfColor` (colour, boundRadius), `atmSdfScale` (shapeScale, rotationSpeed
rad/s world-Y spin), `atmSdfRotation` (xyzw quaternion from authored
yaw/pitch/roll), `atmSdfPrimitive0/1` (brush params packed per `sdfType` like
`BrushSdfRenderer::updateParams`) and `atmSdfExtras.x` (seed).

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
  neighborhood; the shader clamps it to that range.
- The 0.7 step factor and fixed step budget trade some thin-shape accuracy for
  bounded cost.

## Wind field

The wind field is the single wind source for clouds, vegetation, SDF smoke,
water and the wind passes. It is a pure function of position and the caller's
clock; nothing authors a separate direction. `Clouds.glsl` includes
`WindField.glsl` itself and samples `windSVF()` for its drift, and `Gerstner.glsl`
evaluates caller-supplied, wind-blended wave direction/amplitude. The block
layout is documented in [`../../ubo/WindField.glsl`](../../ubo/WindField.glsl)
and mirrored by `vulkan/ubo/WindField.hpp`.

## Water surface

`Gerstner.glsl` is the pure wave train used by the water surface: the
wind-driven directional swell with crest sharpening, the horizontal pinch, the
exact analytic normal of the displaced surface, the shore swell profile and a
per-pixel fBm ripple normal. The shared wind field supplies direction and
amplitude; this file evaluates the resulting geometry only.

- Consumer: [`octree/RaymarchPrelude.glsl`](../octree/RaymarchPrelude.glsl) for the water surface composed by the octree raymarcher; the result type is [`../../types/WaterWaveField.glsl`](../../types/WaterWaveField.glsl).
- The train generates no foam: `foam` and `contact` are returned as 0 and the comment states that wind/pressure growth is the caller's responsibility. Do not document or use them as produced here.
- Parameters are read through the named view of the packed water material ([`../../types/WaterParamsNamed.glsl`](../../types/WaterParamsNamed.glsl), CPU twin `vulkan/ssbo/WaterParams.hpp`); fields ending in `Scale` are 1/period and are converted at the upload boundary.
- The normal comes from the inverse-transpose Jacobian of the Gerstner sum, not finite differences, and `waterRippleNormal()` builds its tangent frame from the undisplaced base normal so the raster and raymarched water paths match.

## Aurora

`Aurora.glsl` draws the aurora as an iterated function system (IFS) "flame"
instead of noise: four affine contractions and an animated nonlinear twist run
as a chaos game, and every orbit point is splatted into azimuth/elevation space
with a narrow-across / tall-along kernel, so the visible structure is the
attractor of the IFS.

- Consumer: [`renderer/sky/SkyRenderer.frag`](../../renderer/sky/SkyRenderer.frag)
  and [`renderer/sky/SkyRendererEquirect.frag`](../../renderer/sky/SkyRendererEquirect.frag)
  both call `auroraRadiance(dir, 1.0 - dayFactor)` and add the result to the sky
  background before the cloud march, so the probe and the on-screen dome agree.
- The transform sequence is a hash of the iteration index only, never of the
  pixel, so the attractor is one fixed point set shared by every pixel (a
  per-pixel sequence would turn the curtains into noise).
- Address colouring recombines `address * 0.25 + 0.25 * (k + 0.5)` each step and
  feeds `mix(auroraColorLow, auroraColorHigh, ...)`, giving coherent colour
  bands along a filament instead of random per-point colour.
- The azimuth delta is wrapped to `(-π, π]`, so a splat straddling the ±π seam
  does not replicate on the opposite side of the sky.
- Burn-in: the first 4 steps settle the orbit onto the attractor and are not
  splatted; the remaining splats are renormalized by `28 / (iterations - 4)`, so
  changing the iteration count changes detail, not total brightness.
- `auroraCoverage` raises a weight threshold (`density`) that trims sparse orbit
  points, `auroraHeight` (a `dir.y`) ends the curtain with a top fade,
  `auroraGlow` feeds the wide inverse-distance halo and `auroraSpeed` scales the
  global sky clock (`sky.auroraTime`). All values are CPU-sanitised by
  `SkySphere::fillSkyUniform`.
- The `0.25` radiance gain is display-referred: the splat sum is HDR (knots can
  reach several units), so the gain keeps the default curtain bright against the
  near-black night gradient (~0.02..0.08) without clipping the whole band in an
  8-bit target.
- Disabled (`auroraEnabled == 0`), below the horizon or by day the function
  returns zero, so the sky is unchanged when no aurora is authored.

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
- [../../../docs/weather.md](../../../docs/weather.md) — design notes.
- [../../../docs/atmosphere.tex](../../../docs/atmosphere.tex) and [../../../docs/celestial-sky.md](../../../docs/celestial-sky.md) — sky model details.
- [../octree/README.md](../octree/README.md) — the raymarch field snow offsets and the water surface composition.
- [../solid/README.md](../solid/README.md) — the shared surface shading.
- [../vegetation/README.md](../vegetation/README.md) — blade/grass helpers that consume the wind field and cloud shadows.
- [../../ubo/README.md](../../ubo/README.md) — `SkyUniform` and `WindField` block layouts.
