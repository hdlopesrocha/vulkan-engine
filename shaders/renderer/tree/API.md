# `shaders/renderer/tree/` API

Far-distance tree impostor interface: a ground-anchored billboard vertex stage that blends the nearest atlas views, passes the instance yaw and wind-sways its upper vertices, plus an opaque cutout fragment stage that re-lights the captured surface with the live scene light.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `TreeImpostor.vert` | Vertex | none | Attributes: location 0 `vec2 inPosition` (x ∈ [-0.5, 0.5], y ∈ [0, 1]), 1 `vec2 inTexCoord`, 2 `vec4 inPositionHeight` (xyz = ground position, w = world height), 3 `vec4 inYawAspect` (x = stamp yaw in radians, y = width/height, z = wind sway scale, w = per-asset impostor distance or 0), 4 `vec4 inTint`. Set 0 `SolidParamsBlock` (binding 0). Push constant `PushConstants`. Outputs: locations 0–3 `vec2 outUV0..outUV3`, 4 `vec4 outWeights`, 5 `vec3 outTint`, 6 `vec3 outWorldPos`, 7 flat `vec2 outYawCosSin`. |
| `TreeImpostor.frag` | Fragment | none | Inputs: locations 0–7 from the vertex stage; set 0 `SolidParamsBlock` (binding 0); set 1 `impostorAtlas` (binding 0, `sampler2D`, premultiplied albedo + coverage) and `impostorShading` (binding 1, `sampler2D`, octahedral normal + leaf mask + AO). Output: location 0 `vec4 outColor`; ordered-dither `discard` for leaf coverage; solid texels (foliage mask 0) use a hard alpha test so thin statue/bridge silhouettes survive at distance. Honors `DEBUG_MODE_ALBEDO` and `DEBUG_MODE_SHADING_NORMAL`; other debug modes fall through to normal shading. |

## Parameters

- Push constant `PushConstants` (48 bytes): `vec4 params` = (x = impostor distance, y = atlas columns, z = atlas rows, w = tile size); `vec4 rowPitch` = (x/y/z/w = baked pitch row elevations in radians); `vec4 wind` = (x/y = horizontal wind direction, z = strength, w = seconds since renderer start). The fragment stage does not read the push constant.
- Set 0 `SolidParamsBlock` is the canonical [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl) block; the vertex reads `ubo.viewPosition` and `ubo.viewProjection`; the fragment reads `ubo.lightDirection`, `ubo.lightColor`, `ubo.viewPosition`, `ubo.debugMode` and the seasonal foliage tint fields.
- Albedo atlas layout: `params.y` yaw-view columns × `params.z` pitch rows; UVs are inset to `[0.012, 0.988]` per cell so linear filtering cannot cross into the transparent gutter. `LayerImpostor::kRowPitchRadians` must stay in sync with the `rowPitch` values pushed by `TreeImpostorRenderer::draw()`.
- Shading atlas layout: the same 12x4 cell grid at `LayerImpostor::kNormalTileSize` (128 px): RG = octahedral tree-space normal (decoded by `octahedralDecode`), B = foliage mask (`1` leaf, `0` bark), A = baked canopy AO. It has no mip chain and is read with explicit LOD 0; the empty-texel fill is oct center (view-facing normal), full leaf mask and AO 1.

## Contracts

- The quad is built per instance from a square cell extent (`yawAspect.y * height`) centred at `ground + worldUp * height * 0.5`. It is camera-facing: `right` is horizontal and `up` is world up projected onto the view plane, so the quad stands upright for horizontal views and lies flat for the 90-degree top-down row. Instances with `params.x <= 0`, distance `< params.x`, distance `> 20000` or `height <= 0` are degenerate and culled.
- Column selection: the nearest signed yaw turn of `cameraYaw + instanceYaw` maps to `columnF = turns * columns`; `column0 = floor(columnF)` (wrapped) and `column1 = column0 + 1` (wrapped) with fractional weight. Adding the stamp yaw matches `Transformation::getRotation(yaw)`, which maps local azimuth `theta` to world `theta - yaw`. Row selection: camera pitch `asin(toCamera.y)` maps into the four `rowPitch` entries (6, 22, 42 and 90 degrees) and blends the two nearest rows; the last interval reaches the top-down row.
- Wind sway uses `wind.z * height * 0.045 * heightT² * inYawAspect.z` with a three-sine phase from the ground XZ and `wind.w`; static landmarks set the scale to 0. The base row (`heightT = 0`) never moves and the cull uses `inYawAspect.w` when nonzero.
- The albedo atlas is premultiplied: the fragment accumulates `sN * weightN`, takes A as coverage and divides RGB by that alpha. Coverage is `smoothstep(0.26, 0.58, alpha)` against a 4x4 Bayer threshold. The pass is opaque with depth write enabled; there is no blend and no render-pass alpha-to-coverage.
- Shading: the normal is rotated by `R_y(yaw)` (`outYawCosSin`), flipped toward the viewer, and lit with the same model as `Foliage.frag` for leaf pixels (`N·L`, `0.22` back-light, hemisphere ambient × AO, Blinn-Phong) and the 0.4 solid-surface ambient for bark. `applyFoliageTint()` uses the captured leaf mask, so trunks do not take the seasonal hue.
- Renders inside the solid colour/depth pass, so depth test/write and occlusion match SDF trees; trees inside the hand-off distance are switched back to SDF geometry by `MyApp`. CPU owner: [`../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp`](../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp).
