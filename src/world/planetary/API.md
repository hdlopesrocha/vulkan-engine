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
