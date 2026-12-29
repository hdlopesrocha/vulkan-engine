# `src/world/worldgen/` API

All types are Vulkan-free and live in `src/world/worldgen/` (with new Stage F
surface types in `src/world/environment/`). One public type per header; enum
helpers/counts live with their enum header.

## Stages, status, quality and seeds

- `enum class WorldGenerationStage : std::uint8_t { Foundation, GeologicalStructure, Climate, Hydrology, LandscapeEvolution, SurfaceFormation, Ecosystems, LinearFeatures, EnvironmentPreparation, Count }`
  - `kWorldGenerationStageCount`, `WorldGenerationStageMask` (`uint16_t`),
    `kAllWorldGenerationStagesMask`, `worldGenerationStageBit(stage)`
  - `worldGenerationStageName`, `worldGenerationStageLetter`,
    `worldGenerationStageAlgorithmVersion`, `worldGenerationStageFromName`,
    `worldGenerationStageFromValue`
- `enum class WorldGenerationStageStatus : std::uint8_t { Pending, Running, Completed, Reused, Skipped, Failed, Cancelled }`
  - `worldGenerationStageStatusName`
- `enum class WorldGenerationQuality : std::uint8_t { Draft, Standard, High, Count }`
  - `worldGenerationQualityName`, `worldGenerationQualityFromName`,
    `worldGenerationQualityResolutionScale` (Draft 2.0, Standard 1.0, High 0.5)
- `std::uint64_t worldGenerationSplitMix64(std::uint64_t)`
- `std::uint32_t worldGenerationStageSeed(std::uint32_t worldSeed, WorldGenerationStage stage, std::uint32_t baseSeed = 0, std::uint32_t stream = 0)`

## `WorldGenerationDependencyGraph`

```cpp
WorldGenerationDependencyGraph(); // canonical A->B->...->I chain
static WorldGenerationDependencyGraph canonical();
void clear(); void resetCanonical();
bool addDependency(WorldGenerationStage stage, WorldGenerationStage prerequisite);
bool removeDependency(WorldGenerationStage stage, WorldGenerationStage prerequisite);
WorldGenerationStageMask prerequisitesOf(WorldGenerationStage) const;
WorldGenerationStageMask dependentsOf(WorldGenerationStage) const;
const std::array<WorldGenerationStageMask, kWorldGenerationStageCount>& prerequisiteMasks() const;
WorldGenerationStageMask withPrerequisites(WorldGenerationStageMask mask) const;
bool topologicalOrder(WorldGenerationStageMask enabledStages, std::vector<WorldGenerationStage>& order) const;
bool validate(WorldGenerationStageMask enabledStages, std::string* error = nullptr, std::vector<WorldGenerationStage>* cycle = nullptr) const;
WorldGenerationStageMask invalidatedStages(WorldGenerationStageMask changedStages, WorldGenerationStageMask enabledStages) const;
```
Canonical prerequisites: GeologicalStructure<-Foundation, Climate<-GeologicalStructure, Hydrology<-Climate, LandscapeEvolution<-Hydrology, SurfaceFormation<-LandscapeEvolution, Ecosystems<-SurfaceFormation, LinearFeatures<-Ecosystems, EnvironmentPreparation<-LinearFeatures. Validation rejects unknown mask bits, self-dependencies, missing enabled prerequisites and cycles; topological order is deterministic.

## Configuration and identity

`WorldGenesisConfig` (`WorldGenesisConfig.hpp`):
```cpp
bool enabled = false;
std::uint32_t seed = 0x574F524Cu;
WorldGenerationQuality quality = WorldGenerationQuality::Standard;
float resolutionScale = 1.0f; // [0.25, 4]
float worldSizeMeters = 8192.0f; // [256, 65536]
float chunkSizeMeters = 512.0f;  // [64, 4096], <= worldSize
WorldGenerationStageMask enabledStages = kAllWorldGenerationStagesMask;
bool preserveAuthoredLinearFeatures = true;
bool allowRegionalGeneration = true;
WorldGenerationStageMask regenerateStageMask = 0u; // runtime only, not serialized
void sanitize(); void fromJson(const geojson::Value&); geojson::Value toJson() const;
```

`WorldGenerationConfig` (`WorldGenerationConfig.hpp`):
```cpp
WorldGenesisConfig genesis;
OpenWorldTerrainAlgorithm algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
OpenWorldSurface::Parameters classicFbm;
FibonacciTerrainParameters fibonacci;
EnvironmentFieldConfig environment;
VegetationDensityConfig vegetationDensity;
LinearFeatureConfig linearFeatures;
HydrologyConfig hydrology;
ClimateConfig climate;
ErosionConfig erosion;
SurfaceFormationConfig surfaceFormation;
EcosystemConfig ecosystem;
BoundingBox bounds;
float waterLevelMeters = 0.0f;
float terrainTileSize = 16.0f;
void sanitize();
geojson::Value toJson() const;
```
`OpenWorldTerrainSettings::toWorldGenerationConfig() const` fills this snapshot (bounds fixed to the Open World map, selected water level, tile size 16) and sanitizes it.

`WorldIdentity.hpp`:
```cpp
inline constexpr const char* kWorldGenerationAlgorithmVersion = "phase11-worldgen-v1";
std::uint64_t worldGenerationConfigHash(const WorldGenerationConfig& config);
WorldIdentity makeWorldIdentity(const WorldGenerationConfig& config);
struct WorldIdentity { bool valid; std::string id; std::uint32_t seed; std::string algorithmVersion; std::uint64_t configHash; };
```

## Manifest, results, progress, data

`WorldGenerationStageResult`:
```cpp
struct WorldGenerationStageResult {
    WorldGenerationStage stage = WorldGenerationStage::Foundation;
    WorldGenerationStageStatus status = WorldGenerationStageStatus::Pending;
    std::uint64_t configHash = 0;
    std::uint64_t outputId = 0;
    bool regional = false;
    double durationMs = 0.0; // logs/UI only; not serialized into manifest JSON
    std::string message;
};
```
`WorldGenerationManifest`: `kFormatVersion=1`, `valid`, `formatVersion`, `worldId`, `algorithmVersion`, `seed`, `configHash`, `enabledStages`, `completedStages`, `rebuiltStages`, `reusedStages`, `skippedStages`, `prerequisiteMasks[9]`, `stages[9]`, `lastRegion`; methods `complete()`, `compatible(version)`, `stageResult(stage)`, `outputId(stage)`, `toJson()`, `fromJson(node)`. Serialized JSON uses hex strings for 64-bit hashes, includes `dependencies`, compact stage records and metadata; does not serialize octree/runtime structures or timings.

`WorldGenerationProgress`: `valid`, `running`, `cancelled`, `failed`, `currentStage`, `enabledStages`, `completedStages`, `rebuiltStages`, `reusedStages`, `failedStages`, `stageProgress`, `overallProgress`, `message`, `error`.

`WorldGenerationData`:
```cpp
bool valid = false;
WorldGenerationConfig config;
WorldGenerationManifest manifest;
std::shared_ptr<const HeightFunction> baseHeightSurface;
std::shared_ptr<const SignedDistanceFunction> baseDistanceSurface;
std::shared_ptr<const GeologicalTerrainSurface> geologicalSurface;
std::shared_ptr<const ErodedTerrainSurface> erodedSurface;
std::shared_ptr<const RoadModifiedTerrainSurface> roadSurface;
std::shared_ptr<const HeightFunction> finalHeightSurface;
std::shared_ptr<const SignedDistanceFunction> finalDistanceSurface;
std::shared_ptr<EnvironmentalField> environmentField; // read-only after publication
std::shared_ptr<const ClimateField> climateField;
std::shared_ptr<const HydrologyField> hydrologyField;
std::shared_ptr<const HydrologyField> preErosionHydrology;
std::shared_ptr<const ErosionField> erosionField;
std::shared_ptr<const SurfaceFormationField> surfaceFormationField;
std::shared_ptr<const EcosystemField> ecosystemField;
std::shared_ptr<const VegetationDensityField> vegetationDensityField;
std::shared_ptr<const LinearFeatureNetwork> linearFeatures;
WorldEnvironmentPreparation environmentPreparation;
std::size_t memoryBytes() const;
```
`WorldEnvironmentPreparation`: `valid`, `seasonPosition`, `weatherState`, `temperatureOffsetC`, `precipitationIntensity`, `cloudCoverage`, `windIntensity`, `solarExposureStrength`, `snowAccumulation`, `snowMelt`, `snowlineOffsetMeters`, `materialTint[3]`.

`WorldGenerationResult`: `bool success`, `bool cancelled`, `std::string error`, `std::shared_ptr<const WorldGenerationData> data`, `WorldGenerationProgress progress`.

## `WorldGenerationCache`

```cpp
void clear();
std::shared_ptr<const WorldGenerationData> data() const;
std::shared_ptr<const WorldGenerationManifest> manifest() const;
WorldGenerationConfig config() const;
WorldGenerationProgress progress() const;
bool hasData() const;
void updateProgress(const WorldGenerationProgress& progress);
void publishResult(const WorldGenerationResult& result); // success replaces data; failure/cancel keeps previous data
void requestCancel(); void clearCancel(); bool cancelRequested() const;
const std::atomic<bool>* cancelFlag() const;
```

## Regional/chunk sampling

`WorldGenerationRegion`: `minX, minZ, maxX, maxZ`; `valid()`, `contains(x,z)`.
`WorldGenerationChunkGrid`: `WorldGenerationChunkGrid(bounds, chunkSizeMeters)`, `valid()`, `bounds()`, `chunkSizeMeters()`, `chunkCountX/Z()`, `chunkCount()`, `chunkCoordAt(x,z,cx,cz)`, `chunkIndexAt(x,z,index)`, `chunkBounds(cx,cz,out)`, `chunkBoundsByIndex(index,out)`.
`WorldGenerationChunkSample`: `x,z,elevationMeters,slope,temperatureC,precipitationMmPerYear,waterProximity,wetland,watershedId,erosionDeltaMeters,soilMoisture,organicMatter,forestSoilPotential,canopyCoverage,grassCoverage,substrate,dominantBiome,waterBody`.
`WorldChunkSampler::sampleChunk(const WorldGenerationData& data, const WorldGenerationChunkGrid& grid, int chunkX, int chunkZ, int samplesX, int samplesZ, std::vector<WorldGenerationChunkSample>& out)` → deterministic row-major inclusive chunk samples; fails for invalid data/chunk.

`WorldGenerationDebugChannel` (13 channels): `GeologicalRegions, Elevation, Slope, Climate, Precipitation, Watersheds, Rivers, Erosion, Soil, Materials, Biomes, SpeciesDensity, StageBoundaries, Count`; `worldGenerationDebugChannelName`.

## `WorldGenerationCoordinator`

```cpp
explicit WorldGenerationCoordinator(WorldGenerationDependencyGraph graph = canonical());
const WorldGenerationDependencyGraph& graph() const;
void setGraph(WorldGenerationDependencyGraph graph);

static WorldGenerationConfig effectiveConfig(const WorldGenerationConfig& config);
static std::uint64_t stageConfigHash(const WorldGenerationConfig& effectiveConfig,
                                     WorldGenerationStage stage);
static WorldGenerationStageMask invalidatedStages(
    const WorldGenerationConfig& previous,
    const WorldGenerationConfig& next,
    const WorldGenerationDependencyGraph& graph = canonical());

WorldGenerationResult generate(
    const WorldGenerationConfig& config,
    std::shared_ptr<const WorldGenerationData> previous = {},
    const std::atomic<bool>* cancel = nullptr,
    const std::function<void(const WorldGenerationProgress&)>& progress = {}) const;

WorldGenerationResult regenerateStages(
    const WorldGenerationConfig& config,
    WorldGenerationStageMask forceStages,
    std::shared_ptr<const WorldGenerationData> previous = {},
    const std::atomic<bool>* cancel = nullptr,
    const std::function<void(const WorldGenerationProgress&)>& progress = {}) const;

WorldGenerationResult regenerateRegion(
    const WorldGenerationConfig& config,
    const WorldGenerationRegion& region,
    std::shared_ptr<const WorldGenerationData> previous,
    const std::atomic<bool>* cancel = nullptr,
    const std::function<void(const WorldGenerationProgress&)>& progress = {}) const;
```

`effectiveConfig()` applies `sanitize()`, clears `regenerateStageMask`, makes the stage mask authoritative for per-stage `enabled` flags, derives independent stage seeds with `worldGenerationStageSeed` (environment/climate/hydrology/erosion/linear/ecosystem/vegetation/terrain), derives Classic fBM flatten/ridge seeds and Fibonacci seed from the world seed + base values, scales environment/climate/hydrology/erosion/surface/ecosystem resolutions with quality×resolutionScale, and forces an 8192-entry environment cache when Geological Structure is enabled and cache was 0. `stageConfigHash()` serializes stage-specific config + effective seeds/resolutions + bounds + algorithm version (excludes runtime season/weather for Climate, excludes materialTint for Surface/Environment Preparation). `invalidatedStages()` compares effective stage hashes/enabled masks and expands through graph dependents. `generate()`/`regenerateStages()` validate graph/bounds, execute/reuse stages in deterministic topological order, emit progress, check cancellation before/after stages, and publish a complete data bundle only on success. `regenerateRegion()` requires compatible previous complete data and unchanged config, copies SurfaceFormationField/EcosystemField and calls their `rebuildRegion()` inside the region, marks stages F/G regional and preserves outside values.

## Stage F environment types

Definitions live under `src/world/environment/`:
- `SurfaceSubstrate` (`Bedrock, Gravel, Sand, Alluvium, Loam, Organic, Count`), `surfaceSubstrateName`, `kSurfaceSubstrateCount`.
- `SurfaceFormationConfig`: `enabled, resolutionMeters, geologyInfluence, erosionInfluence, hydrologyInfluence, climateInfluence, organicMatterRate, alluvialDepositionStrength, rockExposureStrength, soilDepthScale, materialTint[3]`; `sanitize()`, `fromJson()`, `toJson()`. `materialTint` is presentation-only and excluded from generation stage hashes.
- `SurfaceFormationSample`: `valid, elevationMeters, slope, exposedRock, soilDepthMeters, soilFertility, moisture, wetness, organicMatter, alluvium, sand, gravel, clay, loam, forestSoilPotential, erosionDepthMeters, depositionHeightMeters, substrate, materialWeights[kSurfaceSubstrateCount]`.
- `SurfaceFormationField`: constructor `(shared_ptr<const EnvironmentalField>, shared_ptr<const HydrologyField>, shared_ptr<const ErosionField>, shared_ptr<const ClimateField>, bounds, waterLevelMeters, SurfaceFormationConfig)`; `valid()`, `config()`, `bounds()`, `waterLevelMeters()`, `cellStepMeters()`, `gridWidth/Height()`, `cellCount()`, `sample(x,z,out)`, `sampleCell(index,out)`, `rebuildRegion(minX,minZ,maxX,maxZ)`, `meanExposedRock/OrganicMatter/Alluvium()`, `substrateCoverage()`, `memoryBytes()`.

## Integration signatures

- `OpenWorldTerrainSettings`: members `WorldGenesisConfig worldGenesis; SurfaceFormationConfig surfaceFormation;`; `sanitize()` and `terrainConfiguration` codec read/write `worldGenesis`/`surfaceFormation`; `WorldGenerationConfig toWorldGenerationConfig() const`.
- `OpenWorldTerrain`: constructor `(foliage::FoliageSettings = {}, shared_ptr<BiomeTreeCache> = {}, shared_ptr<WorldGenerationCache> = {})`; overrides `surfaceFormationField()`, `worldGenerationManifest()`, `worldGenerationProgress()`; `worldGenerationData()`. When `settings.worldGenesis.enabled` it runs the coordinator/cache, throws on cancelled/failed generation before mutating live octrees, assigns generated surfaces/fields, logs summary/stage statuses, then uses existing stamping/water/forest pipeline.
- `scene::LoadOptions`: `std::shared_ptr<WorldGenerationCache> worldGenerationCache;`.
- `SceneContentBuilder`: virtual `surfaceFormationField()`, `worldGenerationManifest()`, `worldGenerationProgress()` (default null); forwarded by `SceneDocumentScene`.
- `OpenWorldTerrainWidget`: `setSurfaceFormationField()`, `setWorldGenerationState(manifest, progress)`, `setWorldGenerationCancelCallback(callback)`, private `drawWorldGenesisControls()` / `refreshWorldGenesisDebugMap()`; 13-channel CPU preview, progress/manifest display, stage selection/regeneration/invalidated/original/saved/cancel actions.
- `MyApp`: owns `std::shared_ptr<WorldGenerationCache>`, passes it in `applyOpenWorldTerrain()`, syncs widget state/field, writes applied Open World `terrainConfiguration` back in `saveActiveSceneDocument()`.
- `EcosystemField`: optional fourth constructor argument `const SurfaceFormationField* surfaceFormation = nullptr`; when valid, Stage F surface fertility/forest-soil/organic/moisture modestly adjust cell fertility/moisture inputs (bounded, read-only).

## Phase 12 additions

- `WorldGenerationConfig` adds `GeologicalTimelineConfig geologicalTime;`
  (`geologicalTime.toJson()` included in Stage E config hash; derived seed in
  `effectiveConfig()`, quality-scaled `resolutionMeters`, enabled only with
  Stage E).
- `WorldGenerationData` adds `std::shared_ptr<const GeologicalEvolutionResult>
  geologicalEvolution;`, `std::shared_ptr<const GeologicalEvolvedTerrainSurface>
  geologicalEvolvedSurface;`, `float effectiveWaterLevelMeters = 0.0f;` and
  memory accounting for both initial/final states and checkpoints.
- Stage E when `geologicalTime.enabled` owns erosion via timeline events:
  `erodedSurface`/`erosionField` remain null; final surfaces are the evolved
  wrapper; `environmentField()` carries the final `GeologicalState`
  exposure provider; `surfaceFormationField` receives it as erosion provider.


## Phase 13 additions

- `WorldGenerationConfig` adds `HydrologyEvolutionConfig hydrologicalEvolution;`
  (included in JSON and Stage E config hash; effective seed stream 3,
  resolution scaled 8--128 m, enabled only with Stage E).
- `WorldGenerationData` adds
  `std::shared_ptr<const HydrologyEvolutionResult> hydrologicalEvolution;` and
  `std::shared_ptr<const HydrologyEvolvedTerrainSurface>
  hydrologicalEvolvedSurface;` plus memory accounting.
- `WorldGenerationCoordinator` Stage E runs dynamic evolution after optional
  geotime, updates `GeologicalState` via `applySurfaceDeltaField`, rebuilds
  final environment/hydrology, passes `HydrologicalLandscapeProvider` to
  Stages F--I, propagates the cancellation token into the simulator and maps
  cancelled dynamic runs to a cancelled result; cached Stage E reuse restores
  the dynamic result/surface.

## Phase 14 additions

- `WorldGenerationConfig` adds `EcologicalEvolutionConfig ecologicalEvolution;`
  (included in JSON and Stage G config hash; effective seed stream 1,
  quality-scaled resolution 8--256 m, enabled only with Stage G).
- `WorldGenerationData` adds `std::shared_ptr<EcologicalWorld> ecologicalWorld;`
  and `std::shared_ptr<const EcologicalRenderSnapshot>
  ecologicalRenderSnapshot;` plus memory accounting.
- `WorldGenerationCoordinator` Stage G builds the Phase 10 ecosystem field when
  enabled and then initializes/simulates `EcologicalWorld` with the
  environment/surface/ecosystem inputs, creates the immutable snapshot,
  forwards the cancellation token, maps cancelled/failed runs to failed stages,
  and restores both outputs on cached-stage reuse.


## Phase 15 additions

- `WorldGenerationConfig` adds `WildlifeConfig wildlife;` (JSON
  `wildlife`, Stage G config hash, effective seed stream 2, quality-scaled
  resolution 8--256 m, enabled only with Stage G).
- `WorldGenerationData` adds `std::shared_ptr<WildlifeWorld> wildlifeWorld;`
  and `std::shared_ptr<const WildlifeRenderSnapshot> wildlifeRenderSnapshot;`
  plus memory accounting.
- `WorldGenerationCoordinator` Stage G builds the Phase 10 ecosystem field and
  optional `EcologicalWorld`, then initializes `WildlifeWorld` with
  environment/surface/ecology inputs and runs optional warm-up years with the
  cancellation token, creates the immutable snapshot, and reuses cached outputs
  when the stage hash/config is unchanged.


## Phase 16 additions

- `WorldGenerationConfig` adds `InsectEcologyConfig insectEcology;` (JSON
  `insectEcology`, Stage G config hash, effective seed stream 3,
  quality-scaled resolution 8--256 m, enabled only with Stage G).
- `WorldGenerationData` adds
  `std::shared_ptr<InsectEcologyWorld> insectEcologyWorld;` and
  `std::shared_ptr<const InsectRenderSnapshot> insectRenderSnapshot;` plus
  memory accounting.
- `WorldGenerationCoordinator` Stage G builds insects after optional ecology
  and before wildlife, wires the wildlife food provider, runs optional warm-up
  with cancellation, and reuses cached outputs when stage hash/config is
  unchanged.
