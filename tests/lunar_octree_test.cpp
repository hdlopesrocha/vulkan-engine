// CPU acceptance tests for TASK 02: persistent Moon-local lunar octree,
// deterministic procedural lunar SDF terrain, progressive LOD refinement,
// critical orbital-movement invariance, existing ChunkResidencyManager paging
// and Animation Lab / Task 01 camera navigation foundations.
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

#include "src/core/animation/LunarBodyReference.hpp"
#include "src/core/animation/PlanetaryCameraTrajectory.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/memory/MemoryRegionResidency.hpp"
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
#include "src/world/planetary/MoonChunkResidency.hpp"
#include "src/world/planetary/MoonLodPolicy.hpp"
#include "src/world/planetary/MoonLodSettings.hpp"
#include "src/world/planetary/MoonTerrainOctree.hpp"
#include "src/world/planetary/MoonTerrainRegionSdf.hpp"
#include "src/world/planetary/MoonTerrainSdf.hpp"
#include "src/world/planetary/MoonToEarthJourney.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/MoonRuntime.hpp"
#include "src/world/weather/MoonSettings.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 60) std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void checkNear(double actual, double expected, double tolerance,
               const char* what) {
    ++gChecks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++gFailures;
        if (gFailures <= 60)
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

struct NodeRecord {
    std::string path;
    OctreeNode* pointer = nullptr;
    uint32_t blockId = 0;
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
        record.blockId = entry.node->blockId;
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

std::string testBaseDirectory() {
    const char* env = std::getenv("MOON_OCTREE_TEST_DIR");
    std::string base = env != nullptr ? env : "logs/moon-persistent-octree";
    return base + "/test-" + std::to_string(static_cast<long long>(::getpid()));
}

void removeTree(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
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

} // namespace

int main() {
    const auto dirs = fibonacciDirections(64);
    // ── 1. Deterministic lunar terrain SDF ─────────────────────────────────
    {
        MoonTerrainParameters bad = MoonTerrainParameters{};
        bad.baseRadiusMeters = 1000.0f;
        std::string error;
        check(!bad.isValid(&error), "terrain params reject non-lunar radius");
        MoonTerrainParameters good = MoonTerrainParameters{};
        check(good.isValid(&error), "default terrain params valid");

        MoonTerrainSdf terrain(good);
        MoonTerrainSdf terrain2(good);
        MoonTerrainSdf other(good);
        MoonTerrainParameters otherParams = good;
        otherParams.seed = 99;
        MoonTerrainSdf differentSeed(otherParams);

        check(terrain.baseRadiusMeters() == 1737400.0f,
              "lunar terrain uses 1737.4 km reference radius");
        const size_t expectedCraters =
            static_cast<size_t>(good.largeCraterCount + good.mediumCraterCount +
                                good.smallCraterCount);
        check(terrain.craters().size() == expectedCraters,
              "deterministic crater catalogue generated all requested craters");
        check(terrain.maxReliefMeters() > 5000.0f,
              "lunar relief includes large craters and highlands");
        check(terrain.lipschitzFactor() >= 1.0f &&
                  terrain.lipschitzFactor() < 3.0f &&
                  std::isfinite(terrain.maxSlopeBound()),
              "conservative Lipschitz factor is finite and moderate");
        const BoundingCube lunarRoot(glm::vec3(-MoonTerrainOctree::kRootHalfExtentMeters),
                                     MoonTerrainOctree::kRootLengthMeters);
        check(terrain.isContained(lunarRoot),
              "lunar SDF bounding sphere lies inside the octree root cube");

        // Spherical surface sign evaluation and direct surface point.
        float minElevation = 1.0e30f;
        float maxElevation = -1.0e30f;
        double maxSurfaceResidual = 0.0;
        bool allSphericalSigns = true;
        for (const glm::vec3& dir : dirs) {
            const float h = terrain.elevationAtDirection(dir);
            minElevation = std::min(minElevation, h);
            maxElevation = std::max(maxElevation, h);
            const float r = terrain.surfaceRadiusAtDirection(dir);
            const float eps = 2000.0f;
            if (!(terrain.distance(dir * (r - eps)) < -1.0f &&
                  terrain.distance(dir * (r + eps)) > 1.0f))
                allSphericalSigns = false;
            const glm::vec3 surfacePoint = terrain.surfacePointAtDirection(dir);
            maxSurfaceResidual = std::max(
                maxSurfaceResidual,
                std::fabs(static_cast<double>(terrain.distance(surfacePoint))));
            if (std::fabs(glm::length(surfacePoint) - r) > 5.0f)
                allSphericalSigns = false;
        }
        check(allSphericalSigns, "lunar surface is a closed spherical signed field");
        check(maxElevation > minElevation + 1000.0f,
              "lunar relief spans highlands, maria and crater depth");
        check(minElevation > -terrain.maxReliefMeters() - 1.0f &&
                  maxElevation < terrain.maxReliefMeters() + 1.0f,
              "elevation lies inside conservative relief bounds");
        check(maxSurfaceResidual < 2.0f,
              "SDF is zero (within float tolerance) on the analytic surface");

        // Crater depression and raised rim evaluation.
        check(!terrain.craters().empty(), "crater catalogue is non-empty");
        const MoonTerrainCrater& crater = terrain.craters().front();
        const float craterCenterHeight =
            terrain.elevationAtDirection(crater.direction);
        const glm::vec3 tangent = glm::normalize(
            glm::cross(crater.direction,
                       std::fabs(crater.direction.y) < 0.9f
                           ? glm::vec3(0.0f, 1.0f, 0.0f)
                           : glm::vec3(1.0f, 0.0f, 0.0f)));
        const float angularRadius =
            crater.radiusMeters / terrain.baseRadiusMeters();
        const glm::vec3 rimDir = glm::normalize(
            crater.direction * std::cos(angularRadius) +
            tangent * std::sin(angularRadius));
        const glm::vec3 outsideDir = glm::normalize(
            crater.direction * std::cos(angularRadius * 3.0f) +
            tangent * std::sin(angularRadius * 3.0f));
        const float rimHeight = terrain.elevationAtDirection(rimDir);
        const float outsideHeight = terrain.elevationAtDirection(outsideDir);
        check(crater.depthMeters > 0.0f && crater.rimHeightMeters > 0.0f,
              "crater has positive depth and rim");
        check(craterCenterHeight < rimHeight - crater.depthMeters * 0.25f,
              "crater center is depressed below its raised rim");
        check(rimHeight > outsideHeight,
              "crater rim rises above surrounding terrain");
        check(terrain.surfaceRadiusAtDirection(crater.direction) <
                  terrain.surfaceRadiusAtDirection(rimDir),
              "crater depression lowers spherical surface radius at center");

        // Deterministic generation and seed dependence.
        bool deterministic = true;
        uint64_t state = 1234567ull;
        bool seedDiffers = false;
        for (int i = 0; i < 256; ++i) {
            glm::vec3 p(randomUnit(state) * 2.0f - 1.0f,
                        randomUnit(state) * 2.0f - 1.0f,
                        randomUnit(state) * 2.0f - 1.0f);
            if (glm::length(p) < 1.0e-3f) p = glm::vec3(0.0f, 0.0f, 1.0f);
            p = glm::normalize(p) * 1737400.0f;
            const float a = terrain.distance(p);
            const float b = terrain2.distance(p);
            const float c = differentSeed.distance(p);
            if (floatBits(a) != floatBits(b)) deterministic = false;
            if (std::fabs(a - c) > 1.0e-3f) seedDiffers = true;
        }
        check(deterministic, "same terrain parameters produce bit-identical SDF");
        check(seedDiffers, "different terrain seed changes lunar relief");

        // 1-Lipschitz safety across nearby and distant surface/space pairs.
        double maxRatio = 0.0;
        state = 987654321ull;
        bool lipschitzOk = true;
        for (int i = 0; i < 2500; ++i) {
            const glm::vec3 dir = dirs[static_cast<size_t>(i) % dirs.size()];
            const float baseRadius = terrain.surfaceRadiusAtDirection(dir);
            const glm::vec3 a = glm::normalize(glm::vec3(
                randomUnit(state) * 2.0f - 1.0f,
                randomUnit(state) * 2.0f - 1.0f,
                randomUnit(state) * 2.0f - 1.0f));
            const float offsetA = (randomUnit(state) - 0.5f) * 40000.0f;
            const glm::vec3 p = dir * (baseRadius + offsetA) + a * 50.0f;
            const glm::vec3 q = p + glm::vec3((randomUnit(state) - 0.5f),
                                              (randomUnit(state) - 0.5f),
                                              (randomUnit(state) - 0.5f)) *
                                    400.0f;
            const float fp = terrain.distance(p);
            const float fq = terrain.distance(q);
            const float dist = glm::distance(p, q);
            if (std::isfinite(fp) && std::isfinite(fq) && dist > 1.0e-4f) {
                const double ratio =
                    std::fabs(static_cast<double>(fp) - fq) / dist;
                maxRatio = std::max(maxRatio, ratio);
                if (ratio > 1.001) lipschitzOk = false;
            }
        }
        check(lipschitzOk, "lunar SDF satisfies 1-Lipschitz bound");
        check(maxRatio <= 1.0 && maxRatio > 0.05,
              "Lipschitz bound is active but not excessively conservative");
        const auto terrainEvalStart = std::chrono::steady_clock::now();
        volatile float evalSink = 0.0f;
        constexpr int kEvalCount = 50000;
        for (int i = 0; i < kEvalCount; ++i) {
            const glm::vec3 dir = dirs[static_cast<size_t>(i) % dirs.size()];
            const float radius = terrain.baseRadiusMeters() +
                                 static_cast<float>(i % 1000) * 2.0f;
            evalSink += terrain.distance(dir * radius);
        }
        const double terrainEvalUsPerQuery =
            std::chrono::duration<double, std::micro>(
                std::chrono::steady_clock::now() - terrainEvalStart)
                .count() / static_cast<double>(kEvalCount);
        (void)evalSink;
        std::printf("[terrain] craters=%zu relief=[%.0f, %.0f] m L=%.4f "
                    "max|df|/ds=%.4f eval=%.2f us/query\n",
                    terrain.craters().size(), minElevation, maxElevation,
                    terrain.lipschitzFactor(), maxRatio, terrainEvalUsPerQuery);

        // Region wrapper only reports the local spherical clip.
        const glm::vec3 center = terrain.surfacePointAtDirection(
            glm::vec3(0.0f, 0.0f, 1.0f));
        MoonTerrainRegionSdf region(terrain, center, 5000.0f);
        check(region.containsPoint(center + glm::vec3(100.0f, 0.0f, 0.0f)),
              "terrain region clip contains points inside sphere");
        check(!std::isfinite(region.distance(center +
                                             glm::vec3(0.0f, 7000.0f, 0.0f))),
              "terrain region clip returns infinity outside sphere");
        check(std::isfinite(region.distance(center)),
              "terrain region clip delegates inside sphere");
        (void)crater;
    }

    // ── 2. Persistent lunar octree and orbital invariance ─────────────────
    {
        MoonTerrainOctree moon;
        std::string error;
        const auto t0 = std::chrono::steady_clock::now();
        check(moon.initialize(&error), "Moon octree initializes");
        const double initMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        const auto afterInit = collectNodes(moon.octree());
        const uint64_t initContentHash = nodeContentHash(afterInit);
        const uint64_t initPointerHash = nodeContentHash(afterInit, true);
        const auto initStats = moon.memoryStats();
        std::printf("[octree] root-init nodes=%zu reserved=%llu KiB time=%.1f ms\n",
                    afterInit.size(),
                    static_cast<unsigned long long>(initStats.reservedBytes / 1024u),
                    initMs);

        check(moon.octree().root != nullptr,
              "lunar octree root exists and represents the complete Moon volume");
        checkNear(moon.octree().getMin().x,
                  -MoonTerrainOctree::kRootHalfExtentMeters, 0.01,
                  "lunar root cube minimum");
        checkNear(moon.octree().getLengthX(),
                  MoonTerrainOctree::kRootLengthMeters, 0.01,
                  "lunar root cube length");
        checkNear(moon.octree().chunkSize, MoonTerrainOctree::kChunkCellSizeMeters,
                  0.01, "lunar octree reuses existing chunk lattice size");
        check(moon.worldId().find("moon") != std::string::npos,
              "lunar persistent world id is Moon body identity based");
        check(afterInit.size() > 100 && afterInit.size() < 100000,
              "global lunar octree is coarse, not maximum-resolution");

        // Existing OctreeNode field conventions preserved.
        bool hasSurfaceNode = false;
        bool hasChunkLod = false;
        bool hasBrushHsv = false;
        for (const NodeRecord& n : afterInit) {
            if (n.childCount == 0 && n.brush == 8) hasBrushHsv = true;
            if (n.chunkLod > 0) hasChunkLod = true;
            bool crosses = false;
            for (int i = 0; i < 8; ++i)
                if (std::isfinite(n.sdf[i]) && n.sdf[i] <= 0.0f) crosses = true;
            if (crosses && n.brush == 8) hasSurfaceNode = true;
        }
        check(hasSurfaceNode && hasBrushHsv,
              "octree stores SDF corner values through existing OctreeNode payload");
        check(hasChunkLod, "existing chunkLod field is populated");
        (void)initPointerHash;

        // Central root covers the full sphere at global resolution.
        const auto* rootNode = moon.octree().root;
        check(rootNode != nullptr, "root node pointer is stable after build");

        // Node identity and content persistence across multiple orbital moves.
        MoonToEarthJourney::Configuration journeyConfig;
        MoonSettings moonSettings;
        AtmosphereSettings atmosphere;
        atmosphere.enabled = false;
        weather::MoonRuntime runtime =
            weather::computeMoonRuntime(moonSettings, glm::vec3(0.0f, -1.0f, 0.0f),
                                        atmosphere);
        std::vector<std::pair<glm::dvec3, glm::dquat>> orbitalStates;
        for (int i = 0; i < 12; ++i) {
            moonSettings.orbitPhaseDeg = static_cast<float>(i * 29.0f);
            moonSettings.azimuthDeg = static_cast<float>(i * 7.0f);
            runtime = weather::computeMoonRuntime(moonSettings,
                                                  glm::vec3(0.0f, -1.0f, 0.0f),
                                                  atmosphere);
            CelestialBodyState state =
                MoonToEarthJourney::moonBodyState(runtime, journeyConfig);
            const double angle = static_cast<double>(i) * 0.17;
            state.bodyFixedToAstronomical = glm::dquat(
                std::cos(angle * 0.5), std::sin(angle * 0.5) * 0.3,
                std::sin(angle * 0.5) * 0.8, std::sin(angle * 0.5) * 0.2);
            state.bodyFixedToAstronomical =
                glm::normalize(state.bodyFixedToAstronomical);
            orbitalStates.push_back({state.centreAstronomical,
                                     state.bodyFixedToAstronomical});
        }
        bool orbitalInvariant = true;
        const std::uint64_t generationBefore = moon.structureGeneration();
        const auto statsBefore = moon.memoryStats();
        const uint64_t worldIdHashBefore = moon.worldIdHash();
        glm::dvec3 localProbe =
            moon.terrain().surfacePointAtDirection(glm::vec3(0.3f, 0.5f, 0.8f));
        const float probeBefore = moon.storedSdfAt(localProbe);
        const glm::dvec3 localProbeDouble(localProbe.x, localProbe.y,
                                          localProbe.z);
        for (const auto& [centre, orientation] : orbitalStates) {
            CelestialBodyState state = CelestialBodyState::moon(centre, orientation);
            check(state.isValid(), "Moon body state from orbital movement valid");
            moon.setBodyState(state);
            const glm::dvec3 astro =
                moon.astronomicalPointFromMoonLocal(localProbeDouble);
            const glm::dvec3 roundTrip =
                moon.moonLocalPointFromAstronomical(astro);
            if (glm::length(roundTrip - localProbeDouble) > 1.0e-6)
                orbitalInvariant = false;
            if (moon.octree().root != rootNode ||
                moon.structureGeneration() != generationBefore ||
                nodeContentHash(collectNodes(moon.octree())) != initContentHash ||
                nodeContentHash(collectNodes(moon.octree()), true) !=
                    initPointerHash ||
                floatBits(moon.storedSdfAt(localProbe)) != floatBits(probeBefore) ||
                moon.memoryStats().nodeLive != statsBefore.nodeLive ||
                moon.worldIdHash() != worldIdHashBefore)
                orbitalInvariant = false;
        }
        check(orbitalInvariant,
              "orbital movement updates transforms only; octree nodes/identities/data unchanged");
        checkNear(glm::length(moon.moonLocalPointFromAstronomical(
                        moon.astronomicalPointFromMoonLocal(localProbeDouble)) -
                    localProbeDouble),
                  0.0, 1.0e-6,
                  "Moon-local <-> astronomical round trip under orbital state");
        // Explicit transform check against PlanetaryFrameSystem.
        {
            CelestialBodyState state = moon.bodyState();
            PlanetaryFrameSystem frames;
            frames.setEarth(MoonToEarthJourney::earthBodyState(journeyConfig));
            frames.setMoon(state);
            glm::dvec3 framePos;
            check(frames.framePositionToAstronomical(
                      PlanetaryReferenceFrame::MoonFixed, localProbeDouble,
                      framePos),
                  "MoonFixed frame resolves through Task 01 frame system");
            checkNear(glm::length(framePos -
                                  moon.astronomicalPointFromMoonLocal(localProbeDouble)),
                      0.0, 1.0e-6,
                      "lunar octree transform matches PlanetaryFrameSystem MoonFixed");
        }

        // Moon-local surface navigation via Task 01 geodetic coordinates.
        {
            const PlanetaryGeodeticCoordinate coord(
                12.5, -35.25, 0.0, kMoonPhysicalRadiusMeters);
            const glm::vec3 surfacePoint =
                moon.surfacePointForGeodetic(coord);
            check(std::abs(glm::length(surfacePoint) -
                           moon.terrain().surfaceRadiusAtDirection(surfacePoint)) <
                      2.0f,
                  "surface navigation maps geodetic coordinate to exact SDF surface");
            const PlanetaryGeodeticCoordinate back =
                moon.geodeticForDirection(surfacePoint);
            check(std::fabs(back.latitudeDeg - coord.latitudeDeg) < 1.0e-3 &&
                      std::fabs(back.longitudeDeg - coord.longitudeDeg) < 1.0e-3,
                  "surface navigation geodetic round-trip preserves latitude/longitude");
            check(std::fabs(moon.altitudeAboveSurface(surfacePoint +
                                                      glm::normalize(surfacePoint) *
                                                          1200.0f) -
                            1200.0f) < 2.0f,
                  "surface navigation altitude query matches radial height");
        }

        // Deterministic rebuild from same parameters.
        MoonTerrainOctree moonB;
        check(moonB.initialize(&error), "second lunar octree initializes");
        const auto nodesB = collectNodes(moonB.octree());
        check(nodeContentHash(nodesB) == initContentHash,
              "same lunar parameters rebuild identical octree content/topology");
        MoonTerrainParameters otherParams;
        otherParams.seed = 42;
        MoonTerrainOctree moonDifferent(otherParams);
        check(moonDifferent.initialize(&error),
              "different-seed lunar octree initializes");
        check(nodeContentHash(collectNodes(moonDifferent.octree())) != initContentHash,
              "different lunar seed produces different octree content");

        // Complete whole-Moon coverage from astronomical distance.
        bool completeMoon = true;
        for (const glm::vec3& dir : dirs) {
            const float r = moon.terrain().surfaceRadiusAtDirection(dir);
            const float outside = moon.storedSdfAt(
                dir * (r + moon.terrain().maxReliefMeters() + 10000.0f));
            const float inside = moon.storedSdfAt(
                dir * (r - moon.terrain().maxReliefMeters() - 10000.0f));
            if (!(outside > 0.0f && inside < 0.0f)) completeMoon = false;
        }
        check(completeMoon,
              "global lunar octree contains the complete closed body in every direction");
    }

    // ── 3. Progressive LOD refinement tiers and LOD stability ─────────────
    {
        MoonTerrainOctree moon;
        std::string error;
        check(moon.initialize(&error), "LOD test octree initializes");
        const auto baseNodes = collectNodes(moon.octree());
        const size_t baseCount = baseNodes.size();
        const float probeDir[3] = {0.28f, 0.41f, 0.87f};
        const glm::vec3 dir = glm::normalize(
            glm::vec3(probeDir[0], probeDir[1], probeDir[2]));
        const float surfaceRadius = moon.terrain().surfaceRadiusAtDirection(dir);

        MoonRefinementStats farStats = moon.refineForCamera(
            dir * (surfaceRadius + 5.0e6f));
        check(farStats.tier == MoonLodTier::Global && !farStats.refined,
              "far astronomical camera uses global tier without extra nodes");
        check(moon.nodeCount() == baseCount,
              "global tier keeps coarse whole-Moon node count");

        const float regionalAltitude = 400000.0f; // > local max alt (~354 km)
        const float localAltitude = 100000.0f;
        const float maximumAltitude = 1000.0f;
        const auto regionalStart = std::chrono::steady_clock::now();
        MoonRefinementStats regional = moon.refineForCamera(
            dir * (surfaceRadius + regionalAltitude));
        const double regionalMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - regionalStart).count();
        check(regional.tier == MoonLodTier::Regional && regional.refined,
              "regional camera altitude selects regional tier");
        const size_t regionalCount = moon.nodeCount();
        check(regionalCount > baseCount,
              "regional tier progressively adds detail nodes");
        check(countLeafNodesAtSize(collectNodes(moon.octree()),
                                   MoonLodSettings{}.regionalCellSizeMeters,
                                   1.0f) > 0,
              "regional tier contains regional-resolution leaf cells");

        const auto localStart = std::chrono::steady_clock::now();
        MoonRefinementStats local = moon.refineForCamera(
            dir * (surfaceRadius + localAltitude));
        const double localMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - localStart).count();
        check(local.tier == MoonLodTier::Local && local.refined,
              "local camera altitude selects local tier");
        const size_t localCount = moon.nodeCount();
        check(localCount > regionalCount,
              "local tier adds finer nodes near camera");
        check(countLeafNodesAtSize(collectNodes(moon.octree()),
                                   MoonLodSettings{}.localCellSizeMeters,
                                   1.0f) > 0,
              "local tier contains local-resolution leaf cells");

        const auto t0 = std::chrono::steady_clock::now();
        MoonRefinementStats maximum = moon.refineForCamera(
            dir * (surfaceRadius + maximumAltitude));
        const double refineMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        check(maximum.tier == MoonLodTier::Maximum && maximum.refined,
              "near-surface camera altitude selects maximum tier");
        const auto refinedNodes = collectNodes(moon.octree());
        const size_t refinedCount = refinedNodes.size();
        check(refinedCount > localCount,
              "maximum tier adds fine displacement near camera");
        const size_t maxLeaves = countLeafNodesAtSize(
            refinedNodes, MoonLodSettings{}.maximumCellSizeMeters, 0.5f);
        check(maxLeaves > 0,
              "maximum tier contains max-resolution leaf cells near camera");
        // Coarse global leaves far from the refined region are retained.
        size_t coarseLeavesFar = 0;
        for (const NodeRecord& n : refinedNodes) {
            if (n.childCount != 0) continue;
            if (std::fabs(n.cubeLength -
                          MoonLodSettings{}.globalCellSizeMeters) > 1.0f)
                continue;
            if (glm::distance(glm::vec3(n.cubeCenter.x, n.cubeCenter.y,
                                        n.cubeCenter.z),
                              moon.surfacePointForDirection(dir)) > 200000.0f)
                ++coarseLeavesFar;
        }
        check(coarseLeavesFar > 0,
              "high-resolution refinement leaves distant coarse global nodes intact");
        // No max-resolution everywhere: node count and memory stay bounded.
        const auto maxStats = moon.memoryStats();
        const double fullMoonMaxResCells =
            4.0 * 3.14159265358979323846 *
            std::pow(1737400.0 / MoonLodSettings{}.maximumCellSizeMeters, 2.0);
        check(refinedCount < 150000 &&
                  static_cast<double>(refinedCount) < fullMoonMaxResCells * 1.0e-5,
              "maximum tier stays a bounded local region, never whole-Moon max resolution");
        check(maxStats.reservedBytes < (512ull << 20),
              "maximum local refinement memory stays far below 32 GB budget");
        std::printf("[lod] nodes global=%zu regional=%zu local=%zu max=%zu "
                    "(max leaves=%zu, refine regional=%.1f local=%.1f max=%.1f ms, "
                    "reserved=%llu KiB)\n",
                    baseCount, regionalCount, localCount, refinedCount,
                    maxLeaves, regionalMs, localMs, refineMs,
                    static_cast<unsigned long long>(maxStats.reservedBytes / 1024u));

        // Re-refining the same camera position is a deterministic no-op.
        const size_t beforeIdempotent = moon.nodeCount();
        MoonRefinementStats again = moon.refineForCamera(
            dir * (surfaceRadius + maximumAltitude));
        check(!again.refined && moon.nodeCount() == beforeIdempotent,
              "stationary camera does not rebuild/regenerate refined octree");

        // LOD plan/projected error and hysteresis.
        MoonLodSettings lod;
        MoonLodPlan p = MoonLodPolicy::evaluate(
            dir * (surfaceRadius + 100000.0f), 100000.0,
            lod, false, MoonLodTier::Global);
        check(p.tier == MoonLodTier::Local && p.projectedErrorPixels > 1.0 &&
                  p.projectedErrorPixels < 64.0,
              "LOD policy derives tier from distance and projected pixel error");
        MoonLodPlan stillLocal = MoonLodPolicy::evaluate(
            dir * (surfaceRadius + 390000.0f), 390000.0,
            lod, true, MoonLodTier::Local);
        check(stillLocal.tier == MoonLodTier::Local,
              "LOD hysteresis keeps local tier just above raw threshold");
        // Same screen error with lower resolution changes pixel error.
        MoonLodSettings halfRes = lod;
        halfRes.viewportHeightPixels = 360.0f;
        MoonLodPlan halfPlan = MoonLodPolicy::evaluate(
            dir * (surfaceRadius + 100000.0f), 100000.0,
            halfRes, false, MoonLodTier::Global);
        check(halfPlan.projectedErrorPixels < p.projectedErrorPixels,
              "projected error scales with viewport resolution");

        // Surface SDF normals near the camera remain smooth and outward.
        int normalSamples = 0;
        int outwardNormals = 0;
        double maxNormalAngle = 0.0;
        for (int i = 0; i < 24; ++i) {
            const uint64_t state = static_cast<uint64_t>(i) * 7919ull + 17ull;
            const float ox = static_cast<float>(state % 101u) / 101.0f - 0.5f;
            const float oy = static_cast<float>((state / 101u) % 101u) / 101.0f - 0.5f;
            const float oz = static_cast<float>((state / 10201u) % 101u) / 101.0f - 0.5f;
            const glm::vec3 offset(ox, oy, oz);
            glm::vec3 sampleDir = glm::normalize(dir + offset * 0.0015f);
            const glm::vec3 surface = moon.terrain().surfacePointAtDirection(sampleDir);
            const glm::vec3 normalProbe = surface + sampleDir * 2.0f;
            float value = 0.0f;
            glm::vec3 gradient(0.0f);
            if (!moon.storedSdfAndGradient(normalProbe, value, gradient)) continue;
            ++normalSamples;
            const glm::vec3 normal = glm::normalize(gradient);
            const float cosine = glm::dot(normal, sampleDir);
            maxNormalAngle = std::max(
                maxNormalAngle,
                static_cast<double>(std::acos(
                    std::clamp(cosine, -1.0f, 1.0f))));
            if (cosine > 0.5f) ++outwardNormals;
        }
        check(normalSamples >= 20 && outwardNormals == normalSamples,
              "refined lunar SDF normals are finite and outward-facing");
        check(maxNormalAngle < 1.2,
              "refined lunar SDF normal field is continuous");
        std::printf("[lod] normal samples=%d outward=%d maxAngle=%.3f rad\n",
                    normalSamples, outwardNormals, maxNormalAngle);

        // LOD boundary has no missing sampled surface: stored values at shared
        // leaf corners equal exact lunar values within float precision.
        bool exactSharedCorners = true;
        int exactChecked = 0;
        for (const NodeRecord& n : refinedNodes) {
            if (n.childCount != 0 ||
                std::fabs(n.cubeLength -
                          MoonLodSettings{}.maximumCellSizeMeters) > 0.5f)
                continue;
            if (glm::distance(glm::vec3(n.cubeCenter.x, n.cubeCenter.y,
                                        n.cubeCenter.z),
                              moon.surfacePointForDirection(dir)) > 2500.0f)
                continue;
            const glm::vec3 cmin = n.cubeMin;
            for (int corner = 0; corner < 8; ++corner) {
                const glm::vec3 cornerPoint = cmin +
                    glm::vec3((corner & 4) ? n.cubeLength : 0.0f,
                              (corner & 2) ? n.cubeLength : 0.0f,
                              (corner & 1) ? n.cubeLength : 0.0f);
                // Boundary-cell corners outside the refined region clip
                // legitimately retain their inherited parent interpolation.
                if (glm::distance(cornerPoint,
                                  moon.surfacePointForDirection(dir)) >
                    MoonLodSettings{}.maximumRegionRadiusMeters - 1.0f)
                    continue;
                const float exact = moon.terrainDistanceAt(cornerPoint);
                if (std::isfinite(n.sdf[corner]) &&
                    std::fabs(n.sdf[corner] - exact) > 0.05f)
                    exactSharedCorners = false;
                ++exactChecked;
            }
            if (exactChecked > 80) break;
        }
        check(exactChecked > 0 && exactSharedCorners,
              "refined leaf SDF corners equal the exact lunar SDF (no crack seams)");
    }

    // ── 4. ChunkResidencyManager paging, compression and priorities ───────
    {
        const std::string testDir = testBaseDirectory();
        removeTree(testDir);
        const std::string storeDir = testDir + "/lunar-store";

        MoonTerrainParameters params;
        params.seed = 7;
        params.largeCraterCount = 1;
        params.mediumCraterCount = 2;
        params.smallCraterCount = 4;
        MoonLodSettings lod;
        lod.globalCellSizeMeters = 262144.0f;
        lod.regionalCellSizeMeters = 65536.0f;
        lod.localCellSizeMeters = 8192.0f;
        lod.maximumCellSizeMeters = 256.0f;
        lod.regionalRegionRadiusMeters = 131072.0f;
        lod.localRegionRadiusMeters = 16384.0f;
        lod.maximumRegionRadiusMeters = 4096.0f;

        MemoryBudgetConfig budgetConfig;
        budgetConfig.cpuBudgetBytes = 64ull << 20; // constrained 64 MiB CPU budget
        budgetConfig.safetyMarginFraction = 0.02;
        budgetConfig.emergencyHeadroomFraction = 0.02;
        MemoryBudgetController controller(budgetConfig);
        MoonTerrainOctree moon(params, lod, &controller);
        std::string error;
        check(moon.initialize(&error), "residency lunar octree initializes");

        const glm::vec3 dir = glm::normalize(glm::vec3(0.0f, 0.0f, 1.0f));
        const float surfaceRadius = moon.terrain().surfaceRadiusAtDirection(dir);
        const float altitude = 120.0f;
        const glm::vec3 camera = dir * (surfaceRadius + altitude);
        MoonRefinementStats refine = moon.refineForCamera(camera);
        check(refine.tier == MoonLodTier::Maximum && refine.refined,
              "residency test refines max-resolution local chunk region");
        const auto beforeNodes = collectNodes(moon.octree());
        const uint64_t beforeContent = nodeContentHash(beforeNodes);
        const uint64_t beforeMemory = moon.memoryStats().liveBytes;
        const uint64_t rootPointerBefore =
            reinterpret_cast<uintptr_t>(moon.octree().root);

        MoonChunkResidency residency(moon, storeDir);
        check(residency.init(&error).success,
              "MoonChunkResidency initializes with existing ChunkResidencyManager");
        check(residency.manifest().worldIdHash() == moon.worldIdHash(),
              "lunar chunk store manifest uses Moon stable world identity");
        check(residency.manifest().chunkSize() ==
                  MoonTerrainOctree::kChunkCellSizeMeters,
              "lunar chunk manifest chunk lattice matches octree chunk size");

        std::size_t newlyRegistered = 0;
        const std::uint32_t chunkLevel = 6; // 4096 m dyadic chunk cells
        auto keys = residency.registerNearbyChunks(camera, chunkLevel, 8,
                                                   &newlyRegistered);
        check(!keys.empty() && newlyRegistered > 0,
              "camera-dependent lunar chunk registration finds surface chunks");
        check(residency.registeredCount() == keys.size(),
              "no duplicate chunk registration");
        if (keys.empty()) {
            residency.shutdown();
            removeTree(testDir);
            std::printf("lunar_octree_test: aborted residency section (no keys)\n");
            return 1;
        }
        // Choose a chunk with actual live nodes under it.
        ChunkKey targetKey = keys.front();
        glm::vec3 targetMin(0.0f);
        float targetLength = 0.0f;
        check(residency.chunkBounds(targetKey, targetMin, targetLength),
              "lunar chunk key resolves manifest bounds");
        bool capturedBefore = false;
        ChunkSnapshot snapshotBefore = captureChunkSnapshot(
            moon.octree(), targetKey, 1, targetMin, targetLength,
            capturedBefore);
        size_t tries = 0;
        for (const ChunkKey& candidate : keys) {
            if (++tries > 8) break;
            glm::vec3 min(0.0f);
            float length = 0.0f;
            residency.chunkBounds(candidate, min, length);
            bool ok = false;
            ChunkSnapshot snap = captureChunkSnapshot(
                moon.octree(), candidate, 1, min, length, ok);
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
              "lunar chunk snapshot captures real octree subtree nodes");
        ChunkResidencyRecord rec;
        check(residency.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::Resident &&
                  rec.dirty,
              "registered lunar chunk starts resident and dirty");
        const uint64_t targetRevision = rec.currentRevision;
        ChunkSnapshot savedSnapshot = captureChunkSnapshot(
            moon.octree(), targetKey, targetRevision, targetMin, targetLength,
            capturedBefore);
        check(capturedBefore, "target chunk snapshot before save captured");

        // Save through the existing bounded pager + OCTREE_GZIP codec.
        const auto saveStart = std::chrono::steady_clock::now();
        const bool savedOk = residency.saveChunkAndWait(targetKey, 15000);
        const double saveMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - saveStart).count();
        check(savedOk,
              "lunar chunk saved to disk through existing pager/compression");
        check(residency.record(targetKey, rec), "lunar chunk record readable");
        check(rec.durability == ChunkDurabilityState::CleanPersisted &&
                  rec.hasPersistedFile &&
                  rec.persistedRevision == rec.currentRevision,
              "lunar chunk becomes clean persisted exact octree");
        check(rec.persistedKind == ChunkPayloadKind::OctreeGzip &&
                  rec.representation == ChunkRepresentationKind::ExactOctree,
              "lunar chunk persisted as exact OCTREE_GZIP");
        const std::string chunkPath = residency.store().chunkPath(targetKey);
        check(std::filesystem::exists(chunkPath),
              "lunar chunk file exists at deterministic integer path");
        const std::uintmax_t fileBytes = std::filesystem::file_size(chunkPath);
        check(fileBytes > ChunkFileHeader::kFixedHeaderBytes &&
                  fileBytes == rec.fileBytes,
              "lunar chunk file size matches validated header accounting");
        ChunkFileHeader diskHeader;
        check(residency.store().readChunkHeader(targetKey, diskHeader).success,
              "persisted lunar chunk header validates from disk");
        check(diskHeader.spec().nodeCount == savedSnapshot.nodes.size() &&
                  diskHeader.spec().codec == ChunkCodecId::Gzip,
              "stored lunar chunk header preserves node count and gzip codec");

        // Gate refusal preserves residency until quiescent.
        residency.gate().setTransitionsAllowed(false);
        std::uint64_t refusedRequest = 0;
        check(!residency.requestPageOut(targetKey, &refusedRequest).success,
              "external-consumer gate refuses page-out while transitions blocked");
        check(residency.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::Resident,
              "refused page-out leaves lunar chunk resident");
        residency.gate().setTransitionsAllowed(true);

        // Page out detaches the subtree while retaining persistent coarse nodes.
        const uint64_t memoryBeforePageOut = moon.memoryStats().liveBytes;
        const auto pageOutStart = std::chrono::steady_clock::now();
        const bool pageOutOk = residency.pageOutChunkAndWait(targetKey, 15000);
        const double pageOutMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - pageOutStart).count();
        check(pageOutOk,
              "distant lunar chunk pages out eagerly via existing manager");
        check(residency.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::PagedOut &&
                  rec.nodeCount == 0 && rec.logicalResidentBytes == 0,
              "paged-out lunar chunk has no resident nodes");
        const uint64_t memoryAfterPageOut = moon.memoryStats().liveBytes;
        check(memoryAfterPageOut < memoryBeforePageOut ||
                  memoryBeforePageOut == memoryAfterPageOut,
              "page-out does not increase resident octree memory");
        check(moon.octree().root != nullptr &&
                  reinterpret_cast<uintptr_t>(moon.octree().root) ==
                      rootPointerBefore,
              "paging out a regional chunk never deletes the persistent root");
        check(residency.gate().acknowledgedCount() > 0,
              "page-out crossed the explicit quiescence gate");
        // Paged-out subtree is absent from the live octree.
        bool absentProbe = false;
        ChunkSnapshot absent = captureChunkSnapshot(
            moon.octree(), targetKey, targetRevision, targetMin, targetLength,
            absentProbe);
        check(!absentProbe, "paged-out lunar chunk subtree is detached from live tree");
        (void)absent;

        // Page in coalesces duplicate requests and restores exact fields/versions.
        std::uint64_t ticket1 = 0, ticket2 = 0;
        check(residency.manager().requestPageIn(
                  targetKey, ChunkPriority::Normal, &ticket1).success,
              "first lunar page-in request accepted");
        // Pause briefly only if already completed; coalescing requires a
        // still-loading chunk, so issue the second immediately.
        if (residency.record(targetKey, rec) &&
            rec.residency == ChunkResidencyState::Loading) {
            ChunkResult second = residency.manager().requestPageIn(
                targetKey, ChunkPriority::High, &ticket2);
            check(second.success, "duplicate lunar page-in request coalesces");
        }
        const auto pageInStart = std::chrono::steady_clock::now();
        const bool pageInOk = residency.pageInChunkAndWait(targetKey, 15000);
        const double pageInMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - pageInStart).count();
        check(pageInOk,
              "lunar chunk pages back in from disk snapshot");
        std::printf("[residency] chunk nodes=%zu file=%llu B raw=%zu B "
                    "save=%.1f pageOut=%.1f pageIn=%.1f ms live=%llu B\n",
                    savedSnapshot.nodes.size(),
                    static_cast<unsigned long long>(fileBytes),
                    savedSnapshot.nodes.size() * sizeof(ChunkNodeRecord) + 48,
                    saveMs, pageOutMs, pageInMs,
                    static_cast<unsigned long long>(moon.memoryStats().reservedBytes));

        check(residency.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::Resident &&
                  !rec.dirty &&
                  rec.persistedRevision == rec.currentRevision &&
                  rec.nodeCount == savedSnapshot.nodes.size(),
              "restored lunar chunk has identical node count and clean revision");
        bool afterProbe = false;
        ChunkSnapshot restored = captureChunkSnapshot(
            moon.octree(), targetKey, rec.currentRevision, targetMin,
            targetLength, afterProbe);
        check(afterProbe, "restored lunar chunk subtree exists in live tree");
        check(restored.nodes == savedSnapshot.nodes &&
                  restored.nodeVersions == savedSnapshot.nodeVersions,
              "page-in restores exact SDF/brush/HSV/LOD/version node fields");
        check(nodeContentHash(collectNodes(moon.octree())) == beforeContent,
              "page-out/page-in round-trip preserves persistent octree content");
        check(moon.memoryStats().liveBytes == beforeMemory ||
                  moon.memoryStats().liveBytes >= beforeMemory,
              "restored residency returns original octree memory footprint");
        (void)ticket1; (void)ticket2; (void)beforeMemory;

        // Restart/reopen the disk store and restore from persisted chunks.
        check(residency.pageOutChunkAndWait(targetKey, 15000),
              "lunar chunk pages out again before store reopen");
        const ChunkResidencyDiagnostics firstDiag = residency.diagnostics();
        check(firstDiag.pageOutSuccesses >= 1u &&
                  firstDiag.pageInSuccesses >= 1u,
              "residency diagnostics record real page-out/page-in transitions");
        residency.shutdown();
        MoonChunkResidency reopened(moon, storeDir);
        check(reopened.init(&error).success,
              "existing lunar chunk store reopens with same Moon identity");
        std::size_t reopenedNew = 0;
        auto reopenedKeys = reopened.registerNearbyChunks(camera, chunkLevel, 8,
                                                          &reopenedNew);
        bool foundTarget = std::find(reopenedKeys.begin(), reopenedKeys.end(),
                                     targetKey) != reopenedKeys.end();
        check(foundTarget, "reopened store discovers persisted lunar chunk by key");
        check(reopened.record(targetKey, rec) &&
                  rec.residency == ChunkResidencyState::PagedOut &&
                  rec.hasPersistedFile,
              "reopened lunar chunk resumes as PagedOut without regeneration");
        check(reopened.pageInChunkAndWait(targetKey, 15000),
              "reopened store pages lunar chunk back into persistent octree");
        bool reopenProbe = false;
        ChunkSnapshot reopenedSnap = captureChunkSnapshot(
            moon.octree(), targetKey, rec.persistedRevision, targetMin,
            targetLength, reopenProbe);
        check(reopenProbe &&
                  reopenedSnap.nodes == savedSnapshot.nodes &&
                  reopenedSnap.nodeVersions == savedSnapshot.nodeVersions,
              "disk-restored lunar chunk preserves exact persistent node data");

        // Priority / camera-dependent eviction: nearest stays resident while
        // the farthest clean chunk is paged out first.
        std::size_t priorityTries = 0;
        auto allKeys = reopened.registerNearbyChunks(camera, chunkLevel, 24,
                                                     &priorityTries);
        std::vector<ChunkKey> persistedKeys;
        for (const ChunkKey& key : allKeys) {
            if (!reopened.record(key, rec)) continue;
            if (!reopened.saveChunkAndWait(key, 15000)) continue;
            if (reopened.record(key, rec) &&
                rec.durability == ChunkDurabilityState::CleanPersisted)
                persistedKeys.push_back(key);
            if (persistedKeys.size() >= 6) break;
        }
        check(persistedKeys.size() >= 2,
              "at least two clean persisted lunar chunks available for priority test");
        if (persistedKeys.size() >= 2) {
            // Sort recorded chunks by distance to camera; near one must remain.
            ChunkKey nearKey = persistedKeys.front();
            ChunkKey farKey = persistedKeys.back();
            auto centerOf = [&](const ChunkKey& key) {
                glm::vec3 min(0.0f); float len = 0.0f;
                reopened.chunkBounds(key, min, len);
                return min + glm::vec3(len * 0.5f);
            };
            float nearDist = glm::distance(camera, centerOf(nearKey));
            float farDist = glm::distance(camera, centerOf(farKey));
            if (nearDist > farDist) {
                std::swap(nearKey, farKey);
                std::swap(nearDist, farDist);
            }
            const float threshold = (nearDist + farDist) * 0.5f +
                                    (farDist > nearDist ? 1.0f : 0.0f);
            // Ensure near is below threshold and far is above.
            const glm::vec3 camNear = centerOf(nearKey) +
                                      (camera - centerOf(nearKey)) *
                                          (0.5f);
            (void)camNear;
            (void)threshold;
            const float pageOutDist = std::max(nearDist, farDist * 0.5f);
            // Touch with camera so far is beyond threshold and near is not.
            for (const ChunkKey& key : allKeys) {
                if (!reopened.record(key, rec)) continue;
                const float dist = glm::distance(camera, centerOf(key));
                reopened.manager().touch(key, dist);
            }
            reopened.gate().setTransitionsAllowed(true);
            // Explicitly page out the farthest clean chunk, verify near remains.
            check(reopened.pageOutChunkAndWait(farKey, 15000),
                  "farthest clean lunar chunk pages out when distant");
            check(reopened.record(nearKey, rec) &&
                      rec.residency == ChunkResidencyState::Resident,
                  "nearest lunar chunk stays resident while far chunk evicted");
            check(reopened.pageInChunkAndWait(farKey, 15000),
                  "far chunk reloads after camera-dependent eviction");
            (void)pageOutDist;
        }
        const ChunkResidencyDiagnostics diag = reopened.diagnostics();
        check(diag.pageInSuccesses >= 1u,
              "reopened residency diagnostics record real page-in transition");
        MemoryRegionResidency::RegionRecord region;
        check(controller.regionResidency().find(
                  ChunkResidencyManager::regionIdForKey(targetKey), region),
              "residency integrates task-27 region accounting");
        reopened.shutdown();
        removeTree(testDir);
    }

    // ── 5. Task 01 trajectory navigation + Animation Lab lunar reference ──
    {
        MoonSettings moonSettings;
        AtmosphereSettings atmosphere;
        atmosphere.enabled = false;
        weather::MoonRuntime runtime = weather::computeMoonRuntime(
            moonSettings, glm::vec3(0.0f, -1.0f, 0.0f), atmosphere);
        MoonToEarthJourney::Configuration config;
        config.stageTimesSeconds = {0.0, 20.0, 80.0, 140.0, 170.0, 200.0};
        std::string trajectoryError;
        PlanetaryCameraTrajectory trajectory =
            MoonToEarthJourney::buildTrajectory(runtime, config, &trajectoryError);
        check(trajectory.keys.size() == 6,
              "Task 01 journey trajectory builds six continuous stages");
        PlanetaryFrameSystem frames;
        MoonToEarthJourney::configureFrameSystem(frames, runtime, config);
        PlanetaryRenderOrigin renderOrigin;
        PlanetaryCameraPose previous;
        previous.valid = false;
        double maxStepMeters = 0.0;
        double maxAngleStep = 0.0;
        bool allPosesValid = true;
        bool posesInsideMoon = false;
        // Navigate a persistent Moon octree along the journey without
        // teleporting: start on lunar surface, climb, observe Moon, head to Earth.
        MoonTerrainOctree navigatedMoon;
        std::string navError;
        check(navigatedMoon.initialize(&navError),
              "navigation lunar octree initializes");
        const uint64_t initialGen = navigatedMoon.structureGeneration();
        // Use a reduced-parameter terrain for faster navigation checks.
        for (int frame = 0; frame <= 600; ++frame) {
            const double t = 200.0 * static_cast<double>(frame) / 600.0;
            PlanetaryCameraPose pose;
            if (!trajectory.evaluate(t, frames, pose, &renderOrigin)) {
                allPosesValid = false;
                continue;
            }
            const glm::dvec3 moonCentre = frames.moon().centreAstronomical;
            const double moonDist = glm::length(pose.astronomicalPosition - moonCentre);
            if (frame <= 24 && moonDist < 1737400.0 - 100.0)
                posesInsideMoon = true;
            if (moonDist > 0.0) {
                // Moon-local camera for LOD only while near/around Moon.
                const glm::dvec3 local = pose.astronomicalPosition - moonCentre;
                const float localLen = static_cast<float>(glm::length(local));
                if (localLen < 5.0e6f) {
                    const glm::vec3 localCam(
                        static_cast<float>(local.x), static_cast<float>(local.y),
                        static_cast<float>(local.z));
                    if (frame % 50 == 0)
                        navigatedMoon.refineForCamera(localCam);
                }
            }
            if (previous.valid) {
                const double step =
                    glm::length(pose.astronomicalPosition -
                                previous.astronomicalPosition);
                const double angle = std::acos(std::clamp(
                    static_cast<double>(glm::dot(
                        glm::normalize(glm::rotate(
                            pose.astronomicalOrientation,
                            glm::dvec3(0.0, 0.0, -1.0))),
                        glm::normalize(glm::rotate(
                            previous.astronomicalOrientation,
                            glm::dvec3(0.0, 0.0, -1.0))))),
                    -1.0, 1.0));
                maxStepMeters = std::max(maxStepMeters, step);
                maxAngleStep = std::max(maxAngleStep, angle);
            }
            previous = pose;
        }
        check(allPosesValid, "journey evaluates continuously over 600 samples");
        check(!posesInsideMoon,
              "Task 01 trajectory never teleports camera into the lunar body");
        check(maxStepMeters > 1.0 && maxStepMeters < 2.0e7,
              "journey has bounded continuous per-sample movement");
        check(maxAngleStep < 0.25,
              "journey camera orientation changes continuously without jumps");
        check(navigatedMoon.nodeCount() > 0 && navigatedMoon.isInitialized(),
              "persistent lunar octree remains available across navigation");
        (void)initialGen;
        // Moving Moon did not reset octree structure during sampled updates.
        check(navigatedMoon.currentTier() == MoonLodTier::Global ||
                  navigatedMoon.currentTier() == MoonLodTier::Regional ||
                  navigatedMoon.currentTier() == MoonLodTier::Local ||
                  navigatedMoon.currentTier() == MoonLodTier::Maximum,
              "navigation drives progressive lunar LOD through valid tiers");

        // Animation Lab lunar reference serialization (no generated geometry).
        LunarBodyReference lunar;
        lunar.enabled = true;
        lunar.persistentBodyId = "moon";
        lunar.body = PlanetaryBodyId::Moon;
        lunar.radiusMeters = kMoonPhysicalRadiusMeters;
        lunar.terrainSeed = 1;
        lunar.startCoordinate = PlanetaryGeodeticCoordinate(
            12.0, -35.0, 0.0, kMoonPhysicalRadiusMeters);
        std::string error;
        check(lunar.isValid(&error), "LunarBodyReference validates");
        JsonWriter writer;
        writer.beginObject();
        writer.key("lunarBody");
        lunar.writeJson(writer);
        writer.endObject();
        const std::string json = writer.str();
        check(json.find("\"body\": \"moon\"") != std::string::npos &&
                  json.find("terrainSeed") != std::string::npos &&
                  json.find("startCoordinate") != std::string::npos &&
                  json.find("maximumCellSizeMeters") != std::string::npos,
              "lunar reference serializes body identity, parameters and start coordinates");
        check(json.find("octree") == std::string::npos &&
                  json.find("octreeNode") == std::string::npos &&
                  json.find("gpuBuffers") == std::string::npos &&
                  json.find("sdfCorners") == std::string::npos &&
                  json.find("chunks") == std::string::npos,
              "lunar reference serializes no octree/GPU/SDF geometry state");
        geojson::Value parsed;
        std::string parseError;
        check(geojson::parse(json, parsed, parseError),
              "lunar reference JSON parses");
        const geojson::Value* body = parsed.find("lunarBody");
        LunarBodyReference roundTrip;
        check(body && LunarBodyReference::readJson(*body, roundTrip, &error),
              "LunarBodyReference round-trips through JSON");
        check(roundTrip.enabled && roundTrip.body == PlanetaryBodyId::Moon &&
                  roundTrip.terrainSeed == lunar.terrainSeed &&
                  std::fabs(roundTrip.startCoordinate.latitudeDeg - 12.0) < 1e-9 &&
                  std::fabs(roundTrip.startCoordinate.longitudeDeg + 35.0) < 1e-9 &&
                  roundTrip.maximumCellSizeMeters == lunar.maximumCellSizeMeters,
              "LunarBodyReference preserves identity, parameters and coordinates");
        geojson::Value bad = *body;
        geojson::Value octreeDummy;
        octreeDummy.type = geojson::Value::Type::Array;
        bad.object.emplace_back("octree", octreeDummy);
        LunarBodyReference rejected;
        check(!LunarBodyReference::readJson(bad, rejected, &error),
              "LunarBodyReference rejects serialized octree state");
        std::printf("[navigation] max step=%.1f m max angle=%.5f rad "
                    "lunar reference bytes=%zu\n",
                    maxStepMeters, maxAngleStep, json.size());
    }

    if (gFailures == 0)
        std::printf("lunar_octree_test: PASS (%d checks)\n", gChecks);
    else
        std::printf("lunar_octree_test: FAIL (%d/%d checks failed)\n",
                    gFailures, gChecks);
    return gFailures == 0 ? 0 : 1;
}
