# `shaders/renderer/video/` API

Fragment interfaces for the video layer: analytic-SDF true displacement driven by the Albedo-derived height field, and the material blend mode in alpha. There is no raster video shader and no base-depth fallback.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `VideoTestShape.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert), vertex-buffer-free triangle) | `VideoSphere1/2/3` select the material/slot via push constants | Push constants `VideoTestPush` (48 B): `vec4 viewport` (target extent), `vec4 sphere` (xyz centre, w radius for spheres / half extent for cubes), `ivec4 params` (x physical video-array layer, y material index). Set 0 scene layout; set 1 `videoArray` (0) and `videoDerivedArray` (1). Output: location 0 `vec4 outColor` + `gl_FragDepth`; pixels outside the displaced sphere are discarded. |
| `VideoTestCube.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert), vertex-buffer-free triangle) | Original `VideoCube` (half extent 64, Screen material) and `VideoCube1/2/3` (half extent 40, Normal materials) | Same sets and push block as `VideoTestShape.frag`; `sphere.w`/`box.w` is the cube half extent. Intersects `sdBox(p - centre, halfExtent) - H(dir(p))`, outputs colour + `gl_FragDepth`, and discards rays outside the displaced cube. |

## Parameters

- Set 1 binding 0 `videoArray`: albedo frames as a `sampler2DArray`. Both fragments read the **physical video-array layer** from push constant `params.x` (the layer published by the newest completed upload; `MyApp` maps the material's logical slot through `VideoTextureService::sampleLayer()`) and the material from `params.y`.
- Set 1 binding 1 `videoDerivedArray`: per-frame derived roughness as an R8 map, produced by `VideoYuvToRgba.comp` and sampled through a `(R,R,R,R)` view so `.a` carries the scalar value; sampled at LOD 0. Only roughness feeds lighting.
- Packed Material `videoBump*` blocks (offsets 256..319) are decoded by [`../../includes/VideoBump.glsl`](../../includes/VideoBump.glsl): enable, extraction mode, transformation, power, smoothstep edges, threshold, height offset, levels, contrast, bump strength, signed world height scale and world-space spatial scale. `videoBumpParams()` clamps every control once per fragment and the march passes the resulting `VideoBumpParams` to each height sample.
- Scene block, material packing and brush/video map helpers: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl), [`../../includes/TextureMapping.glsl`](../../includes/TextureMapping.glsl).
- The 48-byte `VideoTestPush` block is mirrored by `src/render/gpu/pipeline/VideoTestShapePushConstants.hpp`.

## Ray-marched displacement

1. Sample the existing Albedo array (the video frame) at the base-surface projection.
2. Build the final height field in metres: extraction -> transformation -> contrast -> offset -> strength -> signed world height scale.
3. Intersect the displaced implicit surface `F(p) = baseSDF(p) - H(proj(p))` with the camera ray. `H` is anchored to the undisplaced base surface, so the pattern and colour stay locked to the shape while the hit point and `gl_FragDepth` come from the displaced surface.
4. Reconstruct the shading normal as `shadingN = normalize(baseNormal - tangent*dH/du - bitangent*dH/dv)` from central differences of the same height field. No raw RGB gradient is used.
5. Sample Albedo at the base-surface colour UV and the derived roughness; positive heights extend the silhouette and negative world scales carve it. Pixels whose ray misses the displaced surface are discarded.

### Analytic sphere

`VideoTestShape.frag` is the true-displacement path for the three VideoSphere entries.

1. Reconstruct the camera ray from `ubo.invViewProjection` and `ubo.viewPosition`. The exact height interval follows from the normalized extraction range and the clamped Height Offset: `hMin = min(a*o, a*(1+o))`, `hMax = max(a*o, a*(1+o))`, with `a = worldHeightScale * strength` and `o = heightOffset`. Intersect the outer bound `radius + max(hMax, 0) + 1e-3`.
2. For `radius + hMin > 0`, clamp the march end to the entry of that inner sphere. When bump is active **and** the ray reaches that minimum surface radius (squared impact parameter `dot(oc,oc) - b*b <= innerRadius*innerRadius`), also clamp to the ray's closest approach to the centre. Rays that only graze the outer shell keep the full outer-sphere chord: with negative carving the displaced surface is non-convex, so a raised back-side lobe can still be hit after the closest approach. March the resulting interval in four-sample batches with 32 samples and 4 bisection refinements (256 samples and 8 refinements when bump is off), evaluating `F(p) = length(p - centre) - radius - H(dir(p))` at explicit positions and taking the first sign change; the four fetches of a batch are issued before any of their results is used. `dir(p) = normalize(p - centre)` and `H` is sampled on the **undisplaced base sphere** with the dominant projection axis taken directly from `abs(dir)`. The `VideoBumpParams` block is decoded once in `main()` and passed to every sample.
3. Reconstruct the displaced normal with central differences on the same base-sphere height field; the span covers two texels of the displayed colour mip, clamped to 2%-10% of the Spatial Scale. The hit position drives lighting and `gl_FragDepth`.
4. Colour/roughness use the base-sphere position with the material's triplanar colour UVs (`1 / Spatial Scale`). Colour uses the generated mip chain with implicit derivatives; its queried screen-space LOD also drives the shading-normal height samples, while the geometry march uses a stable `log2(0.10 * textureSize)` LOD.
5. Honor `videoBumpEnabled`, zero strength/scale and every extraction/transformation/height parameter. Alpha stays `(blendMode + 1) / 32`.

### Analytic cube

`VideoTestCube.frag` is the cube counterpart for the original `VideoCube` (centre at the origin, half extent 64, Screen material) and `VideoCube1/2/3` (centre at the origin, half extent 40, Normal materials); it reuses the same push-constant block, sets, height field and lighting.

1. Rebuild the camera ray exactly as the sphere pass.
2. Intersect the ray with the surface band instead of the whole corner-radius chord. The outer bound is the box `halfExtent + max(hMax, 0)` (every crossing satisfies `sdBox = H <= hMax`, so it lies inside). The inner-box cutoff (`halfExtent + hMin`) is applied only when `hMin > 0`, where the whole search band is outside the base box; with carving (`hMin <= 0`) the march continues to the outer box exit so the bound never clips a surface inside the base box. March the resulting interval in four-sample batches with 32 samples and 4 bisection refinements (256 samples and 8 refinements when bump is off), evaluating `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))`; the four fetches of a batch are issued before any of their results is used.
3. Project each sample onto the undisplaced box surface along `dir(p)` and use the matching face/edge/corner normal; the height field, colour UV and normal stay locked to the cube faces. The normal is the tangent-plane central difference of `H`, and the hit position drives lighting and `gl_FragDepth`.
4. Colour/roughness use the same base-cube position and material Spatial Scale (`1 / Spatial Scale`; 40 m on the analytic test materials, 10 m on the original demo cube). Colour uses the mip chain; its queried screen-space LOD drives the bump normal, while the march uses the stable `log2(0.10 * textureSize)` LOD.
5. Honor the same bump controls; rays that miss the displaced cube are discarded and alpha stays `(blendMode + 1) / 32`.

## Contracts

- Output alpha encodes the blend mode as `(materialNamed(material).blendMode + 1) / 32`; 0 means "no video" and is the cleared target value, so untouched pixels are transparent to the composite. [`../post/PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes `alpha * 32 - 1` and applies the mode from [`../../includes/BlendModes.glsl`](../../includes/BlendModes.glsl) against the already-composited solid+water colour.
- The raymarched Albedo height field is the only source of geometric relief and additional normal variation; no derived normal/height or RGB gradient is used. Ambient occlusion is unchanged and independent of the bump.
- Both shaders write the displaced hit depth and discard rays that miss the displaced sphere/cube; the composite and in-layer depth test therefore see the same surface the colour was sampled from. There is no base-depth fallback.
- Both shaders write the offscreen colour+depth target with `Fullscreen.vert`. Composite order is Solid -> Water -> Video. CPU owner: [`../../../vulkan/renderer/video/VideoRenderer.hpp`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`../../../docs/specs/videos.md`](../../../docs/specs/videos.md).
