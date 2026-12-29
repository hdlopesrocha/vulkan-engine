# `src/world/insects/` API

All types live in the global namespace (no project namespaces). Simulation is
CPU-only and renderer-independent.

## Enums and helpers

- `enum class InvertebrateCategory : uint8_t { PollinatingInsect, Bee, ButterflyMoth, Beetle, Ant, Fly, HerbivorousInsect, PredatoryInsect, DecomposerInsect, Earthworm, SoilMicroorganism, FungiMycorrhiza, Count }`
- `enum class InvertebrateRepresentation : uint8_t { Individual, Colony, SpatialPopulation, SoilField, FungalNetwork, Count }`
- `enum class InvertebrateActivityPattern : uint8_t { Diurnal, Nocturnal, Crepuscular, Cathemeral, Count }`
- `enum class InvertebrateBehavior : uint8_t { Resting, Foraging, ReturningToNest, MovingBetweenPatches, Feeding, HuntingPrey, Scavenging, SeekingShelter, Swarming, ColonyForaging, Count }`
- Name helpers: `invertebrateCategoryName`, `invertebrateRepresentationName`, `invertebrateActivityPatternName`, `invertebrateBehaviorName`.
- `kInvertebrateCategoryCount`, `kInsectDebugChannelCount`.

## `InvertebrateSpeciesProfile.hpp/.cpp`

```cpp
struct InvertebrateSpeciesProfile {
    std::string id, commonName, scientificName;
    InvertebrateCategory category;
    InvertebrateRepresentation representation;
    InvertebrateActivityPattern activityPattern;
    std::vector<std::string> hostPlantSpeciesIds, preySpeciesIds,
                            consumedByWildlifeSpeciesIds;
    float bodyLengthMeters, bodyHeightMeters, bodyMassKg, wingSpanMeters,
          visualScale;
    bool hasWings, swarming;
    uint8_t bodyMaterialStyle, secondaryMaterialStyle, accentMaterialStyle;
    glm::vec3 bodyColor, secondaryColor, accentColor;
    float minActivityTemperatureC, preferredMinTemperatureC,
          preferredMaxTemperatureC, maxActivityTemperatureC,
          preferredMoistureMin, preferredMoistureMax, maxWindExposure,
          maxPrecipitation, droughtTolerance, frostTolerance, snowTolerance,
          activitySeasonStart, activitySeasonEnd, overwinteringSurvival,
          dailyActivitySpan;
    float flightSpeedMps, walkSpeedMps, maxFlightAltitudeMeters,
          forageRangeMeters, dispersalDistanceMeters, homeRangeRadiusMeters;
    float nectarPreference, pollenPreference, leafHerbivoryRate,
          flowerHerbivoryRate, fruitHerbivoryRate, rootHerbivoryRate,
          predationRate, decompositionRate, soilProcessingRate,
          mycorrhizalGrowthRate, nutrientExchangeRate, pollinationEfficiency,
          flowerConstancy, feedingRateKgPerDay;
    float baseDensityPerSquareKm, maxPopulationPerCell, growthRate,
          mortalityRate, generationYears, maturityYears, fecundity,
          baseSoilBiomassKgPerCell, microbeActivityRate, fungalActivityRate,
          earthwormActivityRate, decompositionEfficiency,
          mineralizationFraction, organicCarbonFraction, soilDisturbanceRate,
          mycorrhizalCompatibility, networkEdgeRadiusMeters,
          networkGrowthRate, networkDecayRate;
    float colonyFoundingWorkers, colonyMaxWorkers, colonyForageRate,
          colonyFoodCapacity, colonyBroodRate, colonyMortalityRate,
          colonyForagingRadiusMeters, colonySwarmThreshold;
    bool isPollinator() const;
    bool isHerbivore() const;
    bool isPredator() const;
    bool isDecomposer() const;
    bool isSocial() const;
    void sanitize();
};
```

- `const std::vector<InvertebrateSpeciesProfile>& defaultInvertebrateSpeciesProfiles();`
- `std::size_t invertebrateSpeciesIndexById(const char* id);`

## `InsectEcologyConfig.hpp/.cpp`

```cpp
struct InsectEcologyConfig {
    bool enabled = false;
    uint32_t seed = 0x494E5345u;
    float resolutionMeters = 64.0f, regionSizeMeters = 512.0f;
    double timeStepYears = 1.0 / 24.0;
    float initialSimulationYears = 0.0f, simulationSpeed = 1.0f,
          runtimeTimeScale = 0.05f;
    float pollinatorDensity = 1.0f, insectPopulationScale = 1.0f,
          colonyDensity = 1.0f, soilActivityScale = 1.0f,
          decompositionScale = 1.0f, herbivoryScale = 1.0f,
          fungalActivityScale = 1.0f, mycorrhizalNetworkScale = 1.0f;
    bool movementEnabled = true, pollinationEnabled = true,
         pollinationGating = true, coloniesEnabled = true,
         soilProcessesEnabled = true, mycorrhizalEnabled = true,
         foodWebEnabled = true;
    int maxIndividuals = 1200, maxColonies = 128, maxPopulations = 2000,
        maxNetworkNodes = 1200, maxNetworkEdges = 4000;
    float flowerUpdateIntervalYears = 0.05f, soilUpdateIntervalYears = 0.10f,
          networkUpdateIntervalYears = 0.10f;
    bool hierarchicalSimulation = true;
    float detailedRadiusMeters = 512.0f, cohortRadiusMeters = 1536.0f,
          detailCenterX = 0.0f, detailCenterZ = 0.0f;
    int renderQuality = 1;
    float nearLodDistanceMeters = 40.0f, farLodDistanceMeters = 180.0f;
    int maxRenderBodies = 600;
    float climateResponse = 1.0f, climateTemperatureOffsetC = 0.0f,
          climatePrecipitationScale = 1.0f, climateMoistureScale = 1.0f,
          climateDroughtStress = 0.0f;
    uint32_t enabledSpeciesMask = 0xFFFFFFFFu;
    std::array<float, 32> speciesPopulationScale;
    InsectEcologyConfig();
    void sanitize();
    double effectiveTimeStepYears() const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
```

## PODs

- `InsectIndividual`, `InsectColony`, `InsectPopulation`, `SoilBiotaCell`,
  `MycorrhizalNetworkNode`, `MycorrhizalNetworkEdge`, `InsectEnvironmentSample`,
  `InsectSample`, `InsectInspection`, `InsectMetrics`, `InsectRenderItem`,
  `InsectDisturbanceRecord`, `InsectProgress`, `InsectCheckpoint` — fields
  documented in their headers.

## `InsectRenderSnapshot.hpp/.cpp`

```cpp
class InsectRenderSnapshot {
public:
    bool valid() const;
    uint64_t revision() const;
    uint32_t seed() const;
    double worldTimeYears() const;
    const BoundingBox& bounds() const;
    float regionSizeMeters() const;
    int regionCols() const, regionRows() const;
    float nearLodDistanceMeters() const, farLodDistanceMeters() const;
    int renderQuality() const, maxRenderBodies() const;
    const std::vector<InsectRenderItem>& items() const;
    const std::vector<uint32_t>& enabledSpecies() const;
    std::size_t memoryBytes() const;
};
```

## `InsectEcologyWorld.hpp/.cpp`

```cpp
class InsectEcologyWorld : public WildlifeInsectFoodProvider {
public:
    InsectEcologyWorld();
    ~InsectEcologyWorld() override;
    InsectEcologyWorld(InsectEcologyWorld&&) noexcept;
    InsectEcologyWorld& operator=(InsectEcologyWorld&&) noexcept;
    bool initialize(const InsectEcologyConfig& config,
                    std::shared_ptr<const EnvironmentalField> environment,
                    const SurfaceFormationField* surfaceFormation = nullptr,
                    EcologicalWorld* ecology = nullptr,
                    std::vector<InvertebrateSpeciesProfile> profiles =
                        defaultInvertebrateSpeciesProfiles());
    bool valid() const;
    const InsectEcologyConfig& config() const;
    const BoundingBox& bounds() const;
    const std::string& worldId() const;
    std::string regionId() const;
    std::string regionId(int col, int row) const;
    std::string regionIdAt(float x, float z) const;
    int regionCols() const, regionRows() const;
    int regionIndexAt(float x, float z) const;
    float regionSizeMeters() const, waterLevelMeters() const;
    const std::vector<InvertebrateSpeciesProfile>& profiles() const;
    const InvertebrateSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;
    double currentTimeYears() const;
    int currentStep() const;
    double effectiveTimeStepYears() const;
    uint64_t stateRevision() const;
    bool step();
    bool simulateYears(float years, const std::atomic<bool>* cancel = nullptr,
                       const std::function<void(const InsectProgress&)>& progress = {});
    void pause(); void resume(); bool paused() const; bool cancelled() const;
    const std::string& lastError() const;
    bool reset();
    bool replay(const std::atomic<bool>* cancel = nullptr,
                const std::function<void(const InsectProgress&)>& progress = {});
    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    std::vector<std::string> checkpointNames() const;
    const std::vector<InsectCheckpoint>& checkpoints() const;
    const std::vector<InsectIndividual>& individuals() const;
    const std::vector<InsectColony>& colonies() const;
    const std::vector<InsectPopulation>& populations() const;
    const std::vector<SoilBiotaCell>& soilCells() const;
    const std::vector<MycorrhizalNetworkNode>& networkNodes() const;
    const std::vector<MycorrhizalNetworkEdge>& networkEdges() const;
    const std::vector<InsectDisturbanceRecord>& disturbanceHistory() const;
    std::size_t individualCount() const, colonyCount() const,
                populationCount() const, totalInsectPopulation() const;
    float totalBiomassKg() const;
    float pollinatorActivity() const, pollinationSuccess() const,
          soilOrganismActivity() const, mycorrhizalConnectivity() const;
    bool sample(float x, float z, InsectSample& out) const;
    bool inspectNearest(float x, float z, float maxDistanceMeters,
                        InsectInspection& out) const;
    bool inspectIndividual(uint64_t id, InsectInspection& out) const;
    bool inspectColony(uint64_t id, InsectInspection& out) const;
    float flowerAvailabilityAt(float x, float z) const;
    float pollinationServiceAt(float x, float z) const;
    float soilOrganicCarbonAt(float x, float z) const;
    bool applyDisturbance(const EcologicalDisturbanceEvent& event);
    void setClimateForcing(float temperatureOffsetC, float precipitationScale,
                           float moistureScale, float extraDroughtStress = 0.0f);
    float climateTemperatureOffsetC() const, climatePrecipitationScale() const,
          climateMoistureScale() const, climateDroughtStress() const;
    InvertebrateRepresentation representationAt(float x, float z) const;
    InvertebrateRepresentation representationAtRegion(int regionIndex) const;
    bool setRegionRepresentation(int regionIndex,
                                 InvertebrateRepresentation representation);
    void setDetailFocus(glm::vec2 center, float detailedRadiusMeters,
                        float cohortRadiusMeters);
    bool setRegionLoaded(int regionIndex, bool loaded);
    InsectMetrics computeMetrics() const;
    void clearMetricsCache() const;
    std::size_t metricsCacheHits() const;
    std::shared_ptr<const InsectRenderSnapshot> createRenderSnapshot() const;
    std::string serialize() const;
    bool deserialize(const std::string& json,
                     std::shared_ptr<const EnvironmentalField> environment,
                     const SurfaceFormationField* surfaceFormation = nullptr,
                     EcologicalWorld* ecology = nullptr,
                     std::vector<InvertebrateSpeciesProfile> profiles = {});
    std::size_t memoryBytes() const;
    float availableInsectBiomassKg(float x, float z,
                                   const std::string& wildlifeSpeciesId) const override;
    float consumeInsectBiomassKg(float x, float z,
                                 const std::string& wildlifeSpeciesId,
                                 float demandKg) override;
};
```

## `InsectDebugMap.hpp/.cpp`

```cpp
class InsectDebugMap {
public:
    static bool render(const InsectEcologyWorld& world,
                       InsectDebugChannel channel, int resolution,
                       std::vector<uint32_t>& rgbaPixels);
};
```

Resolution clamped `[8, 1024]`; pixels are packed `0xAABBGGRR` opaque alpha.
CPU preview only; no GPU resource.

## Integration signatures

- `EcosystemSpeciesProfile` adds `EcosystemPollinationStrategy
  pollinationStrategy`, `floweringSeasonStart/End`,
  `flowerNectarProduction`, `flowerPollenProduction`, `flowerAttractiveness`,
  `flowerSizeMeters`, `fruitProduction`, `pollinationDependence`, `flowerColor`,
  `hasFlowers()` and sanitize clamping.
- `EcologicalWorld`: `applyInvertebrateImpact()`, `pollinationRequired()`,
  `setPollinationRequired()`, `speciesBiomassAt()`, `pollinationServiceAt()`,
  `applyPollinationService()`, `soilOrganicCarbonAt()`; `EcologicalSample`
  adds `soilOrganicCarbonKg`/`pollinationService`.
- `WildlifeWorld::setInsectFoodProvider(WildlifeInsectFoodProvider*)`;
  `WildlifeInsectFoodProvider` virtual interface.
- `OpenWorldTerrainSettings::insectEcology` under
  `terrainConfiguration.insectEcology`; `WorldGenerationConfig::insectEcology`;
  `WorldGenerationData::insectEcologyWorld`/`insectRenderSnapshot`;
  `OpenWorldTerrain::insectEcologyWorld()`/`insectRenderSnapshot()`;
  `SceneContentBuilder`/`SceneDocumentScene` virtual forwarding;
  `OpenWorldTerrainWidget::setInsectEcologyWorld()/insectEcologyWorld()`;
  `MyApp::updateInsectEcologyRuntime()` and combined animal render bodies.
