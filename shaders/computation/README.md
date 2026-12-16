# `shaders/computation/`

Compute shader passes. Each subfolder mirrors the C++ system that dispatches it, and every pass writes device-local buffers or images that a renderer consumes later in the frame. Shared GLSL bodies live in [`../includes/`](../includes/); the mirroring rule is described in [`AGENTS.md`](../../AGENTS.md).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `TextureMixer.comp` | 16x16 workgroups; blends a primary and a secondary texture-array layer (albedo, normal, bump, roughness, AO) into a target layer through single-layer views. Dispatched by [`services/TextureMixer.cpp`](../../services/TextureMixer.cpp). |
| `brush/` | `CompositeBrushEvaluate.comp` evaluates a compiled recursive brush program at an array of world positions; dispatched by [`services/CompositeBrushCompute.cpp`](../../services/CompositeBrushCompute.cpp). |
| `indirect/` | Solid draw-command frustum/LoD culling and compaction, plus the vegetation, SDF-cube, bounding-box and shadow-cascade streams emitted from the same dispatch. |
| `octree/` | GPU Surface-Nets topology (`OctreeTriangles`), the legacy no-op refinement dispatch (`OctreeVirtualRefine`) and raymarch payload derivation (`OctreeDerive`). |
| `physics/` | Generic particle physics: spawn, integrate, spatial-hash passes, contacts/solve and finalize (`ParticlePhysics.comp`). |
| `vegetation/` | GPU grass placement from chunk geometry (`VegetationPlacement`) and the per-instance height-scale bake (`VegetationRendererBake`). |
| `video/` | Packed 4:2:0 to RGBA8 video frame conversion and a derived R8 roughness map (`VideoYuvToRgba.comp`; the video layer and shape shaders read the roughness channel, relief comes from the Albedo bump path). |
| `weather/` | Fractal aurora generation: chaos-game density/address accumulation (`AuroraAccumulate.comp`) and Gaussian-glow resolve into the 3-layer `RGBA32F` aurora texture array (`AuroraResolve.comp`), sampled by the sky shaders at binding 33. |
| `wind/` | Wind-trail particle simulation advanced in the shared fBm wind field (`WindParticles.comp`). |
| `procedural/` | GPU per-texture procedural material generator: surface/albedo pass (`ProceduralTextureSurface.comp`, evaluates the shared true-3D four-component SDF material at the canonical slice for preview/fallback), height-derived normal/height/roughness/AO pass (`ProceduralTextureNormal.comp`, combines SDF AO with height-cavity AO) and combined lit preview (`ProceduralTexturePreview.comp`); dispatched by [`services/ProceduralMaterialGenerator.cpp`](../../services/ProceduralMaterialGenerator.cpp). Test-only compute shaders `ProceduralSdfValidation.comp` and `SnowValidation.comp` numerically check declared conservative Lipschitz bounds against actual GPU gradients (`tests/sdf_lipschitz_gpu_test.cpp`). |

## Notes

- Workgroup sizes are declared in each shader (`local_size_x = 64` for most, 16x16 for `TextureMixer`, 8x8 for the procedural material passes); host dispatch counts derive from them.
- The procedural passes write mapped cache layers of the existing `TextureArrayManager` arrays through single-layer storage views, share one RGBA32F surface intermediate and one RGBA8 preview image, and run surface -> normal plus optional preview per generation; see [`procedural/README.md`](procedural/README.md) and [`../../docs/procedural_materials.md`](../../docs/procedural_materials.md).
- Dispatches are recorded on the application's compute queue and pools, not the graphics queue; the consumer renderer or service is named in each row.
- The octree passes are bit-exactness-sensitive ports of CPU code; see [`docs/gpu_octree_meshing.tex`](../../docs/gpu_octree_meshing.tex) and [`docs/virtual_refinement.md`](../../docs/virtual_refinement.md).
- Passes that produce frame data (indirect, wind, vegetation) keep persistent device-local state instead of per-frame copies; their buffer layouts are declared in [`../includes/`](../includes/) and [`../ubo/`](../ubo/).
