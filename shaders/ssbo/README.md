# `shaders/ssbo/`

Canonical storage-buffer element structs. These are the packed records uploaded from the host and read by the scene, indirect, solid, water and procedural generator paths; named views for shading live in [`../types/`](../types/) and are built on top of these layouts without changing the bytes.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `DrawCmd.glsl` | `DrawCmd`, the engine's `VkDrawIndexedIndirectCommand` mirror (`indexCount`, `instanceCount`, `firstIndex`, `vertexOffset`, `firstInstance`). Used by the indirect culling pass and every consumer of its output. |
| `Material.glsl` | Packed per-material data as a std430 `vec4` stride: flags, mapping/tess params, specular, normal conventions, tess levels, roughness/AO, displacement/pattern blocks and the Albedo-derived video bump/carving parameters. Matches `src/render/gpu/ssbo/Material.hpp`; decoded by the split `Material*Named` views and their `material*Named()` builders. |
| `WaterParams.glsl` | Packed per-water-material parameters (refraction/Fresnel/transparency, noise, glitter, blur, waves). Matches `src/render/gpu/ssbo/WaterParams.hpp`; decoded by `WaterParamsNamed` and its `waterParamsNamed()` builder in [`../types/WaterParamsNamed.glsl`](../types/WaterParamsNamed.glsl). |
| `SdfCompressionTable.glsl` | Read-only flat word buffer (`uint scWords[]`) at set 2 binding 2, sharing set 2 with `RaymarchTable.glsl` bindings 0/1; layout is header (16 words), templates (24 words each), instances (24 words each), LODs (8 words each), optional scene-root records (4 words / 16 B each) and payload at `header.payloadOffsetWords`. Consumed by `SdfCompression.glsl`; bound by `OctreeRaymarchRenderer` on the shared set-2 layout (real compressed revision or a zeroed 64-byte dummy header) for the compressed octree variants. |
| `SurfaceEffectStack.glsl` | Std430 mirror of the Surface Effects sidecar (set 0 bindings 47/48): 32 B `SurfaceEffectStackGpu` stack directory and 352 B `SurfaceEffectLayerGpu` flat layer pool, included by `SceneBindings.glsl`; CPU twins live in `src/geometry/materials/gpu_types/`. |
| `ProceduralLabTable.glsl` | Fixed-size Procedural SDF Texture Studio table instance `proceduralLab` (`ProceduralLabGpuTable`, 215776 B) bound at set 0 binding 46 and included by `SceneBindings.glsl`; holds the global distribution/background/mapping header, eight 336-byte active entry records, 113 per-pack definition graphs and eight live entry graphs. |
| `ProceduralMaterialTable.glsl` | Scene-wide 113-record `ProceduralTextureParamsGpu` array at set 0 binding 45 (included by `SceneBindings.glsl`) for live 3D SDF procedural geometry/shading. |
| `ProceduralTextureParams.glsl` | `ProceduralTextureParamsGpu` (288 B) std430 mirror of `src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp`; declares the generator's compute-local binding 0 `readonly buffer ProceduralTextureParamsBlock { ProceduralTextureParamsGpu procTex; }`. The scene-wide 113-record table `ProceduralMaterialTable.glsl` (set 0 binding 45, via `SceneBindings.glsl`) provides the same records for live 3D SDF ray marching/shading. |

## Notes

- `Material` is bound at set 0 binding 5 and `WaterParams` at set 0 binding 7 by [`../includes/SceneBindings.glsl`](../includes/SceneBindings.glsl); the bindings and the decoder are declared together so shaders only include the scene bindings.
- The packed layout must not change without updating the CPU header, the named view in [`../types/`](../types/) and the `static_assert` offset checks on the C++ side.
- `DrawCmd` was extracted from the old monolithic indirect shader; keeping one declaration guarantees the cull pass and the vegetation/blade streams use the same 20-byte record.
- `ProceduralTextureParams.glsl` is included by the procedural generator adapter and read by the procedural compute shaders; the scene-wide 113-record table is declared by `ProceduralMaterialTable.glsl` (included via `SceneBindings.glsl` at set 0 binding 45).
