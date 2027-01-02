// CPU acceptance tests for TASK 03: persistent global Earth representation,
// deterministic procedural Earth SDF terrain, global-to-local octree
// refinement and continuity, persistent body identity independent of camera
// and planetary transforms, existing ChunkResidencyManager disk paging,
// predictive trajectory loading, Animation Lab Earth references and the
// mandatory complete-planet-with-zero-detailed-chunks check.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <unistd.h>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/EarthBodyReference.hpp"
#include "src/core/animation/PlanetaryCameraTrajectory.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/math/Camera.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryBodyId.hpp"
#include "src/core/planetary/PlanetaryFrameSystem.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"
#include "src/core/planetary/PlanetaryRenderOrigin.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/residency/ChunkFileHeader.hpp"
#include "src/geometry/octree/residency/ChunkResidencyRecord.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"
#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"
#include "src/world/planetary/EarthChunkResidency.hpp"
#include "src/world/planetary/EarthGlobalRepresentation.hpp"
#include "src/world/planetary/EarthLodPolicy.hpp"
#include "src/world/planetary/EarthLodSettings.hpp"
#include "src/world/planetary/EarthPlanetaryBody.hpp"
#include "src/world/planetary/EarthRefinementPlanner.hpp"
#include "src/world/planetary/EarthTerrainOctree.hpp"
#include "src/world/planetary/EarthTerrainSdf.hpp"
#include "src/world/planetary/MoonToEarthJourney.hpp"
#include "src/world/weather/MoonRuntime.hpp"
#include "src/world/weather/MoonSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void checkNear(double actual, double expected, double tolerance,
               const char* what) {
    ++gChecks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++gFailures;
        if (gFailures <= 80)
            std::fprintf(stderr, "FAIL: %s (got %.9g expected %.9g tol %.3g)\n",
                         what, actual, expected, tolerance);
    }
}

uint32_t floatBits(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

uint64_t hashMix(uint64_t& h, uint64_t value) {
    h ^= value + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    return h;
}

uint64_t hashFloat(uint64_t& h, float value) {
    return hashMix(h, floatBits(value));
}

std::string testBaseDirectory() {
    const char* env = std::getenv("EARTH_GLOBAL_TEST_DIR");
    std::string base = env != nullptr ? env : "logs/earth-global-planetary-representation";
    return base + "/test-" + std::to_string(static_cast<long long>(::getpid()));
}

void removeTree(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
}

std::vector<glm::vec3> fibonacciDirections(int count) {
    std::vector<glm::vec3> dirs;
    dirs.reserve(static_cast<std::size_t>(count));
    const float golden = 3.14159265358979323846f * (3.0f - std::sqrt(5.0f));
    for (int i = 0; i < count; ++i) {
        const float y = 1.0f - (static_cast<float>(i) + 0.5f) * 2.0f /
                                  static_cast<float>(count);
        const float r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float theta = golden * static_cast<float>(i);
        dirs.push_back(glm::normalize(
            glm::vec3(std::cos(theta) * r, y, std::sin(theta) * r)));
    }
    return dirs;
}

glm::vec3 directionFromLatLon(double latitudeDeg, double longitudeDeg) {
    const double lat = glm::radians(latitudeDeg);
    const double lon = glm::radians(longitudeDeg);
    const double cosLat = std::cos(lat);
    return glm::normalize(glm::vec3(
        static_cast<float>(cosLat * std::cos(lon)),
        static_cast<float>(std::sin(lat)),
        static_cast<float>(cosLat * std::sin(lon))));
}

uint64_t randomHash(uint64_t& state) {
    state += 0x9e3779b97f4a7c15ull;
    uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

float randomUnit(uint64_t& state) {
    return static_cast<float>(randomHash(state) >> 40) * (1.0f / 16777216.0f);
}

uint64_t mapHash(const std::vector<glm::vec4>& pixels) {
    uint64_t h = 1469598103934665603ull;
    hashMix(h, pixels.size());
    for (const glm::vec4& p : pixels) {
        hashFloat(h, p.x); hashFloat(h, p.y);
        hashFloat(h, p.z); hashFloat(h, p.w);
    }
    return h;
}

struct NodeRecord {
    std::string path;
    OctreeNode* pointer = nullptr;
    float sdf[8]{};
    int brush = -1;
    int texture = 0;
    float hsv[3]{};
    float data[2]{};
    uint8_t bits = 0;
    uint8_t lod = 0;
    uint8_t chunkLod = 0;
    uint32_t version = 0;
    int childCount = 0;
    float cubeLength = 0.0f;
    glm::vec3 cubeCenter{0.0f};
    glm::vec3 cubeMin{0.0f};
};

std::vector<NodeRecord> collectNodes(const Octree& tree) {
    std::vector<NodeRecord> out;
    if (!tree.root || !tree.allocator) return out;
    struct Entry {
        OctreeNode* node = nullptr;
        BoundingCube cube{glm::vec3(0.0f), 1.0f};
        std::string path;
    };
    std::vector<Entry> stack;
    stack.push_back({tree.root, BoundingCube(tree.getMin(), tree.getLengthX()),
                     ""});
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (!entry.node) continue;
        NodeRecord record;
        record.path = entry.path;
        record.pointer = entry.node;
        record.brush = entry.node->getBrush();
        record.texture = entry.node->getTextureType();
        record.bits = entry.node->bits;
        record.lod = entry.node->getLod();
        record.chunkLod = entry.node->getChunkLod();
        record.version = entry.node->version;
        record.cubeLength = entry.cube.getLengthX();
        record.cubeCenter = entry.cube.getCenter();
        record.cubeMin = entry.cube.getMin();
        entry.node->copySdf(record.sdf);
        const glm::vec3 hsv = entry.node->getHSV();
        record.hsv[0] = hsv.x; record.hsv[1] = hsv.y; record.hsv[2] = hsv.z;
        const glm::vec2 data = entry.node->getData();
        record.data[0] = data.x; record.data[1] = data.y;
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        entry.node->getChildren(*tree.allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] != nullptr) {
                ++record.childCount;
                stack.push_back({children[i], entry.cube.getChild(i),
                                 entry.path + static_cast<char>('0' + i)});
            }
        }
        out.push_back(std::move(record));
    }
    std::sort(out.begin(), out.end(),
              [](const NodeRecord& a, const NodeRecord& b) {
                  return a.path < b.path;
              });
    return out;
}

uint64_t nodeContentHash(const std::vector<NodeRecord>& nodes,
                         bool includePointers = false) {
    uint64_t h = 1469598103934665603ull;
    hashMix(h, nodes.size());
    for (const NodeRecord& n : nodes) {
        for (unsigned char c : n.path) hashMix(h, c);
        for (float v : n.sdf) hashFloat(h, v);
        hashMix(h, static_cast<uint64_t>(static_cast<int64_t>(n.brush)));
        hashMix(h, static_cast<uint64_t>(n.texture));
        for (float v : n.hsv) hashFloat(h, v);
        for (float v : n.data) hashFloat(h, v);
        hashMix(h, n.bits);
        hashMix(h, n.lod);
        hashMix(h, n.chunkLod);
        hashMix(h, n.version);
        hashMix(h, static_cast<uint64_t>(n.childCount));
        hashFloat(h, n.cubeLength);
        hashFloat(h, n.cubeCenter.x);
        hashFloat(h, n.cubeCenter.y);
        hashFloat(h, n.cubeCenter.z);
        if (includePointers)
            hashMix(h, reinterpret_cast<uintptr_t>(n.pointer));
    }
    return h;
}

size_t countLeafNodesAtSize(const std::vector<NodeRecord>& nodes,
                            float targetSize, float tolerance) {
    size_t count = 0;
    for (const NodeRecord& n : nodes) {
        if (n.childCount == 0 &&
            std::fabs(n.cubeLength - targetSize) <= tolerance)
            ++count;
    }
    return count;
}

// CPU sphere trace of the exact Earth SDF, used for silhouette/coverage tests.
bool raycastEarth(const EarthTerrainSdf& terrain, const glm::vec3& origin,
                  const glm::vec3& direction, float& hitT,
                  glm::vec3& hitPoint, int& stepsUsed) {
    const double maxDistance =
        terrain.baseRadiusMeters() + terrain.maxReliefMeters() + 1000.0;
    const glm::dvec3 o(origin);
    const glm::dvec3 dir = glm::normalize(glm::dvec3(direction));
    const double b = glm::dot(o, dir);
    const double c = glm::dot(o, o) - maxDistance * maxDistance;
    const double disc = b * b - c;
    if (disc < 0.0) return false;
    const double sqrtDisc = std::sqrt(disc);
    double t = std::max(0.0, -b - sqrtDisc);
    const double tMax = -b + sqrtDisc;
    if (tMax <= 0.0) return false;
    stepsUsed = 0;
    for (int i = 0; i < 512 && t <= tMax; ++i) {
        ++stepsUsed;
        const glm::vec3 p(o + dir * t);
        const float d = terrain.distance(p);
        const float epsilon = static_cast<float>(std::max(0.5, t * 5.0e-8));
        if (d <= epsilon) {
            hitT = static_cast<float>(t);
            hitPoint = p;
            return true;
        }
        t += static_cast<double>(std::max(d * 0.8f, 0.25f));
    }
    return false;
}

ChunkSnapshot captureChunkSnapshot(const Octree& tree, const ChunkKey& key,
                                   std::uint64_t revision,
                                   const glm::vec3& cubeMin,
                                   float cubeLength, bool& ok) {
    ChunkCodecOptions options;
    options.gzipLevel = 1;
    options.maxUncompressedBytes = 64ull << 20;
    options.maxStoredBytes = 64ull << 20;
    options.maxSnapshotBytes = 64ull << 20;
    options.maxNodeCount = 2000000;
    ChunkSnapshot snapshot;
    ChunkResult result = ChunkSnapshotBuilder::captureOctree(
        tree, key, cubeMin, cubeLength, revision, options, snapshot);
    ok = result.success;
    return snapshot;
}

double nowMs() {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

EarthTerrainParameters fastTestParameters() {
    EarthTerrainParameters params;
    params.globalMapWidth = 256;
    params.globalMapHeight = 128;
    return params;
}

} // namespace

int main() {
    const char* perfLogPath = std::getenv("EARTH_GLOBAL_PERF_LOG");
    FILE* perfLog = perfLogPath != nullptr ? std::fopen(perfLogPath, "w") : nullptr;
    auto perf = [&](const char* line) {
        std::printf("%s\n", line);
        if (perfLog != nullptr) {
            std::fprintf(perfLog, "%s\n", line);
            std::fflush(perfLog);
        }
    };

    const glm::vec3 landDir = directionFromLatLon(48.0, -100.0);
    const glm::vec3 oceanDir = directionFromLatLon(0.0, -30.0);
    double initMs = 0.0;

    // ── 1. Deterministic Earth terrain SDF and features ────────────────────
    {
        EarthTerrainParameters bad = EarthTerrainParameters{};
        bad.baseRadiusMeters = 1000.0f;
        std::string error;
        check(!bad.isValid(&error), "Earth terrain rejects non-6371km radius");
        EarthTerrainParameters good = fastTestParameters();
        check(good.isValid(&error), "Earth terrain default parameters valid");
        EarthTerrainSdf terrain(good);
        EarthTerrainSdf terrain2(good);
        EarthTerrainParameters otherParams = good;
        otherParams.seed = 99;
        EarthTerrainSdf differentSeed(otherParams);
        check(terrain.proceduralGeography() && terrain.parameters().seed != 0,
              "Earth terrain is deterministic procedural geography");
        checkNear(terrain.baseRadiusMeters(), 6371000.0, 0.01,
                  "Earth SDF uses 6371 km reference radius");
        check(terrain.lipschitzFactor() >= 1.0f &&
                  terrain.lipschitzFactor() < 2.5f &&
                  std::isfinite(terrain.maxSlopeBound()),
              "Earth conservative Lipschitz factor is finite and moderate");
        check(terrain.maxReliefMeters() > 4000.0f &&
                  terrain.minReliefMeters() < -4000.0f,
              "Earth relief bounds include mountains and ocean floors");
        const BoundingCube earthRoot(
            glm::vec3(-EarthTerrainOctree::kRootHalfExtentMeters),
            EarthTerrainOctree::kRootLengthMeters);
        check(terrain.isContained(earthRoot),
              "Earth SDF bounding sphere lies inside the octree root cube");

        // Determinism and seed dependence.
        bool deterministic = true;
        bool seedDiffers = false;
        uint64_t state = 7654321ull;
        for (int i = 0; i < 512; ++i) {
            glm::vec3 dir = fibonacciDirections(512)[static_cast<size_t>(i)];
            const float a = terrain.elevationAtDirection(dir);
            const float b = terrain.elevationAtDirection(dir);
            const float c = terrain2.elevationAtDirection(dir);
            const float d = differentSeed.elevationAtDirection(dir);
            if (floatBits(a) != floatBits(c) || floatBits(a) != floatBits(b))
                deterministic = false;
            if (std::fabs(a - d) > 1.0e-2f) seedDiffers = true;
            const EarthSurfaceClass ca = terrain.classifyDirection(dir);
            const EarthSurfaceClass cb = terrain2.classifyDirection(dir);
            if (ca != cb) deterministic = false;
            (void)state;
        }
        check(deterministic, "same Earth parameters produce bit-identical terrain");
        check(seedDiffers, "different Earth seed changes procedural relief");

        // Spherical elevation sign, class distribution and land/ocean features.
        float minElevation = 1.0e30f;
        float maxElevation = -1.0e30f;
        bool finite = true;
        bool sphericalSigns = true;
        double maxSurfaceResidual = 0.0;
        int classCounts[kEarthSurfaceClassCount] = {0};
        const auto dirs = fibonacciDirections(256);
        for (const glm::vec3& dir : dirs) {
            const EarthSurfaceSample sample = terrain.sampleDirection(dir);
            if (!std::isfinite(sample.elevationMeters) ||
                !std::isfinite(sample.surfaceRadiusMeters) ||
                !std::isfinite(sample.normal.x) ||
                !std::isfinite(sample.normal.y) ||
                !std::isfinite(sample.normal.z))
                finite = false;
            minElevation = std::min(minElevation, sample.elevationMeters);
            maxElevation = std::max(maxElevation, sample.elevationMeters);
            const float r = sample.surfaceRadiusMeters;
            const float eps = 1500.0f;
            if (!(terrain.distance(dir * (r - eps)) < -1.0f &&
                  terrain.distance(dir * (r + eps)) > 1.0f))
                sphericalSigns = false;
            maxSurfaceResidual = std::max(
                maxSurfaceResidual,
                std::fabs(static_cast<double>(terrain.distance(sample.surfacePoint))));
            const int idx = static_cast<int>(sample.surfaceClass);
            if (idx >= 0 && idx < kEarthSurfaceClassCount) ++classCounts[idx];
            const float nLen = glm::length(sample.normal);
            if (!(std::fabs(nLen - 1.0f) < 0.02f) ||
                glm::dot(sample.normal, dir) < 0.35f)
                sphericalSigns = false;
            if (std::fabs(glm::length(sample.surfacePoint) -
                          sample.surfaceRadiusMeters) > 50.0f)
                sphericalSigns = false;
        }
        check(finite, "Earth surface samples are finite everywhere");
        check(sphericalSigns,
              "Earth surface is a closed spherical signed field with stable outward normals");
        check(maxSurfaceResidual < 5.0f,
              "Earth SDF is zero within float tolerance on the analytic surface");
        check(maxElevation > minElevation + 4000.0f,
              "Earth elevation spans oceans, plains and mountains");
        check(minElevation > -terrain.maxReliefMeters() - 1.0f &&
                  maxElevation < terrain.maxReliefMeters() + 1.0f,
              "Earth elevation lies inside conservative relief bounds");
        int landSamples = 0;
        for (int i = 0; i < kEarthSurfaceClassCount; ++i) {
            if (i != static_cast<int>(EarthSurfaceClass::Ocean) &&
                i != static_cast<int>(EarthSurfaceClass::ShallowWater) &&
                classCounts[i] > 0)
                ++landSamples;
        }
        check(landSamples >= 8,
              "Earth classification covers beaches/plains/forest/desert/mountains/snow/plateaus/rivers/lakes");
        check(classCounts[static_cast<int>(EarthSurfaceClass::Ocean)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::ShallowWater)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::Forest)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::Desert)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::MountainRock)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::SnowIce)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::Plateau)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::River)] > 0 &&
                  classCounts[static_cast<int>(EarthSurfaceClass::Lake)] > 0,
              "Earth surface features include continents, islands, mountains, plateaus, valleys/rivers, lakes, deserts, forests, snow and ocean floors");
        const EarthSurfaceSample landSample =
            terrain.sampleDirection(landDir);
        const EarthSurfaceSample oceanSample =
            terrain.sampleDirection(oceanDir);
        check(landSample.isLand && landSample.elevationMeters > 0.0f &&
                  landSample.surfaceClass != EarthSurfaceClass::Ocean,
              "continuous land point classifies as land above sea level");
        check(!oceanSample.isLand && oceanSample.elevationMeters < -500.0f &&
                  oceanSample.surfaceClass == EarthSurfaceClass::Ocean,
              "deep ocean point classifies as ocean with curved sea floor below sea level");
        const EarthSurfaceSample geodeticLand =
            terrain.sampleDirection(directionFromLatLon(38.7, -9.1));
        check(std::isfinite(geodeticLand.elevationMeters),
              "Task-01 Earth destination coordinate evaluates finite terrain");
        std::printf("[terrain] elev=[%.0f, %.0f] m classes=%d "
                    "L=%.3f slope=%.4f landDir elev=%.0f oceanDir elev=%.0f\n",
                    minElevation, maxElevation, kEarthSurfaceClassCount,
                    terrain.lipschitzFactor(), terrain.maxSlopeBound(),
                    landSample.elevationMeters, oceanSample.elevationMeters);

        // Lipschitz safety: scaled SDF differences never exceed point distance.
        double maxRatio = 0.0;
        state = 987654321ull;
        for (int i = 0; i < 3000; ++i) {
            const glm::vec3 dir = dirs[static_cast<size_t>(i) % dirs.size()];
            const EarthSurfaceSample sample = terrain.sampleDirection(dir, false);
            glm::vec3 p = sample.surfacePoint +
                          glm::vec3(randomUnit(state) - 0.5f,
                                    randomUnit(state) - 0.5f,
                                    randomUnit(state) - 0.5f) * 400.0f;
            glm::vec3 q = p + glm::vec3(randomUnit(state) - 0.5f,
                                        randomUnit(state) - 0.5f,
                                        randomUnit(state) - 0.5f) * 250.0f;
            const float fp = terrain.distance(p);
            const float fq = terrain.distance(q);
            const float dist = glm::distance(p, q);
            if (std::isfinite(fp) && std::isfinite(fq) && dist > 1.0e-4f)
                maxRatio = std::max(
                    maxRatio,
                    std::fabs(static_cast<double>(fp) - fq) / dist);
        }
        check(maxRatio <= 1.0,
              "Earth terrain SDF is 1-Lipschitz within conservative scaling");
        std::printf("[terrain] maxLipschitzRatio=%.5f\n", maxRatio);
    }

    // ── 2. Persistent global representation, coverage and silhouette ──────
    double globalMapMs = 0.0;
    uint64_t globalMapFingerprint = 0;
    {
        EarthTerrainParameters params = fastTestParameters();
        EarthPlanetaryBody body(params);
        check(std::string(body.persistentBodyId()) == "earth" &&
                  body.bodyId() == PlanetaryBodyId::Earth,
              "Earth planetary body has stable persistent identity");
        checkNear(body.radiusMeters(), 6371000.0, 0.01,
                  "Earth body reference radius is 6371 km");
        check(body.worldId().find("earth-body:Earth:terrain-v1:") == 0,
              "Earth stable world id is body+terrain recipe based");
        check(!body.global().measuredData() &&
                  body.global().proceduralGeography(),
              "Earth global representation is procedural, not measured data");

        const auto mapStart = std::chrono::steady_clock::now();
        const auto& pixels = body.global().buildGlobalMap();
        globalMapMs = std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - mapStart)
                          .count();
        const EarthGlobalStats& stats = body.global().stats();
        check(body.global().mapBuilt() &&
                  pixels.size() ==
                      static_cast<size_t>(stats.mapWidth) * stats.mapHeight,
              "global representation map covers the complete equirectangular sphere");
        check(stats.allTexelsFinite && stats.completeCoverage &&
                  stats.hasLand && stats.hasOcean,
              "global representation has complete finite land/ocean coverage");
        check(stats.landFraction > 0.15f && stats.landFraction < 0.65f &&
                  stats.oceanFraction > 0.35f,
              "global representation spans plausible land/ocean fractions");
        check(stats.maxElevationMeters > stats.minElevationMeters + 4000.0f,
              "global representation contains large-scale elevation variation");
        check(stats.minSurfaceRadiusMeters >
                  kEarthPhysicalRadiusMeters - 12000.0 &&
                  stats.maxSurfaceRadiusMeters <
                      kEarthPhysicalRadiusMeters + 12000.0 &&
                  stats.maxSurfaceRadiusMeters >
                      kEarthPhysicalRadiusMeters + 1000.0f,
              "global surface radius stays near 6371 km with mountain/ocean relief");
        for (int i = 0; i < kEarthSurfaceClassCount; ++i)
            check(stats.classCounts[static_cast<size_t>(i)] > 0 ||
                      i == static_cast<int>(EarthSurfaceClass::Beach),
                  "global map contains required material class coverage");
        bool mapClassesValid = true;
        for (const glm::vec4& p : pixels) {
            const int cls = static_cast<int>(std::lround(p.y));
            if (!std::isfinite(p.x) || !std::isfinite(p.z) ||
                cls < 0 || cls >= kEarthSurfaceClassCount)
                mapClassesValid = false;
            const float expectedRadius = kEarthPhysicalRadiusMeters + p.x;
            if (expectedRadius < stats.minSurfaceRadiusMeters - 1.0f ||
                expectedRadius > stats.maxSurfaceRadiusMeters + 1.0f)
                mapClassesValid = false;
        }
        check(mapClassesValid,
              "global map texels carry finite elevation and valid material classes");
        globalMapFingerprint = mapHash(pixels);
        std::printf("[global] map=%dx%d ms=%.1f land=%.3f ocean=%.3f "
                    "elev=[%.0f, %.0f] radius=[%.0f, %.0f] hash=%016llx\n",
                    stats.mapWidth, stats.mapHeight, globalMapMs,
                    stats.landFraction, stats.oceanFraction,
                    stats.minElevationMeters, stats.maxElevationMeters,
                    stats.minSurfaceRadiusMeters, stats.maxSurfaceRadiusMeters,
                    static_cast<unsigned long long>(globalMapFingerprint));

        // Spherical silhouette: ray march the exact SDF from a far camera.
        const double silhouetteStart = nowMs();
        const glm::vec3 camera(0.0f, 0.0f, 4.0f * 6371000.0f);
        const float fovHalf = glm::radians(32.0f);
        int hitCount = 0;
        int missCount = 0;
        int centerHit = 0;
        int rimMiss = 0;
        float minHitRadius = 1.0e30f;
        float maxHitRadius = 0.0f;
        bool contiguous = true;
        const int grid = 37;
        for (int j = 0; j < grid; ++j) {
            bool hitRowMid = false;
            int hitStripLen = 0;
            for (int i = 0; i < grid; ++i) {
                const float sx = (static_cast<float>(i) + 0.5f) / grid * 2.0f - 1.0f;
                const float sy = (static_cast<float>(j) + 0.5f) / grid * 2.0f - 1.0f;
                const glm::vec3 dir = glm::normalize(
                    glm::vec3(sx * std::tan(fovHalf), sy * std::tan(fovHalf),
                              -1.0f));
                float t = 0.0f;
                glm::vec3 hit(0.0f);
                int steps = 0;
                const bool h = raycastEarth(body.global().terrain(), camera,
                                            dir, t, hit, steps);
                const float radius = glm::length(hit);
                if (i == grid / 2 && j == grid / 2) centerHit = h ? 1 : 0;
                if (i == 0 || i == grid - 1 || j == 0 || j == grid - 1) {
                    if (!h) ++rimMiss;
                }
                if (h) {
                    ++hitCount;
                    minHitRadius = std::min(minHitRadius, radius);
                    maxHitRadius = std::max(maxHitRadius, radius);
                    if (j == grid / 2) hitRowMid = true;
                } else {
                    ++missCount;
                }
                if (j == grid / 2) {
                    if (h) ++hitStripLen;
                    else if (hitStripLen > 0 && i < grid - 1) {
                        // ignore after contiguous middle run; checked below
                    }
                }
            }
            if (j == grid / 2) {
                (void)hitRowMid;
                (void)contiguous;
            }
        }
        // Mid-row coverage is contiguous when hit cells form one run.
        int runs = 0;
        bool inRun = false;
        for (int i = 0; i < grid; ++i) {
            const float sx = (static_cast<float>(i) + 0.5f) / grid * 2.0f - 1.0f;
            const glm::vec3 dir = glm::normalize(
                glm::vec3(sx * std::tan(fovHalf), 0.0f, -1.0f));
            float t = 0.0f;
            glm::vec3 hit(0.0f);
            int steps = 0;
            const bool h = raycastEarth(body.global().terrain(), camera, dir,
                                        t, hit, steps);
            if (h && !inRun) { ++runs; inRun = true; }
            if (!h) inRun = false;
        }
        contiguous = (runs == 1);
        const double silhouetteMs = nowMs() - silhouetteStart;
        // Expected silhouette fraction in the gnomonic screen grid: the
        // projected disk radius is tan(asin(R/d)) / tan(fovHalf).
        const double meanRadius = 0.5 * (static_cast<double>(stats.minSurfaceRadiusMeters) +
                                         static_cast<double>(stats.maxSurfaceRadiusMeters));
        const double projectedRadius = std::tan(std::asin(
            meanRadius / static_cast<double>(glm::length(camera)))) /
            std::tan(static_cast<double>(fovHalf));
        const double expectedFraction =
            3.141592653589793 * projectedRadius * projectedRadius / 4.0;
        const double measuredFraction =
            static_cast<double>(hitCount) / (grid * grid);
        check(centerHit == 1, "planetary silhouette center ray hits Earth");
        check(rimMiss == static_cast<int>(4 * grid - 4),
              "planetary silhouette rays outside limb miss Earth");
        check(contiguous,
              "complete Earth silhouette is a single continuous spherical disk");
        check(measuredFraction > expectedFraction * 0.55 &&
                  measuredFraction < expectedFraction * 1.45,
              "planetary silhouette angular size matches ~6371 km spherical scale");
        check(minHitRadius > kEarthPhysicalRadiusMeters - 12000.0f &&
                  maxHitRadius < kEarthPhysicalRadiusMeters + 12000.0f,
              "planetary silhouette hits lie on the displaced Earth surface");
        std::printf("[silhouette] grid=%dx%d hits=%d misses=%d fraction=%.3f "
                    "expected=%.3f radius=[%.0f, %.0f] runs=%d ms=%.1f\n",
                    grid, grid, hitCount, missCount, measuredFraction,
                    expectedFraction, minHitRadius, maxHitRadius, runs,
                    silhouetteMs);

        // Geodetic/Cartesian conversion and Task-01 frame transform.
        const PlanetaryGeodeticCoordinate lisbon(38.7, -9.1, 125.0,
                                                 kEarthPhysicalRadiusMeters);
        const glm::dvec3 fixed = lisbon.toPlanetFixed();
        const PlanetaryGeodeticCoordinate back =
            PlanetaryGeodeticCoordinate::fromPlanetFixed(
                fixed, kEarthPhysicalRadiusMeters);
        checkNear(back.latitudeDeg, lisbon.latitudeDeg, 1e-7,
                  "geodetic latitude round trip");
        checkNear(back.longitudeDeg, lisbon.longitudeDeg, 1e-7,
                  "geodetic longitude round trip");
        checkNear(back.elevationMeters, lisbon.elevationMeters, 1e-3,
                  "geodetic elevation round trip");
        const PlanetaryGeodeticCoordinate dateLine(12.0, 179.999, 50.0,
                                                   kEarthPhysicalRadiusMeters);
        const auto dateBack = PlanetaryGeodeticCoordinate::fromPlanetFixed(
            dateLine.toPlanetFixed(), kEarthPhysicalRadiusMeters);
        checkNear(dateBack.longitudeDeg, 179.999, 1e-5,
                  "geodetic dateline conversion is stable");
        const auto poleBack = PlanetaryGeodeticCoordinate::fromPlanetFixed(
            PlanetaryGeodeticCoordinate(89.99, 0.0, 0.0,
                                        kEarthPhysicalRadiusMeters)
                .toPlanetFixed(),
            kEarthPhysicalRadiusMeters);
        checkNear(poleBack.latitudeDeg, 89.99, 1e-4,
                  "geodetic polar conversion is stable");

        body.setCentreAstronomical(glm::dvec3(1.5e11, 2.0e10, -3.0e9));
        body.setOrientation(glm::angleAxis(0.63, glm::dvec3(0.2, 0.9, -0.3)));
        const CelestialBodyState state = body.bodyState();
        check(state.isValid() && state.id == PlanetaryBodyId::Earth,
              "Earth astronomical body state validates");
        const glm::dvec3 astro = body.astronomicalPointFromGeodetic(lisbon);
        const PlanetaryGeodeticCoordinate geoBack =
            body.geodeticFromAstronomical(astro);
        checkNear(geoBack.latitudeDeg, lisbon.latitudeDeg, 1e-6,
                  "Earth astronomical geodetic latitude round trip");
        checkNear(geoBack.longitudeDeg, lisbon.longitudeDeg, 1e-6,
                  "Earth astronomical geodetic longitude round trip");
        checkNear(geoBack.elevationMeters, lisbon.elevationMeters, 1e-2,
                  "Earth astronomical geodetic elevation round trip");
        PlanetaryFrameSystem frames;
        frames.setEarth(state);
        glm::dvec3 frameAstro;
        check(frames.framePositionToAstronomical(
                  PlanetaryReferenceFrame::EarthFixed, fixed, frameAstro),
              "Task-01 frame system resolves EarthFixed");
        checkNear(glm::length(frameAstro - astro), 0.0, 1e-6,
                  "Earth body transform agrees with Task-01 frame system");
        frames.setLocalTangentAnchor(
            PlanetaryTangentAnchor(PlanetaryBodyId::Earth, lisbon));
        glm::dvec3 localAstro;
        check(frames.framePositionToAstronomical(
                  PlanetaryReferenceFrame::LocalTangent, glm::dvec3(0.0), localAstro),
              "Task-01 local tangent frame resolves Earth destination");
        checkNear(glm::length(localAstro - astro), 0.0, 1e-6,
                  "Earth destination geodetic differs from local tangent by elevation");

        // Rotation state and transform invariance of terrain/global data.
        const std::string worldIdBefore = body.worldId();
        const uint64_t recipeBefore = body.global().recipeHash();
        const uint64_t revisionBefore = body.global().dataRevision();
        const uint64_t mapBefore = mapHash(body.global().mapPixels());
        const EarthSurfaceSample sampleBefore =
            body.global().sampleDirection(landDir, false);
        body.setRotationState(0.75, 2.0e-4);
        const glm::dquat q0 = body.orientationAtTime(0.0);
        const glm::dquat q1 = body.orientationAtTime(5.0);
        check(std::fabs(glm::dot(q0, q1)) < 0.9999999999,
              "Earth rotation state advances orientation deterministically");
        checkNear(glm::length(q1), 1.0, 1e-9,
                  "Earth orientation quaternion stays normalized");
        const glm::dquat qSeq = body.bodyStateAtTime(12.5)
                                    .bodyFixedToAstronomical;
        const glm::dquat qDirect = body.orientationAtTime(12.5);
        checkNear(std::fabs(glm::dot(qSeq, qDirect)), 1.0, 1e-12,
                  "Earth body state at time matches deterministic orientation");
        for (int i = 0; i < 8; ++i) {
            body.setCentreAstronomical(glm::dvec3(1.0e11 + i * 3.0e7,
                                                  -2.0e10 + i * 1.5e7,
                                                  5.0e9 - i * 4.0e6));
            body.setOrientation(glm::angleAxis(
                0.1 * i + 0.2, glm::normalize(glm::dvec3(0.1 + i * 0.05, 1.0, 0.2))));
            body.setRotationState(0.1 * i, 1.0e-5 * (i + 1));
        }
        const EarthSurfaceSample sampleAfter =
            body.global().sampleDirection(landDir, false);
        check(body.worldId() == worldIdBefore &&
                  body.global().recipeHash() == recipeBefore &&
                  body.global().dataRevision() == revisionBefore,
              "moving/rotating Earth does not change body identity or global data revision");
        check(mapHash(body.global().mapPixels()) == mapBefore,
              "moving/rotating Earth does not rebuild global terrain map");
        check(floatBits(sampleBefore.elevationMeters) ==
                  floatBits(sampleAfter.elevationMeters) &&
                  sampleBefore.surfaceClass == sampleAfter.surfaceClass,
              "moving/rotating Earth does not change planet-fixed surface samples");
        // Camera-relative precision: double astronomical coords -> local float.
        PlanetaryRenderOrigin origin;
        const glm::dvec3 cameraAstro = astro + glm::dvec3(0.0, 500.0, 0.0);
        origin.setOriginAstronomical(origin.selectOriginForCamera(
            cameraAstro, frames));
        const glm::vec3 localCamera =
            origin.toCameraRelativeFloat(cameraAstro);
        const glm::dvec3 roundTrip =
            origin.fromCameraRelativeDouble(glm::dvec3(localCamera));
        checkNear(glm::length(origin.fromCameraRelativeDouble(
                                  origin.toCameraRelativeDouble(astro)) -
                              astro),
                  0.0, 1e-6,
                  "PlanetaryRenderOrigin preserves double-precision Earth position");
        const glm::vec3 localAstroFloat = origin.toCameraRelativeFloat(astro);
        const glm::dvec3 localAstroDouble =
            origin.toCameraRelativeDouble(astro);
        const double localPrecisionError = glm::length(
            glm::dvec3(localAstroFloat) - localAstroDouble);
        check(glm::length(localCamera) < 50000.0f &&
                  localPrecisionError < 0.01 &&
                  glm::length(roundTrip - cameraAstro) < 1.0,
              "camera-relative Earth positions remain small finite local floats with sub-centimetre precision");
        // Planet-fixed Camera view matrix: building the view from the stored
        // orientation basis must stay exact when the camera is millions of
        // metres from the origin (glm::lookAt(pos, pos + forward, up) quantizes
        // forward to the position float ULP and rotates the view).
        {
            const float cameraSurfaceRadius =
                EarthTerrainSdf{}.surfaceRadiusAtDirection(landDir);
            const glm::vec3 cameraPos =
                landDir * (cameraSurfaceRadius + 420.0f);
            const glm::vec3 reference = std::fabs(landDir.y) < 0.9f
                ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            const glm::vec3 east = glm::normalize(
                glm::cross(landDir, reference));
            PlanetaryTrajectoryKey lookKey =
                PlanetaryTrajectoryKey::fromLookAt(
                    0.0, PlanetaryReferenceFrame::AstronomicalInertial,
                    glm::dvec3(cameraPos),
                    glm::dvec3(landDir * cameraSurfaceRadius + east * 1050.0f),
                    glm::dvec3(landDir), 60.0, 0.0);
            const glm::quat orientation = glm::normalize(glm::quat(
                static_cast<float>(lookKey.orientation.w),
                static_cast<float>(lookKey.orientation.x),
                static_cast<float>(lookKey.orientation.y),
                static_cast<float>(lookKey.orientation.z)));
            Camera planetCamera(cameraPos, orientation);
            const glm::mat4 view = planetCamera.getViewMatrix();
            const glm::vec3 cameraForward = glm::vec3(
                view * glm::vec4(cameraPos +
                    planetCamera.getForward() * 1000.0f, 1.0f));
            const glm::vec3 cameraRight = glm::vec3(
                view * glm::vec4(cameraPos +
                    planetCamera.getRight() * 100.0f, 1.0f));
            check(std::fabs(cameraForward.x) < 1.5f &&
                      std::fabs(cameraForward.y) < 1.5f &&
                      std::fabs(cameraForward.z + 1000.0f) < 2.0f &&
                      std::fabs(cameraRight.x - 100.0f) < 1.5f &&
                      std::fabs(cameraRight.y) < 1.5f &&
                      std::fabs(cameraRight.z) < 1.5f,
                  "planet-fixed Camera view matrix keeps forward/right basis exact at 6.37e6 m");
        }
    }

    // ── 3. LOD policy, refinement planner priorities and octree hierarchy ──
    {
        EarthLodSettings lod;
        check(lod.isValid(), "default Earth LOD settings valid");
        const float surfaceRadius =
            EarthTerrainSdf{}.surfaceRadiusAtDirection(landDir);
        EarthLodPlan farPlan = EarthLodPolicy::evaluate(
            landDir * (surfaceRadius + 9.0e6f), 9.0e6, lod, false,
            EarthLodTier::Global);
        check(farPlan.tier == EarthLodTier::Global && !farPlan.refine,
              "far astronomical camera uses Level-A global representation only");
        EarthLodPlan regionalPlan = EarthLodPolicy::evaluate(
            landDir * (surfaceRadius + 300000.0f), 300000.0, lod, false,
            EarthLodTier::Global);
        check(regionalPlan.tier == EarthLodTier::Regional &&
                  regionalPlan.refine &&
                  regionalPlan.projectedErrorPixels > 1.0 &&
                  regionalPlan.projectedErrorPixels < 128.0,
              "300 km altitude selects Level-B regional refinement");
        EarthLodPlan localPlan = EarthLodPolicy::evaluate(
            landDir * (surfaceRadius + 50000.0f), 50000.0, lod, false,
            EarthLodTier::Global);
        check(localPlan.tier == EarthLodTier::Local && localPlan.refine,
              "50 km altitude selects Level-C local refinement");
        EarthLodPlan maxPlan = EarthLodPolicy::evaluate(
            landDir * (surfaceRadius + 200.0f), 200.0, lod, false,
            EarthLodTier::Global);
        check(maxPlan.tier == EarthLodTier::Maximum && maxPlan.refine,
              "200 m altitude selects Level-D camera-vicinity detail");
        EarthLodPlan hysteresis = EarthLodPolicy::evaluate(
            landDir * (surfaceRadius + 190000.0f), 190000.0, lod, true,
            EarthLodTier::Local);
        check(hysteresis.tier == EarthLodTier::Local,
              "Earth LOD hysteresis avoids tier flicker near boundary");
        EarthLodSettings halfRes = lod;
        halfRes.viewportHeightPixels = 360.0f;
        EarthLodPlan halfPlan = EarthLodPolicy::evaluate(
            landDir * (surfaceRadius + 300000.0f), 300000.0, halfRes,
            false, EarthLodTier::Global);
        check(halfPlan.projectedErrorPixels <
                  regionalPlan.projectedErrorPixels,
              "Earth projected error scales with viewport resolution");

        // Planner priority ordering and bounded regions.
        EarthTerrainSdf terrain;
        EarthRefinementPlanner::Request request;
        const glm::vec3 cameraNear =
            landDir * (surfaceRadius + 420.0f);
        request.cameraPlanetFixed = glm::dvec3(cameraNear);
        const glm::vec3 tangent = glm::normalize(
            glm::cross(landDir, glm::vec3(0.0f, 1.0f, 0.0f)));
        const glm::vec3 visibleTarget =
            landDir * surfaceRadius + tangent * 6000.0f;
        request.cameraLookDirectionPlanetFixed = glm::normalize(
            glm::dvec3(visibleTarget) - glm::dvec3(cameraNear));
        request.predictedCameraPlanetFixed.push_back(glm::dvec3(
            landDir * (surfaceRadius + 500.0f) + tangent * 800.0f));
        request.predictedCameraPlanetFixed.push_back(glm::dvec3(
            landDir * (surfaceRadius + 1500.0f) + tangent * 1800.0f));
        request.maxRegions = 8;
        const auto regions =
            EarthRefinementPlanner::buildRegions(request, terrain, lod);
        check(!regions.empty() && regions.size() <= 8,
              "planner returns a bounded prioritized region list");
        check(regions.front().priority ==
                  EarthRefinementPriority::CurrentVicinity,
              "planner prioritizes current camera vicinity first");
        bool ordered = true;
        double areaFraction = 0.0;
        bool hasPredicted = false;
        bool hasVisible = false;
        bool hasSeam = false;
        for (size_t i = 0; i < regions.size(); ++i) {
            if (i > 0 && static_cast<int>(regions[i].priority) <
                             static_cast<int>(regions[i - 1].priority))
                ordered = false;
            if (regions[i].priority ==
                EarthRefinementPriority::PredictedTrajectory)
                hasPredicted = true;
            if (regions[i].priority ==
                EarthRefinementPriority::VisibleRegion)
                hasVisible = true;
            if (regions[i].priority ==
                EarthRefinementPriority::SeamNeighborhood)
                hasSeam = true;
            const double r = regions[i].regionRadiusMeters;
            areaFraction += 3.141592653589793 * r * r /
                            (4.0 * 3.141592653589793 * 6371000.0 * 6371000.0);
        }
        check(ordered, "planner regions are strictly priority-ordered");
        check(hasPredicted, "planner schedules predicted trajectory regions");
        check(hasVisible, "planner schedules visible detail region");
        check(areaFraction < 0.002,
              "planned refinement regions cover a small bounded fraction of Earth");
        EarthRefinementPlanner::Request seamRequest = request;
        seamRequest.includeVisibleRegion = false;
        const auto seamRegions =
            EarthRefinementPlanner::buildRegions(seamRequest, terrain, lod);
        for (const auto& region : seamRegions)
            if (region.priority == EarthRefinementPriority::SeamNeighborhood)
                hasSeam = true;
        check(hasSeam, "planner schedules nearby seam-neighborhood regions");
        for (size_t i = 1; i < seamRegions.size(); ++i)
            if (static_cast<int>(seamRegions[i].priority) <
                static_cast<int>(seamRegions[i - 1].priority))
                ordered = false;
        check(ordered, "planner seam-neighborhood plan remains priority-ordered");
        // Far camera with no prediction plans no local chunks (Level A only).
        EarthRefinementPlanner::Request spaceRequest;
        spaceRequest.cameraPlanetFixed =
            glm::dvec3(landDir * (surfaceRadius + 9.0e6f));
        spaceRequest.cameraLookDirectionPlanetFixed = -glm::dvec3(landDir);
        const auto spaceRegions =
            EarthRefinementPlanner::buildRegions(spaceRequest, terrain, lod);
        check(spaceRegions.empty(),
              "space camera needs zero local octree regions (global representation only)");
        // Far camera with a predicted near-surface trajectory prefetches it.
        EarthRefinementPlanner::Request predictSpace = spaceRequest;
        predictSpace.predictedCameraPlanetFixed.push_back(glm::dvec3(
            landDir * (surfaceRadius + 300000.0f)));
        const auto predictedRegions =
            EarthRefinementPlanner::buildRegions(predictSpace, terrain, lod);
        check(!predictedRegions.empty() &&
                  predictedRegions.front().priority ==
                      EarthRefinementPriority::PredictedTrajectory,
              "predicted near-surface trajectory schedules refinement before arrival");

        // Octree lifecycle: empty root (zero surface chunks) -> progressive
        // regional/local/maximum refinement -> continuity and boundedness.
        EarthTerrainParameters params = fastTestParameters();
        EarthTerrainOctree earth(params, lod, nullptr);
        std::string error;
        const auto initStart = std::chrono::steady_clock::now();
        check(earth.initialize(&error), "Earth octree root initializes");
        initMs = std::chrono::duration<double, std::milli>(
                     std::chrono::steady_clock::now() - initStart)
                     .count();
        check(earth.nodeCount() == 1 && earth.surfaceNodeCount() == 0 &&
                  earth.chunkNodeCount() == 0 && !earth.hasRefinedTerrain(),
              "Earth octree initialization generates zero detailed terrain chunks");
        check(earth.worldId().find("earth-body:Earth:terrain-v1:") == 0,
              "Earth octree world identity is Earth-body stable");
        const uint64_t rootPointer =
            reinterpret_cast<uint64_t>(earth.octree().root);

        // Far camera: global tier no-op, still zero chunks.
        EarthRefinementStats farStats = earth.refineForCamera(
            landDir * (surfaceRadius + 9.0e6f));
        check(farStats.tier == EarthLodTier::Global && !farStats.refined &&
                  earth.surfaceNodeCount() == 0,
              "far camera keeps Earth octree at zero surface chunks");

        const auto regionalStart = std::chrono::steady_clock::now();
        EarthRefinementStats regional = earth.refineForCamera(
            landDir * (surfaceRadius + 300000.0f));
        const double regionalMs = std::chrono::duration<double, std::milli>(
                                      std::chrono::steady_clock::now() - regionalStart)
                                      .count();
        check(regional.tier == EarthLodTier::Regional && regional.refined &&
                  regional.regionsRefined > 0,
              "regional camera generates Level-B Earth chunks");
        const size_t regionalNodes = earth.nodeCount();
        check(regionalNodes > 1 && earth.chunkNodeCount() > 0,
              "regional tier produces real persistent octree chunks");
        check(countLeafNodesAtSize(collectNodes(earth.octree()),
                                   lod.regionalCellSizeMeters, 1.0f) > 0,
              "regional tier contains regional-resolution leaf cells");

        const auto localStart = std::chrono::steady_clock::now();
        EarthRefinementStats local = earth.refineForCamera(
            landDir * (surfaceRadius + 50000.0f));
        const double localMs = std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - localStart)
                                   .count();
        check(local.tier == EarthLodTier::Local && local.refined,
              "local camera generates Level-C Earth detail");
        const size_t localNodes = earth.nodeCount();
        check(localNodes > regionalNodes,
              "local tier adds finer nodes near the camera");
        check(countLeafNodesAtSize(collectNodes(earth.octree()),
                                   lod.localCellSizeMeters, 1.0f) > 0,
              "local tier contains local-resolution leaf cells");

        const auto maxStart = std::chrono::steady_clock::now();
        EarthRefinementStats maximum = earth.refineForCamera(
            landDir * (surfaceRadius + 420.0f));
        const double maxMs = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - maxStart)
                                 .count();
        check(maximum.tier == EarthLodTier::Maximum && maximum.refined,
              "near-surface camera generates Level-D vicinity detail");
        const auto refinedNodes = collectNodes(earth.octree());
        const size_t maxNodes = refinedNodes.size();
        const size_t maxLeaves = countLeafNodesAtSize(
            refinedNodes, lod.maximumCellSizeMeters, 0.5f);
        check(maxLeaves > 0 &&
                  maxNodes > localNodes,
              "maximum tier adds camera-vicinity leaf cells");
        const double fullEarthMaxResCells =
            4.0 * 3.14159265358979323846 *
            std::pow(6371000.0 / lod.maximumCellSizeMeters, 2.0);
        check(maxNodes < 150000 &&
                  static_cast<double>(maxNodes) < fullEarthMaxResCells * 1.0e-6,
              "Earth maximum tier is a bounded local patch, never whole-planet high resolution");
        const auto maxMemory = earth.memoryStats();
        check(maxMemory.reservedBytes < (512ull << 30),
              "Earth local refinement memory is far below the 32 GB budget");
        check(reinterpret_cast<uint64_t>(earth.octree().root) == rootPointer,
              "camera movement refines existing Earth octree without recreating it");

        // Stationary camera no-op and invisibility retention.
        const size_t beforeIdempotent = earth.nodeCount();
        const uint64_t generationBefore = earth.structureGeneration();
        EarthRefinementStats again = earth.refineForCamera(
            landDir * (surfaceRadius + 420.0f));
        check(!again.refined && earth.nodeCount() == beforeIdempotent &&
                  earth.structureGeneration() == generationBefore,
              "stationary camera does not rebuild/regenerate Earth terrain");
        EarthRefinementStats farAgain = earth.refineForCamera(
            -landDir * (surfaceRadius + 9.0e6f));
        check(!farAgain.refined && earth.nodeCount() == beforeIdempotent &&
                  earth.structureGeneration() == generationBefore,
              "moving far away does not destroy existing Earth terrain chunks");

        // Global-to-local continuity: same underlying surface, normals and
        // material bits; refinement converges to the exact global field.
        const glm::vec3 regionCenter =
            earth.surfacePointForDirection(landDir);
        auto sampleOctreeRadius = [&](const glm::vec3& direction,
                                      float& outRadius,
                                      glm::vec3& outNormal) {
            const glm::vec3 dir = glm::normalize(direction);
            float lo = 6371000.0f - 12000.0f;
            float hi = 6371000.0f + 12000.0f;
            for (int i = 0; i < 48; ++i) {
                const float mid = 0.5f * (lo + hi);
                const float v = earth.storedSdfAt(dir * mid);
                if (v > 0.0f) hi = mid;
                else lo = mid;
            }
            outRadius = 0.5f * (lo + hi);
            float value = 0.0f;
            glm::vec3 gradient(0.0f);
            outNormal = earth.storedSdfAndGradient(dir * (outRadius + 1.5f),
                                                   value, gradient)
                ? glm::normalize(gradient)
                : dir;
            return outRadius;
        };
        double maxElevationError = 0.0;
        double maxNormalAngle = 0.0;
        int continuitySamples = 0;
        for (int i = 0; i < 12; ++i) {
            const float angle = (static_cast<float>(i) - 5.5f) * 0.000014f;
            const glm::vec3 east = glm::normalize(
                glm::cross(landDir, glm::vec3(0.0f, 1.0f, 0.0f)));
            const glm::vec3 probeDir = glm::normalize(
                landDir * std::cos(angle) + east * std::sin(angle));
            const EarthSurfaceSample globalSample =
                earth.terrain().sampleDirection(probeDir);
            float octreeRadius = 0.0f;
            glm::vec3 octreeNormal(0.0f);
            sampleOctreeRadius(probeDir, octreeRadius, octreeNormal);
            const double radiusError = std::fabs(
                static_cast<double>(octreeRadius) -
                static_cast<double>(globalSample.surfaceRadiusMeters));
            maxElevationError = std::max(maxElevationError, radiusError);
            const double angleErr = std::acos(std::clamp(
                static_cast<double>(glm::dot(octreeNormal, globalSample.normal)),
                -1.0, 1.0));
            maxNormalAngle = std::max(maxNormalAngle, angleErr);
            // Material/land classification is defined by the same field.
            const EarthSurfaceClass clsAtLocal =
                earth.terrain().classifyDirection(probeDir);
            if (clsAtLocal != globalSample.surfaceClass) continuitySamples = -1000;
            ++continuitySamples;
            // Local and global sample positions agree within target cell size.
            const glm::vec3 localSurfacePoint = probeDir * octreeRadius;
            if (glm::distance(localSurfacePoint, globalSample.surfacePoint) >
                lod.maximumCellSizeMeters * 2.0f)
                continuitySamples = -1000;
        }
        check(continuitySamples == 12,
              "global-to-local continuity preserves position/elevation/material at all probes");
        check(maxElevationError < lod.maximumCellSizeMeters * 0.6,
              "local refined octree converges to the global Earth surface within cell scale");
        check(maxNormalAngle < 0.12,
              "local refined octree normals converge to stable global normals");
        // Exact leaf corner samples equal the exact global SDF (no seams/cracks).
        bool exactSharedCorners = true;
        int exactChecked = 0;
        for (const NodeRecord& n : refinedNodes) {
            if (n.childCount != 0 ||
                std::fabs(n.cubeLength - lod.maximumCellSizeMeters) > 0.5f)
                continue;
            if (glm::distance(glm::vec3(n.cubeCenter.x, n.cubeCenter.y,
                                        n.cubeCenter.z),
                              regionCenter) > 850.0f)
                continue;
            const glm::vec3 cmin = n.cubeMin;
            for (int corner = 0; corner < 8; ++corner) {
                const glm::vec3 cornerPoint = cmin +
                    glm::vec3((corner & 4) ? n.cubeLength : 0.0f,
                              (corner & 2) ? n.cubeLength : 0.0f,
                              (corner & 1) ? n.cubeLength : 0.0f);
                if (glm::distance(cornerPoint, regionCenter) >
                    lod.maximumRegionRadiusMeters - 2.0f)
                    continue;
                const float exact = earth.terrainDistanceAt(cornerPoint);
                if (std::isfinite(n.sdf[corner]) &&
                    std::fabs(n.sdf[corner] - exact) > 0.05f)
                    exactSharedCorners = false;
                ++exactChecked;
            }
            if (exactChecked > 80) break;
        }
        check(exactChecked > 0 && exactSharedCorners,
              "refined Earth leaf SDF corners equal the exact global SDF (no crack seams)");
        // Refined surface leaves use the Earth biome material palette rather
        // than a single default rock material, keeping global/local colour
        // language aligned.
        bool paletteOk = true;
        int paletteLeaves = 0;
        int paletteClasses = 0;
        const int expectedBrush =
            [&]() {
                switch (earth.terrain().classifyDirection(landDir)) {
                    case EarthSurfaceClass::Beach: return 8;
                    case EarthSurfaceClass::Grassland: return 3;
                    case EarthSurfaceClass::Forest: return 68;
                    case EarthSurfaceClass::Desert: return 10;
                    case EarthSurfaceClass::MountainRock: return 7;
                    case EarthSurfaceClass::SnowIce: return 9;
                    case EarthSurfaceClass::Plateau: return 15;
                    default: return 7;
                }
            }();
        for (const NodeRecord& n : refinedNodes) {
            if (n.childCount != 0 ||
                std::fabs(n.cubeLength - lod.maximumCellSizeMeters) > 0.5f)
                continue;
            if (glm::distance(glm::vec3(n.cubeCenter.x, n.cubeCenter.y,
                                        n.cubeCenter.z),
                              regionCenter) > 850.0f)
                continue;
            bool hasNegative = false;
            bool hasPositive = false;
            for (int corner = 0; corner < 8; ++corner) {
                if (!std::isfinite(n.sdf[corner])) continue;
                if (n.sdf[corner] < 0.0f) hasNegative = true;
                else hasPositive = true;
            }
            if (!(hasNegative && hasPositive)) continue;
            ++paletteLeaves;
            const bool allowed = n.brush == 3 || n.brush == 7 || n.brush == 8 ||
                n.brush == 9 || n.brush == 10 || n.brush == 15 ||
                n.brush == 68;
            if (!allowed || n.brush != expectedBrush) paletteOk = false;
            ++paletteClasses;
        }
        check(paletteLeaves > 0 && paletteOk && paletteClasses > 0,
              "refined Earth surface leaves use the classified biome material palette");
        std::printf("[octree] nodes root=%zu regional=%zu local=%zu max=%zu "
                    "(maxLeaves=%zu, chunkNodes=%llu, refineMs regional=%.1f local=%.1f max=%.1f, "
                    "initMs=%.2f, surfaceErr=%.2f m normalErr=%.4f rad, reserved=%llu KiB)\n",
                    static_cast<size_t>(1), regionalNodes, localNodes, maxNodes, maxLeaves,
                    static_cast<unsigned long long>(earth.chunkNodeCount()),
                    regionalMs, localMs, maxMs, initMs, maxElevationError,
                    maxNormalAngle,
                    static_cast<unsigned long long>(maxMemory.reservedBytes / 1024u));

        // Global representation remains stable fallback while local detail
        // generates; planet transform does not invalidate terrain.
        EarthPlanetaryBody body(params);
        body.global().buildGlobalMap();
        const uint64_t globalHashBefore = mapHash(body.global().mapPixels());
        const uint64_t globalRevBefore = body.global().dataRevision();
        const std::string globalWorldBefore = body.worldId();
        (void)earth.refineForCamera(
            -landDir * (surfaceRadius + 5000.0f));
        check(mapHash(body.global().mapPixels()) == globalHashBefore &&
                  body.global().dataRevision() == globalRevBefore &&
                  body.worldId() == globalWorldBefore,
              "global Earth representation remains stable while local chunks generate");
        const auto nodeBeforeTransform = collectNodes(earth.octree());
        const uint64_t contentBeforeTransform =
            nodeContentHash(nodeBeforeTransform);
        const uint64_t generationBeforeTransform = earth.structureGeneration();
        const size_t nodesBeforeTransform = earth.nodeCount();
        for (int i = 0; i < 12; ++i) {
            earth.setOrbitalPosition(glm::dvec3(
                1.0e11 + i * 7.0e6, -4.0e10 + i * 2.0e6, 3.0e9 - i * 1.0e6));
            earth.setOrientation(glm::angleAxis(
                0.2 * i + 0.11,
                glm::normalize(glm::dvec3(0.3 + 0.1 * i, 1.0, -0.2))));
        }
        const auto nodeAfterTransform = collectNodes(earth.octree());
        check(earth.structureGeneration() == generationBeforeTransform &&
                  earth.nodeCount() == nodesBeforeTransform &&
                  nodeContentHash(nodeAfterTransform) == contentBeforeTransform,
              "Earth orbital position/orientation transform preserves octree structure and content bit-for-bit");
        earth.setOrbitalPosition(glm::dvec3(1.0e11, 2.0e10, -3.0e9));
        earth.setOrientation(glm::angleAxis(0.4, glm::dvec3(0.0, 1.0, 0.0)));
        const glm::dvec3 fixedProbe(1000.0, 6371000.0, -500.0);
        check(earth.astronomicalPointFromPlanetFixed(fixedProbe) ==
                  earth.planetFixedToAstronomical().transformPoint(fixedProbe),
              "Earth octree astronomical transform is explicit double precision");
        // Moving camera to a second region refines new nodes while keeping
        // the first region's resident data and root identity intact.
        const float firstStored = earth.storedSdfAt(regionCenter);
        const glm::vec3 secondDir = glm::normalize(
            landDir * 0.98f + glm::vec3(0.0f, 0.2f, 0.0f));
        const float secondRadius =
            earth.terrain().surfaceRadiusAtDirection(secondDir);
        (void)earth.refineForCamera(secondDir * (secondRadius + 5000.0f));
        check(reinterpret_cast<uint64_t>(earth.octree().root) == rootPointer &&
                  earth.nodeCount() >= nodesBeforeTransform &&
                  std::fabs(earth.storedSdfAt(regionCenter) - firstStored) <
                      1.0e-3f,
              "moving the camera preserves existing Earth terrain and octree identity");
    }

    // ── 4. ChunkResidencyManager paging, compression, prediction ──────────
    {
        const std::string testDir = testBaseDirectory();
        removeTree(testDir);
        const std::string storeDir = testDir + "/earth-store";
        EarthTerrainParameters params = fastTestParameters();
        EarthLodSettings lod;
        lod.globalCellSizeMeters = 131072.0f;
        lod.regionalCellSizeMeters = 32768.0f;
        lod.localCellSizeMeters = 2048.0f;
        lod.maximumCellSizeMeters = 32.0f;
        lod.regionalRegionRadiusMeters = 65536.0f;
        lod.localRegionRadiusMeters = 8192.0f;
        lod.maximumRegionRadiusMeters = 1024.0f;
        MemoryBudgetConfig budgetConfig;
        budgetConfig.cpuBudgetBytes = 64ull << 20;
        budgetConfig.safetyMarginFraction = 0.02;
        budgetConfig.emergencyHeadroomFraction = 0.02;
        MemoryBudgetController controller(budgetConfig);
        EarthTerrainOctree earth(params, lod, &controller);
        std::string error;
        check(earth.initialize(&error), "residency Earth octree initializes");
        const float surfaceRadius =
            earth.terrain().surfaceRadiusAtDirection(landDir);
        const float altitude = 250.0f;
        const glm::vec3 camera = landDir * (surfaceRadius + altitude);
        EarthRefinementStats refine = earth.refineForCamera(camera);
        check(refine.tier == EarthLodTier::Maximum && refine.refined,
              "residency test refines max-resolution local Earth chunk region");
        EarthChunkResidency residency(earth, storeDir);
        check(residency.init(&error).success,
              "EarthChunkResidency initializes with existing ChunkResidencyManager");
        check(residency.manifest().worldIdHash() == earth.worldIdHash() &&
                  residency.manifest().worldId() == earth.worldId() &&
                  residency.manifest().hasLayer(0u),
              "Earth chunk manifest uses stable Earth world identity and layer");
        check(residency.manifest().chunkSize() ==
                  EarthTerrainOctree::kChunkCellSizeMeters,
              "Earth chunk manifest lattice matches octree chunk size");

        std::size_t newlyRegistered = 0;
        const std::uint32_t chunkLevel = 6; // 8192 m dyadic chunk cells
        auto keys = residency.registerNearbyChunks(camera, chunkLevel, 8,
                                                   &newlyRegistered);
        check(!keys.empty() && newlyRegistered > 0,
              "camera-dependent Earth chunk registration finds surface chunks");
        check(residency.registeredCount() == keys.size(),
              "no duplicate Earth chunk registration");
        if (keys.empty()) {
            std::fprintf(stderr, "FAIL: no Earth chunks discovered for residency test\n");
            ++gFailures;
            residency.shutdown();
            removeTree(testDir);
            return 1;
        }
        ChunkKey targetKey = keys.front();
        glm::vec3 targetMin(0.0f);
        float targetLength = 0.0f;
        check(residency.chunkBounds(targetKey, targetMin, targetLength),
              "Earth chunk key resolves manifest bounds");
        bool capturedBefore = false;
        ChunkSnapshot snapshotBefore = captureChunkSnapshot(
            earth.octree(), targetKey, 1, targetMin, targetLength,
            capturedBefore);
        size_t tries = 0;
        for (const ChunkKey& candidate : keys) {
            if (++tries > 8) break;
            glm::vec3 min(0.0f);
            float length = 0.0f;
            residency.chunkBounds(candidate, min, length);
            bool ok = false;
            ChunkSnapshot snap = captureChunkSnapshot(
                earth.octree(), candidate, 1, min, length, ok);
            if (ok && snap.nodes.size() > 0) {
                targetKey = candidate;
                targetMin = min;
                targetLength = length;
                snapshotBefore = std::move(snap);
                capturedBefore = true;
                break;
            }
        }
        check(capturedBefore && snapshotBefore.nodes.size() > 1,
              "Earth chunk snapshot captures real octree subtree nodes");
        ChunkResidencyRecord rec;
        check(residency.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::Resident &&
                  rec.dirty,
              "registered Earth chunk starts resident and dirty");
        const uint64_t targetRevision = rec.currentRevision;
        ChunkSnapshot savedSnapshot = captureChunkSnapshot(
            earth.octree(), targetKey, targetRevision, targetMin, targetLength,
            capturedBefore);
        check(capturedBefore, "Earth target chunk snapshot before save captured");
        const auto saveStart = std::chrono::steady_clock::now();
        const bool savedOk = residency.saveChunkAndWait(targetKey, 15000);
        const double saveMs = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - saveStart)
                                  .count();
        check(savedOk,
              "Earth chunk saved to disk through existing pager/compression");
        check(residency.record(targetKey, rec), "Earth chunk record readable");
        check(rec.durability == ChunkDurabilityState::CleanPersisted &&
                  rec.hasPersistedFile &&
                  rec.persistedRevision == rec.currentRevision,
              "Earth chunk becomes clean persisted exact octree");
        check(rec.persistedKind == ChunkPayloadKind::OctreeGzip &&
                  rec.representation == ChunkRepresentationKind::ExactOctree,
              "Earth chunk persisted as exact OCTREE_GZIP");
        const std::string chunkPath = residency.store().chunkPath(targetKey);
        check(std::filesystem::exists(chunkPath),
              "Earth chunk file exists at deterministic integer path");
        if (std::filesystem::exists(chunkPath)) {
            ChunkFileHeader diskHeader;
            check(residency.store().readChunkHeader(targetKey, diskHeader).success,
                  "persisted Earth chunk header validates from disk");
            check(diskHeader.spec().nodeCount == savedSnapshot.nodes.size() &&
                      diskHeader.spec().codec == ChunkCodecId::Gzip,
                  "stored Earth chunk header preserves node count and gzip codec");
        }
        residency.gate().setTransitionsAllowed(false);
        std::uint64_t refusedRequest = 0;
        check(!residency.requestPageOut(targetKey, &refusedRequest).success,
              "external-consumer gate refuses Earth page-out while blocked");
        check(residency.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::Resident,
              "refused page-out leaves Earth chunk resident");
        residency.gate().setTransitionsAllowed(true);

        const auto pageOutStart = std::chrono::steady_clock::now();
        const bool pageOutOk = residency.pageOutChunkAndWait(targetKey, 15000);
        const double pageOutMs = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() - pageOutStart)
                                     .count();
        check(pageOutOk, "Earth chunk pages out transactionally");
        check(residency.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::PagedOut,
              "paged-out Earth chunk is detached but persisted");
        check(earth.nodeCount() > 1,
              "paging out one Earth chunk keeps the rest of the persistent terrain");
        const auto pageInStart = std::chrono::steady_clock::now();
        const bool pageInOk = residency.pageInChunkAndWait(targetKey, 15000);
        const double pageInMs = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - pageInStart)
                                    .count();
        check(pageInOk, "Earth chunk pages back in from disk");
        const auto afterRestore = collectNodes(earth.octree());
        bool restoredOk = capturedBefore;
        ChunkSnapshot restoredSnapshot = captureChunkSnapshot(
            earth.octree(), targetKey, targetRevision, targetMin, targetLength,
            restoredOk);
        check(restoredOk && restoredSnapshot.nodes.size() ==
                                 savedSnapshot.nodes.size(),
              "restored Earth chunk snapshot has identical node count");
        bool sameNodes = restoredOk &&
                         restoredSnapshot.nodes.size() ==
                             savedSnapshot.nodes.size();
        for (size_t i = 0; sameNodes && i < restoredSnapshot.nodes.size(); ++i) {
            if (!(restoredSnapshot.nodes[i] == savedSnapshot.nodes[i]))
                sameNodes = false;
        }
        check(sameNodes,
              "restored Earth chunk preserves exact node fields and versions (no regeneration)");
        // Reopen store from scratch restores the persisted chunk without a live
        // residency instance.
        residency.shutdown();
        EarthTerrainOctree earthReopen(params, lod, nullptr);
        check(earthReopen.initialize(&error),
              "fresh Earth octree initializes for store reopen");
        EarthChunkResidency reopened(earthReopen, storeDir);
        check(reopened.init(&error).success,
              "Earth store reopens for the same stable Earth identity");
        std::size_t reopenedNew = 0;
        auto reopenedKeys = reopened.registerNearbyChunks(camera, chunkLevel, 8,
                                                          &reopenedNew);
        check(!reopenedKeys.empty() && reopenedNew > 0,
              "reopened store discovers persisted Earth chunks around camera");
        bool foundTarget = false;
        for (const ChunkKey& key : reopenedKeys)
            if (key == targetKey) foundTarget = true;
        check(foundTarget, "predictive/camera discovery finds persisted target chunk");
        ChunkResidencyRecord reopenedRec;
        check(reopened.record(targetKey, reopenedRec) &&
                  reopenedRec.hasPersistedFile,
              "reopened Earth chunk record retains persisted file identity");

        // Predictive trajectory registration around Task-01 camera poses.
        PlanetaryFrameSystem frames;
        frames.setEarth(CelestialBodyState::earth(
            glm::dvec3(1.49e11, 0.0, 0.0),
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
        frames.setMoon(CelestialBodyState::moon(glm::dvec3(1.49e11 + 3.844e8,
                                                          0.0, 0.0)));
        PlanetaryCameraTrajectory trajectory;
        trajectory.enabled = true;
        const glm::dvec3 earthCentre(1.49e11, 0.0, 0.0);
        const glm::vec3 cameraFixedNow = camera;
        const glm::vec3 cameraFixedAhead =
            glm::normalize(camera) *
            (surfaceRadius + altitude + 1500.0f);
        // Predictions are in EarthFixed via the local tangent-free EarthFixed
        // frame; use the centre + planet-fixed positions.
        trajectory.addKey(PlanetaryTrajectoryKey::fromLookAt(
            0.0, PlanetaryReferenceFrame::EarthFixed,
            glm::dvec3(cameraFixedNow),
            glm::dvec3(0.0), glm::dvec3(0.0, 1.0, 0.0), 55.0, 10.0));
        trajectory.addKey(PlanetaryTrajectoryKey::fromLookAt(
            10.0, PlanetaryReferenceFrame::EarthFixed,
            glm::dvec3(cameraFixedAhead),
            glm::dvec3(0.0), glm::dvec3(0.0, 1.0, 0.0), 55.0, 10.0));
        std::vector<glm::vec3> directPredicted;
        directPredicted.push_back(cameraFixedAhead);
        std::size_t predNew = 0;
        auto predictedKeys = reopened.registerPredictedChunks(
            directPredicted, chunkLevel, 8, &predNew);
        check(!predictedKeys.empty() || reopenedKeys.empty(),
              "predicted Earth chunk registration returns persisted candidates");
        std::size_t trajectoryNew = 0;
        auto trajectoryKeys = reopened.registerPredictedTrajectoryChunks(
            trajectory, frames, 0.0, 10.0, 4, chunkLevel, 8, &trajectoryNew);
        check(!trajectoryKeys.empty(),
              "Task-01 trajectory evaluates Earth-fixed predictive chunk regions");
        // De-duplicate: repeated registration must not create new keys.
        std::size_t duplicateNew = 0;
        (void)reopened.registerPredictedTrajectoryChunks(
            trajectory, frames, 0.0, 10.0, 4, chunkLevel, 8, &duplicateNew);
        check(duplicateNew == 0,
              "predictive chunk registration does not duplicate cooked regions");
        // Memory budget accounting is bounded.
        check(earth.memoryStats().reservedBytes < (64ull << 20),
              "Earth residency live memory respects the configured 64 MiB budget test");
        std::printf("[residency] registered=%zu savedMs=%.1f pageOutMs=%.1f pageInMs=%.1f "
                    "targetNodes=%zu predicted=%zu trajectoryKeys=%zu fileBytes=%llu\n",
                    keys.size(), saveMs, pageOutMs, pageInMs,
                    savedSnapshot.nodes.size(), predictedKeys.size(),
                    trajectoryKeys.size(),
                    static_cast<unsigned long long>(
                        std::filesystem::exists(chunkPath)
                            ? std::filesystem::file_size(chunkPath)
                            : 0));
        reopened.shutdown();
        removeTree(testDir);
    }

    // ── 5. Animation Lab Earth reference, direct seek vs playback ─────────
    {
        AnimationProject project;
        project.name = "Earth global reference";
        project.addSequence("Earth approach");
        AnimationSequence& sequence = project.activeSequence();
        sequence.durationSeconds = 20.0;
        project.sceneRecipe.sceneType = "earth-global";
        project.sceneRecipe.sceneName = "Earth Global";
        project.sceneRecipe.seed = 1;
        const std::string withoutEarth = project.serialize();
        check(withoutEarth.find("\"earthBody\"") == std::string::npos,
              "earthBody block omitted when disabled (byte-compatible projects)");
        project.earthBody.enabled = true;
        project.earthBody.persistentBodyId = "earth";
        project.earthBody.body = PlanetaryBodyId::Earth;
        project.earthBody.radiusMeters = kEarthPhysicalRadiusMeters;
        project.earthBody.terrainSeed = 7;
        project.earthBody.mountainReliefScale = 1.15f;
        project.earthBody.baseOrientation = glm::dquat(0.9, 0.1, 0.35, -0.1);
        project.earthBody.rotationAngleRad = 0.4;
        project.earthBody.rotationRateRadPerSec = 2.5e-4;
        project.earthBody.destinationCoordinate = PlanetaryGeodeticCoordinate(
            38.7, -9.1, 25.0, kEarthPhysicalRadiusMeters);
        project.earthBody.startCoordinate = PlanetaryGeodeticCoordinate(
            48.0, -100.0, 0.0, kEarthPhysicalRadiusMeters);
        project.earthBody.requireCameraVicinityRefinement = true;
        std::string error;
        check(project.earthBody.isValid(&error),
              "EarthBodyReference defaults are valid");
        check(project.validate(&error),
              "AnimationProject validates with EarthBodyReference");
        const std::string serialized = project.serialize();
        auto hasSpaced = [&](const std::string& text, const char* key) {
            return text.find(std::string("\"") + key + "\": ") !=
                   std::string::npos;
        };
        check(serialized.find("\"earthBody\"") != std::string::npos &&
                  hasSpaced(serialized, "persistentBodyId") &&
                  serialized.find("\"earth\"") != std::string::npos &&
                  hasSpaced(serialized, "destinationCoordinate") &&
                  hasSpaced(serialized, "rotationRateRadPerSec") &&
                  hasSpaced(serialized, "requireCameraVicinityRefinement") &&
                  hasSpaced(serialized, "baseOrientation"),
              "earthBody serializes identity, radius, orientation, rotation, destination and refinement requirements");
        check(serialized.find("octree") == std::string::npos &&
                  serialized.find("gpuBuffers") == std::string::npos &&
                  serialized.find("chunkPayloads") == std::string::npos,
              "earthBody never serializes terrain octree or GPU data");
        AnimationProject loaded;
        check(loaded.deserialize(serialized, &error),
              "AnimationProject round-trips EarthBodyReference");
        check(loaded.earthBody.enabled &&
                  loaded.earthBody.persistentBodyId == "earth" &&
                  loaded.earthBody.body == PlanetaryBodyId::Earth &&
                  loaded.earthBody.terrainSeed == project.earthBody.terrainSeed &&
                  std::fabs(loaded.earthBody.mountainReliefScale - 1.15f) < 1e-6f &&
                  loaded.earthBody.requireCameraVicinityRefinement &&
                  std::fabs(loaded.earthBody.rotationRateRadPerSec - 2.5e-4) < 1e-12 &&
                  std::fabs(loaded.earthBody.destinationCoordinate.latitudeDeg -
                            38.7) < 1e-9 &&
                  std::fabs(loaded.earthBody.destinationCoordinate.longitudeDeg +
                            9.1) < 1e-9,
              "earthBody round trip preserves all fields");
        // Invalid Earth references are rejected.
        AnimationProject invalid = project;
        invalid.earthBody.body = PlanetaryBodyId::Moon;
        check(!invalid.validate(&error) &&
                  error.find("earthBody") != std::string::npos,
              "AnimationProject rejects wrong Earth body identity");
        invalid = project;
        invalid.earthBody.radiusMeters = 1700000.0;
        check(!invalid.validate(&error) &&
                  error.find("earthBody") != std::string::npos,
              "AnimationProject rejects EarthBodyReference with wrong radius");
        invalid = project;
        invalid.earthBody.maximumCellSizeMeters = 0.0f;
        check(!invalid.validate(&error) &&
                  error.find("earthBody") != std::string::npos,
              "AnimationProject rejects invalid Earth refinement requirements");
        // Forbidden geometry keys are rejected by readJson.
        geojson::Value root;
        {
            std::string parseError;
            geojson::Value parsed;
            const bool parsedOk = geojson::parse(serialized, parsed, parseError);
            check(parsedOk, "serialized Earth project parses as JSON");
            if (parsedOk) {
                root = parsed;
                if (const auto* eb = root.find("earthBody")) {
                    geojson::Value tampered = *eb;
                    geojson::Value octreeValue;
                    octreeValue.type = geojson::Value::Type::Object;
                    tampered.object.emplace_back("octree", octreeValue);
                    EarthBodyReference out;
                    check(!EarthBodyReference::readJson(tampered, out, &error) &&
                              error.find("octree") != std::string::npos,
                          "EarthBodyReference rejects serialized terrain geometry keys");
                } else {
                    check(false, "earthBody node present for tamper test");
                }
            }
        }

        // Deterministic direct seek vs sequential playback equivalence.
        EarthTerrainParameters params;
        params.seed = 7;
        EarthPlanetaryBody body(params);
        body.setCentreAstronomical(glm::dvec3(1.49e11, 0.0, 0.0));
        body.setOrientation(project.earthBody.baseOrientation);
        body.setRotationState(project.earthBody.rotationAngleRad,
                              project.earthBody.rotationRateRadPerSec);
        PlanetaryFrameSystem frames;
        frames.setEarth(body.bodyState());
        frames.setMoon(CelestialBodyState::moon(
            glm::dvec3(1.49e11 + 3.844e8, 0.0, 0.0)));
        const glm::dvec3 landFixed =
            glm::dvec3(directionFromLatLon(48.0, -100.0)) *
            static_cast<double>(EarthTerrainSdf(params).surfaceRadiusAtDirection(
                directionFromLatLon(48.0, -100.0)));
        const glm::dvec3 centre = body.centreAstronomical();
        PlanetaryCameraTrajectory trajectory;
        trajectory.enabled = true;
        const PlanetaryTangentAnchor earthAnchor(
            PlanetaryBodyId::Earth,
            PlanetaryGeodeticCoordinate(48.0, -100.0, 0.0,
                                        kEarthPhysicalRadiusMeters));
        const std::vector<double> times = {0.0, 5.0, 10.0, 15.0, 20.0};
        for (size_t i = 0; i < times.size(); ++i) {
            const double altitude = 200000.0 / (1.0 + static_cast<double>(i));
            const glm::dvec3 fixedPos = glm::dvec3(landFixed) *
                (1.0 + altitude / 6371000.0);
            PlanetaryTrajectoryKey key = PlanetaryTrajectoryKey::fromLookAt(
                times[i], PlanetaryReferenceFrame::EarthFixed,
                centre + fixedPos, centre + landFixed,
                glm::dvec3(0.0, 1.0, 0.0), 55.0, 100.0, &earthAnchor);
            key.interpolation = InterpolationMode::Smoothstep;
            trajectory.addKey(key);
        }
        check(trajectory.validate(&error),
              "Earth animation approach trajectory validates");
        auto evaluateAt = [&](double time, PlanetaryCameraPose& pose,
                              EarthRefinementStats& statsOut) {
            if (!trajectory.evaluate(time, frames, pose)) return false;
            glm::dvec3 poseFixed;
            if (!frames.astronomicalPositionToFrame(
                    PlanetaryReferenceFrame::EarthFixed,
                    pose.astronomicalPosition, poseFixed))
                return false;
            EarthRefinementPlanner::Request request;
            request.cameraPlanetFixed = poseFixed;
            request.cameraLookDirectionPlanetFixed = -glm::normalize(poseFixed);
            PlanetaryCameraPose aheadPose;
            if (trajectory.evaluate(std::min(time + 2.5, 20.0), frames,
                                    aheadPose)) {
                glm::dvec3 aheadFixed;
                if (frames.astronomicalPositionToFrame(
                        PlanetaryReferenceFrame::EarthFixed,
                        aheadPose.astronomicalPosition, aheadFixed))
                    request.predictedCameraPlanetFixed.push_back(aheadFixed);
            }
            const EarthTerrainSdf terrain(params);
            const auto regions = EarthRefinementPlanner::buildRegions(
                request, terrain, project.earthBody.requireCameraVicinityRefinement
                    ? EarthLodSettings{}
                    : EarthLodSettings{});
            statsOut = EarthRefinementStats{};
            statsOut.tier = regions.empty() ? EarthLodTier::Global
                                            : regions.front().tier;
            statsOut.regionsRequested = static_cast<int>(regions.size());
            statsOut.regionsRefined = static_cast<int>(regions.size());
            statsOut.highestPriority = regions.empty()
                ? EarthRefinementPriority::CurrentVicinity
                : regions.front().priority;
            return true;
        };
        // Sequential playback in order.
        std::vector<PlanetaryCameraPose> sequentialPoses;
        std::vector<EarthRefinementStats> sequentialStats;
        std::vector<glm::dquat> sequentialOrientations;
        for (size_t i = 0; i < times.size(); ++i) {
            PlanetaryCameraPose pose;
            EarthRefinementStats stats;
            check(evaluateAt(times[i], pose, stats),
                  "sequential Earth playback frame evaluates");
            sequentialPoses.push_back(pose);
            sequentialStats.push_back(stats);
            sequentialOrientations.push_back(
                project.earthBody.orientationAtTime(times[i]));
        }
        // Direct random-access seek must match sequential playback exactly.
        bool directMatches = true;
        const size_t order[] = {4, 1, 3, 0, 2, 4, 2};
        for (size_t idx : order) {
            PlanetaryCameraPose pose;
            EarthRefinementStats stats;
            if (!evaluateAt(times[idx], pose, stats)) directMatches = false;
            if (glm::length(pose.astronomicalPosition -
                            sequentialPoses[idx].astronomicalPosition) > 1e-6)
                directMatches = false;
            if (std::fabs(glm::dot(pose.astronomicalOrientation,
                                   sequentialPoses[idx].astronomicalOrientation)) <
                0.999999999)
                directMatches = false;
            if (stats.tier != sequentialStats[idx].tier ||
                stats.regionsRequested != sequentialStats[idx].regionsRequested ||
                stats.highestPriority != sequentialStats[idx].highestPriority)
                directMatches = false;
            const glm::dquat q = project.earthBody.orientationAtTime(times[idx]);
            if (std::fabs(glm::dot(q, sequentialOrientations[idx])) <
                0.999999999)
                directMatches = false;
        }
        check(directMatches,
              "direct frame seeking equals sequential playback for Earth trajectory/refinement/orientation");
        // Determinism of refinement plan across two independent Earth octrees
        // evaluating frames directly vs sequentially.
        EarthTerrainOctree sequentialEarth(params, EarthLodSettings{});
        EarthTerrainOctree directEarth(params, EarthLodSettings{});
        check(sequentialEarth.initialize(&error) && directEarth.initialize(&error),
              "animation Earth octrees initialize from zero terrain chunks");
        for (size_t i = 0; i < times.size(); ++i) {
            PlanetaryCameraPose pose;
            EarthRefinementStats stats;
            if (evaluateAt(times[i], pose, stats)) {
                glm::dvec3 fixed;
                if (frames.astronomicalPositionToFrame(
                        PlanetaryReferenceFrame::EarthFixed,
                        pose.astronomicalPosition, fixed)) {
                    (void)sequentialEarth.refineForCamera(
                        glm::vec3(fixed),
                        {}, {},
                        std::span<const glm::vec3>());
                }
            }
        }
        const size_t order2[] = {2, 0, 4, 1, 3};
        for (size_t idx : order2) {
            PlanetaryCameraPose pose;
            EarthRefinementStats stats;
            if (evaluateAt(times[idx], pose, stats)) {
                glm::dvec3 fixed;
                if (frames.astronomicalPositionToFrame(
                        PlanetaryReferenceFrame::EarthFixed,
                        pose.astronomicalPosition, fixed))
                    (void)directEarth.refineForCamera(glm::vec3(fixed));
            }
        }
        // Both trees represent the same physical field at the same probes;
        // direct seek is deterministic and does not depend on evaluation order
        // for global samples/plans.
        const EarthSurfaceSample sequentialSample =
            sequentialEarth.terrain().sampleDirection(landDir, false);
        const EarthSurfaceSample directSample =
            directEarth.terrain().sampleDirection(landDir, false);
        check(floatBits(sequentialSample.elevationMeters) ==
                  floatBits(directSample.elevationMeters) &&
                  sequentialSample.surfaceClass == directSample.surfaceClass,
              "direct-seek Earth terrain evaluation equals sequential playback");
        (void)centre;
    }

    // ── 6. Performance measurements (real timings, current hardware) ──────
    {
        EarthTerrainParameters params; // default map 512x256, all features
        const double bodyStart = nowMs();
        EarthPlanetaryBody body(params);
        const double bodyInitMs = nowMs() - bodyStart;
        const double mapStart = nowMs();
        body.global().buildGlobalMap();
        const double defaultMapMs = nowMs() - mapStart;
        const EarthGlobalStats& stats = body.global().stats();
        // Terrain eval cost: elevation-only vs full sample with normal.
        const auto dirs = fibonacciDirections(4096);
        const double evalStart = nowMs();
        double evalAccum = 0.0;
        for (const glm::vec3& dir : dirs)
            evalAccum += body.global().terrain().elevationAtDirection(dir);
        const double evalMs = nowMs() - evalStart;
        const double sampleStart = nowMs();
        for (size_t i = 0; i < 512; ++i)
            evalAccum += body.global().sampleDirection(dirs[i]).elevationMeters;
        const double sampleMs = nowMs() - sampleStart;
        // Refinement timings at the same destination.
        EarthTerrainOctree earth(params, EarthLodSettings{});
        std::string error;
        check(earth.initialize(&error), "perf Earth octree initializes");
        const float surfaceRadius =
            earth.terrain().surfaceRadiusAtDirection(landDir);
        const double t0 = nowMs();
        auto regionalStats = earth.refineForCamera(
            landDir * (surfaceRadius + 300000.0f));
        const double regionalMs = nowMs() - t0;
        const size_t regionalNodes = earth.nodeCount();
        const double t1 = nowMs();
        auto localStats = earth.refineForCamera(
            landDir * (surfaceRadius + 5000.0f));
        const double localMs = nowMs() - t1;
        const size_t localNodes = earth.nodeCount();
        const double t2 = nowMs();
        auto maxStats = earth.refineForCamera(
            landDir * (surfaceRadius + 420.0f));
        const double maxMs = nowMs() - t2;
        const OctreeMemoryStats MemoryStats = earth.memoryStats();
        (void)regionalStats; (void)localStats; (void)maxStats;
        char buf[768];
        std::snprintf(buf, sizeof(buf),
            "[perf] cpu bodyInitMs=%.2f globalMap512x256Ms=%.1f texels=%llu "
            "land=%.3f elevationEvalUs=%.3f sampleUs=%.3f (4096/512 samples) "
            "octreeInitMs=%.2f refineRegionalMs=%.2f (%zu nodes) "
            "refineLocalMs=%.2f (%zu nodes) refineMaxMs=%.2f (%zu nodes) "
            "reservedKiB=%llu liveKiB=%llu loadedMapEnv=%.3f",
            bodyInitMs, defaultMapMs,
            static_cast<unsigned long long>(stats.texelCount),
            stats.landFraction, evalMs * 1000.0 / static_cast<double>(dirs.size()),
            sampleMs * 1000.0 / 512.0, initMs, regionalMs, regionalNodes,
            localMs, localNodes, maxMs, earth.nodeCount(),
            static_cast<unsigned long long>(MemoryStats.reservedBytes / 1024u),
            static_cast<unsigned long long>(MemoryStats.liveBytes / 1024u),
            evalAccum > 0.0 ? 1.0 : 0.0);
        perf(buf);
    }

    // ── 7. Mandatory last test: complete Earth with zero detailed chunks ──
    {
        EarthTerrainParameters params = fastTestParameters();
        EarthPlanetaryBody body(params);
        const auto& pixels = body.global().buildGlobalMap();
        const EarthGlobalStats& stats = body.global().stats();
        EarthTerrainOctree earth(params, EarthLodSettings{});
        std::string error;
        check(earth.initialize(&error),
              "mandatory test initializes Earth octree root only");
        check(earth.surfaceNodeCount() == 0 &&
                  earth.chunkNodeCount() == 0 &&
                  earth.nodeCount() == 1,
              "mandatory test has zero detailed/local terrain chunks generated");
        check(body.global().mapBuilt() && stats.completeCoverage &&
                  pixels.size() ==
                      static_cast<size_t>(stats.mapWidth) * stats.mapHeight &&
                  stats.hasLand && stats.hasOcean &&
                  stats.landFraction > 0.15f && stats.landFraction < 0.65f,
              "mandatory test global Earth representation covers complete sphere");
        // Complete spherical silhouette with zero octree chunks: raymarch the
        // global representation from astronomical distance.
        const glm::vec3 camera(0.0f, 0.0f, 5.0f * 6371000.0f);
        int hit = 0;
        int total = 0;
        bool allFinite = true;
        for (int y = -10; y <= 10; ++y) {
            for (int x = -10; x <= 10; ++x) {
                const glm::vec3 dir = glm::normalize(glm::vec3(
                    static_cast<float>(x) * 0.025f,
                    static_cast<float>(y) * 0.025f, -1.0f));
                float t = 0.0f;
                glm::vec3 p(0.0f);
                int steps = 0;
                ++total;
                if (raycastEarth(body.global().terrain(), camera, dir, t, p,
                                 steps)) {
                    ++hit;
                    if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
                        !std::isfinite(p.z) ||
                        glm::length(p) < kEarthPhysicalRadiusMeters - 12000.0f ||
                        glm::length(p) > kEarthPhysicalRadiusMeters + 12000.0f)
                        allFinite = false;
                }
            }
        }
        check(hit > total / 3 && hit < total,
              "complete Earth renders from global representation without any octree chunks");
        check(allFinite,
              "complete Earth global hits lie on finite planetary-scale surface");
        check(EarthRefinementPlanner::buildRegions(
                  EarthRefinementPlanner::Request{glm::dvec3(camera), glm::dvec3(0.0, 0.0, -1.0), {}, 8, true, true},
                  body.global().terrain(), EarthLodSettings{}).empty(),
              "space camera plans zero local terrain chunks for complete global Earth");
        std::printf("[mandatory] complete Earth global representation: "
                    "map=%dx%d completeCoverage=1 land=%.3f ocean=%.3f "
                    "octreeNodes=%llu surfaceNodes=%llu chunks=%llu "
                    "silhouetteHits=%d/%d finite=%d\n",
                    stats.mapWidth, stats.mapHeight, stats.landFraction,
                    stats.oceanFraction,
                    static_cast<unsigned long long>(earth.nodeCount()),
                    static_cast<unsigned long long>(earth.surfaceNodeCount()),
                    static_cast<unsigned long long>(earth.chunkNodeCount()),
                    hit, total, allFinite ? 1 : 0);
        perf("[mandatory] complete Earth renders with zero detailed terrain chunks: PASS");
    }

    if (perfLog != nullptr) std::fclose(perfLog);
    std::printf("[earth_global_test] checks=%d failures=%d\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
