# `shaders/renderer/video/` API

Fragment interface for video-material octree geometry: ray-marched Albedo-derived geometric relief plus the material blend mode in alpha.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `VideoRenderer.frag` | Fragment (vertex: [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`) | none | Inputs: `VARY_UV` (7, vec2), `VARY_NORMAL` (8, vec3), `VARY_POSWORLD` (9, world position), `VARY_LOCALPOS` (undisplaced world position), `VARY_BRUSHPATCH` (10, flat `ivec3` texture indices), `VARY_TEXTURETYPE` (24, flat `ivec3` texture types); set 0 scene layout (`SolidParamsBlock` 0, `Materials` 5, texture arrays 1/2/3/12/13, `BrushMapBuffer` 28); set 1 `videoArray` (0, `sampler2DArray`), `videoDerivedArray` (1, `sampler2DArray`). Output: location 0 `vec4 outColor` + `gl_FragDepth`. |

## Parameters

- Set 1 binding 0 `videoArray`: albedo frames as a `sampler2DArray`; slot from `brushVideoSlot(brushIndex)` when the brush is a Video source, otherwise `materialNamed(materials[brushIndex]).textureIndex` when non-negative, otherwise the material index.
- Set 1 binding 1 `videoDerivedArray`: per-frame derived maps packed as RG = tangent-space normal XY, B = height, A = roughness, produced by `VideoYuvToRgba.comp`; sampled at LOD 0. Only the roughness channel feeds lighting.
- Packed Material `videoBump*` blocks (offsets 256..319) are decoded by [`../../includes/VideoBump.glsl`](../../includes/VideoBump.glsl): enable, extraction mode, transformation, power, smoothstep edges, threshold, height offset, levels, contrast, bump strength, signed world height scale and world-space spatial scale.
- Scene block, material packing and brush/video map helpers: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl), [`../../includes/TextureMapping.glsl`](../../includes/TextureMapping.glsl).
- No push constants in the fragment stage.

## Ray-marched displacement

1. Sample the existing Albedo array (the video frame).
2. Build the final height field in metres: extraction → transformation → contrast → offset → strength → signed world height scale.
3. Start the view ray above the maximum field height, march 32 steps down through the base surface, and bisect the first crossing five times. The ray is tested in world space along the surface tangent frame; triplanar/Custom use the dominant projection and Projection X/Y/Z/Angular use their own mapping. Custom UV keeps the base surface because its painted UV cannot be re-projected.
4. The hit base position supplies the colour/roughness UV; the hit point supplies the lighting position and `gl_FragDepth`. When no crossing/raymarch is possible the base surface and geometric normal are used.
5. Central differences of the same height field at the hit reconstruct `shadingN = normalize(geomN - tangent * dH/du - bitangent * dH/dv)`. Positive height raises, negative world scale carves. The field's normalized value also drives the existing ambient height modulation.

## Contracts

- Output alpha encodes the blend mode as `(materialNamed(material).blendMode + 1) / 32`; 0 means "no video" and is the cleared target value, so untouched pixels are transparent to the composite. [`../post/PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes `alpha * 32 - 1` and applies the mode from [`../../includes/BlendModes.glsl`](../../includes/BlendModes.glsl) against the already-composited solid+water colour.
- The raymarched height field is the only source of geometric relief and additional normal variation; no derived normal/height or RGB gradient is used. Ambient occlusion is unchanged and independent of the bump.
- `gl_FragDepth` is written on every path (base depth when disabled/no hit), matching the raymarched surface so the composite and in-layer depth test see the relief.
- Writes to its own offscreen colour+depth target; the vertex path supplies the raster interface only. Composite order is Solid → Water → Video. CPU owner: [`../../../vulkan/renderer/video/VideoRenderer.hpp`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`../../../docs/videos.md`](../../../docs/videos.md).
