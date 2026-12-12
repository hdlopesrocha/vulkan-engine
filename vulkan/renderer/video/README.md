# `vulkan/renderer/video/`

Video-material scene layer. `VideoRenderer` draws octree geometry whose materials are `MaterialKind::Video` after solid and water, into its own offscreen color+depth targets, and also ray-marches the three analytic VideoSphere and three VideoCube test shapes in that pass. The color target stores albedo in RGB and the encoded blend mode in alpha, because the layer must blend against the already composed scene; `PostProcessRenderer` decodes the mode and applies it.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `VideoRenderer.hpp`, `.cpp` | Owns the video `IndirectRenderer` (cull + draws), both pipelines, per-frame targets, video texture array binding and the layer descriptor set; `draw()` records cull, clear, the raster layer draw, the optional test-shape raymarch and layout restore. |

## Notes

- The raster fragment shader samples the video texture array through the material's `textureIndex`; the second set carries the derived map array, whose roughness channel feeds the material's default lighting values. It ray-marches the Albedo-derived height field (parameters packed in `Material`) for tangent-frame relief and writes `gl_FragDepth`; the derived normal channels are not used.
- `setTestShape()` enables the dedicated analytic pass for the active Test-scene `VideoSphere1/2/3` or `VideoCube1/2/3`. Both draw one fullscreen triangle with the shared `Fullscreen.vert`: `VideoTestShape.frag` intersects `F(p) = length(p - centre) - radius - H(dir(p))` and `VideoTestCube.frag` intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))`, sampling `H` on the undisplaced base surface. Both write colour plus the true hit depth into the same targets. The video array carries a full mip chain, so colour filters implicitly; the geometry march uses a stable `log2(0.10 * textureSize)` LOD, and the bump normal reuses the colour's queried mip so slot n is shaded from the displayed video n. The shared 48-byte push constants live in `../../pipeline/VideoTestShapePushConstants.hpp`.
- With no `VideoTextureService`, set 1 keeps a 1x1 black dummy and the target clears to "no video".
- Shaders: `../../../shaders/renderer/video/VideoRenderer.frag` with the non-tessellated solid vertex stage; `../../../shaders/renderer/video/VideoTestShape.frag` and `VideoTestCube.frag` with `../../../shaders/renderer/Fullscreen.vert`.
- Decoding, asset layout and material conventions are documented in `../../../docs/videos.md`.
