# `shaders/computation/procedural/`

GPU per-texture procedural material generator passes. The three cache-generation
passes use 8x8 compute workgroups and the generator's single set-0 descriptor
layout (binding 0 parameter SSBO; bindings 1-7 storage images) owned by
[`src/render/gpu/resources/procedural/ProceduralMaterialGenerator.cpp`](../../../services/ProceduralMaterialGenerator.cpp).
The Test Scene thumbnail pass uses its own two-binding set-0 layout (binding 0
array of all `ProceduralTextureParamsGpu` records; binding 1 `image2DArray`).
Shared true-3D SDF evaluator, generator adapter and preview lighting live in
[`../../includes/procedural/`](../../includes/procedural/) (`ProceduralMaterial3D.glsl` + `common/`/`materials/`, `ProceduralSdf.glsl` facade + `common/ProceduralSdf*.glsl`, `ProceduralTextureFields.glsl`, `ProceduralPreview.glsl`).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `ProceduralTextureSurface.comp` | Stage 1: evaluates `procEvaluateTexture()`, the generator adapter that samples the shared true-3D four-component SDF evaluator (`ProceduralMaterial3D.glsl`) at the canonical slice `vec3(uv, 0.5)`. Writes linear albedo (binding 2) plus the shared RGBA32F `surfaceTex` record (binding 1: R height, G roughness, B SDF cavity AO, A = 1). |
| `ProceduralTextureNormal.comp` | Stage 2: reads `surfaceTex`, differentiates the height for a tangent-space normal, derives multi-radius height-cavity AO, combines it with the stored SDF AO and writes normal (binding 3), height (binding 4), roughness (binding 5) and AO (binding 6) into the RGBA8 material texture-array layers. |
| `ProceduralTexturePreview.comp` | Combined lit preview: reads the freshly generated output storage views (bindings 2, 3, 5, 6) and writes the generator-owned shared RGBA8 preview image (binding 7) through the shared `procPreviewLighting()` helper for the widget's Combined tab. |
| `ProceduralTextureThumbnail.comp` | Material-picker thumbnails: one dispatch evaluates every base profile via `procEvaluateTexture()` plus wrapped height neighbours for the normal/cavity and `procPreviewLighting()`, writing all 64x64 RGBA8 layers of the generator-owned `image2DArray`. |
| `ProceduralSdfValidation.comp` | Test-only validation compute shader (`tests/sdf_lipschitz_gpu_test.cpp`): over all 113 profiles x 128 scattered points compares central-difference gradients of the combined/solid/accent/SurfaceShift fields against the packed conservative Lipschitz bounds (`lipParams`) and writes the ratios; binding layout profiles SSBO (0) + results SSBO (1), local size 16x16. |
| `SnowValidation.comp` | Test-only validation compute shader: reads a std140 `SkyUniform` UBO (binding 0) with snow enabled and a results SSBO (binding 1), evaluates `snowHeight(p,n(p))` and `snowCombinedField` over a 64x64 grid and writes gradient/bound ratios against `snowHeightLipschitzWorld(normalLip)` / `1+L_h`; local size 16x16. |

## Notes

- Passes are dispatched synchronously by the generator (surface -> normal plus
  optional preview, 2 or 3 dispatches); the layer layout transitions and
  Synchronization2 barriers are recorded in the same command buffer. The
  thumbnail pass is one dispatch (`groups x groups x baseCount`) on first
  request and after a settled profile edit; it transitions the RGBA8 thumbnail
  array `SHADER_READ_ONLY_OPTIMAL -> GENERAL -> SHADER_READ_ONLY_OPTIMAL` in
  the same submission. See [../../README.md](../../README.md) and
  [`docs/specs/procedural_materials.md`](../../../docs/specs/procedural_materials.md).
- `ProceduralTextureFields.glsl` is binding-free (it includes only the profile
  type); `ProceduralTextureSurface.comp` and `ProceduralTextureNormal.comp`
  declare `procTex` via `../../ssbo/ProceduralTextureParams.glsl`, while the
  thumbnail pass binds the 113-record scene table as a runtime array.
- No CPU texture generation or normal-path readback occurs; the generator
  writes only mapped cache layers in the existing material arrays and the
  separate 64x64 thumbnail image array.
