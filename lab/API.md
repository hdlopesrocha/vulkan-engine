# `lab/` API

All lab types live in the global namespace and are Vulkan-free.

### `LabShape` (`LabShape.hpp`)
- `enum class LabShape : uint32_t { Cube=0, RoundedCube, Plane, Extend, Sphere, Torus, Cone, Cylinder, Pyramid, Rock, Tetrahedron, Octahedron, Dodecahedron, Icosahedron, StarIcosahedron, Count }`
- `inline constexpr uint32_t kLabShapeCount`
- `const char* labShapeName(LabShape)`

### `LabMappingSpace` (`LabMappingSpace.hpp`)
- `enum class LabMappingSpace : uint32_t { World=0, Object=1 }`
- `inline constexpr uint32_t kLabMappingSpaceCount = 2`
- `const char* labMappingSpaceName(LabMappingSpace)`

### `LabNoiseAlgorithm` (`LabNoiseAlgorithm.hpp`)
- `enum class LabNoiseAlgorithm : uint32_t { PerlinFbm=0, Voronoi=1, Wave=2, Count }`
- `inline constexpr uint32_t kLabNoiseAlgorithmCount`
- `const char* labNoiseAlgorithmName(LabNoiseAlgorithm)`

### `LabDistributionStyle` (`LabDistributionStyle.hpp`)
- `enum class LabDistributionStyle : uint32_t { Smooth=0, Organic=1, Sharp=2, NoiseDriven=3, Count }`
- `inline constexpr uint32_t kLabDistributionStyleCount`
- `const char* labDistributionStyleName(LabDistributionStyle)`

### `LabPreviewMode` (`LabPreviewMode.hpp`)
- `enum class LabPreviewMode : uint32_t { Final=0, Albedo, Normal, HeightRelief, Roughness, Metallic, AmbientOcclusion, MaterialDistribution, SdfGeometry, NoiseVisualization, Count }`
- `inline constexpr uint32_t kLabPreviewModeCount`
- `const char* labPreviewModeName(LabPreviewMode)`

### `LabDistributionSettings` (`LabDistributionSettings.hpp`)
Fields: `LabNoiseAlgorithm noiseAlgorithm`, `LabDistributionStyle style`, `float noiseScale`, `float frequency`, `int octaves`, `float persistence`, `float domainWarp`, `float cellJitter`, `float contrast`, `float transitionSoftness`, `uint32_t seed`, `float backgroundCoverage`, `glm::vec3 backgroundColor`, `float backgroundRoughness`, `float backgroundMetallic`, `uint32_t maxActiveMaterials`. `inline constexpr uint32_t kLabMaxCompositionEntries = 8`.

### `LabCompositionEntry` (`LabCompositionEntry.hpp`)
Fields: `uint32_t instanceId`, `uint32_t baseMaterial`, `bool enabled`, `float amount`, `float scale`, `float blendIntensity`, `float blendSoftness`, `float randomVariation`, `ProceduralTextureSettings settings`, `ProceduralSdfGraph graph`, `bool graphEdited`, `bool graphEnabled`.

### `LabViewerSettings` (`LabViewerSettings.hpp`)
Fields: `LabShape shape`, `float objectScale`, `glm::vec3 objectRotationDeg` (x = yaw, y = pitch, z = roll), `float mappingScale`, `LabMappingSpace mappingSpace`.

### `LabStudioLight` (`LabStudioLight.hpp`)
Fields: `bool enabled`, `bool point`, `float intensity`, `glm::vec3 color`, `float azimuthDeg`, `float elevationDeg`, `glm::vec3 position`, `float range`, `glm::vec3 attenuation`.

### `LabStudioSettings` (`LabStudioSettings.hpp`)
Fields: `LabStudioLight key`, `fill`, `rim`, `float rigRotationDeg`, `glm::vec3 ambientColor`, `float ambientIntensity`, `glm::vec3 backgroundColor`, `glm::vec3 zenithColor`, `bool shadows`. Constructor initializes the authored neutral studio rig.

### `ProceduralTextureLabState` (`ProceduralTextureLabState.hpp`)
- Public members: `std::vector<LabCompositionEntry> entries`, `uint32_t selectedEntry`, `LabDistributionSettings distribution`, `LabViewerSettings viewer`, `LabStudioSettings studio`, `LabPreviewMode previewMode`, `uint32_t nextInstanceId`, `uint64_t revision`.
- `ProceduralTextureLabState()` — two-entry Rock + Moss default.
- `void resetToDefaults()`, `void touch()`
- `bool addMaterial(uint32_t baseMaterial)`, `bool removeEntry(uint32_t index)`, `int duplicateEntry(uint32_t index)`, `void resetEntry(uint32_t index)`, `void randomizeSeed(uint32_t index, uint32_t seed)`, `void select(uint32_t index)`, `LabCompositionEntry* selected()`, `const LabCompositionEntry* selected() const`.

### Composition math (`LabCompositionMath.hpp`)
- `std::vector<uint32_t> labActiveEntryIndices(const ProceduralTextureLabState&)` — enabled + amount > 0 + SDF-enabled, sorted by amount desc/index asc, capped by `maxActiveMaterials`.
- `std::vector<float> labNormalizedEntryWeights(const ProceduralTextureLabState&, const std::vector<uint32_t>& active)`
- `float labNormalizedBackgroundCoverage(const ProceduralTextureLabState&, bool hasActiveEntries)`
- `float labMaterialCoverage(const ProceduralTextureLabState&, bool hasActiveEntries)`
- `void sanitizeLabState(ProceduralTextureLabState&)`

### GPU packing (`LabGpuPack.hpp`)
- `ProceduralLabGpuTable packProceduralLabGpuTable(const ProceduralTextureLabState&, const ProceduralSdfSettings* quality = nullptr)` — packs the 215632-byte table: base composition header/entries plus `definitionGraphs[113]` and active `entryGraphs[8]`; disabled/invalid entry graphs fall back to empty/catalogue graphs.

### Presets (`LabPreset.hpp`)
- `struct LabPreset { std::string name; ProceduralTextureLabState state; bool builtIn = false; }`
- `inline constexpr uint32_t kLabPresetVersion = 2` (v2 appends per-entry graph serialization)
- `const std::vector<LabPreset>& builtInLabPresets()`
- `const LabPreset* findBuiltInLabPreset(const std::string& name)`
- `bool serializeLabPreset(const LabPreset&, std::vector<uint8_t>& out, std::string* error = nullptr)`
- `bool deserializeLabPreset(const uint8_t* data, size_t size, LabPreset& out, std::string* error = nullptr)`
- `bool saveLabPreset(const LabPreset&, const std::string& path, std::string* error = nullptr)`
- `bool loadLabPreset(LabPreset& out, const std::string& path, std::string* error = nullptr)`
- `void randomizeLabPreset(ProceduralTextureLabState&, uint32_t seed)`
