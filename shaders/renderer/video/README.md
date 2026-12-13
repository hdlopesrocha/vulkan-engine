# `shaders/renderer/video/`

Every video shape is an analytic-SDF true-displacement surface. The video pass draws one fullscreen triangle with `VideoTestShape.frag` (spheres) or `VideoTestCube.frag` (cubes) and writes the displaced hit colour and depth into its own offscreen colour+depth target, which the post-process composite blends after solid and water. There is no raster video mesh, no POM path and no parallax UV offset.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VideoTestShape.frag` | Fragment | Analytic-SDF raymarch for `VideoSphere1/2/3`: intersects `F(p) = length(p - centre) - radius - H(dir(p))` with the height field anchored to the undisplaced base sphere, derives the tangent-plane normal from the field's spatial derivatives, samples the mip-filtered video arrays and writes colour plus `gl_FragDepth` into the video targets. |
| `VideoTestCube.frag` | Fragment | Analytic-SDF raymarch for the original `VideoCube` and `VideoCube1/2/3`: intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))` with the height field anchored to the undisplaced base cube, derives the tangent-plane normal, samples the mip-filtered video arrays and writes colour plus `gl_FragDepth`. |

## Notes

- Vertex stage: the shared [`../Fullscreen.vert`](../Fullscreen.vert), a vertex-buffer-free fullscreen triangle.
- Set 1 binding 0 is the video frame array and binding 1 the derived map array produced by `VideoYuvToRgba.comp`. The fragment shaders read only the derived roughness channel; the ray-marched Albedo height field is the sole source of geometric relief and additional normal variation. Both fragments declare their own set 1 samplers before including `VideoBump.glsl`.
- The displaced surface is the zero level set of `F(p) = baseSDF(p) - H(proj(p))`. `H` is the signed world-space height extracted and transformed from the current Albedo frame; it is sampled on the undisplaced base surface (sphere, or cube face/edge/corner) so the bump and colour patterns stay locked to the shape. Positive heights raise the silhouette, negative `World Height Scale` carves it.
- `H` uses the shared `VideoBump.glsl` pipeline: extraction (`Luminance`, `Red`, `Green`, `Blue`, `Maximum RGB`, `Minimum RGB`, `Saturation`), transformation (`Linear`, `Power`, `Smoothstep`, `Threshold`, `Levels`, `Contrast`), independent contrast, height offset, bump strength and the signed world-space height scale (default 10 m, range -100..100 m). The world-space `Spatial Scale` sets one Albedo repeat in metres (10 m default; 40 m on the analytic test materials).
- The sphere march is bounded by the exact height interval (`outer radius + hMax`, inner `radius + hMin` when positive); the cube march is bounded by the corner radius plus the largest positive height. Both march 256 uniform steps with 8 bisection refinements, then sample the colour at the base-surface UV with the displayed screen-space LOD. The geometry march uses the stable `log2(0.10 * textureSize)` LOD; the shading normal and colour use the queried colour mip (two-texel span, clamped to 2%-10% of the Spatial Scale).
- The shading normal is `normalize(baseNormal - tangent*dH/du - bitangent*dH/dv)` from central differences of the same height field. No raw RGB gradient is used as a normal.
- Alpha stores `(blendMode + 1) / 32`, with 0 meaning "no video"; [`PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes it and applies the mode from [`BlendModes.glsl`](../../includes/BlendModes.glsl).
- CPU owner: [`VideoRenderer`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`docs/videos.md`](../../../docs/videos.md).
