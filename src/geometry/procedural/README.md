# `src/geometry/procedural/`

CPU-side procedural SDF/material data: graph definitions and validation,
node operators, catalogue/family tables, source metrics, studio presets,
quality tiers, settings, packed GPU layout mirrors and the Procedural Texture
Lab state (`lab/`). No Vulkan calls live here; GPU dispatch lives in
`src/render/gpu/resources/procedural/` and `src/app/controllers/ProceduralTextureLabGpu`.

**API reference:** [API.md](API.md)

## Layout

| Path | Contents |
|---|---|
| `ProceduralSdfGraph*`, `ProceduralSdfNodeOp*`, `ProceduralSdfGraphValidation*`, `ProceduralSdfGraphCompiler*` | Graph model, node operator definitions and validation, plus the CPU compiler (`compileProceduralSdfGraphProgram()`): validation, backward dependency pruning of dead/disabled nodes, node/input/output compaction and deterministic packing into `ProceduralSdfGraphGpu` (`ProceduralSdfGraphCompileStats`). Used by `lab/LabGpuPack.cpp` for definition and entry graphs with raw-pack fallback; no constant folding or shader specialization. |
| `ProceduralTextureDocument*`, `ProceduralTextureEntry.hpp` | Versioned `.vkprocedural` document (`assets/materials/scene.vkprocedural`): catalogue identity and **all** `ProceduralTextureSettings` variables for the 113 bases, validated JSON, atomic save/load, cached `builtin()`, path resolution. New coordinate/displacement JSON fields are optional on load (older documents keep safe defaults) and always written on save. |
| `ProceduralTextureCatalog*`, `ProceduralTextureFamily*`, `ProceduralTextureQuality*`, `ProceduralTextureSource*` | Texture-pack catalogue (loaded from `.vkprocedural` with the compiled table as fallback), 13 families with expanded subtype tables (161 total named subtypes: 113 original + 48 new), quality tiers, reference maps and source metrics. |
| `ProceduralTextureStudio*`, `ProceduralCompositionTechnique*` | Authored studio definitions/catalogue and composition techniques. |
| `ProceduralTextureSettings*`, `ProceduralSdfBounds*`, `ProceduralSdfGraphGpuPack*` | Packed settings, bounds helpers and deterministic GPU packing. Settings include continuous 3D coordinate controls (`coordinateSpace`, `coordinateFrequency`, `coordinateOrigin`, `coordinateYawDeg`) and true-SDF displacement controls (`displacementPositive/Negative`, `displacementStrength`, `displacementDetailScale`, `displacementNoiseIntensity`, `displacementScales`, `displacementInfluence`); `applyProceduralTextureSubtypeDefaults()` supplies expanded subtype defaults. |
| `ProceduralCoordinateSpace*`, `ProceduralDisplacementEncoding*` | Continuous 3D coordinate space enum/name and 24-bit displacement-control word packing/unpacking in reserved `lipParams.w` (quantization documented in header). |
| `ProceduralMaterialRecipe*`, `ProceduralMaterialRecipeCatalog*` | Curated procedural material recipe model (id/name/category/family/subtype/base profile/shader file/newSubtype flag), 112-entry catalogue (all 48 expanded subtypes + 64 curated existing-profile recipes) and `applyProceduralMaterialRecipe()` application to editable settings. |
| `gpu_types/` | std430 layout mirrors shared with shaders. |
| `lab/` | `ProceduralTextureLabState`, presets, composition math, distribution/noise/shape settings and `LabGpuPack`. |

## Football Stadium appended profiles

| Path | Contents |
|---|---|
| `StadiumMaterialProfiles.hpp/.cpp` | Append-only loader for `assets/materials/stadium.vkprocedural`: 54 canonical stadium profiles at authoring slots 113--166 (`kBaseSlot=113`, `kProfileCount=54`, `kSlotCount=167`) mapped one-to-one onto the dedicated material/brush bases 199--252 (`kMaterialBase=199`, `kMaterialSlotLimit=253`) to avoid the engine's terrain-mix/paint/video/extra material slots 113--198. Exposes `entry()`, `entryForMaterialBase()`, `findSlot()`, `findMaterialBase()`, `profileName()`, `profileNameForMaterialBase()`, slot/base conversion helpers and `isSupportedMaterialBase()`. `resetProceduralTextureSettings()` and `packProceduralTextureParameters()` resolve material bases 199--252 from the stadium document (with `header.x == material base`) while source indices 0--112 remain driven by `scene.vkprocedural`. The nine stadium models activate 43 dedicated bases (199--252, including base 200 precast concrete and base 236 ceramic wall/floor tile), fitting the 43-slot procedural cache; per-profile optional `coordinateFrequency`/coordinate-frame fields scale physical features consistently for cache and live paths. |
