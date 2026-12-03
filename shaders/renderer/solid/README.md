# `shaders/renderer/solid/`

Tessellation shader family for the solid terrain mesh: a vertex stage with two compile paths, a patch-compressing control stage and a displacement evaluation stage. Terrain rasterization was retired in favour of the octree raymarch; the variant still consumed by a live pipeline is the non-tessellated vertex path used by the video layer.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `SolidRenderer.vert` | Vertex | Default path writes the TCS interface (UV, normal, world/local position, per-vertex brush index and texture type, HSV); `SOLID_NO_TESS` writes the fragment interface directly for triangle-list pipelines. |
| `SolidRenderer.tesc` | Tess. control | Computes crack-free per-edge tessellation levels from material settings and view distance, compresses the three corner materials into flat patch indices/weights and passes the per-vertex data through. |
| `SolidRenderer.tese` | Tess. evaluation | Interpolates the patch, applies per-material height-map displacement and emits the displaced world position plus the material/UV varyings. |

## Notes

- The stage bodies live in [`SolidTesc.glsl`](../../includes/solid/SolidTesc.glsl) and [`SolidTese.glsl`](../../includes/solid/SolidTese.glsl); displacement uses [`Displacement.glsl`](../../includes/solid/Displacement.glsl) and the shared material helpers.
- The Makefile compiles `SolidRenderer.vert` with `-DSOLID_NO_TESS=1` to `shaders/renderer/solid/SolidRendererNoTess.vert.spv`, which [`VideoRenderer`](../../../vulkan/renderer/video/VideoRenderer.hpp) pairs with [`VideoRenderer.frag`](../video/VideoRenderer.frag).
- No current C++ pipeline loads the tessellated vertex/TCS/TES trio: [`SolidRenderer.hpp`](../../../vulkan/renderer/solid/SolidRenderer.hpp) documents that the octree SDF raymarch replaced the raster terrain pass. The `SHADOW_PASS` TES variant was retired with the CSM shadow maps.
