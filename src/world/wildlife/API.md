# `src/world/wildlife/` API

Ground-query boundary/adapters: see [`ground/API.md`](ground/API.md).
Pose/contact solve: see [`pose/API.md`](pose/API.md).

All types live in the global namespace (no project namespaces). Simulation is
CPU-only and renderer-independent.

## Enums

- `enum class WildlifeSpeciesCategory : uint8_t { Herbivore, Carnivore, Omnivore, Insectivore, Bird, SmallMammal, LargeMammal, ReptileAmphibian, Count }`
- `enum class WildlifeDietClass : uint8_t { Herbivore, Carnivore, Omnivore, Insectivore, Scavenger, Count }`
- `enum class WildlifeActivityPattern : uint8_t { Diurnal, Nocturnal, Crepuscular, Cathemeral, Count }`
- `enum class WildlifeSocialStructure : uint8_t { Solitary, Pair, Herd, Flock, Pack, Colony, Count }`
- `enum class WildlifeBehavior : uint8_t { Idle, Walking, Running, Grazing, Browsing, Hunting, Stalking, Drinking, Resting, Sleeping, FeedingOffspring, SearchingFood, SeekingShelter, Escaping, FollowingGroup, DefendingTerritory, Courtship, Mating, Migrating, Exploring, Investigating, Scavenging, Count }`
- `enum class WildlifeActivity : uint8_t { Idle, Moving, Feeding, Resting, Fleeing, Social, Reproduction, Migration, Count }`
- `enum class WildlifeDevelopmentalStage : uint8_t { Juvenile, Subadult, Adult, Senior, Count }`
- `enum class WildlifeSex : uint8_t { Unknown, Female, Male, Count }`
- `enum class WildlifeRepresentation : uint8_t { Detailed, Cohort, Statistical, Count }`
- Name helpers: `wildlifeSpeciesCategoryName`, `wildlifeDietClassName`, `wildlifeActivityPatternName`, `wildlifeSocialStructureName`, `wildlifeBehaviorName`, `wildlifeActivityName`, `wildlifeDevelopmentalStageName`, `wildlifeSexName`, `wildlifeRepresentationName`.
- `kWildlifeSpeciesCategoryCount`; `kWildlifeDebugChannelCount`.

## `WildlifePaletteSlot.hpp`

- `enum class WildlifePaletteSlot : uint32_t { Body=0, Secondary=1, Accent=2, Count=3 }`
- `constexpr uint32_t kWildlifePaletteSlotCount`; `wildlifePaletteSlotName(WildlifePaletteSlot)`.

## `WildlifeSpeciesProfile.hpp/.cpp`

```cpp
struct WildlifeSpeciesProfile {
    std::string id, commonName, scientificName;
    WildlifeSpeciesCategory category;
    WildlifeDietClass dietClass;
    WildlifeActivityPattern activityPattern;
    WildlifeSocialStructure socialStructure;
    float bodyLengthMeters, bodyHeightMeters, bodyMassKg, maxLifespanYears,
          growthRate, maturityAgeYears, gestationYears, offspringPerBirth,
          reproductionCooldownYears, reproductionEnergyThreshold,
          juvenileMortalityRate;
    float plantDiet, meatDiet, insectDiet, fruitDiet, scavengeDiet;
    float foodRequirementKgPerKgDay, waterRequirementLitersPerKgDay,
          energyPerKgFood, maxEnergy, maxHydration;
    float minTemperatureC, preferredMinTemperatureC, preferredMaxTemperatureC,
          maxTemperatureC, minPrecipitationMm, preferredMinPrecipitationMm,
          preferredMaxPrecipitationMm, maxPrecipitationMm,
          preferredMoistureMin, preferredMoistureMax,
          preferredElevationMinMeters, preferredElevationMaxMeters,
          maxSlope, minGrassCover, minShrubCover, minCanopyCover,
          shelterCoverPreference, waterProximityPreference, wetlandAffinity,
          maxWaterDepthMeters;
    bool canSwim, canClimb, canFly;
    float flightAltitudeMeters, walkSpeedMps, runSpeedMps, maxSpeedMps,
          accelerationMps2, turnRateRadPerSec, swimSpeedMps, climbSpeedMps,
          flightSpeedMps;
    float visionRangeMeters, hearingRangeMeters, smellRangeMeters,
          threatDetectionRangeMeters, foodDetectionRangeMeters,
          groupAwarenessRangeMeters, perceptionIntervalYears;
    float fleeDistanceMeters, alarmCallRangeMeters;
    int groupMinSize, groupMaxSize;
    float groupCohesion, groupSeparationMeters, groupAlignment,
          groupAlarmResponse, defenseCapability;
    std::vector<std::string> preySpeciesIds, predatorSpeciesIds;
    float baseHuntSuccess, huntingEnergyThreshold, huntingTimeoutYears,
          escapeSpeedBonus, injuryRisk;
    float homeRangeRadiusMeters, territoryRadiusMeters, dispersalDistanceMeters;
    bool migratory;
    float migrationSeasonStart, migrationSeasonEnd, migrationDistanceMeters,
          migrationStressThreshold;
    float seedDispersalAmount;
    std::string dispersedPlantSpeciesId;
    float pollinationFactor, soilDisturbanceFactor, nutrientDepositionFactor,
          rootingFactor, aquaticForageFactor, baseDensityPerSquareKm;
    bool hasWings, hasTail, hasEars, hasAntlers, hasHorns;
    uint8_t bodyMaterialStyle, secondaryMaterialStyle, accentMaterialStyle;
    glm::vec3 bodyColor, secondaryColor, accentColor;
    void sanitize();
};
```

- Visual/anatomy flags are explicit: `hasWings` controls wing geometry (folded
  if `canFly` is false), `hasTail`, `hasEars`, mutually exclusive
  `hasAntlers`/`hasHorns` (antlers win in `sanitize()`), and `canFly` is the
  separate simulation flight capability; `sanitize()` sets `hasWings=true`
  when `canFly=true` and preserves valid winged-flightless profiles. Legacy
  `*MaterialStyle` ids stay as metadata; the renderer resolves
  `bodyColor`/`secondaryColor`/`accentColor` via `WildlifePaletteSlot`.

- `const std::vector<WildlifeSpeciesProfile>& defaultWildlifeSpeciesProfiles();`
- `std::size_t wildlifeSpeciesIndexById(const char* id);`

## `anatomy/` schema and catalogue (Task 03)

See [`anatomy/API.md`](anatomy/API.md) for the complete descriptor field list.
Summary of public entry points:

```cpp
struct WildlifeSpeciesAnatomy {
    std::string id; uint32_t revision;
    // body plan: torsoParts/headParts arrays + neck chain + centerOfMass
    // head anatomy: muzzle, beak, jaw, eyes, ears, antennae, tusks, antlers, horns
    // explicit limb pairs: limbs / limbPairCount + foot descriptors
    // flight/tail/appendages: wings / wingPairCount, tail, spines, insect
    WildlifeGaitProfile gait; // Task 04 explicit gait modes/limits
    void sanitize();
    uint64_t contentHash() const;
};

const std::vector<WildlifeSpeciesAnatomy>& defaultWildlifeSpeciesAnatomies();
const WildlifeSpeciesAnatomy* defaultWildlifeSpeciesAnatomyById(const char* id);
void applyWildlifeProfileAnatomyFlags(WildlifeSpeciesAnatomy& anatomy,
                                      const WildlifeSpeciesProfile& profile);
WildlifeSpeciesAnatomy resolveWildlifeSpeciesAnatomy(
    const WildlifeSpeciesProfile& profile,
    const WildlifeSpeciesAnatomy* anatomyOverride = nullptr);
```

- Descriptor headers under `anatomy/`: `WildlifeAnatomyLimits.hpp`,
  `WildlifeBeakKind.hpp`, `WildlifeFootKind.hpp`, `WildlifeLimbPairId.hpp`,
  `WildlifeWingKind.hpp`, `WildlifeEllipsoidPart.hpp`,
  `WildlifeTaperedNode.hpp`, `WildlifeTaperedChain.hpp`,
  `WildlifeMuzzleSpec.hpp`, `WildlifeBeakSpec.hpp`, `WildlifeJawSpec.hpp`,
  `WildlifeEyeSpec.hpp`, `WildlifeEarSpec.hpp`, `WildlifeAntennaSpec.hpp`,
  `WildlifeTuskSpec.hpp`, `WildlifeAntlerTine.hpp`, `WildlifeAntlerSpec.hpp`,
  `WildlifeHornSpec.hpp`, `WildlifeFootSpec.hpp`, `WildlifeLimbPairSpec.hpp`,
  `WildlifeWingSpec.hpp`, `WildlifeTailSpec.hpp`, `WildlifeSpineSpec.hpp`,
  `WildlifeInsectBodySpec.hpp`, plus Task 04 gait headers
  `WildlifeGaitFamily.hpp`, `WildlifeGaitMode.hpp`,
  `WildlifeGaitProfile.hpp/.cpp` (`WildlifeSpeciesAnatomy::gait` embedded,
  explicit 13-species profiles, sanitize/contentHash).
- Positions/centers are normalized `(L,H,L)` anatomical coordinates; radii
  normalized `(L,H,L)` for ellipsoids and `L` for capsule radii/lengths.
  Palette slots are explicit `WildlifePaletteSlot` values; `lodMask` bits
  select near/mid/far emission; repeated features are bounded by limits.
- `resolveWildlifeSpeciesAnatomy()` selects the explicit 13-species default
  by profile id (or sanitized generic fallback for custom ids / supplied
  override), applies profile `hasEars/hasTail/hasAntlers/hasHorns/hasWings`
  flags, sanitizes and returns a value whose `contentHash()` invalidates the
  renderer pose cache on any anatomy/material/LOD edit.

## `pose/` procedural articulation and gait layer (Task 04)

See [`pose/API.md`](pose/API.md) for complete field lists. Entry points:

```cpp
struct WildlifePoseInput { /* snapshot-derived motion/pose inputs + legacy
    Task 03 rest fallback fields; static extract(animal, profile, anatomy, lod) */ };
struct WildlifeGaitSelection { /* up to 2 active mode/family/weights, idle
    weight, flight mode/weight, phaseRad/cycleFraction/speedNorm/gaitStrength */ };
class WildlifeGaitController {
    static WildlifeGaitSelection select(const WildlifePoseInput&,
                                        const WildlifeSpeciesAnatomy&);
    static float smoothstep(float, float, float);
    static float wrapPhaseFraction(float);
};
class WildlifePoseSolver {
    static WildlifeArticulatedPose solve(
        const WildlifePoseInput&, const WildlifeGaitSelection&,
        const WildlifeSpeciesAnatomy&, int lod,
        const WildlifeGroundProvider* groundProvider = nullptr,
        WildlifePoseSolveStats* stats = nullptr); // Task 05
};
struct WildlifeArticulatedPose { /* root/torso/neck/head/ear-antenna-local/
    insect/spine transforms, limb/foot/wing/tail poses, bounded joint array,
    Task 05 terrain/support summary, diagnostics + effective cacheHash() +
    findJoint(role,pair,segment,side) */ };
```
Task 05 ground contract/adapters live in `src/world/wildlife/ground/`
(`WildlifeGroundProvider`, `WildlifeGroundSample`, `WildlifeGroundStatus`,
`WildlifeGroundProviderKind`, `WildlifeHeightFunctionGroundProvider`,
`WildlifeColumnGridGroundProvider`, `WildlifeSdfOctreeGroundProvider`,
`WildlifeAnalyticTerrain`, `WildlifeTerrainPatchProvider`); see
[`ground/API.md`](ground/API.md) and [`pose/API.md`](pose/API.md).

Supporting types one per header: `WildlifeTransform`, `WildlifeJointRole`,
`WildlifeJoint`, `WildlifeFootPose`, `WildlifeLimbPose`, `WildlifeWingPose`,
`WildlifeTailPose`, `WildlifePoseLimits.hpp` (`kWildlifePoseMaxJoints=80`,
`kWildlifePoseMaxActiveModes=2`). The pose layer is Vulkan-free, deterministic,
allocation-free (bounded stack arrays) and never mutates anatomy/profile/
simulation state.

## `WildlifeConfig.hpp/.cpp`

```cpp
struct WildlifeConfig {
    bool enabled = false;
    uint32_t seed = 0x57494C44u;
    float resolutionMeters = 64.0f, regionSizeMeters = 512.0f;
    double timeStepYears = 1.0 / 12.0;
    float initialSimulationYears = 0.0f, simulationSpeed = 1.0f,
          runtimeTimeScale = 0.05f, populationDensity = 1.0f;
    int maxIndividuals = 2000, maxCohorts = 4000, maxGroups = 256;
    bool hierarchicalSimulation = true;
    float detailedRadiusMeters = 512.0f, cohortRadiusMeters = 1536.0f,
          detailCenterX = 0.0f, detailCenterZ = 0.0f;
    bool movementEnabled = true, reproductionEnabled = true,
         predatorPreyEnabled = true, migrationEnabled = true;
    float perceptionQuality = 1.0f;
    int renderQuality = 1;
    float nearLodDistanceMeters = 120.0f, farLodDistanceMeters = 600.0f;
    int maxRenderBodies = 1200;
    float climateResponse = 1.0f, climateTemperatureOffsetC = 0.0f,
          climatePrecipitationScale = 1.0f, climateMoistureScale = 1.0f,
          climateDroughtStress = 0.0f;
    uint32_t enabledSpeciesMask = 0xFFFFFFFFu;
    std::array<float, 32> speciesPopulationScale;
    WildlifeConfig();
    void sanitize();
    double effectiveTimeStepYears() const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
```

## PODs

- `WildlifeAnimal`, `WildlifeCohort`, `WildlifeGroup`, `WildlifeCarcass`,
  `WildlifeMigrationRoute`, `WildlifeEnvironmentSample`, `WildlifeSample`,
  `WildlifeInspection`, `WildlifeMetrics`, `WildlifeRenderAnimal`,
  `WildlifeDisturbanceRecord`, `WildlifeProgress`, `WildlifeCheckpoint` — fields
  documented in their headers (individual/cohort/group/carcass/route state,
  environment/sample/inspection/metrics/render readouts and progress/checkpoint
  records).

## `WildlifeSpatialGrid.hpp/.cpp`

```cpp
class WildlifeSpatialGrid {
public:
    void build(const std::vector<glm::vec2>& positions,
               const BoundingBox& bounds, float cellSizeMeters);
    void clear();
    void query(float x, float z, float radiusMeters,
               std::vector<std::uint32_t>& outIndices) const;
    std::size_t cellCount() const;
    float cellSize() const;
    std::size_t itemCount() const;
};
```

## `WildlifeRenderSnapshot.hpp/.cpp`

```cpp
class WildlifeRenderSnapshot {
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
    const std::vector<WildlifeRenderAnimal>& animals() const;
    const std::vector<uint32_t>& enabledSpecies() const;
    std::size_t memoryBytes() const;

    // Diagnostic-only capture factory (isolated baseline evidence): builds a
    // valid immutable snapshot from explicit renderer animals without a
    // WildlifeWorld. Never called by simulation/population code.
    static WildlifeRenderSnapshot createDiagnostic(
        std::vector<WildlifeRenderAnimal> animals,
        int renderQuality, float nearLodDistanceMeters,
        float farLodDistanceMeters, int maxRenderBodies);
};
```

## `WildlifeWorld.hpp/.cpp`

```cpp
class WildlifeWorld {
public:
    WildlifeWorld();
    ~WildlifeWorld();
    WildlifeWorld(WildlifeWorld&&) noexcept;
    WildlifeWorld& operator=(WildlifeWorld&&) noexcept;
    WildlifeWorld(const WildlifeWorld&) = delete;
    WildlifeWorld& operator=(const WildlifeWorld&) = delete;

    bool initialize(const WildlifeConfig& config,
                    std::shared_ptr<const EnvironmentalField> environment,
                    const SurfaceFormationField* surfaceFormation = nullptr,
                    EcologicalWorld* ecology = nullptr,
                    std::vector<WildlifeSpeciesProfile> profiles =
                        defaultWildlifeSpeciesProfiles());
    bool valid() const;
    const WildlifeConfig& config() const;
    const BoundingBox& bounds() const;
    const std::string& worldId() const;
    std::string regionId() const;
    std::string regionId(int col, int row) const;
    std::string regionIdAt(float x, float z) const;
    int regionCols() const, regionRows() const;
    int regionIndexAt(float x, float z) const;
    float regionSizeMeters() const, waterLevelMeters() const;
    const std::vector<WildlifeSpeciesProfile>& profiles() const;
    const WildlifeSpeciesProfile* profileAt(std::size_t index) const;
    bool profileEnabled(std::size_t index) const;
    std::size_t enabledProfileCount() const;

    // Independent renderer growth scale (cube-root mass ratio relative to
    // species adult reference mass; 1.0 at reference, finite positive at
    // numerical bounds [kMinRenderScale, kMaxRenderScale]).
    static constexpr float kMinRenderScale = 1.0e-3f;
    static constexpr float kMaxRenderScale = 16.0f;
    static float renderScaleForMass(float bodyMassKg,
                                    float adultReferenceMassKg);

    double currentTimeYears() const;
    int currentStep() const;
    double effectiveTimeStepYears() const;
    uint64_t stateRevision() const;
    bool step();
    bool simulateYears(float years,
                       const std::atomic<bool>* cancel = nullptr,
                       const std::function<void(const WildlifeProgress&)>& progress = {});
    void pause();
    void resume();
    bool paused() const, cancelled() const;
    const std::string& lastError() const;
    bool reset();
    bool replay(const std::atomic<bool>* cancel = nullptr,
                const std::function<void(const WildlifeProgress&)>& progress = {});
    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    std::vector<std::string> checkpointNames() const;
    const std::vector<WildlifeCheckpoint>& checkpoints() const;

    const std::vector<WildlifeAnimal>& animals() const;
    const std::vector<WildlifeCohort>& cohorts() const;
    const std::vector<WildlifeGroup>& groups() const;
    const std::vector<WildlifeCarcass>& carcasses() const;
    const std::vector<WildlifeMigrationRoute>& migrationRoutes() const;
    const std::vector<WildlifeDisturbanceRecord>& disturbanceHistory() const;
    std::size_t individualCount() const, cohortCount() const, groupCount() const,
                carcassCount() const, totalPopulation() const;
    float totalBiomassKg() const, meanHealth() const, meanEnergy() const;

    bool sample(float x, float z, WildlifeSample& out) const;
    bool nearestAnimal(float x, float z, float maxDistanceMeters,
                       WildlifeAnimal& out) const;
    bool inspectAnimal(uint64_t animalId, WildlifeInspection& out) const;
    bool inspectNearestAnimal(float x, float z, float maxDistanceMeters,
                              WildlifeInspection& out) const;

    bool applyDisturbance(const EcologicalDisturbanceEvent& event);
    void setClimateForcing(float temperatureOffsetC, float precipitationScale,
                           float moistureScale, float extraDroughtStress = 0.0f);
    float climateTemperatureOffsetC() const;
    float climatePrecipitationScale() const;
    float climateMoistureScale() const;
    float climateDroughtStress() const;

    WildlifeRepresentation representationAt(float x, float z) const;
    WildlifeRepresentation representationAtRegion(int regionIndex) const;
    bool setRegionRepresentation(int regionIndex, WildlifeRepresentation representation);
    void setDetailFocus(glm::vec2 center, float detailedRadiusMeters,
                        float cohortRadiusMeters);
    bool setRegionLoaded(int regionIndex, bool loaded);

    WildlifeMetrics computeMetrics() const;
    WildlifeMetrics computeMetricsInRegion(float minX, float minZ,
                                           float maxX, float maxZ) const;
    void clearMetricsCache() const;
    std::size_t metricsCacheHits() const;

    std::shared_ptr<const WildlifeRenderSnapshot> createRenderSnapshot() const;
    std::string serialize() const;
    bool deserialize(const std::string& json,
                     std::shared_ptr<const EnvironmentalField> environment,
                     const SurfaceFormationField* surfaceFormation = nullptr,
                     EcologicalWorld* ecology = nullptr,
                     std::vector<WildlifeSpeciesProfile> profiles = {});
    std::size_t memoryBytes() const;
};
```

## `WildlifeDebugMap.hpp/.cpp`

```cpp
class WildlifeDebugMap {
public:
    static bool render(const WildlifeWorld& world, WildlifeDebugChannel channel,
                       int resolution, std::vector<std::uint32_t>& rgbaPixels);
};
```


## Phase 16 additions

```cpp
class WildlifeInsectFoodProvider {
public:
    virtual ~WildlifeInsectFoodProvider() = default;
    virtual float availableInsectBiomassKg(float x, float z,
        const std::string& wildlifeSpeciesId) const = 0;
    virtual float consumeInsectBiomassKg(float x, float z,
        const std::string& wildlifeSpeciesId, float demandKg) = 0;
};
```
- `void WildlifeWorld::setInsectFoodProvider(WildlifeInsectFoodProvider* provider);`
  Optional provider for bounded insect/scavenger diet transfer; null preserves
  exact Phase 15 behavior.
