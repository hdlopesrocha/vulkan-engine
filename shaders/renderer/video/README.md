# `shaders/renderer/video/`

Shades the video scene layer: octree geometry whose materials are `MaterialKind::Video`. The layer renders into its own offscreen colour+depth target and is composited after solid and water, because a forward draw cannot read the destination colour that its blend mode needs.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VideoRenderer.frag` | Fragment | Samples the material's video-array slot, ray-marches the Albedo-derived height field for geometric displacement/depth, reconstructs the shading normal, shades with the material defaults and writes colour with the blend mode encoded in alpha. |

## Notes

- Vertex stage: [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`; it supplies the undisplaced raster interface (`VARY_LOCALPOS` plus the displaced-world slot left to the fragment raymarch).
- Set 1 binding 0 is the video frame array and binding 1 the derived map array produced by `VideoYuvToRgba.comp`. The fragment reads only the derived roughness channel; the ray-marched Albedo height field is the sole source of geometric relief and additional normal variation.
- The height field is built from Albedo samples in world space (all extraction/transform/contrast/offset/strength/world-scale/spatial-scale parameters come from the packed Material record edited in the Video Textures widget). The fragment starts the view ray above the maximum height and steps down through the base surface (32 steps + 5 bisections), takes the first crossing, writes its depth to `gl_FragDepth`, and uses its base position for the colour UV and its world position for lighting.
- Triplanar/Custom use the dominant projection during the march (one Albedo fetch per step) to keep the cost bounded; Projection X/Y/Z and Angular use their own mapping. Central differences of the same field reconstruct the shading normal.
- Alpha stores `(blendMode + 1) / 32`, with 0 meaning "no video"; [`PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes it and applies the mode from [`BlendModes.glsl`](../../includes/BlendModes.glsl).
- CPU owner: [`VideoRenderer`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`docs/videos.md`](../../../docs/videos.md).
