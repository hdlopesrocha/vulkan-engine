# `shaders/renderer/video/` API

Fragment interface for video-material octree geometry, writing the frame colour plus the material blend mode into an offscreen colour+depth layer.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `VideoRenderer.frag` | Fragment (vertex: [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`) | none | Inputs: `VARY_UV` (7, vec2), `VARY_NORMAL` (8, vec3), `VARY_POSWORLD` (9, vec3), `VARY_BRUSHPATCH` (10, flat `ivec3` texture indices), `VARY_TEXTURETYPE` (24, flat `ivec3` texture types); set 0 scene layout (`SolidParamsBlock` 0, `Materials` 5, texture arrays 1/2/3/12/13, `BrushMapBuffer` 28); set 1 `videoArray` (0, `sampler2DArray`), `videoDerivedArray` (1, `sampler2DArray`). Output: location 0 `vec4 outColor`. |

## Parameters

- Set 1 binding 0 `videoArray`: albedo frames as a `sampler2DArray`; slot from `brushVideoSlot(brushIndex)` when the brush is a Video source, otherwise `materialNamed(materials[brushIndex]).textureIndex` when non-negative, otherwise the material index.
- Set 1 binding 1 `videoDerivedArray`: per-frame derived maps packed as RG = tangent-space normal XY, B = height, A = roughness, produced by `VideoYuvToRgba.comp`; sampled at LOD 0.
- Scene block, material packing and brush/video map helpers: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl), [`../../includes/TextureMapping.glsl`](../../includes/TextureMapping.glsl).
- No push constants in the fragment stage.

## Contracts

- Output alpha encodes the blend mode as `(materialNamed(material).blendMode + 1) / 32`; 0 means "no video" and is the cleared target value, so untouched pixels are transparent to the composite. [`../post/PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes `alpha * 32 - 1` and applies the mode from [`../../includes/BlendModes.glsl`](../../includes/BlendModes.glsl) against the already-composited solid+water colour.
- UVs use the per-vertex technique selected by `fragTextureTypes.x` through `computeMaterialUVs` / `dominantMappingUV`, so triplanar, projection and angular mappings behave like the solid layer. The tangent frame is derived from the mapping's screen-space derivatives; the video layer is not displaced.
- Writes to its own offscreen colour+depth target; the vertex path supplies the fragment interface only (no displacement). Composite order is Solid → Water → Video. CPU owner: [`../../../vulkan/renderer/video/VideoRenderer.hpp`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`../../../docs/videos.md`](../../../docs/videos.md).
