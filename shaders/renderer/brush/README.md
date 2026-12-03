# `shaders/renderer/brush/`

Ray-marches the selected brush's SDF into an offscreen brush colour/depth pair for the editing preview. The preview replaces the retired tessellated brush raster pass, so it matches the volume the brush applies to the octree.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `BrushSdf.frag` | Fragment | Fullscreen brush raymarcher: analytic sphere-shell bounds, up to 192 SDF steps, tetrahedral gradient, triplanar material shading and HSV tint; writes colour and `gl_FragDepth`. |

## Notes

- The vertex stage is the shared [`../Fullscreen.vert`](../Fullscreen.vert); the ray is rebuilt from the inverse view-projection in the scene UBO.
- The pass renders with depth test and depth write enabled into its own colour+depth targets; [`PostProcessRenderer`](../../../vulkan/renderer/post/PostProcessRenderer.hpp) composites them over the scene by depth.
- Shading reuses [`BrushSdf.glsl`](../../includes/brush/BrushSdf.glsl), [`Triplanar.glsl`](../../includes/solid/Triplanar.glsl), [`TangentBasis.glsl`](../../includes/solid/TangentBasis.glsl) and [`Hsv.glsl`](../../includes/Hsv.glsl), mirroring the solid terrain material path.
- CPU owner: [`BrushSdfRenderer`](../../../vulkan/renderer/brush/BrushSdfRenderer.hpp).
