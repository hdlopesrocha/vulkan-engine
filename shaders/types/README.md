# `shaders/types/`

Shared GLSL value types: the canonical SDF scene structs, smoke/bullet state, water wave and parameter views, plus debug instance payloads. The canonical structs are byte-for-byte twins of CPU headers; the `*Named` structs reinterpret the same packed bytes through descriptive field names.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SdfContainer.glsl`, `SdfDefinition.glsl`, `SdfInstance.glsl`, `SdfMaterial.glsl`, `SdfGridCell.glsl`, `SdfGlyphRecord.glsl`, `SdfModel.glsl` | Canonical SDF scene records (std430) consumed by the generic raymarcher: container bounds/hint flags, primitive definition, instance transform + glyph index, material, uniform-grid cell, per-glyph atlas record and the local-to-world model. The first six mirror `sdf/types/*.hpp`; `SdfModel` is a GLSL-side transform type with helpers in `includes/sdf/SdfModel.glsl`. |
| `SdfPrimitiveType.glsl`, `SdfOpType.glsl`, `SdfDeformFlags.glsl`, `SdfMaterialType.glsl` | Enum ids for primitives, CSG operators, deform flags and material shading modes; mirrored by `sdf/types/*.hpp` and used by the primitive/operation dispatchers. |
| `Smoke.glsl`, `Bullet.glsl`, `SmokeFragBullet.glsl` | Canonical smoke tuning block, bullet path state and the combined per-instance smoke/bullet block (the latter is std430, 656 B). CPU twins in `sdf/types/`. |
| `SmokeSample.glsl`, `SmokeBulletState.glsl`, `SmokeBulletFX.glsl` | Shader-internal value types returned by the smoke evaluation (density sample, per-bullet runtime state, bullet field magnitudes); no CPU mirror. |
| `WaterParamsNamed.glsl`, `WaterWaveField.glsl` | Named view over the packed `WaterParams` (including its `waterParamsNamed()` decoder, which lives here so a shader can decode water params without including `SceneBindings.glsl`) and the Gerstner wave-field result (height, gradient, foam, contact, swell). |
| `ProceduralTextureParamsGpu.glsl` | Pure 288-byte std430 procedural material profile shared by the generator adapter and the scene-wide profile table (binding 45): geometry/colour/shading fields plus `qualityParams`, conservative `lipParams`, precomputed geometry `cellParams` and `cellOffset`; CPU twin `vulkan/ssbo/ProceduralTextureParamsGpu.hpp`. |
| `ProceduralLabGpu.glsl` | Pure binding-free structs for the Procedural Texture Lab composition table: `ProceduralLabEntryGpu` (288 B profile + coverage/identity controls, 320 B) and `ProceduralLabGpuTable` (header/background/noise/mapping/object-inverse-rotation + 8 entries, 2672 B); CPU twins `vulkan/ssbo/ProceduralLabEntryGpu.hpp` and `ProceduralLabGpuTable.hpp`. |
| `MaterialNamed.glsl` | Named view over the packed `Material` (flags, mapping, specular, tess, roughness/AO, displacement/pattern, CPU-precomputed secondary-pattern Lipschitz bounds and Albedo-derived video bump/carving). |
| `DebugCubeInstanceData.glsl` / `...Named.glsl`, `DebugSdfInstanceData.glsl` / `...Named.glsl` | Instance payloads for the debug cube and debug SDF renderers: a packed struct plus a named view over the same bytes (model matrix, colour, or eight SDF corner values and brush index). |

## Notes

- Every canonical header documents its byte offsets and names the CPU twin; the C++ side verifies the layout with `static_assert`. Examples: `SdfInstance` 96 B, `SdfContainer` 48 B, `SdfDefinition` 48 B, `SdfGridCell` 8 B, `SdfGlyphRecord` 48 B, `SmokeFragBullet` 656 B.
- The `*Named` views are built once at the point where the packed value is obtained and passed by value; the compiler keeps them in registers and drops unread fields, so the SSBO layout is untouched.
- Primitive and operation ids are stable: retired values (for example the old rock primitive) stay as gaps so the remaining ids do not shift.
- Consumers: [`shaders/renderer/sdf/`](../renderer/sdf/), [`includes/sdf/`](../includes/sdf/), [`includes/weather/`](../includes/weather/) and the debug renderers.
