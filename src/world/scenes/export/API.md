# `src/world/scenes/export/` API

Plain-old-data metadata passed from the application to the offline Blender exporter: options, SDF effect instances and the final statistics, with no Vulkan or Blender types.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `Options` | `Options.hpp` | `std::string outputPath`; `std::atomic<bool>* cancel = nullptr`; `bool includeWater = true`, `includeGrass = true`; `uint32_t billboardCount = 3`; `float billboardScale = 10.0f`; `size_t maxGrassInstances = 120000`; `std::string blenderScriptSource`; `glm::vec3 lightDirection{-0.35f, -0.86f, -0.37f}`, `lightColor{1.0f, 1.0f, 0.9f}`; `std::string blenderExecutable = "blender"`; `bool pruneIntermediateGlb = true`; `bool haveCamera = false`; `glm::vec3 cameraPosition{0.0f}`, `cameraTarget{0.0f}`; `float cameraFovYDegrees = 60.0f`, `triplanarThreshold = 0.12f`, `triplanarExponent = 1.0f` | `.glb` output plus optional headless `.blend` step; `cancel` is overwritten by `app::BlenderExportController`. |
| `Extras` | `Extras.hpp` | `std::vector<SdfPrimitiveInfo> sdfDefinitions`; `std::vector<SdfMaterialInfo> sdfMaterials`; `std::vector<SdfInstanceInfo> sdfInstances` | `sdf_gpu` effect input (flames, smoke); empty in headless exports. |
| `SdfPrimitiveInfo` | `SdfPrimitiveInfo.hpp` | `uint32_t type = 0`; `glm::vec4 params0{0.0f}`, `params1{0.0f}` | One SDF primitive: type id plus two parameter blocks. |
| `SdfMaterialInfo` | `SdfMaterialInfo.hpp` | `glm::vec4 baseColor{1.0f}`; `glm::vec3 emission{0.0f}`; `float emissionIntensity = 0.0f`, `roughness = 0.5f`, `metallic = 0.0f`, `opacity = 1.0f`, `textureLayer = -1.0f`, `textureTiling = 64.0f` | SDF surface appearance; `textureLayer` is a terrain texture layer. |
| `SdfInstanceInfo` | `SdfInstanceInfo.hpp` | `glm::vec3 position{0.0f}`, `rotation{0.0f}`; `float scale = 1.0f`, `heightScale = 1.0f`, `radiusScale = 1.0f`, `intensity = 1.0f`, `seed = 0.0f`; `uint32_t defIdx = 0`, `matIdx = 0` | One placed effect; `rotation` is Euler radians, `R = Rx*Ry*Rz`. |
| `Stats` | `Stats.hpp` | `bool ok = false`; `std::string error`; `size_t layers`, `chunks`, `solidTriangles`, `solidVertices`, `waterTriangles`, `grassInstances`, `sdfInstances`, `usedMaterials`, `embeddedImages`; `std::string outputPath`, `blendPath`, `scriptPath`, `configPath`, `readmePath`, `blenderLogPath`, `warning`; `bool blendWritten = false` | Export result and counters plus output paths and non-fatal warning. |

## Contracts

- `Options::cancel` is overwritten by `app::BlenderExportController` with its own atomic flag; the exporter polls it between chunks and layers.
- `Extras` is only needed for `sdf_gpu` effects (flames, smoke). Scene geometry, water, grass and trees are read directly from `Scene`.
- `Stats` is transferred once to the UI through `BlenderExportController::takeStatus()`; see [docs/specs/blender_export.md](../../docs/specs/blender_export.md) for the generated file set and the headless Blender step.
- The exporter entry point `blender_export::exportSceneToBlender` lives in [../API.md](../API.md).
- Sidecar format version 2 appends a `"compression"` object containing `enabled`, `algorithm`, `preset`, all `SdfCompressionConfig` quality/algorithm/quantization/optimizer/runtime/LOD fields, `debugView` and measured `stats` (`sourceNodes`, `uniqueTemplates`, `compressedInstances`, `originalBytes`, `compressedBytes`, `compressionRatio`, `symbolReuseCount`, runtime direct/predecoded template counts, max/RMS errors). Version 1 sidecars remain accepted by the importer with the disabled Hybrid/Balanced default.
