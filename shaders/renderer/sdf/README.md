# `shaders/renderer/sdf/`

Ray-marches the generic SDF scene (containers of primitives, operations and effects) for fire, smoke, font-to-SDF text and the wind-reactive SDF-repetition vegetation layer (grass/flower/small-plant patches and tree leaf clusters). One unit-cube proxy per container bounds the per-pixel traversal to visible extents; every text glyph is its own container, so its AABB is tested and rejected independently.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `SdfRenderer.vert` | Vertex | Expands one unit-cube instance per SDF container to its `boundsMin`/`boundsMax` and forwards the world position and container index. |
| `SdfRenderer.frag` | Fragment | Ray/AABB entry, scene-depth clamp, uniform-grid DDA, combined-SDF stepping and front-to-back density/emission accumulation for the surface, volume, emissive and transparent modes; evaluates glyph records/atlas for `SDF_PRIM_TEXT_GLYPH`, includes `Perlin.glsl`, `WindField.glsl`, `SdfVegetation.glsl` and `SdfPitchGrass.glsl` and evaluates `SDF_PRIM_GRASS`/`SDF_PRIM_LEAF_CLUSTER`/`SDF_PRIM_PITCH_GRASS` with a 4-slot per-ray wind cache (resolved wind direction/lean for the march and normal taps), opaque vegetation/turf surfaces in every render mode, grass root-to-tip gradient shading, leaf colours and roughness-aware pitch turf/painted-line shading; writes colour, opacity and `gl_FragDepth`. |

## Notes

- `SDF_VARIANT=1` (built as `SdfRendererSurface.frag.spv`) compiles out the smoke two-phase resolve for the Surface and Transparent modes; the default variant serves volume/emissive and remains the fallback. `SDF_STRIP_DEBUG` gates the debug ramps.
- Container, material, definition and glyph-record layouts come from [`../../types/`](../../types/), the parameter block from [`SdfParamsUBO.glsl`](../../ubo/SdfParamsUBO.glsl), and the material helpers from [`SdfMaterial.glsl`](../../includes/sdf/SdfMaterial.glsl). `SdfRenderer.frag` declares the glyph record SSBO (set=1 binding=11) and the R16 atlas sampler (binding=12), then includes `includes/sdf/primitives/TextGlyph.glsl`.
- Text containers carry `SDF_CONTAINER_TEXT`: the smoke march-start dither is skipped for them, and text hits shade as opaque surfaces in every render mode. Font/atlas setup: [`../../../text/README.md`](../../../text/README.md) and [`../../../docs/specs/text-sdf.md`](../../../docs/specs/text-sdf.md).
- SDF vegetation comes from `SdfRenderer::setVegetationScene()` (merged into the generic march after lava/smoke and before text). Its shared wind field is resolved once per candidate instance into local XZ direction and clamped lean (cached in a small 4-slot per-ray cache and reused by the tetrahedral/forward-difference normal taps). Grass, leaf-cluster and football-pitch turf hits are opaque in every render mode (even when the pass runs in Volume mode for smoke/fire); grass shades with a deterministic variant/flower/plant palette plus a dark-root to sunlit-tip gradient, leaves with per-cell variation and height shading (both modulated by the seasonal foliage tint), and pitch turf with mowing stripes, green variation, root/tip shading, white painted markings with wear and a roughness-aware specular/ambient mix. Pitch blades use a blade-radius-tied hit epsilon, small normal epsilon and sub-centimetre step floor so 3-5 mm mown blades render correctly despite the global fire/smoke epsilon/minStep; the tight pitch container sets `SDF_CONTAINER_TEXT` to skip the smoke dither. `vegetationMarching_` lets the scene enable the march independently of the optional fire/smoke raymarch master gate.
- The pass writes its own colour and depth targets; [`PostProcessRenderer`](../../../vulkan/renderer/post/PostProcessRenderer.hpp) composites them as the fire/smoke layer.
- CPU owner: [`SdfRenderer`](../../../vulkan/renderer/sdf/SdfRenderer.hpp), which binds the surface or generic fragment variant.
