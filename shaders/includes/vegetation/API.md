# `shaders/includes/vegetation/` API

Bladed-grass and impostor helpers: blade placement/palette, grass shading, impostor view selection and the shared impostor placement block. The wind-field sampling contract now lives in [`../weather/WindField.glsl`](../weather/WindField.glsl).

## Entry points / bindings

No stage entry point. The shared wind block (set 0 binding 27) is declared by [`../weather/WindField.glsl`](../weather/WindField.glsl); include that file for `windSVF()`.

`WindParamsUBO` (`windParams`) is bound separately at set 1 binding 0 by the blade/depth shaders and at set 2 binding 0 by the impostor shaders; it is not declared in this folder, and the capture variant declares no wind binding.

Include order:

- `Perlin.glsl` before `VegetationCommon.glsl` (`perlin2d`).
- `NormalTilt.glsl` is dependency-free.
- `VegetationCommon.glsl` includes `NormalTilt.glsl` and requires `perlin2d()` plus `windParams` first.
- `GrassShading.glsl` requires `SceneBindings.glsl` (`ubo`), `weather/SkyView.glsl` (`sky`) and `weather/Clouds.glsl` (`cloudShadowAt`/`cloudLightTransmittance`) first.
- `BladeGrass.glsl` requires nothing.

## Functions

### Vegetation (`VegetationCommon.glsl`)

- `vec3 tiltToNormal(vec3 v, vec3 n)` — shortest-arc tilt mapping +Y onto a surface normal; identity for +Y, safe for zero normals.
- `float vegetationHeightScale(vec2 worldXZ)` — per-instance height scale in [0.6, 1.4] from 2D Perlin.
- `float densityFactorForDistance(float distanceToCamera)` — distance thinning from `windParams`; 1 when disabled.

### Normal tilt (`NormalTilt.glsl`)

- `vec3 rotateY(vec3 v, float c, float s)` — rotate around world Y by `(c, s)`.
- `vec3 grassTiltToNormal(vec3 v, vec3 n)` — dependency-free twin of `tiltToNormal()` for impostor fragment shaders.

### Blades (`BladeGrass.glsl`)

- `vec4 bladeHash(float bladeIdx)` — four uncorrelated [0,1) values, canonical in the blade index only (never the instance position).
- `void bladePalette(int variant, out vec3 rootColor, out vec3 tipColor)` — root/tip palette for variant 0 foliage, 1 grass, 2 wild/dry.

### Grass shading (`GrassShading.glsl`)

- `float grassVariation(vec3 worldPos)` — per-tuft albedo variation from 3 m world cells.
- `vec3 grassShade(vec3 albedo, vec3 N, vec3 L, vec3 worldPos, bool shadowPass)` — ambient + Lambert + Blinn-Phong + view-dependent backlit translucency (surface back-lit term plus `pow(dot(-V,L),3)` forward transmission), gated by cloud shadows; returns the shaded colour. Consumes the derived `ubo.moonLight` alongside the scene lights and uses Moonlight cloud-shadow transmittance when active; blades and captured impostors share the exact expression.
- `float vegetationClump(vec3 p)` (`VegetationClump.glsl`) — deterministic world-space grass clump density in [0.55,1] (0.55 = clearing, 1 = dense clump), mirroring `src/world/vegetation/VegetationClump.hpp::vegetation::clumpAt` used by CPU placement.

### Impostor view selection (`ImpostorViews.glsl`)

- `int impostorBestLayerIndex(vec3 toCamera, float rotFrac, int billboardIdx)` — Fibonacci best-view index; result is `clamp(billboardIdx, 0, 2) * 20 + bestIdx`.

### Impostor placement (`ImpostorPlacement.glsl`)

No function. It is a code block with a fixed inclusion contract:

- Inputs required from the includer: `worldPos`, `billboardScale` (push constant), `hs`, `toCamera`, `layerIdx`, `inCornerUV`, `inInstanceNormal` and `ubo`.
- Locals defined by the block: `surfN`, `center`, `right`, `upDir`, `quadHalfW`, `quadHalfH`, `u`, `v`, `offset`, `finalPos`.
- Outputs written: `outTexCoord` (`vec3`, layer in `z`), `outWorldPos`, `gl_Position`.

## Types

| Type | Definition | Contract |
|------|------------|----------|
| `BLADE_COUNT` | `12` | Blades per tuft (36 vertices / 12 triangles); must match `RendererUtils::kBladeCount`. |
| `kGrassAmbient` | `0.32` | Grass ambient gain. |
| `kGrassSpecular` | `0.06` | Grass specular gain. |
| `kGrassShine` | `24.0` | Blinn-Phong exponent. |
| `kGrassTransl` | `0.25` | Backlit translucency gain. |

## Contracts

- The shared wind block and `windSVF()` live in [`../weather/WindField.glsl`](../weather/WindField.glsl); vegetation, clouds, SDF smoke, water and the wind passes sample that one field rather than inventing a wind vector.
- `bladeHash()` must depend only on the blade index: impostor capture bakes the canonical tuft, so any instance-position dependence would make the impostor differ from the blades.
- `ImpostorViews.glsl` and `ImpostorPlacement.glsl` carry bit-identical contracts: the same inputs must produce the same layer/position as the inline code they replaced.
- `GrassShading.grassShade()` must produce the same brightness for blades and captured tufts; do not add height-dependent terms.
- Related API: [`../API.md`](../API.md), [`../../ubo/API.md`](../../ubo/API.md), [`../weather/API.md`](../weather/API.md), [`../noise/API.md`](../noise/API.md), [`../../../docs/specs/foliage_variations.md`](../../../docs/specs/foliage_variations.md).
