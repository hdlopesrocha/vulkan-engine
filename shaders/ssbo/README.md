# `shaders/ssbo/`

Canonical storage-buffer element structs. These are the packed records uploaded from the host and read by the scene, indirect, solid, water and procedural generator paths; named views for shading live in [`../types/`](../types/) and are built on top of these layouts without changing the bytes.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `DrawCmd.glsl` | `DrawCmd`, the engine's `VkDrawIndexedIndirectCommand` mirror (`indexCount`, `instanceCount`, `firstIndex`, `vertexOffset`, `firstInstance`). Used by the indirect culling pass and every consumer of its output. |
| `Material.glsl` | Packed per-material data as a std430 `vec4` stride: flags, mapping/tess params, specular, normal conventions, tess levels, roughness/AO, displacement/pattern blocks and the Albedo-derived video bump/carving parameters. Matches `src/render/gpu/ssbo/Material.hpp`; decoded by `MaterialNamed` and `materialNamed()`. |
| `WaterParams.glsl` | Packed per-water-material parameters (refraction/Fresnel/transparency, noise, glitter, blur, waves). Matches `src/render/gpu/ssbo/WaterParams.hpp`; decoded by `WaterParamsNamed` and its `waterParamsNamed()` builder in [`../types/WaterParamsNamed.glsl`](../types/WaterParamsNamed.glsl). |
| `SdfCompressionTable.glsl` | Experimental flat word buffer (`uint scWords[]`) for the adaptive compressed SDF table at set 2 binding 2; layout is header (16 words), templates (24), instances (24), LODs (8) and payload words. Consumed by `SdfCompression.glsl`; not yet bound by the shipped raymarch traversal. |
| `ProceduralLabTable.glsl` | Fixed-size Procedural SDF Texture Studio table instance `proceduralLab` (`ProceduralLabGpuTable`, 215776 B) bound at set 0 binding 46 and included by `SceneBindings.glsl`; holds the global distribution/background/mapping header, eight 336-byte active entry records, 113 per-pack definition graphs and eight live entry graphs. |
| `ProceduralMaterialTable.glsl` | Scene-wide 113-record `ProceduralTextureParamsGpu` array at set 0 binding 45 (included by `SceneBindings.glsl`) for live 3D SDF procedural geometry/shading. |
| `ProceduralTextureParams.glsl` | `ProceduralTextureParamsGpu` (288 B) std430 mirror of `src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp`; declares the generator's compute-local binding 0 `readonly buffer ProceduralTextureParamsBlock { ProceduralTextureParamsGpu procTex; }`. The scene-wide 113-record table `ProceduralMaterialTable.glsl` (set 0 binding 45, via `SceneBindings.glsl`) provides the same records for live 3D SDF ray marching/shading. |

## Notes

- `Material` is bound at set 0 binding 5 and `WaterParams` at set 0 binding 7 by [`../includes/SceneBindings.glsl`](../includes/SceneBindings.glsl); the bindings and the decoder are declared together so shaders only include the scene bindings.
- The packed layout must not change without updating the CPU header, the named view in [`../types/`](../types/) and the `static_assert` offset checks on the C++ side.
- `DrawCmd` was extracted from the old monolithic indirect shader; keeping one declaration guarantees the cull pass and the vegetation/blade streams use the same 20-byte record.
- `ProceduralTextureParams.glsl` is included by the procedural generator adapter and read by the procedural compute shaders; the scene-wide 113-record table is declared by `ProceduralMaterialTable.glsl` (included via `SceneBindings.glsl` at set 0 binding 45).
