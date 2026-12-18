# `shaders/renderer/brush/` API

Fullscreen raymarch interface that shades the selected brush's SDF into the offscreen brush colour+depth pair used by the editing preview.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `BrushSdf.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert)) | none | Inputs: set 0 scene UBO (`SolidParamsBlock`, binding 0), `Materials` SSBO (binding 5), texture arrays (`albedoArray` 1, `normalArray` 2, `heightArray` 3, `roughnessArray` 12, `aoArray` 13), `BrushMapBuffer` (28); set 1 `BrushSdfBlock` (binding 0). No interpolated varyings. Outputs: `FRAG_OUT_COLOR` location 0 (`vec4`) and `gl_FragDepth`. `discard` when the brush radius is 0, the ray misses the bounding sphere, the front surface is entered from inside, or the march finds no hit. |

## Parameters

- Set 1 binding 0, `layout(std140) BrushSdfBlock`: `xTranslate` (vec4), `xScale` (vec4), `xRotation` (quaternion, vec4 xyzw), `xParams0`, `xParams1`, `xEffect0` (amplitude, frequency, threshold, cellSize), `xEffect1` (brightness, contrast, unused, unused), `xSweepStart` (xyz = previous world translate), `xBounds` (xyz = world bounding-sphere centre, w = radius), `xFlags` (`uvec4`: x = sdfType, y = effectType+1 with 0 = off, z = material, w = sweep), `xHsv` (xyz = paint tint HSV), `xViewport` (xy = target size in pixels), `xInterp` (x = factor, y = enabled), `xTargetTranslate`, `xTargetScale`, `xTargetRotation`, `xTargetParams0`, `xTargetParams1`, `xTargetSweepStart`, `xTargetFlags` (x = sdfType, w = sweepMode), `xBevel` (x = current tetra bevel, y = target tetra bevel). Canonical type and field contract: [`../../includes/brush/BrushSdf.glsl`](../../includes/brush/BrushSdf.glsl); CPU twin `src/render/gpu/ubo/BrushSdfUBO.hpp`.
- Scene block and material layout: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl), [`../../includes/Textures.glsl`](../../includes/Textures.glsl).
- No push constants. Shading uses `ubo.invViewProjection`, `ubo.viewProjection`, `ubo.viewPosition`, `ubo.lightDirection`, `ubo.lightColor`, the triplanar/normal/roughness/AO gates and `materials[brushBaseIndex(brush.xFlags.z)]` (the full brush index drives `brushLayer()` so MSB-procedural cache layers are sampled); the fragment tint is `brush.xHsv`.

## Contracts

- Renders into its own dynamic-rendering colour+depth pair with depth test and depth write enabled; `gl_FragDepth` is `clip.z / clip.w`.
- One output attachment (`FRAG_OUT_COLOR = 0`), no normal/depth colour attachments; colour is written only on a front-surface hit, so the later composite can hide the overlay where no brush depth exists.
- The preview evaluates the same [`BrushSdf.glsl`](../../includes/brush/BrushSdf.glsl) field as the solid PAINT/REMOVE test and the octree raymarch shading body, so the preview matches the volume applied to the octree.
- Pass order and depth composite: [`../post/API.md`](../post/API.md). CPU owner: [`../../../vulkan/renderer/brush/BrushSdfRenderer.hpp`](../../../vulkan/renderer/brush/BrushSdfRenderer.hpp).
