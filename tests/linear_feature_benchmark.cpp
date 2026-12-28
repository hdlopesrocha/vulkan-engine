// Phase 4 CPU benchmark: terrain-aware linear feature curve/profile/network
// construction and queries, incremental conservative terrain wrapper updates,
// bounded A* route planning, vegetation clearance/density overhead, material
// resolution and both Open World terrain generators (Classic fBM and Fibonacci
// Curves). No GPU resources are created by this core CPU feature.
//
// Build/run: scripts/bench_linear_features.sh

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <sys/resource.h>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearFeatureCurve.hpp"
#include "src/world/linear/LinearFeatureMaterialResolver.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearFeatureVerticalProfile.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/linear/RoadModifiedTerrainSurface.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const std::size_t n = values.size();
    if (n % 2 == 1) return values[n / 2];
    return 0.5 * (values[n / 2 - 1] + values[n / 2]);
}

long peakRssKiB() {
    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
    return usage.ru_maxrss;
}

std::string cpuModelName() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos)
                return line.substr(colon + 1);
        }
    }
    return "unknown";
}

class RollingTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 120.0f + 32.0f * std::sin(x / 260.0f) *
                            std::cos(z / 310.0f) +
               11.0f * std::sin((x + 0.7f * z) / 115.0f) +
               0.01f * x;
    }
    float distance(const glm::vec3& p) const override {
        const float e = 0.5f;
        const float hx =
            (getHeightAt(p.x + e, p.z) - getHeightAt(p.x - e, p.z)) /
            (2.0f * e);
        const float hz =
            (getHeightAt(p.x, p.z + e) - getHeightAt(p.x, p.z - e)) /
            (2.0f * e);
        const float slope = std::sqrt(hx * hx + hz * hz);
        return (p.y - getHeightAt(p.x, p.z)) /
               std::sqrt(1.0f + slope * slope);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
};

class BasinTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float r = std::sqrt(x * x + z * z);
        const float t = std::clamp((r - 120.0f) / 260.0f, 0.0f, 1.0f);
        const float s = t * t * (3.0f - 2.0f * t);
        return 140.0f - 180.0f * (1.0f - s) +
               12.0f * std::sin(x / 310.0f) * std::cos(z / 290.0f);
    }
};

LinearFeatureControlPoint cp(float x, float z, float width = 0.0f) {
    LinearFeatureControlPoint p;
    p.position = glm::vec3(x, 0.0f, z);
    p.width = width;
    return p;
}

LinearFeature makeRoad(std::uint64_t id, const std::string& name,
                       LinearFeatureType type,
                       const std::vector<glm::vec2>& points,
                       LinearFeatureSurface surface) {
    LinearFeature feature;
    feature.id = id;
    feature.name = name;
    feature.type = type;
    feature.style = defaultLinearFeatureStyle(type);
    feature.style.surface = surface;
    for (const glm::vec2& p : points)
        feature.controlPoints.push_back(cp(p.x, p.y));
    feature.sanitize();
    return feature;
}

std::vector<glm::vec2> arcPoints(float radius, float startAngle,
                                 float endAngle, int count) {
    std::vector<glm::vec2> out;
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const float t = count > 1
                            ? static_cast<float>(i) /
                                  static_cast<float>(count - 1)
                            : 0.0f;
        const float angle = glm::mix(startAngle, endAngle, t);
        const float r = radius * (1.0f + 0.10f * std::sin(t * 7.0f));
        out.emplace_back(std::cos(angle) * r, std::sin(angle) * r);
    }
    return out;
}

struct GeneratorMetrics {
    std::string algorithm;
    double baseSurfaceMs = 0.0;
    double networkBuildMs = 0.0;
    double wrapperBakeMs = 0.0;
    double heightQueryNs = 0.0;
    double sdfQueryNs = 0.0;
    double networkDeltaNs = 0.0;
    double updateMs = 0.0;
    std::size_t updatedNodes = 0;
    std::size_t gridNodes = 0;
    std::size_t networkBytes = 0;
    std::size_t wrapperBytes = 0;
    bool deterministic = true;
    bool sdfConservative = true;
};

} // namespace

int main(int argc, char** argv) {
    std::string outputDirectory;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output-dir" && i + 1 < argc)
            outputDirectory = argv[++i];
    }
    if (!outputDirectory.empty())
        std::filesystem::create_directories(outputDirectory);

    // ── Synthetic core benchmark (deterministic analytical terrain) ──────
    const auto terrain = std::make_shared<RollingTerrain>();
    const BoundingBox bounds(glm::vec3(-2048.0f, -128.0f, -2048.0f),
                             glm::vec3(2048.0f, 1024.0f, 2048.0f));

    // Curve/profile construction on a ~1.6 km curved road with 18 controls.
    const std::vector<glm::vec2> curvePoints =
        arcPoints(760.0f, -1.15f, 1.25f, 18);
    std::vector<LinearFeatureControlPoint> curveControls;
    curveControls.reserve(curvePoints.size());
    for (std::size_t i = 0; i < curvePoints.size(); ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(curvePoints.size() - 1);
        curveControls.push_back(
            cp(curvePoints[i].x, curvePoints[i].y, 8.0f + 4.0f * t));
    }
    const LinearFeatureStyle profileStyle =
        defaultLinearFeatureStyle(LinearFeatureType::MainRoad);
    std::vector<double> curveTimes;
    std::vector<double> profileTimes;
    for (int repeat = 0; repeat < 5; ++repeat) {
        const auto start = Clock::now();
        LinearFeatureCurve curve(curveControls, 8.0f);
        curveTimes.push_back(msSince(start));
        const auto pstart = Clock::now();
        LinearFeatureVerticalProfile profile;
        profile.build(curve, *terrain, profileStyle);
        profileTimes.push_back(msSince(pstart));
        (void)curve.lengthMeters();
    }
    const double curveBuildMs = median(curveTimes);
    const double profileBuildMs = median(profileTimes);

    LinearFeature mainRoad =
        makeRoad(1, "Main Curved Road", LinearFeatureType::MainRoad,
                 curvePoints, LinearFeatureSurface::Asphalt);
    mainRoad.style.banking = 0.35f;
    mainRoad.style.maxCutDepth = 6.0f;
    mainRoad.style.maxFillHeight = 5.0f;
    mainRoad.sanitize();
    LinearFeature ruralRoad =
        makeRoad(2, "Rural Connector", LinearFeatureType::RuralRoad,
                 {{-900.0f, -700.0f}, {-400.0f, -850.0f},
                  {150.0f, -600.0f}, {700.0f, -800.0f}},
                 LinearFeatureSurface::Gravel);
    ruralRoad.sanitize();
    LinearFeature trail =
        makeRoad(3, "Hiking Trail", LinearFeatureType::HikingTrail,
                 {{-1300.0f, 900.0f}, {-700.0f, 1150.0f},
                  {0.0f, 950.0f}, {700.0f, 1200.0f}},
                 LinearFeatureSurface::NaturalTrail);
    trail.sanitize();
    LinearFeature dirtTrack =
        makeRoad(4, "Local Dirt Track", LinearFeatureType::DirtTrack,
                 {{-750.0f, 300.0f}, {-500.0f, 450.0f},
                  {-250.0f, 320.0f}},
                 LinearFeatureSurface::Dirt);
    dirtTrack.sanitize();

    LinearFeatureConfig config;
    config.enabled = true;
    config.terrainModificationEnabled = true;
    config.vegetationClearanceEnabled = true;
    config.terrainGridStepMeters = 8.0f;
    config.paintTileMeters = 4.0f;
    config.seed = 0x4C465452u;
    config.features = {mainRoad, ruralRoad, trail, dirtTrack};
    config.sanitize();

    std::vector<double> networkTimes;
    for (int repeat = 0; repeat < 3; ++repeat) {
        const auto start = Clock::now();
        auto net = LinearFeatureNetwork::build(config, terrain, bounds, 0.0f);
        networkTimes.push_back(msSince(start));
        (void)net;
    }
    const double networkBuildMs = median(networkTimes);
    auto network = LinearFeatureNetwork::build(config, terrain, bounds, 0.0f);
    if (!network || !network->valid()) {
        std::cerr << "failed to build benchmark network\n";
        return 1;
    }

    // Sample-frame, hit, terrain-delta and clearance query latencies.
    constexpr int kQueries = 8192;
    std::vector<glm::vec2> queryPoints;
    queryPoints.reserve(kQueries);
    for (int i = 0; i < kQueries; ++i) {
        queryPoints.emplace_back(-1700.0f + (i % 128) * 26.7f,
                                 -1700.0f + ((i / 128) % 64) * 53.3f);
    }
    volatile double sink = 0.0;
    const auto frameStart = Clock::now();
    for (int i = 0; i < kQueries; ++i) {
        LinearFeatureSample sample;
        if (network->sampleFeatureNormalized(
                0, static_cast<float>(i % 97) / 96.0f, sample)) {
            sink += sample.position.y + sample.grade;
        }
    }
    const double frameSampleNs = msSince(frameStart) * 1.0e6 / kQueries;

    const auto hitStart = Clock::now();
    for (const glm::vec2& p : queryPoints) {
        LinearFeatureHit hit;
        if (network->closestPoint(p.x, p.y, hit)) {
            sink += hit.roadSurfaceElevation + hit.cutFillMeters;
        }
    }
    const double closestPointNs = msSince(hitStart) * 1.0e6 / kQueries;

    double checksum = 0.0;
    const auto deltaStart = Clock::now();
    for (const glm::vec2& p : queryPoints) {
        const float base = terrain->getHeightAt(p.x, p.y);
        checksum += network->heightDeltaAt(p.x, p.y, base);
    }
    const double heightDeltaNs = msSince(deltaStart) * 1.0e6 / kQueries;

    const auto clearanceStart = Clock::now();
    for (const glm::vec2& p : queryPoints) {
        checksum += network->vegetationClearanceAt(p.x, p.y);
    }
    const double clearanceNs =
        msSince(clearanceStart) * 1.0e6 / kQueries;
    (void)sink;

    // Material resolver & route planner latencies.
    EnvironmentFieldSample exposedEnv;
    exposedEnv.geologicalClass = GeologicalClass::ExposedRock;
    exposedEnv.rockExposure = 0.85f;
    exposedEnv.soilClass = SoilClass::Gravelly;
    const auto materialStart = Clock::now();
    int materialChecksum = 0;
    for (int i = 0; i < kQueries; ++i) {
        materialChecksum += LinearFeatureMaterialResolver::resolveSurface(
            static_cast<LinearFeatureSurface>(
                i % static_cast<int>(LinearFeatureSurface::Count)),
            (i & 1) ? &exposedEnv : nullptr,
            static_cast<std::uint64_t>(i) * 17u);
    }
    const double materialResolveNs =
        msSince(materialStart) * 1.0e6 / kQueries;
    (void)materialChecksum;

    // Route planner on a bounded basin field.
    const BoundingBox routeBounds(glm::vec3(-1024.0f, -128.0f, -1024.0f),
                                  glm::vec3(1024.0f, 1024.0f, 1024.0f));
    EnvironmentFieldConfig fieldConfig;
    fieldConfig.enabled = true;
    fieldConfig.seed = 0x5F1B0A21u;
    fieldConfig.sampleStepMeters = 16.0f;
    fieldConfig.cacheCapacity = 8192u;
    fieldConfig.sanitize();
    const auto basinHeight = std::make_shared<BasinTerrain>();
    const auto basinField = std::make_shared<EnvironmentalField>(
        basinHeight, routeBounds, fieldConfig, 0.0f);
    LinearRouteRequest routeRequest;
    routeRequest.type = LinearFeatureType::SecondaryRoad;
    routeRequest.name = "Benchmark Route";
    routeRequest.start = glm::vec2(-800.0f, 0.0f);
    routeRequest.end = glm::vec2(800.0f, 0.0f);
    routeRequest.gridStepMeters = 32.0f;
    routeRequest.searchPaddingMeters = 512.0f;
    routeRequest.hardMaxSlope = 2.0f;
    routeRequest.hardMaxGrade = 1.5f;
    routeRequest.corridorWeight = 0.0f;
    routeRequest.sanitize();
    std::vector<double> routeTimes;
    std::size_t routeExpanded = 0;
    std::size_t routeControlPoints = 0;
    float routeCost = 0.0f;
    std::vector<glm::vec2> firstRoute;
    bool routeDeterministic = true;
    for (int repeat = 0; repeat < 3; ++repeat) {
        const auto start = Clock::now();
        const LinearRouteResult result =
            LinearRoutePlanner::plan(*basinField, routeRequest);
        routeTimes.push_back(msSince(start));
        routeExpanded = result.expandedNodes;
        routeControlPoints = result.controlPoints.size();
        routeCost = result.cost;
        if (repeat == 0)
            firstRoute = result.controlPoints;
        else if (result.controlPoints != firstRoute)
            routeDeterministic = false;
        if (!result.success) {
            std::cerr << "benchmark route planning failed\n";
            return 1;
        }
    }
    const double routePlanMs = median(routeTimes);

    // Conservative modified terrain wrapper + incremental update.
    std::vector<double> wrapperTimes;
    for (int repeat = 0; repeat < 3; ++repeat) {
        const auto start = Clock::now();
        RoadModifiedTerrainSurface surface(terrain, terrain, network, bounds,
                                           8.0f);
        wrapperTimes.push_back(msSince(start));
        (void)surface.memoryBytes();
    }
    const double wrapperBakeMs = median(wrapperTimes);
    RoadModifiedTerrainSurface surface(terrain, terrain, network, bounds, 8.0f);
    if (!surface.valid() || !surface.hasBakedGrid()) {
        std::cerr << "benchmark modified terrain surface failed\n";
        return 1;
    }
    LinearFeature moved = dirtTrack;
    moved.controlPoints[1].position.x += 35.0f;
    moved.controlPoints[1].position.z -= 20.0f;
    moved.sanitize();
    const auto updatedNetwork = network->withUpdatedFeature(moved);
    double updateMs = 0.0;
    const auto updateStart = Clock::now();
    const bool updateOk = surface.updateNetwork(updatedNetwork, &updateMs);
    const double updateWallMs = msSince(updateStart);
    if (!updateOk) {
        std::cerr << "benchmark incremental surface update failed\n";
        return 1;
    }
    const std::size_t updatedNodes = surface.lastUpdatedNodeCount();
    const std::size_t gridNodes = surface.gridNodeCount();

    // Immediate query latencies on the modified surface.
    const auto surfaceQueryStart = Clock::now();
    double surfaceChecksum = 0.0;
    for (int i = 0; i < 4096; ++i) {
        const float x = -1600.0f + (i % 64) * 50.0f;
        const float z = -1200.0f + ((i / 64) % 64) * 38.0f;
        surfaceChecksum += surface.getHeightAt(x, z);
    }
    const double surfaceHeightNs = msSince(surfaceQueryStart) * 1.0e6 / 4096.0;
    const auto surfaceSdfStart = Clock::now();
    for (int i = 0; i < 4096; ++i) {
        const float x = -1600.0f + (i % 64) * 50.0f;
        const float z = -1200.0f + ((i / 64) % 64) * 38.0f;
        surfaceChecksum +=
            surface.distance(glm::vec3(x, terrain->getHeightAt(x, z) + 4.0f,
                                       z));
    }
    const double surfaceSdfNs = msSince(surfaceSdfStart) * 1.0e6 / 4096.0;
    (void)surfaceChecksum;
    bool syntheticSdfConservative = true;
    for (int i = 0; i < 512; ++i) {
        const float x = -1400.0f + (i % 32) * 90.0f;
        const float z = -1000.0f + ((i / 32) % 16) * 120.0f;
        const float h = surface.getHeightAt(x, z);
        const float gap = 6.0f;
        const float d = surface.distance(glm::vec3(x, h + gap, z));
        if (!std::isfinite(d) || std::fabs(d) > gap + 1.0e-3f ||
            d < -1.0e-4f) {
            syntheticSdfConservative = false;
        }
    }

    // Vegetation density field overhead with/without road clearance.
    VegetationDensityConfig densityConfig;
    densityConfig.enabled = true;
    densityConfig.seed = 0x5EEDBEEFu;
    densityConfig.sanitize();
    const auto envSim = std::make_shared<EnvironmentalField>(
        terrain, bounds, fieldConfig, 0.0f);
    const auto densityBase = std::make_shared<VegetationDensityField>(
        envSim, densityConfig, defaultVegetationProfiles());
    const auto densityRoad = std::make_shared<VegetationDensityField>(
        envSim, densityConfig, defaultVegetationProfiles(), network);
    const std::size_t meadowIndex =
        vegetationProfileIndexById("grass_meadow");
    double densitySink = 0.0;
    std::vector<double> densityBaseTimes;
    std::vector<double> densityRoadTimes;
    for (int repeat = 0; repeat < 3; ++repeat) {
        for (int mode = 0; mode < 2; ++mode) {
            const auto& field = mode == 0 ? densityBase : densityRoad;
            envSim->clearCache();
            const auto start = Clock::now();
            for (const glm::vec2& p : queryPoints) {
                VegetationDensitySample sample;
                if (field->sampleProfile(p.x, p.y, meadowIndex, sample))
                    densitySink += sample.density;
            }
            const double elapsed = msSince(start) * 1.0e6 / kQueries;
            if (mode == 0)
                densityBaseTimes.push_back(elapsed);
            else
                densityRoadTimes.push_back(elapsed);
        }
    }
    const double densityBaseNs = median(densityBaseTimes);
    const double densityRoadNs = median(densityRoadTimes);
    (void)densitySink;

    // Real Open World generators with the full 8.192 km conservative wrapper.
    const OpenWorldTerrainSettings defaults;
    const BoundingBox openWorldBounds(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const std::vector<glm::vec2> realRoadPoints = {
        {-1700.0f, -400.0f}, {-800.0f, 150.0f}, {100.0f, -80.0f},
        {950.0f, 420.0f}, {1750.0f, 250.0f}};
    LinearFeature realRoad =
        makeRoad(201, "Generator Benchmark Road",
                 LinearFeatureType::SecondaryRoad, realRoadPoints,
                 LinearFeatureSurface::Asphalt);
    realRoad.style.maxCutDepth = 5.0f;
    realRoad.style.maxFillHeight = 4.0f;
    realRoad.sanitize();
    LinearFeature realTrail =
        makeRoad(202, "Generator Benchmark Trail",
                 LinearFeatureType::HikingTrail,
                 {{-1100.0f, 850.0f}, {-200.0f, 620.0f},
                  {700.0f, 900.0f}},
                 LinearFeatureSurface::NaturalTrail);
    realTrail.sanitize();
    LinearFeatureConfig realConfig;
    realConfig.enabled = true;
    realConfig.terrainModificationEnabled = true;
    realConfig.vegetationClearanceEnabled = true;
    realConfig.features = {realRoad, realTrail};
    realConfig.sanitize();
    LinearFeature realMoved = realTrail;
    realMoved.controlPoints[1].position.z += 25.0f;
    realMoved.sanitize();

    std::vector<GeneratorMetrics> generators;
    for (int gen = 0; gen < 2; ++gen) {
        GeneratorMetrics metrics;
        metrics.algorithm = gen == 0 ? "classic" : "fibonacci";
        std::shared_ptr<HeightFunction> base;
        const auto baseStart = Clock::now();
        if (gen == 0) {
            base = std::make_shared<OpenWorldSurface>(
                OpenWorldTerrainConfig::terrainParameters(), openWorldBounds,
                OpenWorldTerrainConfig::kTileSize);
        } else {
            base = std::make_shared<FibonacciTerrainSurface>(
                OpenWorldTerrainConfig::fibonacciParameters(), openWorldBounds,
                OpenWorldTerrainConfig::kTileSize);
        }
        metrics.baseSurfaceMs = msSince(baseStart);
        std::shared_ptr<const HeightFunction> baseConst = base;
        std::shared_ptr<const SignedDistanceFunction> baseSdf =
            std::dynamic_pointer_cast<const SignedDistanceFunction>(base);
        const auto netStart = Clock::now();
        auto genNetwork = LinearFeatureNetwork::build(
            realConfig, baseConst, openWorldBounds,
            gen == 0 ? defaults.classicFbm.waterLevel
                     : defaults.fibonacci.waterLevel);
        metrics.networkBuildMs = msSince(netStart);
        if (!genNetwork || !genNetwork->valid()) {
            std::cerr << "generator benchmark network failed\n";
            return 1;
        }
        metrics.networkBytes = genNetwork->memoryBytes();
        const auto wrapperStart = Clock::now();
        RoadModifiedTerrainSurface genSurface(baseConst, baseSdf, genNetwork,
                                              openWorldBounds, 8.0f);
        metrics.wrapperBakeMs = msSince(wrapperStart);
        if (!genSurface.valid() || !genSurface.hasBakedGrid()) {
            std::cerr << "generator benchmark wrapper failed\n";
            return 1;
        }
        metrics.gridNodes = genSurface.gridNodeCount();
        metrics.wrapperBytes = genSurface.memoryBytes();

        constexpr int kGenQueries = 2048;
        const auto hstart = Clock::now();
        volatile double hsink = 0.0;
        for (int i = 0; i < kGenQueries; ++i) {
            const float x = -3500.0f + (i % 64) * 110.0f;
            const float z = -3000.0f + ((i / 64) % 32) * 190.0f;
            hsink += genSurface.getHeightAt(x, z);
        }
        metrics.heightQueryNs =
            msSince(hstart) * 1.0e6 / kGenQueries;
        const auto dstart = Clock::now();
        bool sdfGood = true;
        for (int i = 0; i < kGenQueries; ++i) {
            const float x = -3500.0f + (i % 64) * 110.0f;
            const float z = -3000.0f + ((i / 64) % 32) * 190.0f;
            const float h = genSurface.getHeightAt(x, z);
            const float d = genSurface.distance(glm::vec3(x, h + 5.0f, z));
            hsink += d;
            if (!std::isfinite(d) || std::fabs(d) > 5.0f + 1.0e-3f ||
                d < -1.0e-4f) {
                sdfGood = false;
            }
        }
        metrics.sdfQueryNs = msSince(dstart) * 1.0e6 / kGenQueries;
        metrics.sdfConservative = sdfGood;
        const auto nstart = Clock::now();
        volatile double ndelta = 0.0;
        for (int i = 0; i < kGenQueries; ++i) {
            const float x = -3500.0f + (i % 64) * 110.0f;
            const float z = -3000.0f + ((i / 64) % 32) * 190.0f;
            const float h = baseConst->getHeightAt(x, z);
            ndelta += genNetwork->heightDeltaAt(x, z, h);
        }
        metrics.networkDeltaNs =
            msSince(nstart) * 1.0e6 / kGenQueries;
        (void)hsink;
        (void)ndelta;
        auto genUpdated = genNetwork->withUpdatedFeature(realMoved);
        if (!genUpdated || !genUpdated->valid()) {
            std::cerr << "generator benchmark update network failed\n";
            return 1;
        }
        double genUpdateMs = 0.0;
        if (!genSurface.updateNetwork(genUpdated, &genUpdateMs)) {
            std::cerr << "generator benchmark surface update failed\n";
            return 1;
        }
        metrics.updateMs = genUpdateMs;
        metrics.updatedNodes = genSurface.lastUpdatedNodeCount();
        // Deterministic repeat signature across generator wrapper.
        auto genAgain = LinearFeatureNetwork::build(
            realConfig, baseConst, openWorldBounds,
            gen == 0 ? defaults.classicFbm.waterLevel
                     : defaults.fibonacci.waterLevel);
        for (int i = 0; i < 32 && metrics.deterministic; ++i) {
            const float x = -2000.0f + (i % 8) * 520.0f;
            const float z = -1600.0f + (i / 8) * 420.0f;
            const float baseH = baseConst->getHeightAt(x, z);
            if (genNetwork->heightDeltaAt(x, z, baseH) !=
                    genAgain->heightDeltaAt(x, z, baseH) ||
                genNetwork->vegetationClearanceAt(x, z) !=
                    genAgain->vegetationClearanceAt(x, z)) {
                metrics.deterministic = false;
            }
        }
        generators.push_back(metrics);
    }

    const long peakRss = peakRssKiB();
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"host_cpu\": \"" << cpuModelName() << "\",\n"
         << "  \"peak_rss_kib\": " << peakRss << ",\n"
         << "  \"curve_build_ms\": " << curveBuildMs << ",\n"
         << "  \"profile_build_ms\": " << profileBuildMs << ",\n"
         << "  \"network_build_ms\": " << networkBuildMs << ",\n"
         << "  \"feature_count\": " << network->featureCount() << ",\n"
         << "  \"spatial_entries\": " << network->spatialEntryCount() << ",\n"
         << "  \"network_memory_bytes\": " << network->memoryBytes() << ",\n"
         << "  \"frame_sample_ns\": " << frameSampleNs << ",\n"
         << "  \"closest_point_query_ns\": " << closestPointNs << ",\n"
         << "  \"height_delta_query_ns\": " << heightDeltaNs << ",\n"
         << "  \"clearance_query_ns\": " << clearanceNs << ",\n"
         << "  \"material_resolve_ns\": " << materialResolveNs << ",\n"
         << "  \"route_plan_ms\": " << routePlanMs << ",\n"
         << "  \"route_expanded_nodes\": " << routeExpanded << ",\n"
         << "  \"route_control_points\": " << routeControlPoints << ",\n"
         << "  \"route_cost\": " << routeCost << ",\n"
         << "  \"route_deterministic\": "
         << (routeDeterministic ? "true" : "false") << ",\n"
         << "  \"wrapper_bake_ms\": " << wrapperBakeMs << ",\n"
         << "  \"wrapper_grid_nodes\": " << gridNodes << ",\n"
         << "  \"wrapper_memory_bytes\": " << surface.memoryBytes() << ",\n"
         << "  \"wrapper_update_ms\": " << (updateMs > 0.0 ? updateMs
                                                          : updateWallMs)
         << ",\n"
         << "  \"wrapper_updated_nodes\": " << updatedNodes << ",\n"
         << "  \"wrapper_update_node_fraction\": "
         << static_cast<double>(updatedNodes) /
                static_cast<double>(std::max<std::size_t>(gridNodes, 1u))
         << ",\n"
         << "  \"wrapper_update_speedup\": "
         << (updateMs > 0.0 ? wrapperBakeMs / updateMs : 0.0) << ",\n"
         << "  \"surface_height_query_ns\": " << surfaceHeightNs << ",\n"
         << "  \"surface_sdf_query_ns\": " << surfaceSdfNs << ",\n"
         << "  \"synthetic_sdf_conservative\": "
         << (syntheticSdfConservative ? "true" : "false") << ",\n"
         << "  \"density_base_query_ns\": " << densityBaseNs << ",\n"
         << "  \"density_road_clearance_query_ns\": " << densityRoadNs
         << ",\n"
         << "  \"generators\": [\n";
    for (std::size_t i = 0; i < generators.size(); ++i) {
        const GeneratorMetrics& g = generators[i];
        json << "    {\"algorithm\": \"" << g.algorithm << "\", "
             << "\"base_surface_ms\": " << g.baseSurfaceMs << ", "
             << "\"network_build_ms\": " << g.networkBuildMs << ", "
             << "\"wrapper_bake_ms\": " << g.wrapperBakeMs << ", "
             << "\"height_query_ns\": " << g.heightQueryNs << ", "
             << "\"sdf_query_ns\": " << g.sdfQueryNs << ", "
             << "\"network_delta_ns\": " << g.networkDeltaNs << ", "
             << "\"wrapper_update_ms\": " << g.updateMs << ", "
             << "\"wrapper_updated_nodes\": " << g.updatedNodes << ", "
             << "\"wrapper_grid_nodes\": " << g.gridNodes << ", "
             << "\"network_memory_bytes\": " << g.networkBytes << ", "
             << "\"wrapper_memory_bytes\": " << g.wrapperBytes << ", "
             << "\"sdf_conservative\": "
             << (g.sdfConservative ? "true" : "false") << ", "
             << "\"deterministic\": "
             << (g.deterministic ? "true" : "false") << "}";
        if (i + 1 < generators.size()) json << ",";
        json << "\n";
    }
    json << "  ]\n}\n";

    if (!outputDirectory.empty()) {
        std::ofstream out(outputDirectory + "/benchmark.json");
        out << json.str();
    }
    std::cout << json.str();
    return 0;
}
