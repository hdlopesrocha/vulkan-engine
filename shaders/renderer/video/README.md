# `shaders/renderer/video/`

Shades the video scene layer: octree geometry whose materials are `MaterialKind::Video`. The layer renders into its own offscreen colour+depth target and is composited after solid and water, because a forward draw cannot read the destination colour that its blend mode needs.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VideoRenderer.frag` | Fragment | Samples the material's video-array slot, generates the Albedo-derived bump/carving height field and world-space normal, shades with the material defaults and writes colour with the blend mode encoded in alpha. |

## Notes

- Vertex stage: [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`, with the same varyings as the solid layer but no displacement.
- Set 1 binding 0 is the video frame array and binding 1 the derived map array produced by `VideoYuvToRgba.comp`. The fragment stage now reads only the derived roughness channel; the Albedo-derived height field is the sole source of additional normal variation.
- The bump height field is built from Albedo samples in world space: all extraction modes, transformations, the independent contrast stage, height offset, bump strength, signed world height scale and spatial scale come from the packed Material parameters edited in the Video Textures widget. Central differences along the world-space surface tangent/bitangent reconstruct the shading normal; the master toggle skips every bump sample.
- Alpha stores `(blendMode + 1) / 32`, with 0 meaning "no video"; [`PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes it and applies the mode from [`BlendModes.glsl`](../../includes/BlendModes.glsl).
- CPU owner: [`VideoRenderer`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`docs/videos.md`](../../../docs/videos.md).
