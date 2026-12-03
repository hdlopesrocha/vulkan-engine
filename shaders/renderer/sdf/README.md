# `shaders/renderer/sdf/`

Ray-marches the generic SDF effect scene (containers of primitives, operations and effects) for fire, smoke and other effect volumes. One unit-cube proxy per container bounds the per-pixel traversal to visible extents.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `SdfRenderer.vert` | Vertex | Expands one unit-cube instance per SDF container to its `boundsMin`/`boundsMax` and forwards the world position and container index. |
| `SdfRenderer.frag` | Fragment | Ray/AABB entry, scene-depth clamp, uniform-grid DDA, combined-SDF stepping and front-to-back density/emission accumulation for the surface, volume, emissive and transparent modes; writes colour, opacity and `gl_FragDepth`. |

## Notes

- `SDF_VARIANT=1` (built as `SdfRendererSurface.frag.spv`) compiles out the smoke two-phase resolve for the Surface and Transparent modes; the default variant serves volume/emissive and remains the fallback. `SDF_STRIP_DEBUG` gates the debug ramps.
- Container, material and definition layouts come from [`../../types/`](../../types/), the parameter block from [`SdfParamsUBO.glsl`](../../ubo/SdfParamsUBO.glsl), and the material helpers from [`SdfMaterial.glsl`](../../includes/sdf/SdfMaterial.glsl).
- The pass writes its own colour and depth targets; [`PostProcessRenderer`](../../../vulkan/renderer/post/PostProcessRenderer.hpp) composites them as the fire/smoke layer.
- CPU owner: [`SdfRenderer`](../../../vulkan/renderer/sdf/SdfRenderer.hpp), which binds the surface or generic fragment variant.
