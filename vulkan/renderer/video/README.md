# `vulkan/renderer/video/`

Video-material scene layer. `VideoRenderer` draws octree geometry whose materials are `MaterialKind::Video` after solid and water, into its own offscreen color+depth targets. The color target stores albedo in RGB and the encoded blend mode in alpha, because the layer must blend against the already composed scene; `PostProcessRenderer` decodes the mode and applies it.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `VideoRenderer.hpp`, `.cpp` | Owns the video `IndirectRenderer` (cull + draws), pipeline, per-frame targets, video texture array binding and the layer descriptor set; `draw()` records cull, clear, draw and layout restore. |

## Notes

- The fragment shader samples the video texture array through the material's `textureIndex`; the second set carries the derived map array, whose roughness channel feeds the material's default lighting values. The fragment shader ray-marches the Albedo-derived height field (parameters packed in `Material`) for geometric relief and writes `gl_FragDepth`; the derived normal channels are not used.
- With no `VideoTextureService`, set 1 keeps a 1x1 black dummy and the target clears to "no video".
- Shaders: `../../../shaders/renderer/video/VideoRenderer.frag` with the non-tessellated solid vertex stage.
- Decoding, asset layout and material conventions are documented in `../../../docs/videos.md`.
