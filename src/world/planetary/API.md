# `src/world/planetary/` API

Signature-level reference for the persistent lunar octree and navigable
surface layer. See [README.md](README.md) for behaviour and invariants.

## `MoonTerrainCrater.hpp`
```cpp
struct MoonTerrainCrater {
    glm::vec3 direction{0.0f, 0.0f, 1.0f};
    float radiusMeters = 1.0f;
    float depthMeters = 0.0f;
    float rimHeightMeters = 0.0f;
    float supportRadiusMeters = 1.0f;
    float cosSupport = 1.0f;
};
```

## `MoonTerrainParameters.hpp`
```cpp
class MoonTerrainParameters {
public:
    uint64_t seed = 1;
    float baseRadiusMeters = 1737400.0f;
    int largeCraterCount = 6;
    int mediumCraterCount = 24;
    int smallCraterCount = 72;
    float largeCraterMinRadiusMeters = 65000.0f;
    float largeCraterMaxRadiusMeters = 190000.0f;
    float mediumCraterMinRadiusMeters = 7000.0f;
    float mediumCraterMaxRadiusMeters = 45000.0f;
    float smallCraterMinRadiusMeters = 700.0f;
    float smallCraterMaxRadiusMeters = 5500.0f;
    float craterDepthRatio = 0.16f;
    float craterRimRatio = 0.22f;
    float craterSupportFactor = 1.8f;
    float baseReliefScale = 1.0f;
    float roughReliefScale = 1.0f;
    bool isValid(std::string* error = nullptr) const;
};
```

## `MoonTerrainSdf.hpp`
```cpp
class MoonTerrainSdf : public SignedDistanceFunction {
public:
    explicit MoonTerrainSdf(const MoonTerrainParameters& parameters = {});
    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;
    float elevationAtDirection(const glm::vec3& direction) const;
    float surfaceRadiusAtDirection(const glm::vec3& direction) const;
    glm::vec3 surfacePointAtDirection(const glm::vec3& direction) const;
    const MoonTerrainParameters& parameters() const;
    const std::vector<MoonTerrainCrater>& craters() const;
    float baseRadiusMeters() const;
    float maxReliefMeters() const;
    float minReliefMeters() const;
    float maxSlopeBound() const;
    float lipschitzFactor() const;
};
```

## `MoonTerrainRegionSdf.hpp`
```cpp
class MoonTerrainRegionSdf : public SignedDistanceFunction {
public:
    MoonTerrainRegionSdf(const SignedDistanceFunction& source,
                         const glm::vec3& center, float radiusMeters);
    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isInfinite() const override;
    bool isContained(const BoundingCube& cube) const override;
    const glm::vec3& center() const;
    float radiusMeters() const;
    bool containsPoint(const glm::vec3& p) const;
};
```

## `MoonLodTier.hpp`, `MoonLodSettings.hpp`, `MoonLodPlan.hpp`
```cpp
enum class MoonLodTier { Global = 0, Regional = 1, Local = 2, Maximum = 3 };
const char* moonLodTierName(MoonLodTier tier);

struct MoonLodSettings {
    float globalCellSizeMeters = 131072.0f;
    float regionalCellSizeMeters = 32768.0f;
    float localCellSizeMeters = 4096.0f;
    float maximumCellSizeMeters = 32.0f;
    float regionalRegionRadiusMeters = 131072.0f;
    float localRegionRadiusMeters = 16384.0f;
    float maximumRegionRadiusMeters = 1024.0f;
    float globalMaxProjectedPixels = 48.0f;
    float regionalMaxProjectedPixels = 20.0f;
    float localMaxProjectedPixels = 8.0f;
    float maximumMaxProjectedPixels = 3.0f;
    float verticalFovDegrees = 55.0f;
    float viewportHeightPixels = 720.0f;
    float tierHysteresis = 1.2f;
    bool isValid() const;
};

struct MoonLodPlan {
    MoonLodTier tier = MoonLodTier::Global;
    float targetCellSizeMeters = 131072.0f;
    glm::vec3 regionCenter{0.0f};
    float regionRadiusMeters = 0.0f;
    double altitudeMeters = 0.0;
    double projectedErrorPixels = 0.0;
    double focalLengthPixels = 0.0;
    bool refine = false;
};
```

## `MoonLodPolicy.hpp`
```cpp
class MoonLodPolicy {
public:
    static double focalLengthPixels(const MoonLodSettings& settings);
    static double cellAltitudeThresholdMeters(float cellSizeMeters,
                                              float maxProjectedPixels,
                                              const MoonLodSettings& settings);
    static MoonLodPlan evaluate(const glm::vec3& cameraMoonLocal,
                                double altitudeAboveSurfaceMeters,
                                const MoonLodSettings& settings,
                                bool hasPreviousTier = false,
                                MoonLodTier previousTier = MoonLodTier::Global);
};
```

## `MoonRefinementStats.hpp`
```cpp
struct MoonRefinementStats {
    MoonLodTier tier = MoonLodTier::Global;
    bool refined = false;
    float targetCellSizeMeters = 0.0f;
    float regionRadiusMeters = 0.0f;
    double projectedErrorPixels = 0.0;
    std::uint64_t nodesBefore = 0;
    std::uint64_t nodesAfter = 0;
    std::uint64_t structureGenerationBefore = 0;
    std::uint64_t structureGenerationAfter = 0;
    std::uint64_t reservedBytesAfter = 0;
};
```

## `MoonTerrainOctree.hpp`
```cpp
class MoonTerrainOctree {
public:
    static constexpr float kRootHalfExtentMeters = 2097152.0f;
    static constexpr float kRootLengthMeters = kRootHalfExtentMeters * 2.0f;
    static constexpr float kChunkCellSizeMeters = 262144.0f;
    static constexpr int kMaxChunkLevel = 12;
    explicit MoonTerrainOctree(const MoonTerrainParameters& parameters = {},
                               MemoryBudgetController* memoryBudget = nullptr);
    MoonTerrainOctree(const MoonTerrainParameters& parameters,
                      const MoonLodSettings& lodSettings,
                      MemoryBudgetController* memoryBudget = nullptr);
    MoonTerrainOctree(const MoonTerrainParameters& parameters,
                      const MoonLodSettings& lodSettings,
                      MemoryBudgetController* memoryBudget,
                      Octree* externalOctree);
    ~MoonTerrainOctree();
    bool initialize(std::string* error = nullptr);
    bool isInitialized() const;
    MoonRefinementStats refineForCamera(
        const glm::vec3& cameraMoonLocal,
        Octree::OctreeNodeDataHandler updateHandler = {},
        Octree::OctreeNodeDataHandler deleteHandler = {});
    MoonLodPlan evaluateLodPlan(const glm::vec3& cameraMoonLocal) const;
    Octree& octree();
    const Octree& octree() const;
    std::shared_ptr<Octree> octreeRef() const;
    bool ownsOctree() const;
    const MoonTerrainSdf& terrain() const;
    const MoonTerrainParameters& parameters() const;
    const MoonLodSettings& lodSettings() const;
    MoonLodTier currentTier() const;
    bool hasRefinedLocalRegion() const;
    glm::vec3 lastRefinementCenter() const;
    void setBodyState(const CelestialBodyState& state);
    const CelestialBodyState& bodyState() const;
    void setOrbitalPosition(const glm::dvec3& centreAstronomical);
    void setOrientation(const glm::dquat& bodyFixedToAstronomical);
    glm::dvec3 orbitalPosition() const;
    glm::dquat orientation() const;
    PlanetaryRigidTransform moonFixedToAstronomical() const;
    PlanetaryRigidTransform astronomicalToMoonFixed() const;
    glm::dvec3 astronomicalPointFromMoonLocal(const glm::dvec3& local) const;
    glm::dvec3 moonLocalPointFromAstronomical(const glm::dvec3& astro) const;
    glm::dquat astronomicalOrientationFromMoonFixed(const glm::dquat& local) const;
    float terrainDistanceAt(const glm::vec3& moonLocal) const;
    float storedSdfAt(const glm::vec3& moonLocal) const;
    bool storedSdfAndGradient(const glm::vec3& moonLocal, float& value,
                              glm::vec3& gradient) const;
    float altitudeAboveSurface(const glm::vec3& moonLocal) const;
    glm::vec3 surfacePointForDirection(const glm::vec3& direction) const;
    glm::vec3 surfacePointForGeodetic(const PlanetaryGeodeticCoordinate& coordinate) const;
    PlanetaryGeodeticCoordinate geodeticForDirection(const glm::vec3& direction,
                                                     double elevation = 0.0) const;
    std::uint64_t nodeCount() const;
    OctreeMemoryStats memoryStats() const;
    std::uint64_t structureGeneration() const;
    std::string worldId() const;
    std::uint64_t worldIdHash() const;
};
```

## `MoonQuiescenceGate.hpp`
```cpp
class MoonQuiescenceGate final : public ChunkExternalConsumerGate {
public:
    bool acknowledgeQuiescent(const ChunkKey& key, std::uint64_t generation,
                              std::string* reason) override;
    bool residencyTransitionsBlocked(
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal = nullptr) const override;
    void setTransitionsAllowed(bool allowed);
    bool transitionsAllowed() const;
    void setQuiescent(bool quiescent);
    bool quiescent() const;
    std::uint64_t acknowledgedCount() const;
};
```

## `MoonChunkResidency.hpp`
```cpp
class MoonChunkResidency {
public:
    MoonChunkResidency(MoonTerrainOctree& moon, std::string storeRoot,
                       const ChunkResidencyConfig& config = {},
                       MemoryBudgetController* memoryBudget = nullptr);
    ~MoonChunkResidency();
    ChunkResult init(std::string* error = nullptr);
    bool initialized() const;
    void shutdown();
    const std::string& storeRoot() const;
    const ChunkStoreManifest& manifest() const;
    MoonTerrainOctree& moon();
    const MoonTerrainOctree& moon() const;
    ChunkStore& store();
    const ChunkStore& store() const;
    ChunkResidencyManager& manager();
    const ChunkResidencyManager& manager() const;
    MoonQuiescenceGate& gate();
    const ChunkResidencyConfig& config() const;
    ChunkKey keyForCell(const glm::vec3& cubeMin, std::uint32_t chunkLevel) const;
    ChunkKey keyForChunkAtPoint(const glm::vec3& moonLocal,
                                std::uint32_t chunkLevel) const;
    bool chunkBounds(const ChunkKey& key, glm::vec3& cubeMin,
                     float& cubeLength) const;
    std::vector<ChunkKey> discoverSurfaceChunks(
        const glm::vec3& cameraMoonLocal, std::uint32_t chunkLevel,
        std::size_t maxCount) const;
    std::vector<ChunkKey> registerNearbyChunks(
        const glm::vec3& cameraMoonLocal, std::uint32_t chunkLevel,
        std::size_t maxCount, std::size_t* outNewlyRegistered = nullptr);
    ChunkResult updateCamera(const glm::vec3& cameraMoonLocal,
                             float pageInDistanceMeters,
                             float pageOutDistanceMeters,
                             std::uint32_t maxPageInPerUpdate = 2,
                             std::uint32_t maxPageOutPerUpdate = 2);
    ChunkResult requestSave(const ChunkKey& key,
                            ChunkPriority priority = ChunkPriority::Normal);
    ChunkResult requestPageIn(const ChunkKey& key,
                              ChunkPriority priority = ChunkPriority::Normal,
                              std::uint64_t* outTicket = nullptr);
    ChunkResult requestPageOut(const ChunkKey& key,
                               std::uint64_t* outRequestId = nullptr);
    ChunkResult poll();
    ChunkResult maintenance();
    bool saveChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);
    bool pageOutChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);
    bool pageInChunkAndWait(const ChunkKey& key, int timeoutMs = 10000);
    bool record(const ChunkKey& key, ChunkResidencyRecord& out) const;
    std::vector<ChunkResidencyRecord> records() const;
    ChunkResidencyDiagnostics diagnostics() const;
    std::size_t registeredCount() const;
};
```

## `MoonToEarthJourney.hpp`
See the existing Task 01 API: `Configuration`, `moonBodyState`, `earthBodyState`,
`configureFrameSystem`, `buildTrajectory`.


## Earth global planetary representation (TASK 03)

### `EarthSurfaceClass.hpp`
```cpp
enum class EarthSurfaceClass : int {
    Ocean = 0, ShallowWater = 1, Beach = 2, Grassland = 3, Forest = 4,
    Desert = 5, MountainRock = 6, SnowIce = 7, Plateau = 8, River = 9, Lake = 10
};
inline constexpr int kEarthSurfaceClassCount = 11;
inline const char* earthSurfaceClassName(EarthSurfaceClass);
inline bool earthSurfaceClassIsWater(EarthSurfaceClass);
```

### `EarthSurfaceSample.hpp`
```cpp
struct EarthSurfaceSample {
    float elevationMeters; float surfaceRadiusMeters;
    glm::vec3 surfacePoint; glm::vec3 normal;
    EarthSurfaceClass surfaceClass; bool isLand; bool isWater;
    float waterDepthMeters; float moisture;
};
```

### `EarthTerrainParameters.hpp`
```cpp
class EarthTerrainParameters {
public:
    uint64_t seed = 1; float baseRadiusMeters = 6371000.0f;
    float seaLevelMeters = 0.0f;
    float continentReliefScale = 1.0f, mountainReliefScale = 1.0f;
    float detailReliefScale = 1.0f, oceanDepthScale = 1.0f;
    int globalMapWidth = 512, globalMapHeight = 256;
    bool isValid(std::string* error = nullptr) const;
};
```

### `EarthTerrainSdf.hpp`
```cpp
class EarthTerrainSdf : public SignedDistanceFunction {
public:
    explicit EarthTerrainSdf(const EarthTerrainParameters& parameters = {});
    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;
    float elevationAtDirection(const glm::vec3& direction) const;
    float surfaceRadiusAtDirection(const glm::vec3& direction) const;
    glm::vec3 surfacePointAtDirection(const glm::vec3& direction) const;
    glm::vec3 normalAtPoint(const glm::vec3& planetFixed,
                            float stepMeters = 8.0f) const;
    glm::vec3 normalAtDirection(const glm::vec3& direction) const;
    glm::vec3 surfaceNormalAtDirection(const glm::vec3& direction) const;
    EarthSurfaceSample sampleDirection(const glm::vec3& direction,
                                       bool computeNormal = true) const;
    EarthSurfaceSample samplePoint(const glm::vec3& planetFixed) const;
    EarthSurfaceClass classifyDirection(const glm::vec3& direction) const;
    float moistureAtDirection(const glm::vec3& direction) const;
    const EarthTerrainParameters& parameters() const;
    float baseRadiusMeters() const; float seaLevelMeters() const;
    float maxReliefMeters() const; float minReliefMeters() const;
    float maxSlopeBound() const; float lipschitzFactor() const;
    bool proceduralGeography() const;
    struct ContinentBlob {
        glm::vec3 direction; float angularRadiusRad; float weight;
    };
    const std::vector<ContinentBlob>& continents() const;
};
```

### `EarthGlobalStats.hpp`
```cpp
struct EarthGlobalStats {
    int mapWidth, mapHeight; std::uint64_t texelCount;
    float minElevationMeters, maxElevationMeters, meanElevationMeters;
    float minSurfaceRadiusMeters, maxSurfaceRadiusMeters;
    float landFraction, oceanFraction;
    std::array<std::uint64_t, kEarthSurfaceClassCount> classCounts;
    bool allTexelsFinite, completeCoverage, hasLand, hasOcean;
    bool proceduralGeography, measuredData;
    double buildMilliseconds;
};
```

### `EarthGlobalRepresentation.hpp`
```cpp
class EarthGlobalRepresentation {
public:
    explicit EarthGlobalRepresentation(const EarthTerrainParameters& parameters = {});
    const EarthTerrainParameters& parameters() const;
    const EarthTerrainSdf& terrain() const;
    EarthSurfaceSample sampleDirection(const glm::vec3& direction,
                                       bool computeNormal = true) const;
    EarthSurfaceSample sampleGeodetic(double latitudeDeg, double longitudeDeg,
                                      bool computeNormal = true) const;
    const std::vector<glm::vec4>& buildGlobalMap(int width = 0, int height = 0);
    bool mapBuilt() const; int mapWidth() const; int mapHeight() const;
    const std::vector<glm::vec4>& mapPixels() const;
    const EarthGlobalStats& stats() const;
    std::uint64_t dataRevision() const;
    std::string worldId() const; std::uint64_t worldIdHash() const;
    std::uint64_t recipeHash() const;
    bool proceduralGeography() const; bool measuredData() const;
    const char* sourceDescription() const;
};
```

### `EarthPlanetaryBody.hpp`
```cpp
class EarthPlanetaryBody {
public:
    static constexpr const char* kPersistentBodyId = "earth";
    static constexpr double kDefaultSpinRateRadPerSec = 7.2921159e-5;
    EarthPlanetaryBody();
    explicit EarthPlanetaryBody(const EarthTerrainParameters& parameters);
    const char* persistentBodyId() const;
    PlanetaryBodyId bodyId() const;
    double radiusMeters() const;
    const EarthTerrainParameters& parameters() const;
    const EarthGlobalRepresentation& global() const;
    EarthGlobalRepresentation& global();
    std::string worldId() const; std::uint64_t worldIdHash() const;
    void setBodyState(const CelestialBodyState& state);
    const CelestialBodyState& bodyState() const;
    void setCentreAstronomical(const glm::dvec3& centre);
    const glm::dvec3& centreAstronomical() const;
    void setOrientation(const glm::dquat& baseBodyFixedToAstronomical);
    const glm::dquat& orientation() const;
    const glm::dquat& baseOrientation() const;
    void setRotationState(double angleRad, double rateRadPerSec);
    void setRotationAngle(double angleRad);
    void setRotationRate(double rateRadPerSec);
    void advanceRotation(double deltaSeconds);
    double rotationAngleRad() const;
    double rotationRateRadPerSec() const;
    glm::dquat orientationAtTime(double seconds) const;
    CelestialBodyState bodyStateAtTime(double seconds) const;
    PlanetaryRigidTransform planetFixedToAstronomical() const;
    PlanetaryRigidTransform astronomicalToPlanetFixed() const;
    glm::dvec3 astronomicalPointFromPlanetFixed(const glm::dvec3& fixed) const;
    glm::dvec3 planetFixedPointFromAstronomical(const glm::dvec3& astro) const;
    glm::dquat astronomicalOrientationFromPlanetFixed(const glm::dquat& fixedOrientation) const;
    glm::dquat planetFixedOrientationFromAstronomical(const glm::dquat& astroOrientation) const;
    glm::dvec3 astronomicalPointFromGeodetic(const PlanetaryGeodeticCoordinate&) const;
    PlanetaryGeodeticCoordinate geodeticFromAstronomical(const glm::dvec3&) const;
    PlanetaryGeodeticCoordinate geodeticFromPlanetFixed(const glm::dvec3&) const;
};
```

### `EarthTerrainRegionSdf.hpp`
```cpp
class EarthTerrainRegionSdf : public SignedDistanceFunction {
public:
    EarthTerrainRegionSdf(const SignedDistanceFunction& source,
                          const glm::vec3& center, float radiusMeters);
    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isInfinite() const override;
    bool isContained(const BoundingCube& cube) const override;
    const glm::vec3& center() const; float radiusMeters() const;
    bool containsPoint(const glm::vec3& p) const;
};
```

### `EarthLodTier.hpp`, `EarthLodSettings.hpp`, `EarthLodPlan.hpp`, `EarthLodPolicy.hpp`
```cpp
enum class EarthLodTier { Global = 0, Regional = 1, Local = 2, Maximum = 3 };
const char* earthLodTierName(EarthLodTier);
struct EarthLodSettings {
    float globalCellSizeMeters = 131072.0f;
    float regionalCellSizeMeters = 32768.0f;
    float localCellSizeMeters = 2048.0f;
    float maximumCellSizeMeters = 32.0f;
    float regionalRegionRadiusMeters = 131072.0f;
    float localRegionRadiusMeters = 16384.0f;
    float maximumRegionRadiusMeters = 1024.0f;
    float globalMaxProjectedPixels = 48.0f;
    float regionalMaxProjectedPixels = 20.0f;
    float localMaxProjectedPixels = 8.0f;
    float maximumMaxProjectedPixels = 3.0f;
    float verticalFovDegrees = 55.0f;
    float viewportHeightPixels = 720.0f;
    float tierHysteresis = 1.2f;
    float visibleRegionRadiusMeters = 131072.0f;
    bool isValid() const;
};
struct EarthLodPlan {
    EarthLodTier tier; float targetCellSizeMeters; glm::vec3 regionCenter;
    float regionRadiusMeters; double altitudeMeters; double projectedErrorPixels;
    double focalLengthPixels; bool refine;
};
class EarthLodPolicy {
public:
    static double focalLengthPixels(const EarthLodSettings&);
    static double cellAltitudeThresholdMeters(float cellSizeMeters,
        float maxProjectedPixels, const EarthLodSettings&);
    static EarthLodPlan evaluate(const glm::vec3& cameraEarthLocal,
        double altitudeAboveSurfaceMeters, const EarthLodSettings&,
        bool hasPreviousTier = false,
        EarthLodTier previousTier = EarthLodTier::Global);
};
```

### `EarthRefinementPlanner.hpp` / `EarthRefinementRegion.hpp` / `EarthRefinementStats.hpp`
```cpp
enum class EarthRefinementPriority {
    CurrentVicinity = 0, PredictedTrajectory = 1, VisibleRegion = 2,
    SeamNeighborhood = 3
};
const char* earthRefinementPriorityName(EarthRefinementPriority);
struct EarthRefinementRegion {
    EarthRefinementPriority priority; EarthLodTier tier;
    glm::vec3 direction; glm::vec3 centerPlanetFixed;
    float regionRadiusMeters; float targetCellSizeMeters;
    double altitudeMeters; double projectedErrorPixels; double score;
};
struct EarthRefinementStats {
    EarthLodTier tier; bool refined; float targetCellSizeMeters;
    float regionRadiusMeters; double projectedErrorPixels;
    int regionsRequested; int regionsRefined;
    EarthRefinementPriority highestPriority;
    std::uint64_t nodesBefore, nodesAfter, surfaceNodesBefore, surfaceNodesAfter;
    std::uint64_t structureGenerationBefore, structureGenerationAfter;
    std::uint64_t reservedBytesAfter;
};
class EarthRefinementPlanner {
public:
    struct Request {
        glm::dvec3 cameraPlanetFixed; glm::dvec3 cameraLookDirectionPlanetFixed;
        std::vector<glm::dvec3> predictedCameraPlanetFixed;
        int maxRegions = 8;
        bool includeVisibleRegion = true;
        bool includeSeamNeighborhoods = true;
    };
    static EarthLodPlan evaluateCameraPlan(const glm::dvec3& cameraPlanetFixed,
        const EarthTerrainSdf&, const EarthLodSettings&,
        bool hasPreviousTier = false,
        EarthLodTier previousTier = EarthLodTier::Global);
    static std::vector<EarthRefinementRegion> buildRegions(
        const Request&, const EarthTerrainSdf&, const EarthLodSettings&,
        bool hasPreviousTier = false,
        EarthLodTier previousTier = EarthLodTier::Global);
    static void sortByPriority(std::vector<EarthRefinementRegion>&);
    static const char* priorityName(EarthRefinementPriority);
};
```

### `EarthTerrainOctree.hpp`
```cpp
class EarthTerrainOctree {
public:
    static constexpr float kRootHalfExtentMeters = 8388608.0f;
    static constexpr float kRootLengthMeters = 16777216.0f;
    static constexpr float kChunkCellSizeMeters = 524288.0f;
    static constexpr int kMaxChunkLevel = 16;
    explicit EarthTerrainOctree(const EarthTerrainParameters& parameters = {},
        MemoryBudgetController* memoryBudget = nullptr);
    EarthTerrainOctree(const EarthTerrainParameters&,
        const EarthLodSettings&, MemoryBudgetController* = nullptr);
    EarthTerrainOctree(const EarthTerrainParameters&, const EarthLodSettings&,
        MemoryBudgetController*, Octree* externalOctree);
    ~EarthTerrainOctree();
    bool initialize(std::string* error = nullptr);
    bool isInitialized() const;
    EarthLodPlan evaluateLodPlan(const glm::vec3& cameraEarthLocal) const;
    std::vector<EarthRefinementRegion> planRefinement(
        const EarthRefinementPlanner::Request& request) const;
    EarthRefinementStats refineForCamera(const glm::vec3& cameraEarthLocal,
        Octree::OctreeNodeDataHandler = {}, Octree::OctreeNodeDataHandler = {},
        std::span<const glm::vec3> predictedCameraEarthLocal = {});
    bool refineRegion(const EarthRefinementRegion&,
        Octree::OctreeNodeDataHandler = {}, Octree::OctreeNodeDataHandler = {});
    Octree& octree(); const Octree& octree() const;
    std::shared_ptr<Octree> octreeRef() const; bool ownsOctree() const;
    const EarthTerrainSdf& terrain() const;
    const EarthTerrainParameters& parameters() const;
    const EarthLodSettings& lodSettings() const;
    EarthLodTier currentTier() const;
    const EarthRefinementStats& lastRefinementStats() const;
    bool hasRefinedTerrain() const;
    void setBodyState(const CelestialBodyState&);
    const CelestialBodyState& bodyState() const;
    void setOrbitalPosition(const glm::dvec3&);
    void setOrientation(const glm::dquat&);
    glm::dvec3 orbitalPosition() const; glm::dquat orientation() const;
    PlanetaryRigidTransform planetFixedToAstronomical() const;
    PlanetaryRigidTransform astronomicalToPlanetFixed() const;
    glm::dvec3 astronomicalPointFromPlanetFixed(const glm::dvec3&) const;
    glm::dvec3 planetFixedPointFromAstronomical(const glm::dvec3&) const;
    glm::dquat astronomicalOrientationFromPlanetFixed(const glm::dquat&) const;
    float terrainDistanceAt(const glm::vec3&) const;
    float storedSdfAt(const glm::vec3&) const;
    bool storedSdfAndGradient(const glm::vec3&, float&, glm::vec3&) const;
    float altitudeAboveSurface(const glm::vec3&) const;
    glm::vec3 surfacePointForDirection(const glm::vec3&) const;
    glm::vec3 surfacePointForGeodetic(const PlanetaryGeodeticCoordinate&) const;
    PlanetaryGeodeticCoordinate geodeticForDirection(const glm::vec3&,
        double elevation = 0.0) const;
    std::uint64_t nodeCount() const; std::uint64_t surfaceNodeCount() const;
    std::uint64_t chunkNodeCount() const; OctreeMemoryStats memoryStats() const;
    std::uint64_t structureGeneration() const;
    std::string worldId() const; std::uint64_t worldIdHash() const;
};
```

### `EarthQuiescenceGate.hpp` / `EarthChunkResidency.hpp`
```cpp
class EarthQuiescenceGate final : public ChunkExternalConsumerGate {
public:
    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t, std::string*) override;
    bool residencyTransitionsBlocked(std::string*,
        ChunkPageOutRefusalReason* = nullptr) const override;
    void setTransitionsAllowed(bool); bool transitionsAllowed() const;
    void setQuiescent(bool); bool quiescent() const;
    std::uint64_t acknowledgedCount() const;
};
class EarthChunkResidency {
public:
    EarthChunkResidency(EarthTerrainOctree& earth, std::string storeRoot,
        const ChunkResidencyConfig& = {}, MemoryBudgetController* = nullptr);
    ~EarthChunkResidency();
    ChunkResult init(std::string* error = nullptr);
    bool initialized() const; void shutdown();
    const std::string& storeRoot() const;
    const ChunkStoreManifest& manifest() const;
    EarthTerrainOctree& earth(); const EarthTerrainOctree& earth() const;
    ChunkStore& store(); const ChunkStore& store() const;
    ChunkResidencyManager& manager(); const ChunkResidencyManager& manager() const;
    EarthQuiescenceGate& gate(); const ChunkResidencyConfig& config() const;
    ChunkKey keyForCell(const glm::vec3& cubeMin, std::uint32_t chunkLevel) const;
    ChunkKey keyForChunkAtPoint(const glm::vec3& earthLocal,
                                std::uint32_t chunkLevel) const;
    bool chunkBounds(const ChunkKey&, glm::vec3& cubeMin, float& cubeLength) const;
    std::vector<ChunkKey> discoverSurfaceChunks(const glm::vec3& cameraEarthLocal,
        std::uint32_t chunkLevel, std::size_t maxCount) const;
    std::vector<ChunkKey> registerNearbyChunks(const glm::vec3& cameraEarthLocal,
        std::uint32_t chunkLevel, std::size_t maxCount,
        std::size_t* outNewlyRegistered = nullptr);
    std::vector<ChunkKey> registerPredictedTrajectoryChunks(
        const PlanetaryCameraTrajectory&, const PlanetaryFrameSystem&,
        double startTimeSeconds, double horizonSeconds, int sampleCount,
        std::uint32_t chunkLevel, std::size_t maxCount,
        std::size_t* outNewRegistrations = nullptr);
    std::vector<ChunkKey> registerPredictedChunks(
        const std::vector<glm::vec3>& predictedEarthLocal,
        std::uint32_t chunkLevel, std::size_t maxCount,
        std::size_t* outNewRegistrations = nullptr);
    ChunkResult updateCamera(const glm::vec3& cameraEarthLocal,
        float pageInDistanceMeters, float pageOutDistanceMeters,
        std::uint32_t maxPageInPerUpdate = 2,
        std::uint32_t maxPageOutPerUpdate = 2,
        const std::vector<glm::vec3>& predictedEarthLocal = {});
    ChunkResult requestSave(const ChunkKey&,
        ChunkPriority priority = ChunkPriority::Normal);
    ChunkResult requestPageIn(const ChunkKey&,
        ChunkPriority priority = ChunkPriority::Normal,
        std::uint64_t* outTicket = nullptr);
    ChunkResult requestPageOut(const ChunkKey&, std::uint64_t* outRequestId = nullptr);
    ChunkResult poll(); ChunkResult maintenance();
    bool saveChunkAndWait(const ChunkKey&, int timeoutMs = 10000);
    bool pageOutChunkAndWait(const ChunkKey&, int timeoutMs = 10000);
    bool pageInChunkAndWait(const ChunkKey&, int timeoutMs = 10000);
    bool record(const ChunkKey&, ChunkResidencyRecord& out) const;
    std::vector<ChunkResidencyRecord> records() const;
    ChunkResidencyDiagnostics diagnostics() const;
    std::size_t registeredCount() const;
};
```

## Earth atmosphere, clouds and weather (TASK 04)

```cpp
enum class EarthWeatherState : int {
    Clear = 0, ThinClouds = 1, DenseClouds = 2, Storm = 3,
    RainBearing = 4, Haze = 5, SunriseSunset = 6, Night = 7, Count = 8
};
const char* earthWeatherStateName(EarthWeatherState state);
const char* earthWeatherStateSlug(EarthWeatherState state);
bool earthWeatherStateFromString(const char* text, EarthWeatherState& out);

struct EarthWeatherProfile {
    float cloudCoverageScale = 1.0f; float cloudDensityScale = 1.0f;
    float cloudAltitudeOffsetMeters = 0.0f; float hazeScale = 1.0f;
    float storminess = 0.0f; float precipitation = 0.0f;
    float sunIntensityScale = 1.0f; glm::vec3 sunTint{1.0f};
    float ambientScale = 1.0f; float windScale = 1.0f;
};
EarthWeatherProfile earthWeatherProfile(EarthWeatherState state);
EarthWeatherProfile lerpEarthWeatherProfile(const EarthWeatherProfile& a,
                                            const EarthWeatherProfile& b, float t);
EarthWeatherProfile evaluateEarthWeatherProfile(float stateCoordinate);

struct EarthAtmosphereOverrides {
    float atmosphereDensityScale = 1.0f; float visibilityKm = -1.0f;
    float cloudCoverageScale = 1.0f; float cloudAltitudeOffsetMeters = 0.0f;
    float cloudDensityScale = 1.0f; float weatherState = -1.0f;
};

struct EarthCloudLayerParameters {
    bool enabled = false; float baseAltitudeMeters = 2000.0f;
    float thicknessMeters = 400.0f; float coverage = 0.45f; float density = 1.0f;
    float scale = 0.00045f; float windMultiplier = 1.0f;
    float verticalDevelopment = 0.45f; float edgeErosion = 0.45f;
    float internalVariation = 0.55f; float extinctionPerMeter = 0.018f;
};

struct EarthAtmosphereFrame { /* planet radius/top, scale heights, ozone,
    rayleighCoefficient/mieCoefficient/ozoneCoefficient/hazeCoefficient,
    mieAnisotropy, multipleScattering, skyExposure, sunColor/sunIntensity,
    cloudsEnabled, cloudTimeSeconds/timeScale, windResponse, densityScale,
    exposure, detail/shadow/ambient/silver/sunForward/multi-scatter/attenuation
    controls, cloudTint, layers[3], dynamics, weatherState, weatherProfile,
    deterministic step/octave budgets, parameterHash */ };

struct EarthAtmosphereBuildInputs {
    const AtmosphereSettings* atmosphere = nullptr;
    const CloudSettings* clouds = nullptr;
    const CloudDynamicsSettings* dynamics = nullptr;
    EarthAtmosphereOverrides overrides{};
    glm::vec3 sunColor{1.0f}; float sunIntensity = 1.0f;
    float ambientStrength = 0.08f; float timeSeconds = 0.0f;
    double planetRadiusMeters = 0.0; bool cloudsEnabled = true;
};
EarthAtmosphereFrame buildEarthAtmosphereFrame(const EarthAtmosphereBuildInputs&);

class EarthAtmosphereModel {
public:
    struct Medium { double planetRadiusMeters, topAltitudeMeters,
        scaleHeightRayleigh, scaleHeightMie, ozoneCenterMeters,
        ozoneHalfWidthMeters; glm::dvec3 betaRayleigh, betaMie, betaOzone,
        betaHaze; double mieAnisotropy, multipleScattering, skyExposure,
        atmosphereDensityScale, visibilityKm, cloudAtmosphereAttenuation; };
    struct RaySegment { bool hitsGround; double groundT; bool hitsAtmosphere;
        double enterT, exitT, pathLength; };
    static Medium buildMedium(const AtmosphereSettings& settings,
        float densityScale = 1.0f, float visibilityKmOverride = -1.0f,
        float hazeScale = 1.0f, double planetRadiusMeters = 6371000.0);
    static bool intersectSphere(const glm::dvec3& origin,
        const glm::dvec3& direction, double radius, double& tNear, double& tFar);
    static RaySegment raySegment(const glm::dvec3& origin,
        const glm::dvec3& direction, const Medium& medium);
    static double rayleighDensity(double altitudeMeters, const Medium&);
    static double mieDensity(double altitudeMeters, const Medium&);
    static double ozoneDensity(double altitudeMeters, const Medium&);
    static glm::dvec3 extinctionAtAltitude(double altitudeMeters, const Medium&);
    static double rayleighPhase(double cosTheta);
    static double miePhase(double cosTheta, double g);
    static glm::dvec3 opticalDepthSegment(const glm::dvec3& origin,
        const glm::dvec3& direction, double tStart, double tEnd,
        const Medium&, int steps);
    static glm::dvec3 opticalDepth(const glm::dvec3& origin,
        const glm::dvec3& direction, const Medium&, int steps = 32,
        double maxDistance = -1.0);
    static glm::dvec3 transmittance(const glm::dvec3& origin,
        const glm::dvec3& direction, const Medium&, int steps = 32,
        double maxDistance = -1.0);
    static glm::dvec3 sunTransmittance(const glm::dvec3& point,
        const glm::dvec3& sunDirection, const Medium&, int steps = 16);
    static glm::dvec3 scatter(const glm::dvec3& origin,
        const glm::dvec3& direction, const glm::dvec3& sunDirection,
        const glm::vec3& sunColor, double sunIntensity, const Medium&,
        int steps = 20, int sunSteps = 8, double maxDistance = -1.0);
};

class EarthCloudModel {
public:
    static glm::dvec3 directionFromLatLon(double latitudeDeg, double longitudeDeg);
    static glm::dvec2 latLonFromDirection(const glm::dvec3& direction);
    static glm::dvec3 rotateAroundY(const glm::dvec3& direction, double angleRad);
    static glm::dvec3 planetFixedFromInertialDirection(
        const glm::dvec3& inertialDirection,
        const glm::dquat& planetFixedToAstronomical);
    static double valueNoise(const glm::dvec3& p);
    static double fbm(const glm::dvec3& p, int octaves);
    static double weatherMod(const glm::dvec3& planetFixedDirection,
        const EarthAtmosphereFrame& frame);
    static double verticalProfile(const EarthCloudLayerParameters&, double height01);
    static double layerDensityAt(const glm::dvec3& pointPlanetFixed,
        int layerIndex, const EarthAtmosphereFrame& frame);
    static double densityAt(const glm::dvec3& pointPlanetFixed,
        const EarthAtmosphereFrame& frame, int* dominantLayer = nullptr);
    static double densityAtInertialPoint(const glm::dvec3& pointPlanetFixedOrigin,
        const glm::dquat& planetFixedToAstronomical,
        const EarthAtmosphereFrame& frame, int* dominantLayer = nullptr);
    static double opticalDepthAlongRay(const glm::dvec3& originPlanetFixed,
        const glm::dvec3& direction, const EarthAtmosphereFrame& frame,
        int steps = 48);
    static double transmittanceAlongRay(const glm::dvec3& originPlanetFixed,
        const glm::dvec3& direction, const EarthAtmosphereFrame& frame,
        int steps = 48);
    static double sunTransmittanceAt(const glm::dvec3& pointPlanetFixed,
        const glm::dvec3& sunDirectionPlanetFixed,
        const EarthAtmosphereFrame& frame, int steps = 4);
};
```
