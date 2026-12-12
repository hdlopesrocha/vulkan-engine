# `shaders/renderer/video/`

Shades the video scene layer: octree geometry whose materials are `MaterialKind::Video`, plus the analytic displaced sphere/cube passes for the VideoSphere and VideoCube test entries. The layer renders into its own offscreen colour+depth target and is composited after solid and water, because a forward draw cannot read the destination colour that its blend mode needs.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VideoRenderer.frag` | Fragment | Samples the material's video-array slot, ray-marches the Albedo-derived height field for tangent-frame displacement/depth, reconstructs the shading normal, shades with the material defaults and writes colour with the blend mode encoded in alpha. |
| `VideoTestShape.frag` | Fragment | Analytic-SDF raymarch for `VideoSphere1/2/3`: intersects `F(p) = length(p - centre) - radius - H(dir(p))` with the height field anchored to the undisplaced base sphere, derives the tangent-plane normal, samples the mip-filtered video arrays and writes colour plus `gl_FragDepth` into the video targets. |
| `VideoTestCube.frag` | Fragment | Analytic-SDF raymarch for `VideoCube1/2/3`: intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))` with the height field anchored to the undisplaced base cube, derives the tangent-plane normal, samples the mip-filtered video arrays and writes colour plus `gl_FragDepth`. |

## Notes

- Vertex stage (raster path): [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`; it supplies the undisplaced raster interface (`VARY_LOCALPOS` plus the displaced-world slot left to the fragment raymarch).
- Vertex stage (test-shape paths): the shared [`../Fullscreen.vert`](../Fullscreen.vert), a vertex-buffer-free fullscreen triangle.
- Set 1 binding 0 is the video frame array and binding 1 the derived map array produced by `VideoYuvToRgba.comp`. The fragment shaders read only the derived roughness channel; the ray-marched Albedo height field is the sole source of geometric relief and additional normal variation. The test-shape fragments declare their own set 1 samplers before including `VideoBump.glsl`.
- The raster height field is built from Albedo samples in world space (all extraction/transform/contrast/offset/strength/world-scale/spatial-scale parameters come from the packed Material record edited in the Video Textures widget). It starts the view ray above the maximum height and steps down through the base surface (32 steps + 5 bisections), takes the first crossing, writes its depth to `gl_FragDepth`, and uses its base position for the colour UV and its world position for lighting.
- `VideoTestShape.frag` instead marches the analytic sphere's camera-ray interval with 256 uniform steps plus 8 bisections, bounded by the exact `[hMin, hMax]` height interval (outer sphere `radius + max(hMax, 0)`; the march stops before entering `radius + hMin` when that inner sphere exists). `VideoTestCube.frag` uses the same march against the displaced box SDF, bounded by the cube corner radius plus the largest positive height. Both test shaders sample the height field on the undisplaced base surface (sphere, or cube face/edge/corner), so the bump and colour patterns stay locked to the shape; the normal is `normalize(baseNormal - tangent*dH/du - bitangent*dH/dv)` from central differences spanning two texels of the displayed colour mip (clamped to 2%-10% of the Spatial Scale). They use the material's triplanar scale (`1 / Spatial Scale`; 40 m per repeat on the test materials) with implicit mip filtering; the geometry march uses a stable `log2(0.10 * textureSize)` LOD to suppress texel static, while the bump normal is sampled at the colour's queried mip so slot n is shaded from the displayed video n. The hit position drives lighting and depth, so positive heights extend and negative heights carve the silhouette. The Enable toggle, zero strength/scale and all extraction/transformation parameters gate the same height field.
- Triplanar/Custom use the dominant projection during the raster march (one Albedo fetch per step) to keep the cost bounded; Projection X/Y/Z and Angular use their own mapping. Central differences of the same field reconstruct the raster shading normal.
- Alpha stores `(blendMode + 1) / 32`, with 0 meaning "no video"; [`PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes it and applies the mode from [`BlendModes.glsl`](../../includes/BlendModes.glsl).
- CPU owner: [`VideoRenderer`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`docs/videos.md`](../../../docs/videos.md).
