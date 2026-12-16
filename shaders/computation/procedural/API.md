# `shaders/computation/procedural/` API

Compute stages of the GPU per-texture procedural material generator. All four
shaders use `layout(local_size_x = 8, local_size_y = 8) in`; the three cache
generation passes share the generator's set 0 descriptor layout and the
thumbnail pass has its own two-binding set 0 layout. There are no push
constants.

## Entry points

| Shader | Dispatched when | Inputs | Outputs |
|---|---|---|---|
| `ProceduralTextureSurface.comp` | every profile generation (stage 1) | binding 0 params | binding 1 `surfaceTex` (RGBA32F: R height, G roughness, B SDF cavity AO), binding 2 `albedoOut` (RGBA8) |
| `ProceduralTextureNormal.comp` | after the surface stage (stage 2) | bindings 0, 1 | binding 3 `normalOut`, 4 `heightOut`, 5 `roughnessOut`, 6 `aoOut` (RGBA8) |
| `ProceduralTexturePreview.comp` | optional third dispatch when the generated base is the selected preview target | bindings 2, 3, 5, 6 read-only | binding 7 shared `previewOut` (RGBA8) via `procPreviewLighting()` |
| `ProceduralTextureThumbnail.comp` | first Test Scene picker request and after a settled profile edit (one dispatch, `z = baseCount`) | thumbnail layout binding 0 all 113 profiles, binding 1 `image2DArray` write | all 64x64 RGBA8 thumbnail layers |
| `ProceduralSdfValidation.comp` | test runner (`tests/sdf_lipschitz_gpu_test.cpp`) | binding 0 `profiles[]` (288 B records), binding 1 `vec4 results[]` | gradient/declared-bound ratios: x combined, y solid, z accent, w SurfaceShift (x = sample index stride 113) |
| `SnowValidation.comp` | test runner when arg 2 is supplied | set 0 binding 0 `SkyUniform` UBO (snow fields at documented offsets), binding 1 results SSBO | 64x64 `vec4(height ratio, combined ratio, |grad h|, L_h)` |

Descriptor layout (set 0):

| Binding | Type | Declaration |
|---|---|---|
| 0 | `STORAGE_BUFFER` | `readonly buffer ProceduralTextureParamsBlock { ProceduralTextureParamsGpu procTex; };` (from [`../../ssbo/ProceduralTextureParams.glsl`](../../ssbo/ProceduralTextureParams.glsl)) |
| 1 | `STORAGE_IMAGE` (`rgba32f`) | `surfaceTex` — R height `[0,1]`, G roughness `[0.02,1]`, B SDF cavity AO `[0,1]`, A = 1 (stage 1 writes, stage 2 reads) |
| 2 | `STORAGE_IMAGE` (`rgba8`) | albedo output layer (stage 1 writes, preview reads) |
| 3 | `STORAGE_IMAGE` (`rgba8`) | normal output layer (stage 2 writes, preview reads) |
| 4 | `STORAGE_IMAGE` (`rgba8`) | height output layer (stage 2 writes) |
| 5 | `STORAGE_IMAGE` (`rgba8`) | roughness output layer (stage 2 writes, preview reads) |
| 6 | `STORAGE_IMAGE` (`rgba8`) | AO output layer (stage 2 writes, preview reads) |
| 7 | `STORAGE_IMAGE` (`rgba8`) | shared combined preview output image (preview writes; its sampler descriptor reads it in `SHADER_READ_ONLY_OPTIMAL`) |

## Thumbnail descriptor layout (set 0, `ProceduralTextureThumbnail.comp`)

| Binding | Type | Declaration |
|---|---|---|
| 0 | `STORAGE_BUFFER` | `readonly buffer ProceduralThumbnailParamsBlock { ProceduralTextureParamsGpu params[]; };` bound to the generator's `sceneParamsBuffer()` |
| 1 | `STORAGE_IMAGE` (`rgba8`) | `writeonly image2DArray thumbnailOut` — 64x64x`baseCount` thumbnail array, layer = base brushIndex |

The two validation shaders are compiled by the normal shader rule into `bin/shaders/computation/procedural/` and are not loaded by the application; each uses `local_size_x=16, local_size_y=16` and returns per-sample gradient/bound ratios for `tests/sdf_lipschitz_gpu_test.cpp`.

## Contracts

- Family/subtype formulas and the four-component 3D SDF composition live in
  [`../../includes/procedural/ProceduralMaterial3D.glsl`](../../includes/procedural/ProceduralMaterial3D.glsl);
  [`../../includes/procedural/ProceduralTextureFields.glsl`](../../includes/procedural/ProceduralTextureFields.glsl)
  is binding-free and adapts that shared true-3D evaluator at the canonical
  slice `q = vec3(uv, 0.5)` on top of the seamless 3D SDF/primitive library in
  [`../../includes/procedural/ProceduralSdf.glsl`](../../includes/procedural/ProceduralSdf.glsl)
  and tileable 2D noise from
  [`../../includes/noise/ProceduralNoise.glsl`](../../includes/noise/ProceduralNoise.glsl);
  every generated map and every material-picker thumbnail is a sample of the
  same 3D field used live by the raymarcher and shading path.
- `ProceduralTexturePreview.comp` and `ProceduralTextureThumbnail.comp` share
  [`../../includes/procedural/ProceduralPreview.glsl`](../../includes/procedural/ProceduralPreview.glsl)
  (`kProceduralPreviewNormalScale`, `procPreviewLighting()`): the thumbnail
  pass evaluates `procEvaluateTexture()` at the centre and four wrapped height
  neighbours to derive the same central-difference normal and near-cavity AO
  as the normal stage, then applies the same fixed-light preview and gamma as
  the full combined preview.
- The thumbnail pass transitions the entire thumbnail image2DArray to
  `GENERAL`, publishes the host-coherent `sceneParamsBuffer()` write with a
  `HOST -> COMPUTE` barrier, dispatches `groups x groups x baseCount`, and
  transitions the image back to `SHADER_READ_ONLY_OPTIMAL` in the same
  command buffer; descriptor sets for `ImGui::Image` are standard
  sampled-image descriptors registered lazily through
  `ImGui_ImplVulkan_AddTexture()`.
- Stage 2 derives the tangent-space normal (wrapped texel-neighbour
  differences) and local height-cavity AO solely from the stored `surfaceTex`
  height, then multiplies that cavity term with the SDF cavity AO in
  `surfaceTex.b`, so normals and AO describe the exact solid surface the
  albedo/roughness came from.
- `surfaceTex` stays in `GENERAL`; the five output layers are transitioned to
  `GENERAL` for the generation stages and the optional preview, then returned
  to `SHADER_READ_ONLY_OPTIMAL` after mip generation. The preview image is
  transitioned to `GENERAL` for its dispatch and back to
  `SHADER_READ_ONLY_OPTIMAL` for the widget descriptor.
- All channels match [`../../../vulkan/resources/TextureArrayManager.hpp`](../../../vulkan/resources/TextureArrayManager.hpp)
  conventions (linear RGBA8 UNORM: albedo RGB + alpha opacity, normal RGB
  encoded `n*0.5+0.5`, height/roughness/AO in `.r`). Generated maps stay
  linear; only the combined preview applies display gamma.
