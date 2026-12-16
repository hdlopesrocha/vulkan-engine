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
```

`Settings::SurfaceMappingMode` is an alias of this enum; the default and
`Settings::resetToDefaults()` value is `Triplanar`.

## `SurfaceMappingManager` — `SurfaceMappingManager.hpp`

```cpp
struct Stats {
    SurfaceMappingMode mode;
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
  (`triplanar|sdf|spline`) and `VULKAN_SURFACE_MAPPING_STATS`.
- `notifySceneRevision()` snapshots the Solid octrees and records either a
  full rebuild or the scoped dirty world AABB against the previously published
  raymarch revision.
- `update()` is the per-frame pump: clamps settings, switches modes
  immediately, consumes finished futures only when their generation, revision
  and mode match, launches background preprocessing, uploads changed mapping
  tables and reads optional GPU counters.
- `applyToUniformObject()` writes the appended mapping UBO block. While a
  non-triplanar cache is stale, all counts are zero so the shader uses the
  unchanged Triplanar path.
- `readyForCapture()` is true in Triplanar mode or once the active cache is
  ready and no build future is pending.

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
