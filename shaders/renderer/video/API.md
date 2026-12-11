# `shaders/renderer/video/` API

Fragment interface for video-material octree geometry, writing the frame colour plus the material blend mode into an offscreen colour+depth layer.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `VideoRenderer.frag` | Fragment (vertex: [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`) | none | Inputs: `VARY_UV` (7, vec2), `VARY_NORMAL` (8, vec3), `VARY_POSWORLD` (9, vec3), `VARY_BRUSHPATCH` (10, flat `ivec3` texture indices), `VARY_TEXTURETYPE` (24, flat `ivec3` texture types); set 0 scene layout (`SolidParamsBlock` 0, `Materials` 5, texture arrays 1/2/3/12/13, `BrushMapBuffer` 28); set 1 `videoArray` (0, `sampler2DArray`), `videoDerivedArray` (1, `sampler2DArray`). Output: location 0 `vec4 outColor`. |

## Parameters

- Set 1 binding 0 `videoArray`: albedo frames as a `sampler2DArray`; slot from `brushVideoSlot(brushIndex)` when the brush is a Video source, otherwise `materialNamed(materials[brushIndex]).textureIndex` when non-negative, otherwise the material index.
- Set 1 binding 1 `videoDerivedArray`: per-frame derived maps packed as RG = tangent-space normal XY, B = height, A = roughness, produced by `VideoYuvToRgba.comp`; sampled at LOD 0. Only the roughness channel feeds lighting.
- Packed Material `videoBump*` blocks (offsets 256..319): enable, `VideoBumpExtractionMode`, `VideoBumpTransform`, power, smoothstep edges, threshold, height offset, levels minimum/maximum, contrast, bump strength, signed world height scale (metres) and world-space spatial scale (metres). They are edited by the Video Textures widget and clamped to the widget ranges in the shader.
- Scene block, material packing and brush/video map helpers: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl), [`../../includes/TextureMapping.glsl`](../../includes/TextureMapping.glsl).
- No push constants in the fragment stage.

## Height pipeline

1. Sample the existing Albedo array (the video frame).
2. Extract one scalar with the selected mode: Rec. 709 luminance, R/G/B, max RGB, min RGB or HSV saturation.
3. Apply the selected transformation: linear, power, smoothstep (edge 0/1), threshold, levels (min/max) or the contrast pass-through.
4. Apply the independent contrast stage `(h - 0.5) * contrast + 0.5`.
5. Add the normalized height offset, multiply by bump strength, then by the signed world height scale (metres). The result is the final height field.
6. Sample the height field at `worldPos ± eps * tangent` and `worldPos ± eps * bitangent`; `eps = 10%` of the spatial scale (broad relief, not per-texel noise). Central differences give `dH/du` and `dH/dv`.
7. `shadingN = normalize(geomN - tangent * dH/du - bitangent * dH/dv)`. Positive height raises, a negative world scale carves, and a zero height scale or disabled toggle keeps `geomN`. The final field's normalized value also drives the existing subtle ambient height modulation (`heightTerm`); the centre value is the mean of the four taps already fetched (their first-order terms cancel), so the baseline is visible without a fifth height-field fetch.

## Mapping

- Triplanar uses the geometric-normal weights and evaluates the weighted sum of the X/Y/Z projected height fields; the same weights are used for every finite-difference sample, so the derivative is that of the blended field. Projection X/Y/Z use their single world-space projection. Angular uses arc-length tiling around the material's mapping origin. Custom UV falls back to the world-space triplanar projections so the pattern stays metric.
- Colour UVs still use `computeMaterialUVs` / `dominantMappingUV`, so the original Albedo colour mapping is unchanged.

## Contracts

- Output alpha encodes the blend mode as `(materialNamed(material).blendMode + 1) / 32`; 0 means "no video" and is the cleared target value, so untouched pixels are transparent to the composite. [`../post/PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes `alpha * 32 - 1` and applies the mode from [`../../includes/BlendModes.glsl`](../../includes/BlendModes.glsl) against the already-composited solid+water colour.
- The bump height field is the only source of additional normal variation; no derived normal or RGB gradient is used. Ambient occlusion is unchanged and independent of the bump.
- The world-space tangent frame is built from the geometric normal (not screen-space UV derivatives), so the pattern is stable while the camera moves and free of projection seams. The bump samples use `textureLod(..., 0.0)` and the existing repeat sampler.
- Writes to its own offscreen colour+depth target; the vertex path supplies the fragment interface only (no displacement). Composite order is Solid → Water → Video. CPU owner: [`../../../vulkan/renderer/video/VideoRenderer.hpp`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`../../../docs/videos.md`](../../../docs/videos.md).
