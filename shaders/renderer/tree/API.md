# `shaders/renderer/tree/` API

Far-distance tree impostor interface: a ground-anchored billboard vertex stage that blends the nearest atlas views and wind-sways its upper vertices, plus an opaque cutout fragment stage writing into the solid colour/depth pass.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `TreeImpostor.vert` | Vertex | none | Attributes: location 0 `vec2 inPosition` (x ∈ [-0.5, 0.5], y ∈ [0, 1]), 1 `vec2 inTexCoord`, 2 `vec4 inPositionHeight` (xyz = ground position, w = world height), 3 `vec4 inYawAspect` (x = yaw, y = width/height), 4 `vec4 inTint`. Set 0 `SolidParamsBlock` (binding 0). Push constant `PushConstants`. Outputs: locations 0–3 `vec2 outUV0..outUV3`, 4 `vec4 outWeights`, 5 `vec3 outTint`, 6 `vec3 outWorldPos`. |
| `TreeImpostor.frag` | Fragment | none | Inputs: locations 0–6 from the vertex stage; set 0 `SolidParamsBlock` (binding 0); set 1 `impostorAtlas` (binding 0, `sampler2D`). Output: location 0 `vec4 outColor`; ordered-dither `discard` when coverage is below the 4x4 Bayer threshold. |

## Parameters

- Push constant `PushConstants` (48 bytes): `vec4 params` = (x = impostor distance, y = atlas columns, z = atlas rows, w = tile size); `vec4 rowPitch` = (x/y/z = baked pitch row elevations in radians, w unused); `vec4 wind` = (x/y = horizontal wind direction, z = strength, w = seconds since renderer start).
- Set 0 `SolidParamsBlock` is the canonical [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl) block; the vertex reads `ubo.viewPosition` and `ubo.viewProjection`, the fragment reads `ubo.lightDirection`, `ubo.lightColor` and the seasonal foliage tint fields.
- Atlas layout: `params.y` yaw-view columns × `params.z` pitch rows; UVs are inset to `[0.012, 0.988]` per cell so linear filtering cannot cross into the transparent gutter. `LayerImpostor::kRowPitchRadians` must stay in sync with the `rowPitch` values pushed by `TreeImpostorRenderer::draw()`.
- The leaf-atlas normal/params maps are not sampled at runtime: `treeimpostor::bake` consumes them for card lighting, AO and opacity and stores a single straight-alpha RGBA atlas.

## Contracts

- The quad is built per instance: width = `max(0.05, yawAspect.y) * height`, centred at `ground + worldUp * height * 0.5`, rotated only around world +Y toward the camera. Instances with `params.x <= 0`, distance `< params.x`, distance `> 20000` or `height <= 0` are degenerate and culled.
- Column selection: the nearest signed yaw turn maps to `columnF = turns * columns`; `column0 = floor(columnF)` (wrapped) and `column1 = column0 + 1` (wrapped) with fractional weight. Row selection: camera pitch `asin(toCamera.y)` maps into the three `rowPitch` entries and blends the two nearest rows.
- Wind sway uses `wind.z * height * 0.045 * heightT²` with a three-sine phase from the ground XZ and `wind.w`; the base row (`heightT = 0`) never moves and the distance cull is unchanged.
- The fragment sums `texture(impostorAtlas, uvN) * weightN` in premultiplied space, divides by the summed alpha, applies the instance tint and `applyFoliageTint()`, then `coverage = smoothstep(0.26, 0.58, alpha)` against a 4x4 Bayer threshold. The pass is opaque with depth write enabled; there is no blend and no render-pass alpha-to-coverage.
- Renders inside the solid colour/depth pass, so depth test/write and occlusion match SDF trees; trees inside the hand-off distance are switched back to SDF geometry by `MyApp`. CPU owner: [`../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp`](../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp).
