# `mapping/` API

Public signatures for the surface texture mapping subsystem. Internal
`mapping/detail/` headers are implementation details and are not included in
this reference.

## `SurfaceMappingMode` — `types/SurfaceMappingMode.hpp`

```cpp
enum class SurfaceMappingMode : uint32_t {
    Triplanar = 0,
    SdfSurfaceFollowing = 1,
    SmoothedGeodesicSplines = 2,
};
inline constexpr const char* kSurfaceMappingModeNames[];
inline constexpr uint32_t kSurfaceMappingModeCount = 3u;
const char* surfaceMappingModeName(SurfaceMappingMode mode);
SurfaceMappingMode surfaceMappingModeFromInt(int value);
SurfaceMappingMode effectiveSurfaceMappingMode(
    SurfaceMappingMode materialMode, bool useGlobal,
    SurfaceMappingMode globalMode);
inline constexpr uint32_t surfaceMappingModeBit(SurfaceMappingMode mode);
```

`Settings::SurfaceMappingMode` is an alias of this enum; the default and
`Settings::resetToDefaults()` value is `Triplanar`, the global default for
materials whose selector inherits it. `MaterialProperties::surfaceMappingMode`
is the per-material selector (`surfaceMappingUseGlobal` follows the global
default while the material mode is Triplanar; a non-Triplanar value overrides
it). Organic and natural scene materials default to `SdfSurfaceFollowing`.

## `SurfaceMappingManager` — `SurfaceMappingManager.hpp`

```cpp
struct Stats {
    SurfaceMappingMode mode;     // global default (Settings)
    uint32_t requestedModes;     // per-material non-triplanar bitmask (SDF = 1u<<1, Spline = 1u<<2)
    uint64_t revision;
    bool building, ready, cacheValid;
    double lastGenerationMs, averageGenerationMs;
    uint64_t buildCount, discards;
    uint32_t fullBuilds, incrementalBuilds;
    bool lastBuildIncremental;
    uint64_t cpuSdfEvals;
    uint32_t activeSeeds, validSeeds, invalidSeeds, seedEdges;
    uint32_t activeCharts, validCharts, invalidCharts;
    uint32_t acceptedSeeds, rejectedSeeds;
    uint32_t acceptedCharts, rejectedCharts;
    uint64_t dataBytes, gridBytes, statsBytes, dataWords, gridCells;
    uint64_t gpuSdfEvals, gpuWalkSteps, gpuSeedCandidates, gpuWalkFailures;
    uint64_t gpuChartEvals, gpuInverseIterations, gpuInverseValid;
    uint64_t gpuValidHits, gpuInvalidHits, gpuFallbackHits;
    uint64_t gpuOverlapCandidates, gpuChartRejects, gpuTextureFetches;
    uint64_t gpuWalkStarted, gpuWalkInitFails, gpuWalkStepSdfFails;
    uint64_t gpuWalkNonfiniteFails, gpuWalkSharpFails, gpuWalkMaxWalkFails;
    uint64_t gpuWalkConvergeFails;
    bool gpuStatsEnabled;
};

SurfaceMappingManager();
~SurfaceMappingManager();
bool initialize(VulkanApp* app, Settings* settings);
void shutdown(VulkanApp* app);
void setRequestedModes(uint32_t modeMask);
void notifySceneRevision(uint64_t revision, bool fullRebuild, bool hasDirty,
                         const glm::vec3& dirtyMin, const glm::vec3& dirtyMax,
                         const std::vector<std::shared_ptr<Octree>>& solidOctrees);
void update(VulkanApp* app, const glm::vec3& cameraPos);
void applyToUniformObject(UniformObject& ubo) const;
bool buffersDirty() const;
void clearBuffersDirty();
const Buffer& dataBuffer() const;
const Buffer& gridBuffer() const;
const Buffer& statsBuffer() const;
VkDeviceSize dataBufferSize() const;
VkDeviceSize gridBufferSize() const;
VkDeviceSize statsBufferSize() const;
bool readyForCapture() const;
const Stats& stats() const;
SurfaceMappingMode mode() const;
void logStats(const char* tag) const;
```

- `initialize()` creates the persistent fallback data/grid and optional atomic
  statistics buffers, resolves `VULKAN_SURFACE_MAPPING_MODE`
  (`triplanar|sdf|spline`) and `VULKAN_SURFACE_MAPPING_STATS`. The mode env
  sets the global default; `MyApp` also switches every material to inherit it
  for the global benchmark override (while
  `VULKAN_SURFACE_MAPPING_MATERIAL_MODE` can override individual materials).
- `setRequestedModes()` sets the non-triplanar algorithm bitmask requested by
  the current material table (`surfaceMappingModeBit()`: bit 1/SDF = 2, bit
  2/Spline = 4; the Triplanar bit is ignored). Both tables can be published
  together; removing a bit republishes without that table.
- `notifySceneRevision()` snapshots the Solid octrees and records per-mode
  full/incremental dirty work against the previously published raymarch
  revision.
- `update()` is the per-frame pump: clamps settings, consumes finished futures
  only when their generation, revision and requested-mode mask match, launches
  the next requested-mode build one at a time (incremental when the cache
  revision is the incremental base and a scoped dirty box exists), republishes
  the combined seed/chart table and reads optional GPU counters.
- `applyToUniformObject()` writes the appended mapping UBO block. It reports
  the global default mode plus published seed/chart counts so materials using
  either algorithm resolve their own table; a stale/missing mode contributes
  zero counts and falls back to Triplanar.
- `readyForCapture()` is true when no non-triplanar mode is requested or once
  every requested cache is current and no build future is pending.

## `SurfaceMappingSdf` — `SurfaceMappingSdf.hpp`

```cpp
void clear();
void addOctree(std::shared_ptr<Octree> tree);
bool empty() const;
size_t size() const;
const std::vector<std::shared_ptr<Octree>>& octrees() const;
float value(const glm::vec3& p) const;
bool valueAndGradient(const glm::vec3& p, float& value,
                      glm::vec3& gradient) const;
void resetEvaluationCount() const;
uint64_t evaluationCount() const;
```

`value()` returns the union signed distance over the added layers (+infinity
outside every root or when no layer has a finite sample).
`valueAndGradient()` returns the winning layer's unnormalized gradient and
finite value. Both mirror the octree raymarch trilinear finite-corner
reconstruction.

## `SurfaceMappingGeodesic` — `SurfaceMappingGeodesic.hpp`

```cpp
struct Result {
    bool ok;
    glm::vec2 uv;
    float distance, remaining, curvature;
    int steps;
    glm::mat3 transport;
};

static glm::mat3 minimalRotation(const glm::vec3& n1, const glm::vec3& n2);
static glm::vec3 projectOntoTangent(const glm::vec3& v, const glm::vec3& n);
static glm::mat3 tangentFrame(const glm::vec3& normal, glm::vec3& e1,
                              glm::vec3& e2);
static bool projectOntoSurface(const SurfaceMappingSdf& sdf,
                               const glm::vec3& start,
                               glm::vec3& outP, glm::vec3& outNormal,
                               int maxIterations = 8,
                               float tolerance = 1.0e-3f);
static Result logMap(const SurfaceMappingSdf& sdf,
                     const glm::vec3& query, const glm::vec3& seedPos,
                     const glm::vec3& seedNormal,
                     const glm::vec3& seedE1,
                     float maxWalkDist, int integrationSteps,
                     bool curvatureAware,
                     float sharpFeatureTolerance = 0.35f,
                     float minWalkDistance = 0.05f);
```

`minimalRotation()` implements Rodrigues parallel transport with an antipodal
180-degree fallback. `logMap()` walks from `query` toward `seedPos` under a
bounded curvature-aware step, projects each step back to the SDF zero set and
returns the local log-map coordinate in the seed frame, geodesic distance,
parallel transport matrix and step/curvature diagnostics.

## GPU layout constants — `SurfaceMappingGpuLayout.hpp`

```cpp
namespace surface_mapping {
inline constexpr uint32_t kDataBinding = 42;
inline constexpr uint32_t kGridBinding = 43;
inline constexpr uint32_t kStatsBinding = 44;
inline constexpr uint32_t kMaxSeeds = 1024;
inline constexpr uint32_t kSeedWords = 11;
inline constexpr uint32_t kMaxSeedConnections = 8;
inline constexpr uint32_t kMaxCharts = 1024;
inline constexpr uint32_t kChartHeaderWords = 5;
inline constexpr uint32_t kChartCellWords = 16;
inline constexpr uint32_t kMaxRadialCurves = 32;
inline constexpr uint32_t kMaxRadialSteps = 16;
inline constexpr uint32_t kMaxGridCells = 262144;
inline constexpr uint32_t kEmptyGridSlot = 0xFFFFFFFFu;
inline constexpr const char* kMappingDataBufferName;
inline constexpr const char* kMappingGridBufferName;
inline constexpr const char* kMappingStatsBufferName;
}
```

Keep these values in sync with
`shaders/includes/SurfaceMapping.glsl` and the appended fields of
[`../vulkan/ubo/UniformObject.hpp`](../vulkan/ubo/UniformObject.hpp).
