# `shaders/renderer/video/`

Shades the video scene layer: octree geometry whose materials are `MaterialKind::Video`. The layer renders into its own offscreen colour+depth target and is composited after solid and water, because a forward draw cannot read the destination colour that its blend mode needs.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VideoRenderer.frag` | Fragment | Samples the material's slot of the video texture array plus the packed derived maps (normal XY, height, roughness), shades with the material defaults and writes colour with the blend mode encoded in alpha. |

## Notes

- Vertex stage: [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`, with the same varyings as the solid layer but no displacement.
- Set 1 binding 0 is the video frame array and binding 1 the derived normal/bump/roughness array produced by `VideoYuvToRgba.comp`; texture coordinates use the shared [`TextureMapping.glsl`](../../includes/TextureMapping.glsl) techniques.
- Alpha stores `(blendMode + 1) / 32`, with 0 meaning "no video"; [`PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes it and applies the mode from [`BlendModes.glsl`](../../includes/BlendModes.glsl).
- CPU owner: [`VideoRenderer`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`docs/videos.md`](../../../docs/videos.md).
