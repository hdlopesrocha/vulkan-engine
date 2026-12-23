# `src/geometry/procedural/lab/` API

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
Fields: `LabNoiseAlgorithm noiseAlgorithm`, `LabDistributionStyle style`, `float noiseScale`, `float frequency`, `int octaves`, `float persistence`, `float domainWarp`, `float cellJitter`, `float contrast`, `float transitionSoftness`, `uint32_t seed`, `float flowTimeSeconds = 0.0f` (non-zero packs into `biome.z`; shader `procLabFlowOffset()` translates detail/distribution coordinates while biome band X stays anchored), `float backgroundCoverage`, `glm::vec3 backgroundColor`, `float backgroundRoughness`, `float backgroundMetallic`, `uint32_t maxActiveMaterials`. `inline constexpr uint32_t kLabMaxCompositionEntries = 8`.

### `LabCompositionEntry` (`LabCompositionEntry.hpp`)
Fields: `uint32_t instanceId`, `uint32_t baseMaterial`, `bool enabled`, `float amount`, `float scale`, `float blendIntensity`, `float blendSoftness`, `float randomVariation`, `glm::vec2 region` (normalized left→right biome band `[start, end]`), `float regionIntensity`, `float regionSoftness`, `ProceduralTextureSettings settings`, `ProceduralSdfGraph graph`, `bool graphEdited`, `bool graphEnabled`.

### `LabViewerSettings` (`LabViewerSettings.hpp`)
- `inline constexpr float kLabPlaneHalfExtentXZ = 128.0f`, `kLabPlaneHalfThickness = 4.0f`, `kLabPlaneCornerRadius = 2.0f` — shared Plane slab dimensions (256 m x 8 m x 256 m before object scale); the scene loader stamps the geometry and `LabGpuPack` packs the matching normalized biome half span from `kLabPlaneHalfExtentXZ`.
Fields: `LabShape shape`, `float objectScale`, `glm::vec3 objectRotationDeg` (x = yaw, y = pitch, z = roll), `float mappingScale`, `LabMappingSpace mappingSpace`.

### `LabStudioLight` (`LabStudioLight.hpp`)
Fields: `bool enabled`, `bool point`, `float intensity`, `glm::vec3 color`, `float azimuthDeg`, `float elevationDeg`, `glm::vec3 position`, `float range`, `glm::vec3 attenuation` (default physical inverse-power falloff `(1.0, 0.04, 0.001)`).

### `LabStudioSettings` (`LabStudioSettings.hpp`)
Fields: `LabStudioLight key`, `fill`, `rim`, `float rigRotationDeg`, `glm::vec3 ambientColor`, `float ambientIntensity`, `glm::vec3 backgroundColor`, `glm::vec3 zenithColor`, `bool shadows`. Constructor initializes the authored neutral studio rig: directional key 1.10, soft point fill 60 at `(220,170,240)` with inverse-power attenuation `(1.0, 0.04, 0.001)` (range 1000 m), directional rim 0.65 and ambient 0.30.

### `ProceduralTextureLabState` (`ProceduralTextureLabState.hpp`)
- Public members: `std::vector<LabCompositionEntry> entries`, `uint32_t selectedEntry`, `LabDistributionSettings distribution`, `LabViewerSettings viewer`, `LabStudioSettings studio`, `LabPreviewMode previewMode`, `uint32_t nextInstanceId`, `uint64_t revision`.
- `ProceduralTextureLabState()` — default Plane test composition with left→right rock (7), sand (8) and water-like (73) biome bands overlapping organically; default viewer shape is `LabShape::Plane`.
- `void resetToDefaults()`, `void touch()`

### Composition math (`LabCompositionMath.hpp`)
- `std::vector<uint32_t> labActiveEntryIndices(const ProceduralTextureLabState&)` — enabled + amount > 0 + SDF-enabled, sorted by amount desc/index asc, capped by `maxActiveMaterials`.
- `std::vector<float> labNormalizedEntryWeights(const ProceduralTextureLabState&, const std::vector<uint32_t>& active)`
- `float labNormalizedBackgroundCoverage(const ProceduralTextureLabState&, bool hasActiveEntries)`
- `float labMaterialCoverage(const ProceduralTextureLabState&, bool hasActiveEntries)`
- `void sanitizeLabState(ProceduralTextureLabState&)`

### GPU packing (`LabGpuPack.hpp`)
- `ProceduralLabGpuTable packProceduralLabGpuTable(const ProceduralTextureLabState&, const ProceduralSdfSettings* quality = nullptr)` — packs the 215776-byte table: base composition header/biome/entries plus `definitionGraphs[113]` and active `entryGraphs[8]`; disabled/invalid entry graphs fall back to empty/catalogue graphs. Each 336-byte entry includes its 16-byte `region` record (`start`, `end`, intensity, softness); `biome.x` is `kLabPlaneHalfExtentXZ` (times `objectScale` in world mapping), `biome.y` is the packed organic warp amplitude `clamp(0.08 + 0.20*domainWarp + 0.16*transitionSoftness, 0, 0.55)` and `biome.z` is `flowTimeSeconds` (`biome.w` remains reserved).

### Presets (`LabPreset.hpp`)
- `struct LabPreset { std::string name; ProceduralTextureLabState state; bool builtIn = false; }`
- `inline constexpr uint32_t kLabPresetVersion = 4` (v4 appends per-entry continuous 3D coordinate controls and true-SDF displacement controls — `coordinateSpace`, `coordinateFrequency`, `coordinateOrigin`, `coordinateYawDeg`, `displacementPositive/Negative/Strength/DetailScale/NoiseIntensity/Scales/Influence`; v2 loads with full-plane regions and v3 adds biome regions, both loading default coordinate/displacement controls)
- `const std::vector<LabPreset>& builtInLabPresets()`
- `const LabPreset* findBuiltInLabPreset(const std::string& name)`
- `bool serializeLabPreset(const LabPreset&, std::vector<uint8_t>& out, std::string* error = nullptr)`
- `bool deserializeLabPreset(const uint8_t* data, size_t size, LabPreset& out, std::string* error = nullptr)`
- `bool saveLabPreset(const LabPreset&, const std::string& path, std::string* error = nullptr)`
- `bool loadLabPreset(LabPreset& out, const std::string& path, std::string* error = nullptr)`
- `void randomizeLabPreset(ProceduralTextureLabState&, uint32_t seed)`
