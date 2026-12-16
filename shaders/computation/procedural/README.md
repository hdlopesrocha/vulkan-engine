# `shaders/computation/procedural/`

GPU per-texture procedural material generator passes. Each pass uses 8x8 compute
workgroups and the generator's single set-0 descriptor layout (binding 0
parameter SSBO; bindings 1-7 storage images) owned by
[`services/ProceduralMaterialGenerator.cpp`](../../../services/ProceduralMaterialGenerator.cpp).
Shared true-3D SDF evaluator and generator adapter live in
[`../../includes/procedural/`](../../includes/procedural/) (`ProceduralSdf.glsl`, `ProceduralMaterial3D.glsl`, `ProceduralTextureFields.glsl`).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `ProceduralTextureSurface.comp` | Stage 1: evaluates `procEvaluateTexture()`, the generator adapter that samples the shared true-3D four-component SDF evaluator (`ProceduralMaterial3D.glsl`) at the canonical slice `vec3(uv, 0.5)`. Writes linear albedo (binding 2) plus the shared RGBA32F `surfaceTex` record (binding 1: R height, G roughness, B SDF cavity AO, A = 1). |
| `ProceduralTextureNormal.comp` | Stage 2: reads `surfaceTex`, differentiates the height for a tangent-space normal, derives multi-radius height-cavity AO, combines it with the stored SDF AO and writes normal (binding 3), height (binding 4), roughness (binding 5) and AO (binding 6) into the RGBA8 material texture-array layers. |
| `ProceduralTexturePreview.comp` | Combined lit preview: reads the freshly generated output storage views (bindings 2, 3, 5, 6) and writes the generator-owned shared RGBA8 preview image (binding 7) for the widget's Combined tab. |

## Notes

- Passes are dispatched synchronously by the generator (surface -> normal plus
  optional preview, 2 or 3 dispatches); the layer layout transitions and
  Synchronization2 barriers are recorded in the same command buffer. See
  [../../README.md](../../README.md) and
  [`docs/procedural_materials.md`](../../../docs/procedural_materials.md).
- No CPU texture generation or normal-path readback occurs; the generator
  writes only mapped cache layers in the existing material arrays.
