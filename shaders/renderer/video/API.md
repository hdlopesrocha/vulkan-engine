# `shaders/renderer/video/` API

Fragment interfaces for the video layer: ray-marched Albedo-derived geometric relief, the analytic displaced test sphere/cube, and the material blend mode in alpha.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `VideoRenderer.frag` | Fragment (vertex: [`../solid/SolidRenderer.vert`](../solid/SolidRenderer.vert) compiled with `SOLID_NO_TESS` as `SolidRendererNoTess.vert.spv`) | none | Inputs: `VARY_UV` (7, vec2), `VARY_NORMAL` (8, vec3), `VARY_POSWORLD` (9, world position), `VARY_LOCALPOS` (undisplaced world position), `VARY_BRUSHPATCH` (10, flat `ivec3` texture indices), `VARY_TEXTURETYPE` (24, flat `ivec3` texture types); set 0 scene layout (`SolidParamsBlock` 0, `Materials` 5, texture arrays 1/2/3/12/13, `BrushMapBuffer` 28); set 1 `videoArray` (0, `sampler2DArray`), `videoDerivedArray` (1, `sampler2DArray`). Output: location 0 `vec4 outColor` + `gl_FragDepth`. No push constants. |
| `VideoTestShape.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert), vertex-buffer-free triangle) | `VideoSphere1/2/3` select the material/slot via push constants | Push constants `VideoTestPush` (48 B): `vec4 viewport` (target extent), `vec4 sphere` (xyz centre, w radius for spheres / half extent for cubes), `ivec4 params` (x video slot, y material index). Set 0 scene layout; set 1 `videoArray` (0) and `videoDerivedArray` (1). Output: location 0 `vec4 outColor` + `gl_FragDepth`; pixels outside the displaced sphere are discarded. |
| `VideoTestCube.frag` | Fragment (vertex: [`../Fullscreen.vert`](../Fullscreen.vert), vertex-buffer-free triangle) | `VideoCube1/2/3` select the material/slot via the same push constants | Same sets and push block as `VideoTestShape.frag`; `sphere.w` is the cube half extent. Intersects `sdBox(p - centre, halfExtent) - H(dir(p))`, outputs colour + `gl_FragDepth`, and discards rays outside the displaced cube. |

## Parameters

- Set 1 binding 0 `videoArray`: albedo frames as a `sampler2DArray`. `VideoRenderer.frag` derives the slot from `brushVideoSlot(brushIndex)` when the brush is a Video source, otherwise `materialNamed(materials[brushIndex]).textureIndex` when non-negative, otherwise the material index; the test-shape fragments read the slot from push constant `params.x`.
- Set 1 binding 1 `videoDerivedArray`: per-frame derived maps packed as RG = tangent-space normal XY, B = height, A = roughness, produced by `VideoYuvToRgba.comp`; sampled at LOD 0. Only the roughness channel feeds lighting.
- Packed Material `videoBump*` blocks (offsets 256..319) are decoded by [`../../includes/VideoBump.glsl`](../../includes/VideoBump.glsl): enable, extraction mode, transformation, power, smoothstep edges, threshold, height offset, levels, contrast, bump strength, signed world height scale and world-space spatial scale.
- Scene block, material packing and brush/video map helpers: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl), [`../../ssbo/Material.glsl`](../../ssbo/Material.glsl), [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl), [`../../includes/TextureMapping.glsl`](../../includes/TextureMapping.glsl).
- `VideoTestShape.frag` and `VideoTestCube.frag` use the 48-byte `VideoTestPush` block mirrored by `vulkan/pipeline/VideoTestShapePushConstants.hpp`; `VideoRenderer.frag` has no push constants.

## Ray-marched displacement

1. Sample the existing Albedo array (the video frame).
2. Build the final height field in metres: extraction → transformation → contrast → offset → strength → signed world height scale.
3. Start the view ray above the maximum field height, march 32 steps down through the base surface, and bisect the first crossing five times. The ray is tested in world space along the surface tangent frame; triplanar/Custom use the dominant projection and Projection X/Y/Z/Angular use their own mapping. Custom UV keeps the base surface because its painted UV cannot be re-projected.
4. The hit base position supplies the colour/roughness UV; the hit point supplies the lighting position and `gl_FragDepth`. When no crossing/raymarch is possible the base surface and geometric normal are used.
5. Central differences of the same height field at the hit reconstruct `shadingN = normalize(geomN - tangent * dH/du - bitangent * dH/dv)`. Positive height raises, negative world scale carves. The field's normalized value also drives the existing ambient height modulation.

## Analytic test sphere

`VideoTestShape.frag` is the true-displacement path for the three VideoSphere test entries; the raster geometry is not stamped for them.

1. Reconstruct the camera ray from `ubo.invViewProjection` and `ubo.viewPosition`. The exact height interval follows from the normalized extraction range and the clamped Height Offset: `hMin = min(a*o, a*(1+o))`, `hMax = max(a*o, a*(1+o))`, with `a = worldHeightScale * strength` and `o = heightOffset`. Intersect the outer bound `radius + max(hMax, 0) + 1e-3`; no surface exists outside it for either displacement sign.
2. For `radius + hMin > 0`, clamp the march end to the entry of that inner sphere: inside it `F < 0` for every possible height, so the first crossing must occur before it. When `hMin` carves through the centre there is no inner boundary and the march continues to the outer exit. March the resulting interval with 256 uniform steps and 8 bisection refinements, evaluating `F(p) = length(p - centre) - radius - H(dir(p))` at each sample and taking the first sign change. `dir(p) = normalize(p - centre)` and `H` is sampled on the **undisplaced base sphere**, so the bump pattern and colour stay locked to the sphere instead of swimming with the displaced hit. This is an actual surface intersection, not a tangent-frame offset: raised features extend the silhouette and negative heights carve it.
3. Reconstruct the displaced normal as `normalize(baseNormal - tangent*dH/du - bitangent*dH/dv)` with central differences on the same base-sphere height field; the span covers two texels of the displayed colour mip, clamped to 2%-10% of the Spatial Scale. The hit position drives lighting and `gl_FragDepth`.
4. Sample the same Albedo array at the base-sphere position with the material's triplanar colour UVs (`1 / Spatial Scale`; the VideoSphere materials default to 40 m, one repeat per radius) and the derived roughness. Colour uses the generated mip chain with implicit derivatives; the colour's queried screen-space LOD also drives the shading-normal height samples, so slot n bumps with the displayed video n, while the geometry march uses a stable `log2(0.10 * textureSize)` LOD to keep texel static out of the silhouette. Apply the material defaults and the same ambient height modulation as the raster path.
5. Honor `videoBumpEnabled`, zero strength/scale and every extraction/transformation/height parameter; pixels outside the displaced sphere are discarded. Alpha stays `(blendMode + 1) / 32`.

## Analytic test cube

`VideoTestCube.frag` is the cube counterpart for `VideoCube1/2/3` and reuses the same push-constant block, sets, height field and lighting.

1. Rebuild the camera ray exactly as the sphere pass.
2. Bound the march by the cube corner radius (`halfExtent * sqrt(3)`) plus the largest positive height. March the full chord with 256 uniform steps and 8 bisection refinements, evaluating `F(p) = sdBox(p - centre, halfExtent) - H(dir(p))`.
3. Project each sample onto the undisplaced box surface along `dir(p)` and use the matching face/edge/corner normal; the height field, colour UV and normal stay locked to the cube faces. The normal is the tangent-plane central difference of `H`, and the hit position drives lighting and `gl_FragDepth`.
4. Colour/roughness use the same base-cube position and material Spatial Scale (`1 / Spatial Scale`; 40 m on the test materials). Colour uses the mip chain; its queried screen-space LOD drives the bump normal, while the march uses the stable `log2(0.10 * textureSize)` LOD.
5. Honor the same bump controls; rays that miss the displaced cube are discarded and alpha stays `(blendMode + 1) / 32`.

## Contracts

- Output alpha encodes the blend mode as `(materialNamed(material).blendMode + 1) / 32`; 0 means "no video" and is the cleared target value, so untouched pixels are transparent to the composite. [`../post/PostProcessRenderer.frag`](../post/PostProcessRenderer.frag) decodes `alpha * 32 - 1` and applies the mode from [`../../includes/BlendModes.glsl`](../../includes/BlendModes.glsl) against the already-composited solid+water colour.
- The raymarched Albedo height field is the only source of geometric relief and additional normal variation; no derived normal/height or RGB gradient is used. Ambient occlusion is unchanged and independent of the bump.
- `VideoRenderer.frag` writes `gl_FragDepth` on every path (base depth when disabled/no hit). `VideoTestShape.frag` and `VideoTestCube.frag` write the displaced hit depth and discard rays that miss the displaced sphere/cube; the composite and in-layer depth test therefore see the same surface the colour was sampled from.
- All three shaders write the offscreen colour+depth target; the raster entry uses the non-tessellated solid vertex stage and the analytic entries use `Fullscreen.vert`. Composite order is Solid → Water → Video. CPU owner: [`../../../vulkan/renderer/video/VideoRenderer.hpp`](../../../vulkan/renderer/video/VideoRenderer.hpp); clip pipeline: [`../../../docs/videos.md`](../../../docs/videos.md).
