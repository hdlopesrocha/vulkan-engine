# `shaders/renderer/sdf/`

Ray-marches the generic SDF effect scene (containers of primitives, operations and effects) for fire, smoke and font-to-SDF text. One unit-cube proxy per container bounds the per-pixel traversal to visible extents; every text glyph is its own container, so its AABB is tested and rejected independently.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `SdfRenderer.vert` | Vertex | Expands one unit-cube instance per SDF container to its `boundsMin`/`boundsMax` and forwards the world position and container index. |
| `SdfRenderer.frag` | Fragment | Ray/AABB entry, scene-depth clamp, uniform-grid DDA, combined-SDF stepping and front-to-back density/emission accumulation for the surface, volume, emissive and transparent modes; evaluates glyph records/atlas for `SDF_PRIM_TEXT_GLYPH`; writes colour, opacity and `gl_FragDepth`. |

## Notes

- `SDF_VARIANT=1` (built as `SdfRendererSurface.frag.spv`) compiles out the smoke two-phase resolve for the Surface and Transparent modes; the default variant serves volume/emissive and remains the fallback. `SDF_STRIP_DEBUG` gates the debug ramps.
- Container, material, definition and glyph-record layouts come from [`../../types/`](../../types/), the parameter block from [`SdfParamsUBO.glsl`](../../ubo/SdfParamsUBO.glsl), and the material helpers from [`SdfMaterial.glsl`](../../includes/sdf/SdfMaterial.glsl). `SdfRenderer.frag` declares the glyph record SSBO (set=1 binding=11) and the R16 atlas sampler (binding=12), then includes `includes/sdf/primitives/TextGlyph.glsl`.
- Text containers carry `SDF_CONTAINER_TEXT`: the smoke march-start dither is skipped for them, and text hits shade as opaque surfaces in every render mode. Font/atlas setup: [`../../../text/README.md`](../../../text/README.md) and [`../../../docs/specs/text-sdf.md`](../../../docs/specs/text-sdf.md).
- The pass writes its own colour and depth targets; [`PostProcessRenderer`](../../../vulkan/renderer/post/PostProcessRenderer.hpp) composites them as the fire/smoke layer.
- CPU owner: [`SdfRenderer`](../../../vulkan/renderer/sdf/SdfRenderer.hpp), which binds the surface or generic fragment variant.
