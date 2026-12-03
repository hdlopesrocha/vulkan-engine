# `shaders/includes/vegetation/` API

Bladed-grass and impostor helpers: the shared wind-field sampling contract, blade placement/palette, grass shading, impostor view selection and the shared impostor placement block.

## Entry points / bindings

No stage entry point. `WindField.glsl` declares the shared wind block:

```glsl
layout(set = 0, binding = 27) uniform WindFieldBlock {
    WindField windField;
};
```

`WindParamsUBO` (`windParams`) is bound separately at set 2 binding 0 by the vegetation/impostor shaders; it is not declared in this folder.

Include order:

- `Perlin.glsl` before `WindField.glsl` (`perlinNoise3D`).
- `NormalTilt.glsl` is dependency-free.
- `VegetationCommon.glsl` includes `NormalTilt.glsl` and requires `perlin2d()` plus `windParams` first.
- `GrassShading.glsl` requires `SceneBindings.glsl` (`ubo`), `SkyView.glsl` (`sky`) and `Clouds.glsl` (`cloudShadowAt`) first.
- `BladeGrass.glsl` requires nothing.

## Functions

### Wind field (`WindField.glsl`)

- `vec3 windFbm3(vec3 p, float time)` — raw vector-valued fBm velocity; `|v| ≤ 1`.
- `vec3 windAmbient(vec3 p, float time)` — fBm gust velocity in m/s.
- `vec2 windTornadoCenter(WindTornado t, float time)` — world XZ funnel center including wander/drift.
- `vec3 tornadoVelocity(WindTornado t, vec3 p, float time)` — one Rankine funnel's velocity.
- `vec3 windSVF(vec3 p, float time)` — ambient + all active tornadoes, the shared space-velocity field.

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
- `vec3 grassShade(vec3 albedo, vec3 N, vec3 L, vec3 worldPos, bool shadowPass)` — ambient + Lambert + Blinn-Phong + backlit translucency, gated by cloud shadows; returns the shaded colour.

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
| `WindTornado` | `vec4 a` baseX/baseZ/groundY/radius; `vec4 b` height/strength/direction/phase; `vec4 c` delta_time/active/wander radius/wander speed; `vec4 d` driftVelX/driftVelZ/swing amplitude/swing frequency | From [`../../ubo/WindField.glsl`](../../ubo/WindField.glsl); std140, 64 B stride. |
| `WindField` | `ambientA`, `ambientB`, `ambientC`, `tornadoes[4]`, `counts` | Canonical block at set 0 binding 27; 320 B. |
| `BLADE_COUNT` | `12` | Blades per tuft (36 vertices / 12 triangles); must match `RendererUtils::kBladeCount`. |
| `kGrassAmbient` | `0.32` | Grass ambient gain. |
| `kGrassSpecular` | `0.06` | Grass specular gain. |
| `kGrassShine` | `24.0` | Blinn-Phong exponent. |
| `kGrassTransl` | `0.25` | Backlit translucency gain. |

## Contracts

- The wind field is a pure function of position and the caller's clock; there is no authored direction. Vegetation, sky/clouds, SDF smoke, water and the wind passes must sample `windSVF()` rather than inventing a wind vector.
- `windFbm3()` clamps frequencies and octave count (`WIND_FBM_MAX_OCTAVES`); keep the caller's octaves within the compile-time bound.
- `bladeHash()` must depend only on the blade index: impostor capture bakes the canonical tuft, so any instance-position dependence would make the impostor differ from the blades.
- `ImpostorViews.glsl` and `ImpostorPlacement.glsl` carry bit-identical contracts: the same inputs must produce the same layer/position as the inline code they replaced.
- `GrassShading.grassShade()` must produce the same brightness for blades and captured tufts; do not add height-dependent terms.
- Related API: [`../API.md`](../API.md), [`../../ubo/API.md`](../../ubo/API.md), [`../sky/API.md`](../sky/API.md), [`../noise/API.md`](../noise/API.md), [`../../../docs/foliage_variations.md`](../../../docs/foliage_variations.md).
