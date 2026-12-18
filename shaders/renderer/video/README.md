# `shaders/renderer/video/`

Every video shape is an analytic-SDF true-displacement surface. The video pass draws one fullscreen triangle with `VideoTestShape.frag` (spheres) or `VideoTestCube.frag` (cubes) and writes the displaced hit colour and depth into its own offscreen colour+depth target, which the post-process composite blends after solid and water. There is no raster video mesh and no base-depth fallback.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `VideoTestShape.frag` | Fragment | Analytic-SDF raymarch for `VideoSphere1/2/3`: intersects `F(p) = length(p - centre) - radius - H(dir(p))` with the height field anchored to the undisplaced base sphere, derives the tangent-plane normal from the field's spatial derivatives, samples the mip-filtered video arrays and writes colour plus `gl_FragDepth` into the video targets. |
| `VideoTestCube.frag` | Fragment | Analytic-SDF raymarch for the original `VideoCube` and `VideoCube1/2/3`: intersects `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))` with the height field anchored to the undisplaced base cube, derives the tangent-plane normal, samples the mip-filtered video arrays and writes colour plus `gl_FragDepth`. |

## Notes

- Vertex stage: the shared [`../Fullscreen.vert`](../Fullscreen.vert), a vertex-buffer-free fullscreen triangle.
- Set 1 binding 0 is the video frame array and binding 1 the derived R8 roughness array produced by `VideoYuvToRgba.comp` (sampled through a `(R,R,R,R)` view, so `.a` reads roughness). The ray-marched Albedo height field is the sole source of geometric relief and additional normal variation. Both fragments declare their own set 1 samplers before including `VideoBump.glsl`.
- The displaced surface is the zero level set of `F(p) = baseSDF(p) - H(proj(p))`. `H` is the signed world-space height extracted and transformed from the current Albedo frame; it is sampled on the undisplaced base surface (sphere, or cube face/edge/corner) so the bump and colour patterns stay locked to the shape. Positive heights raise the silhouette, negative `World Height Scale` carves it.
- `H` uses the shared `VideoBump.glsl` pipeline: extraction (`Luminance`, `Red`, `Green`, `Blue`, `Maximum RGB`, `Minimum RGB`, `Saturation`), transformation (`Linear`, `Power`, `Smoothstep`, `Threshold`, `Levels`, `Contrast`), independent contrast, height offset, bump strength and the signed world-space height scale (default 10 m, range -100..100 m). The world-space `Spatial Scale` sets one Albedo repeat in metres (10 m default; 40 m on the analytic test materials).
- The sphere march is bounded by the exact height interval (`outer radius + hMax`, inner `radius + hMin` when positive) and clamps to the closest approach only when the ray reaches `radius + hMin`; grazing rays keep the full outer-sphere chord because a raised back-side lobe can be hit after the closest approach once carving makes the surface non-convex. The cube march is bounded by the outer box (`halfExtent + max(hMax, 0)`), with the inner box (`halfExtent + hMin`) as an extra end only when `hMin > 0` (raised shells); with carving (`hMin <= 0`) it marches to the outer box exit. Both march in four-sample batches (the four height fetches are issued before any result is consumed, so their latency overlaps): 32 samples with 4 bisection refinements when bump is active, and the original 256 samples with 8 refinements when it is off (no fetch cost). For raised shapes the bounds keep the step near the stable `log2(0.10 * textureSize)` geometry LOD; a carved cube uses the outer chord, so its step is coarser. The clamped bump controls are decoded once per fragment (`VideoBumpParams`), and the projection axis comes directly from `abs(normal)` instead of the triplanar weight pipeline. Both then sample the colour at the base-surface UV with the displayed screen-space LOD; the shading normal and colour use the queried colour mip (two-texel span, clamped to 2%-10% of the Spatial Scale).
- The shading normal is `normalize(baseNormal - tangent*dH/du - bitangent*dH/dv)` from central differences of the same height field. No raw RGB gradient is used as a normal.
- Alpha stores `(blendMode + 1) / 32`, with 0 meaning "no video"; [`PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes it and applies the mode from [`BlendModes.glsl`](../../includes/BlendModes.glsl).
- CPU owner: [`VideoRenderer`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`docs/specs/videos.md`](../../../docs/specs/videos.md).
