# `shaders/renderer/tree/` API

Far-distance tree impostor interface: a ground-anchored billboard vertex stage and an opaque atlas fragment stage that writes into the solid colour/depth pass.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `TreeImpostor.vert` | Vertex | none | Attributes: location 0 `vec2 inPosition` (x ∈ [-0.5, 0.5], y ∈ [0, 1]), 1 `vec2 inTexCoord`, 2 `vec4 inPositionHeight` (xyz = ground position, w = world height), 3 `vec4 inYawAspect` (x = yaw, y = width/height), 4 `vec4 inTint`. Set 0 `SolidParamsBlock` (binding 0). Push constant `PushConstants`. Outputs: location 0 `vec2 outUV`, 1 `vec3 outTint`, 2 `vec3 outWorldPos`. |
| `TreeImpostor.frag` | Fragment | none | Inputs: locations 0/1/2 from the vertex stage; set 0 `SolidParamsBlock` (binding 0); set 1 `impostorAtlas` (binding 0, `sampler2D`). Output: location 0 `vec4 outColor`; `discard` when `texel.a < 0.45`. |

## Parameters

- Push constant `PushConstants`: `vec4 params` = (x = impostor distance, y = atlas columns, z = atlas rows, w = tile size).
- Set 0 `SolidParamsBlock` is the canonical [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl) block; the vertex reads `ubo.viewPosition` and `ubo.viewProjection`, the fragment reads `ubo.lightDirection`.
- Atlas layout: `params.y` yaw-view columns × `params.z` pitch rows; the fragment samples the tile selected by the vertex stage with UVs inset to `[0.006, 0.994]` so linear filtering cannot cross into the transparent gutter.

## Contracts

- The quad is built per instance (no instance buffer): width = `max(0.05, yawAspect.y) * height`, centred at `ground + worldUp * height * 0.5`, rotated only around world +Y toward the camera. Instances with `params.x <= 0`, distance `< params.x`, distance `> 20000` or `height <= 0` are degenerate and culled.
- The fragment applies `texel.rgb * inTint` plus a sun-elevation modulation; the alpha edge is a hard `discard`, not a blend, because the pipeline is opaque with depth write enabled.
- Renders inside the solid colour/depth pass, so depth test/write and occlusion match SDF trees; trees inside the hand-off distance are switched back to SDF geometry by `MyApp`. CPU owner: [`../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp`](../../../vulkan/renderer/tree/TreeImpostorRenderer.hpp).
