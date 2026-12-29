# `src/world/ecology/` API

All types are Vulkan-free and live in `src/world/ecology/`. Headers follow the
one-public-type-per-header rule; helpers/counts live with their owning enum.
`EcologicalEvolutionConfig` is included by the Open World/World Genesis
configuration and serialized as `terrainConfiguration.ecologicalEvolution`.

## Enumerations and helpers

- `enum class EcologicalDispersalMode : std::uint8_t`
  `{ Wind, Animal, Gravity, Water, Count }`
  - `kEcologicalDispersalModeCount`, `ecologicalDispersalModeName`,
    `ecologicalDispersalModeFromName`.
- `enum class EcologicalInitialCondition : std::uint8_t`
  `{ BareGround, PioneerGrassland, Shrubland, YoungWoodland, MatureForest, DisturbedForest, Count }`
  - `kEcologicalInitialConditionCount`, `ecologicalInitialConditionName`,
    `ecologicalInitialConditionKey`, `ecologicalInitialConditionFromKey`.
- `enum class EcologicalRepresentation : std::uint8_t`
  `{ Detailed, Cohort, Statistical, Count }`
  - `ecologicalRepresentationName`.
- `enum class EcologicalDebugChannel : std::uint8_t`
  `{ SpeciesDistribution, VegetationAge, Biomass, HealthStress, CanopyDensity, Regeneration, Mortality, Succession, Biodiversity, DeadwoodLitter, SeedBank, Representation, Count }`
  - `kEcologicalDebugChannelCount`, `ecologicalDebugChannelName`.

## `EcologicalEvolutionConfig.hpp/.cpp`

```cpp
struct EcologicalEvolutionConfig {
    bool enabled = false;
    std::uint32_t seed = 0xEC014F14u;
    EcosystemPreset preset = EcosystemPreset::TemperateMixedForest;
    EcologicalInitialCondition initialCondition =
        EcologicalInitialCondition::YoungWoodland;
    EcosystemDisturbanceType disturbanceType =
        EcosystemDisturbanceType::Windthrow;
    bool fireEnabled = false;
    bool autoDisturbance = false;
    float resolutionMeters = 64.0f;
    float simulationYears = 120.0f;
    double timeStepYears = 5.0;
    int maxSteps = 24;
    float simulationSpeed = 1.0f;
    float growthRate = 1.0f;
    float regenerationIntensity = 1.0f;
    float environmentalStress = 1.0f;
    float populationDensity = 1.0f;
    float disturbanceIntensity = 0.0f;
    float disturbanceYearFraction = 0.5f;
    float decompositionRate = 1.0f;
    float climateResponse = 1.0f;
    float seasonalAmplitude = 0.25f;
    bool recycleNutrients = true;
    float climateTemperatureOffsetC = 0.0f;
    float climateTemperatureDriftCPerCentury = 0.0f;
    float climatePrecipitationScale = 1.0f;
    float climateMoistureScale = 1.0f;
    bool hierarchicalSimulation = true;
    float detailedRadiusMeters = 512.0f;
    float cohortRadiusMeters = 1536.0f;
    float detailCenterX = 0.0f;
    float detailCenterZ = 0.0f;
    int maxOrganisms = 8000;
    int maxCohorts = 30000;
    std::uint32_t enabledSpeciesMask = 0xFFFFFFFFu;
    void sanitize();
    int effectiveStepCount() const;
    double effectiveTimeStepYears() const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
```

`sanitize()` is idempotent: resolution `[8, 256]` m, simulation years
`[1 day, 10000]` years, time step `[1 day, simulationYears]`, max steps
`[1, 64]`, speed `[0.05, 16]`, growth `[0.05, 8]`, regeneration `[0, 8]`,
stress `[0, 4]`, density `[0.05, 4]`, disturbance intensity `[0, 1]`,
decomposition `[0, 8]`, climate response `[0, 4]`, seasonal amplitude `[0, 1]`,
temperature offset `[-25, 25]`, drift `[-15, 15]`, precipitation/moisture
scales `[0.1, 4]`, radii `detailed <= cohort`, budgets organisms `[64, 60000]`,
cohorts `[64, 120000]`; invalid enums are repaired; fire requires
`fireEnabled`. `effectiveTimeStepYears()` enlarges the requested step so
`effectiveStepCount() <= maxSteps` while preserving `simulationYears`.

## State PODs

- `EcologicalEnvironmentSample` (`EcologicalEnvironmentSample.hpp`):
  `valid`, elevation/height above water/slope/aspect, temperature,
  precipitation, moisture, wind/solar exposure, water proximity/wetland/flood/
  channel exposure, rock/soil/formation classes and weights, snow/seasonal
  factors, climate/hydrology availability and water-body flag.
- `EcologicalOrganism` (`EcologicalOrganism.hpp`): `id`, `speciesIndex`,
  `position`, `elevationMeters`, `ageYears`, `heightMeters`,
  `canopyRadiusMeters`, `biomassKg`, `health`, `growthPotential`,
  `reproductiveMaturity`, water/nutrient/temperature/competition/flood/total
  stress, `mortalityRisk`, `disturbanceImpact`, `dead`, `deadAgeYears`,
  `deadwoodKg`, `birthStep`, `carbonKg()` (0.47 × biomass).
- `EcologicalCohort` (`EcologicalCohort.hpp`): `id`, `speciesIndex`, `cellCol`,
  `cellRow`, `count`, `deadCount`, mean/spread age and height, mean canopy,
  total/dead biomass, mean health/growth/reproductive maturity and stress
  components, mortality risk/disturbance impact, dead age/deadwood, birth step.
- `EcologicalDisturbanceEvent` (`EcologicalDisturbanceEvent.hpp`): `id`,
  `type`, `center`, `radiusMeters`, `intensity`, `startTimeYears`,
  `durationYears`, `seed`, `applied`.
- `EcologicalDisturbanceRecord`: `id`, `type`, `timeYears`, `center`,
  `radiusMeters`, `intensity`, `affectedOrganisms`, `affectedCohorts`,
  `killedBiomassKg`.
- `EcologicalSample` (`EcologicalSample.hpp`): includes Phase 15
  `grassBiomassKg`, `groundCoverBiomassKg`, `shrubBiomassKg`,
  `canopyBiomassKg` (living per-layer biomass in the cell) and
  `soilDisturbance` (bounded accumulated rooting/burrowing/disturbance value).
  Original fields: environment fields,
  `totalBiomassKg`, `totalCarbonKg`, `canopyCoverage`,
  `canopyHeightMeters`, `meanAgeYears`, `understoryLight`, `meanHealth`,
  `meanStress`, `deadwoodKg`, `litterKg`, `soilNutrient`, `seedBank`,
  `regenerationDensity`, `mortalityRate`, `speciesRichness`, `biodiversity`,
  `structuralComplexity`, `successionProgress`, `successionStage`,
  `dominantSpecies`, `representation`, organism/cohort/dead/cohort-population
  counts, `speciesAbundance[8]`, `structuralCoverage[7]`.
- `EcologicalMetrics` (`EcologicalMetrics.hpp`): `valid`, `stateRevision`,
  `scaleMeters`, `areaSquareMeters`, `speciesCounts`,
  `speciesRelativeAbundance`, richness/Shannon/evenness, biomass/carbon/canopy,
  `ageDistribution[4]`, `biomassAgeDistribution[4]`, `biomassByLayer[7]`,
  canopy/understory fractions, deadwood/litter, regeneration/mortality/ratio,
  habitat diversity, structural complexity, stability indicator,
  organism/cohort/region-cell counts.
- `EcologicalProgress`: `valid`, `running`, `paused`, `cancelled`, `failed`,
  `step`, `totalSteps`, `timeYears`, `progress`, `process`, `message`.
- `EcologicalCheckpoint`: `name`, `timeYears`, `step`, `serializedState`,
  `automatic`.
- `EcologicalRenderTree`: `organismId`, `position`, `elevationMeters`,
  `speciesIndex`, `treeFamily`, `generation`, `scale`, `health`, `ageYears`,
  `heightMeters`, `dead`.

## `EcologicalRenderSnapshot.hpp/.cpp`

```cpp
class EcologicalRenderSnapshot {
public:
    bool valid() const;
    bool empty() const;
    std::uint64_t revision() const;
    std::uint32_t seed() const;
    double worldTimeYears() const;
    const BoundingBox& bounds() const;
    float waterLevelMeters() const;
    float cellStepMeters() const;
    int gridWidth() const;
    int gridHeight() const;
    bool hasData() const;
    bool sampleTreeFamily(float x, float z, int treeFamily,
                          EcosystemSpeciesSample& out) const;
    bool sampleGroundCover(float x, float z,
                           EcosystemSpeciesSample& out) const;
    const std::vector<EcologicalRenderTree>& renderTrees() const;
    const std::vector<std::uint32_t>& groundSpeciesMask() const;
    std::size_t memoryBytes() const;
};
```

Bilinear queries are clamped to bounds; tree family `0..2`; `sampleGroundCover`
returns density/placement multiplier, foliage tint, dominant species and
understory light. Snapshot arrays are immutable after publication and never
own simulation state.

## Phase 15 animal impact extension

```cpp
struct EcologicalAnimalImpact {
    float grazeDemandKg = 0.0f;
    float browseDemandKg = 0.0f;
    float seedDepositAmount = 0.0f;
    int seedSpeciesIndex = -1;
    float nutrientDepositKg = 0.0f;
    float soilDisturbance = 0.0f;
    float pollinationBoost = 0.0f;
    float litterDepositKg = 0.0f;
};
```

- `float EcologicalWorld::applyAnimalImpact(float x, float z, const EcologicalAnimalImpact& impact);`
  — bounded per-cell grazing/browsing removal from actual local biomass,
  seed/pollination seed-bank deposits, nutrient/litter additions and soil
  disturbance; refreshes only the affected derived region; returns consumed
  biomass.

## `EcologicalWorld.hpp/.cpp`

```cpp
class EcologicalWorld {
public:
    EcologicalWorld();
    ~EcologicalWorld();
    EcologicalWorld(EcologicalWorld&&) noexcept;
    EcologicalWorld& operator=(EcologicalWorld&&) noexcept;
    bool initialize(const EcologicalEvolutionConfig& config,
                    std::shared_ptr<const EnvironmentalField> environment,
                    const SurfaceFormationField* surfaceFormation = nullptr,
                    const EcosystemField* ecosystem = nullptr,
                    std::vector<EcosystemSpeciesProfile> profiles =
                        defaultEcosystemSpeciesProfiles());
    bool valid() const;
    const EcologicalEvolutionConfig& config() const;
    const BoundingBox& bounds() const;
    const std::string& worldId() const;
    std::string regionId() const;
    std::string regionId(int col, int row) const;
    std::string regionIdAt(float x, float z) const;
    float waterLevelMeters() const;
    float cellStepMeters() const;
    int gridWidth() const;
    int gridHeight() const;
    std::size_t cellCount() const;
    const std::vector<EcosystemSpeciesProfile>& profiles() const;
    const EcosystemSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;
    double currentTimeYears() const;
    int currentStep() const;
    int totalSteps() const;
    double effectiveTimeStepYears() const;
    std::uint64_t stateRevision() const;
    bool simulate(const std::atomic<bool>* cancel = nullptr,
                  const std::function<void(const EcologicalProgress&)>& progress = {});
    bool step();
    bool simulateToStep(int stepIndex,
                        const std::atomic<bool>* cancel = nullptr,
                        const std::function<void(const EcologicalProgress&)>& progress = {});
    void pause();
    void resume();
    bool paused() const;
    bool complete() const;
    bool cancelled() const;
    const std::string& lastError() const;
    bool reset();
    bool replay(const std::atomic<bool>* cancel = nullptr,
                const std::function<void(const EcologicalProgress&)>& progress = {});
    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    std::vector<std::string> checkpointNames() const;
    const std::vector<EcologicalCheckpoint>& checkpoints() const;
    const std::vector<EcologicalOrganism>& organisms() const;
    const std::vector<EcologicalCohort>& cohorts() const;
    std::size_t organismCount() const;
    std::size_t cohortCount() const;
    std::size_t totalPopulation() const;
    bool sample(float x, float z, EcologicalSample& out) const;
    bool nearestOrganism(float x, float z, float maxDistanceMeters,
                         EcologicalOrganism& out) const;
    bool applyDisturbance(const EcologicalDisturbanceEvent& event);
    const std::vector<EcologicalDisturbanceRecord>& disturbanceHistory() const;
    const EcologicalEnvironmentSample* environmentAt(float x, float z) const;
    void setClimateForcing(float temperatureOffsetC, float precipitationScale,
                           float moistureScale, float extraDroughtStress = 0.0f);
    float climateTemperatureOffsetC() const;
    float climatePrecipitationScale() const;
    float climateMoistureScale() const;
    float climateDroughtStress() const;
    void setDetailFocus(glm::vec2 center, float detailedRadiusMeters,
                        float cohortRadiusMeters);
    EcologicalRepresentation representationAt(float x, float z) const;
    bool convertCellRepresentation(int col, int row,
                                   EcologicalRepresentation representation);
    bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);
    EcologicalMetrics computeMetrics(float regionSizeMeters = 0.0f) const;
    EcologicalMetrics computeMetricsInRegion(float minX, float minZ,
                                             float maxX, float maxZ) const;
    void clearMetricsCache() const;
    std::size_t metricsCacheHits() const;
    std::shared_ptr<const EcologicalRenderSnapshot> createRenderSnapshot() const;
    std::string serialize() const;
    bool deserialize(const std::string& json,
                     std::shared_ptr<const EnvironmentalField> environment,
                     const SurfaceFormationField* surfaceFormation = nullptr,
                     const EcosystemField* ecosystem = nullptr,
                     std::vector<EcosystemSpeciesProfile> profiles = {});
    float peakBiomassKgPerCell() const;
    float peakDeadwoodKgPerCell() const;
    float peakSeedBankPerCell() const;
    float totalBiomassKg() const;
    float totalCarbonKg() const;
    float meanCanopyCoverage() const;
    float meanHealth() const;
    float meanStress() const;
    std::size_t memoryBytes() const;
};
```

`initialize()` rejects disabled config/invalid environment, allocates grid
(`cols/rows = max(2, ceil(extent/resolution)+1)`, cell budget 250,000), samples
the immutable environment grid once, creates the initial seed bank/population,
captures the deterministic initial state and assigns `worldId`. `simulate`
advances bounded steps with cooperative cancellation/pause/progress; `step`
advances one step (works while paused for inspection); `simulateToStep`
resets/replays to a historical step; `reset` restores initial state and clears
checkpoints; `replay` resets and simulates; checkpoints are bounded (12) named
serialized states and restore pauses the world. `setDetailFocus` converts cells
to Detailed/Cohort/Statistical preserving count/biomass/species;
`convertCellRepresentation` converts one cell; `rebuildRegion` resamples and
recomputes only the inclusive XZ cell region plus the 3×3 pressure ring and
matches a full rebuild at chunk seams. `serialize` writes `version: 1`, config,
bounds, `worldId`, whole-grid `regionId`, `speciesIds` and persistent state;
derived arrays/metrics/snapshots are excluded. `deserialize` validates version,
environment bounds, world/region identity and species catalogue, and accepts an
optional profile vector for custom catalogues.

## `EcologicalDebugMap.hpp/.cpp`

```cpp
class EcologicalDebugMap {
public:
    static bool render(const EcologicalWorld& world,
                       EcologicalDebugChannel channel, int resolution,
                       std::vector<std::uint32_t>& rgbaPixels);
};
```

Resolution clamped `[8, 1024]`; pixels are packed `0xAABBGGRR` with opaque
alpha. CPU preview only; no GPU resource.

## Integration signatures

- `EcosystemSpeciesProfile` adds the Phase 14 life-history fields listed in the
  folder README with defaults preserving Phase 10 and sanitize bounds.
- `OpenWorldTerrainSettings::ecologicalEvolution` (`EcologicalEvolutionConfig`)
  is read/written under `terrainConfiguration.ecologicalEvolution` and copied
  in `toWorldGenerationConfig()`.
- `WorldGenerationConfig::ecologicalEvolution`,
  `WorldGenerationData::ecologicalWorld` (`std::shared_ptr<EcologicalWorld>`)
  and `ecologicalRenderSnapshot`
  (`std::shared_ptr<const EcologicalRenderSnapshot>`); Stage G uses derived
  stage seed stream 1, hash/config invalidation, cache reuse, cancellation and
  memory accounting.
- `OpenWorldTerrain::ecologicalWorld()`/`ecologicalRenderSnapshot()` and
  `SceneContentBuilder`/`SceneDocumentScene` virtual forwarding.
- `tree::findBiomeForests(..., const EcosystemField* ecosystemField = nullptr,
  const EcologicalRenderSnapshot* ecologicalSnapshot = nullptr)` and
  `findFamilyForest` equivalent; `sceneforest::BuildSettings::ecologicalSnapshot`.
- `app::buildVegetationSamples(..., const EcosystemField* ecosystemField = nullptr,
  const EcologicalRenderSnapshot* ecologicalSnapshot = nullptr)`;
  `PendingRaymarchSamples::ecologicalSnapshot`.
- `OpenWorldTerrainWidget::setEcologicalWorld(std::shared_ptr<EcologicalWorld>)`,
  `ecologicalWorld()`, `drawEcologicalControls(bool&)`,
  `refreshEcologicalDebugMap()`.


## Phase 16 additions

```cpp
struct EcologicalInvertebrateImpact {
    float leafDemandKg, flowerDemandKg, fruitDemandKg, rootDamage;
    float decomposeLitterKg, decomposeDeadwoodKg, nutrientMineralizedKg,
          organicCarbonDepositKg, soilDisturbance, mycorrhizalNutrientBoost,
          plantHealthBoost;
};
```
- `EcologicalEvolutionConfig::pollinationRequired` (default false; JSON codec).
- `EcologicalSample` adds `float soilOrganicCarbonKg, pollinationService;`.
- `EcologicalWorld` adds:
  `float applyInvertebrateImpact(float x, float z, const EcologicalInvertebrateImpact&);`
  `bool pollinationRequired() const; void setPollinationRequired(bool);`
  `float speciesBiomassAt(float x, float z, std::size_t speciesIndex) const;`
  `float pollinationServiceAt(float x, float z, std::size_t speciesIndex) const;`
  `float applyPollinationService(float x, float z, std::size_t speciesIndex, float amount);`
  `float soilOrganicCarbonAt(float x, float z) const;`
- Serialization keeps version 1 and adds optional `pollinationService` and
  `soilOrganicCarbonKg` arrays; missing arrays default to zero for backward
  compatibility.
