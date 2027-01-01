# `shaders/types/`

Shared GLSL value types: the canonical SDF scene structs, smoke/bullet state, water wave and parameter views, plus debug instance payloads. The canonical structs are byte-for-byte twins of CPU headers; the `*Named` structs reinterpret the same packed bytes through descriptive field names.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SdfContainer.glsl`, `SdfDefinition.glsl`, `SdfInstance.glsl`, `SdfMaterial.glsl`, `SdfGridCell.glsl`, `SdfGlyphRecord.glsl`, `SdfModel.glsl` | Canonical SDF scene records (std430) consumed by the generic raymarcher: container bounds/hint flags, primitive definition, instance transform + glyph index, material, uniform-grid cell, per-glyph atlas record and the local-to-world model. The first six mirror `src/geometry/sdf/types/*.hpp`; `SdfModel` is a GLSL-side transform type with helpers in `includes/sdf/SdfModel.glsl`. |
| `SdfPrimitiveType.glsl`, `SdfOpType.glsl`, `SdfDeformFlags.glsl`, `SdfMaterialType.glsl` | Enum ids for primitives, CSG operators, deform flags and material shading modes; mirrored by `src/geometry/sdf/types/*.hpp` and used by the primitive/operation dispatchers. `SdfPrimitiveType.glsl` includes the active `SDF_PRIM_GRASS` (11) and `SDF_PRIM_LEAF_CLUSTER` (13) vegetation ids. |
| `Smoke.glsl`, `Bullet.glsl`, `SmokeFragBullet.glsl` | Canonical smoke tuning block, bullet path state and the combined per-instance smoke/bullet block (the latter is std430, 656 B). CPU twins in `src/geometry/sdf/types/`. |
| `SmokeSample.glsl`, `SmokeBulletState.glsl`, `SmokeBulletFX.glsl` | Shader-internal value types returned by the smoke evaluation (density sample, per-bullet runtime state, bullet field magnitudes); no CPU mirror. |
| `WaterParamsNamed.glsl`, `WaterWaveField.glsl` | Named view over the packed `WaterParams` (including its `waterParamsNamed()` decoder, which lives here so a shader can decode water params without including `SceneBindings.glsl`) and the Gerstner wave-field result (height, gradient, foam, contact, swell). |
| `SdfCompressionGpu.glsl` | Binding-free mirrors of the v2 compressed-SDF GPU table: header 64 B; template 96 B (`localBounds.xyz` = localMin, `extra.xyz` = localMax, `errorBounds.w` = conservative error, `evalInfo.x` = GPU cost, `evalInfo.y` = Lipschitz); LOD 32 B; instance 96 B (`position.w` = sourceNode, `scale.w` = hasMaterialOverride, normalized `wxyz` rotation, `materialData`, `hsv.w` = `shapeScale.z`); word counts `SC_HEADER_WORDS` 16 / `SC_TEMPLATE_WORDS` 24 / `SC_LOD_WORDS` 8 / `SC_INSTANCE_WORDS` 24 and `SC_ENCODING_*` 0..7. Mirrored by `src/geometry/octree/compression/gpu_types/`. Scene-root records are 4 words / 16 B appended after the LODs in the flat table and decoded with `scWord` (no GLSL struct here). |
| `ProceduralTextureParamsGpu.glsl` | Pure 288-byte std430 procedural material profile shared by the generator adapter and the scene-wide profile table (binding 45): geometry/colour/shading fields plus `qualityParams`, conservative `lipParams`, precomputed geometry `cellParams` and `cellOffset`; CPU twin `src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp`. |
| `ProceduralSdfGraphGpu.glsl` | Pure std430 GPU SDF graph program: 64-byte node, 32-byte material slot and 1760-byte graph (6 materials, 24 nodes); CPU twin `src/geometry/procedural/gpu_types/ProceduralSdfGraphGpu.hpp`. |
| `ProceduralLabGpu.glsl` | Pure binding-free structs for the Procedural SDF Texture Studio table: `ProceduralLabEntryGpu` (336 B) plus `ProceduralLabGpuTable` (header/background/noise/mapping/object-inverse-rotation/biome, 8 entries, 113 definition graphs and 8 entry graphs; 215776 B); CPU twins `src/render/gpu/ssbo/ProceduralLabEntryGpu.hpp`, `ProceduralLabGpuTable.hpp` and `ProceduralSdfGraphGpu.hpp`. |
| `MaterialMappingNamed.glsl` | Named view over the packed `Material`'s coordinate-mapping, projection and tessellation fields (`mappingEnabled`, `tessLevel`, `invertHeight`, `tessHeightScale`, `flipNormalY`, `swapNormalXZ`, `invertWidth`, `surfaceMappingMode`, `mappingOrigin`, `minLevel`, `maxLevel`) decoded by `materialMappingNamed()`. |
| `MaterialSurfaceNamed.glsl` | Named view over surface shading, bump-mix, roughness/AO, reflection strength and kind/layer/blend fields (`skipEnvMap`, `ambientFactor`, `specularStrength`, `shininess`, `bumpMix*`, `reflectionStrength`, `roughnessFactor`, `aoFactor`, `useAO`, `kind`, `textureIndex`, `blendMode`) decoded by `materialSurfaceNamed()`. |
| `MaterialDisplacementNamed.glsl` | Named view over scalar true-displacement controls (`displacementAmplitude/Frequency/Offset/Strength/Bounds/Texture`) decoded by `materialDisplacementNamed()`. |
| `MaterialPatternNamed.glsl` | Named view over secondary-SDF pattern, segment, primitive, blend and CPU-precomputed `secondaryCsgLip`/`patternDisplacementLip` bounds decoded by `materialPatternNamed()`. |
| `MaterialVideoBumpNamed.glsl` | Named view over the Albedo-derived video bump/carving fields (`videoBumpEnabled/Extraction/Transform/Power/SmoothstepEdge0/1/Threshold/HeightOffset/LevelsMin/Max/Contrast/Strength/WorldHeightScale/SpatialScale`) decoded by `materialVideoBumpNamed()`. |
| `DebugCubeInstanceData.glsl` / `...Named.glsl`, `DebugSdfInstanceData.glsl` / `...Named.glsl` | Instance payloads for the debug cube and debug SDF renderers: a packed struct plus a named view over the same bytes (model matrix, colour, or eight SDF corner values and brush index). |

## Notes

- Every canonical header documents its byte offsets and names the CPU twin; the C++ side verifies the layout with `static_assert`. Examples: `SdfInstance` 96 B, `SdfContainer` 48 B, `SdfDefinition` 48 B, `SdfGridCell` 8 B, `SdfGlyphRecord` 48 B, `SmokeFragBullet` 656 B.
- The `*Named` views are built once at the point where the packed value is obtained and passed by value; the compiler keeps them in registers and drops unread fields, so the SSBO layout is untouched.
- Primitive and operation ids are stable: retired values (for example the old rock primitive) stay as gaps so the remaining ids do not shift.
- Consumers: [`shaders/renderer/sdf/`](../renderer/sdf/), [`includes/sdf/`](../includes/sdf/), [`includes/weather/`](../includes/weather/) and the debug renderers.

`AutomotiveMaterialNamed.glsl`: constants `AUTOMOTIVE_MATERIAL_BASE = 287`, `AUTOMOTIVE_MATERIAL_END = 548`, `isAutomotiveMaterialBase()`, `AutomotiveMaterial` and `decodeAutomotiveMaterial(Material)` for the reserved automotive material slots.
