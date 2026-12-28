// Phase 4 CPU diagnostic map fixture for both Open World terrain generators.
// Builds either the Classic fBM or Fibonacci Curves surface, wraps it with the
// optional geological formation layer, resolves authored + procedural linear
// features against the shared EnvironmentalField, applies the conservative
// RoadModifiedTerrainSurface and writes PPM diagnostic maps plus a JSON
// summary.
//
// Build/run: scripts/generate_linear_feature_maps.sh [classic|fibonacci]

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearFeatureMaterialResolver.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/linear/RoadModifiedTerrainSurface.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"

namespace {

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

std::uint32_t mixHash(std::uint32_t value) {
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return value;
}

void writePpm(const std::string& path, int width, int height,
              const std::vector<std::uint8_t>& rgb) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << width << " " << height << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()),
              static_cast<std::streamsize>(rgb.size()));
}

std::array<std::uint8_t, 3> heat(float value) {
    const float t = clamp01(value);
    const auto r = static_cast<std::uint8_t>(
        clamp01(1.6f * t - 0.25f) * 255.0f);
    const auto g = static_cast<std::uint8_t>(
        clamp01(1.4f * (1.0f - std::fabs(2.0f * t - 1.0f))) * 255.0f);
    const auto b = static_cast<std::uint8_t>(
        clamp01(1.4f * (1.0f - t) - 0.25f) * 255.0f);
    return {r, g, b};
}

std::array<std::uint8_t, 3> featureColor(std::size_t index) {
    static constexpr std::array<std::array<std::uint8_t, 3>, 6> colors = {{
        {244, 216, 96}, {110, 196, 255}, {130, 220, 140},
        {255, 140, 96}, {220, 140, 230}, {180, 180, 180},
    }};
    return colors[index % colors.size()];
}

std::array<std::uint8_t, 3> materialColor(int material) {
    const float hue =
        static_cast<float>(static_cast<std::uint32_t>(material) * 37u % 360u) /
        360.0f;
    const float s = 0.60f;
    const float v = 0.88f;
    const float sector = hue * 6.0f;
    const int i = static_cast<int>(std::floor(sector));
    const float f = sector - static_cast<float>(i);
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - f * s);
    const float t = v * (1.0f - (1.0f - f) * s);
    float r = v, g = v, b = v;
    switch (i % 6) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return {static_cast<std::uint8_t>(r * 255.0f),
            static_cast<std::uint8_t>(g * 255.0f),
            static_cast<std::uint8_t>(b * 255.0f)};
}

LinearFeatureControlPoint cp(float x, float z, float width = 0.0f,
                             bool elevationConstraint = false,
                             float elevation = 0.0f) {
    LinearFeatureControlPoint p;
    p.position = glm::vec3(x, 0.0f, z);
    p.width = width;
    p.hasElevationConstraint = elevationConstraint;
    p.elevation = elevation;
    return p;
}

LinearFeature makeFeature(std::uint64_t id, std::string name,
                          LinearFeatureType type,
                          std::vector<LinearFeatureControlPoint> controls,
                          LinearFeatureSurface surface) {
    LinearFeature feature;
    feature.id = id;
    feature.name = std::move(name);
    feature.type = type;
    feature.generated = false;
    feature.controlPoints = std::move(controls);
    feature.style = defaultLinearFeatureStyle(type);
    feature.style.surface = surface;
    feature.sanitize();
    return feature;
}

glm::vec2 findDryEndpoint(const EnvironmentalField& field,
                          const LinearRouteRequest& baseRequest,
                          glm::vec2 target) {
    const BoundingBox& bounds = field.bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    glm::vec2 best = target;
    float bestDistance = std::numeric_limits<float>::max();
    const float step = 64.0f;
    for (float z = mn.z + step; z <= mx.z - step; z += step) {
        for (float x = mn.x + step; x <= mx.x - step; x += step) {
            LinearRouteCellSample sample;
            if (!LinearRoutePlanner::evaluateCell(field, x, z, baseRequest,
                                                  sample) ||
                !sample.valid || sample.hardBlocked) {
                continue;
            }
            const float d = glm::distance(glm::vec2(x, z), target);
            if (d < bestDistance) {
                bestDistance = d;
                best = glm::vec2(x, z);
            }
        }
    }
    return best;
}

} // namespace

int main(int argc, char** argv) {
    std::string algorithm = "classic";
    std::string outputDirectory;
    int size = 320;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--algorithm" && i + 1 < argc) algorithm = argv[++i];
        else if (arg == "--output" && i + 1 < argc)
            outputDirectory = argv[++i];
        else if (arg == "--size" && i + 1 < argc)
            size = std::atoi(argv[++i]);
    }
    if (outputDirectory.empty()) {
        std::cerr << "usage: linear_feature_debug_maps --output DIR "
                     "[--algorithm classic|fibonacci] [--size N]\n";
        return 2;
    }
    size = std::clamp(size, 32, 512);
    std::filesystem::create_directories(outputDirectory);

    const bool fibonacci =
        algorithm == "fibonacci" || algorithm == "fibonacci-curves";
    const OpenWorldTerrainSettings defaults;
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const float waterLevel =
        fibonacci ? defaults.fibonacci.waterLevel
                  : defaults.classicFbm.waterLevel;

    const auto baseStart = std::chrono::steady_clock::now();
    std::shared_ptr<HeightFunction> baseHeight;
    if (fibonacci) {
        baseHeight = std::make_shared<FibonacciTerrainSurface>(
            OpenWorldTerrainConfig::fibonacciParameters(), mapBox,
            OpenWorldTerrainConfig::kTileSize);
    } else {
        baseHeight = std::make_shared<OpenWorldSurface>(
            OpenWorldTerrainConfig::terrainParameters(), mapBox,
            OpenWorldTerrainConfig::kTileSize);
    }
    const double baseSurfaceMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - baseStart)
                                     .count();
    std::shared_ptr<const HeightFunction> baseHeightConst = baseHeight;
    std::shared_ptr<const SignedDistanceFunction> baseSdf =
        std::dynamic_pointer_cast<const SignedDistanceFunction>(baseHeight);
    if (!baseSdf) {
        std::cerr << "selected terrain does not implement SDF\n";
        return 1;
    }

    EnvironmentFieldConfig fieldConfig;
    fieldConfig.enabled = true;
    fieldConfig.seed = 0x5F1B0A21u;
    fieldConfig.sampleStepMeters = OpenWorldTerrainConfig::kTileSize;
    fieldConfig.formation.enabled = true;
    fieldConfig.formation.refinementLevel = 2;
    fieldConfig.cacheCapacity = 8192u;
    fieldConfig.sanitize();

    const auto geoStart = std::chrono::steady_clock::now();
    auto geologicalSurface = std::make_shared<GeologicalTerrainSurface>(
        baseHeightConst, baseSdf, mapBox, OpenWorldTerrainConfig::kTileSize,
        fieldConfig);
    const double geologicalMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - geoStart)
                                    .count();
    if (!geologicalSurface->valid() || !geologicalSurface->hasBakedGrid()) {
        std::cerr << "geological terrain surface unavailable\n";
        return 1;
    }
    std::shared_ptr<const HeightFunction> preRoadSurface = geologicalSurface;
    std::shared_ptr<const SignedDistanceFunction> preRoadSdf =
        geologicalSurface;

    const auto envStart = std::chrono::steady_clock::now();
    auto routeField = std::make_shared<EnvironmentalField>(
        preRoadSurface, mapBox, fieldConfig, waterLevel,
        geologicalSurface->formation());
    const double preRoadFieldMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - envStart)
                                      .count();
    if (!routeField->valid()) {
        std::cerr << "pre-road environmental field unavailable\n";
        return 1;
    }

    LinearFeature mainRoad = makeFeature(
        1, "Main Coastal Road", LinearFeatureType::MainRoad,
        {cp(-2400.0f, -900.0f, 12.0f), cp(-1200.0f, -100.0f, 12.0f),
         cp(-200.0f, 300.0f), cp(900.0f, -250.0f, 12.0f),
         cp(2200.0f, 600.0f, 12.0f)},
        LinearFeatureSurface::Asphalt);
    mainRoad.style.maxGrade = 0.09f;
    mainRoad.style.maxCutDepth = 5.0f;
    mainRoad.style.maxFillHeight = 4.0f;
    mainRoad.style.banking = 0.35f;
    mainRoad.sanitize();
    LinearFeature ruralRoad = makeFeature(
        2, "Rural Ridge Road", LinearFeatureType::RuralRoad,
        {cp(-1700.0f, 1300.0f), cp(-600.0f, 900.0f),
         cp(400.0f, 1250.0f), cp(1500.0f, 850.0f)},
        LinearFeatureSurface::Gravel);
    ruralRoad.style.maxGrade = 0.14f;
    ruralRoad.style.maxCutDepth = 3.0f;
    ruralRoad.style.maxFillHeight = 2.5f;
    ruralRoad.sanitize();
    LinearFeature trail = makeFeature(
        3, "Valley Hiking Trail", LinearFeatureType::HikingTrail,
        {cp(-1300.0f, -1400.0f), cp(-300.0f, -1100.0f),
         cp(500.0f, -1500.0f), cp(1400.0f, -1000.0f)},
        LinearFeatureSurface::NaturalTrail);
    trail.style.maxGrade = 0.30f;
    trail.style.maxCutDepth = 0.6f;
    trail.style.maxFillHeight = 0.6f;
    trail.sanitize();

    LinearRouteRequest routeRequest;
    routeRequest.id = 100;
    routeRequest.name = "Generated Cross-Island Route";
    routeRequest.type = LinearFeatureType::SecondaryRoad;
    routeRequest.seed = 0x4C465452u;
    routeRequest.gridStepMeters = 64.0f;
    routeRequest.searchPaddingMeters = 1600.0f;
    routeRequest.hardMaxSlope = 2.0f;
    routeRequest.hardMaxGrade = 1.0f;
    routeRequest.hardMinElevationAboveWater = 1.0f;
    routeRequest.corridorWeight = 0.2f;
    routeRequest.simplifyToleranceMeters = 56.0f;
    routeRequest.sanitize();
    const std::array<std::pair<glm::vec2, glm::vec2>, 4> endpointPairs = {{
        {glm::vec2(-1800.0f, -600.0f), glm::vec2(1800.0f, 600.0f)},
        {glm::vec2(-1200.0f, 300.0f), glm::vec2(1200.0f, -300.0f)},
        {glm::vec2(-800.0f, 0.0f), glm::vec2(800.0f, 0.0f)},
        {glm::vec2(-600.0f, 200.0f), glm::vec2(600.0f, -200.0f)},
    }};
    bool routePlanned = false;
    for (const auto& pair : endpointPairs) {
        LinearRouteRequest candidate = routeRequest;
        candidate.start =
            findDryEndpoint(*routeField, candidate, pair.first);
        candidate.end = findDryEndpoint(*routeField, candidate, pair.second);
        if (glm::distance(candidate.start, candidate.end) < 100.0f) continue;
        const LinearRouteResult probe =
            LinearRoutePlanner::plan(*routeField, candidate);
        if (probe.success && probe.controlPoints.size() >= 2) {
            routeRequest = candidate;
            routePlanned = true;
            std::cout << "generated route planned: ("
                      << candidate.start.x << ", " << candidate.start.y
                      << ") -> (" << candidate.end.x << ", "
                      << candidate.end.y << "), cost=" << probe.cost
                      << ", expanded=" << probe.expandedNodes
                      << ", controlPoints=" << probe.controlPoints.size()
                      << std::endl;
            break;
        }
        std::cerr << "route candidate failed: ("
                  << candidate.start.x << ", " << candidate.start.y
                  << ") -> (" << candidate.end.x << ", " << candidate.end.y
                  << "), violation=" << probe.hardConstraintViolation
                  << ", expanded=" << probe.expandedNodes << std::endl;
    }
    if (!routePlanned) {
        std::cerr << "no procedural route could be planned; continuing with "
                     "authored features only\n";
    }

    LinearFeatureConfig config;
    config.enabled = true;
    config.terrainModificationEnabled = true;
    config.vegetationClearanceEnabled = true;
    config.terrainGridStepMeters = 8.0f;
    config.paintTileMeters = 4.0f;
    config.seed = 0x4C465452u;
    config.features = {mainRoad, ruralRoad, trail};
    if (routePlanned) config.routeRequests = {routeRequest};
    config.sanitize();

    const auto resolveStart = std::chrono::steady_clock::now();
    std::vector<LinearFeature> resolved = LinearRoutePlanner::resolveRequests(
        *routeField, config, config.features);
    const double routeResolveMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - resolveStart)
                                      .count();
    const bool routeResolved = resolved.size() > config.features.size();
    LinearFeatureConfig buildConfig = config;
    buildConfig.features = resolved;
    buildConfig.routeRequests.clear();
    buildConfig.sanitize();

    const auto netStart = std::chrono::steady_clock::now();
    auto network = LinearFeatureNetwork::build(buildConfig, preRoadSurface,
                                               mapBox, waterLevel);
    const double networkMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - netStart)
                                 .count();
    if (!network || !network->valid()) {
        std::cerr << "linear feature network unavailable\n";
        return 1;
    }

    const auto surfaceStart = std::chrono::steady_clock::now();
    RoadModifiedTerrainSurface roadSurface(preRoadSurface, preRoadSdf,
                                           network, mapBox, 8.0f);
    const double modifiedSurfaceMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - surfaceStart)
                                         .count();
    if (!roadSurface.valid() || !roadSurface.hasBakedGrid()) {
        std::cerr << "road modified terrain surface unavailable\n";
        return 1;
    }

    std::vector<std::uint8_t> roadLayout(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> suitability(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> constraints(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> gradeMap(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> cutFillMap(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> clearanceMap(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> chunkMap(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> sdfMap(std::size_t(size) * size * 3u);
    std::vector<std::uint8_t> materialMap(std::size_t(size) * size * 3u);

    std::vector<glm::vec2> featureMin;
    std::vector<glm::vec2> featureMax;
    for (std::size_t i = 0; i < network->featureCount(); ++i) {
        glm::vec2 mn, mx;
        if (network->featureInfluenceBounds(i, mn, mx)) {
            featureMin.push_back(mn);
            featureMax.push_back(mx);
        } else {
            featureMin.emplace_back(0.0f);
            featureMax.emplace_back(0.0f);
        }
    }

    const glm::vec3 boundsMin = mapBox.getMin();
    const glm::vec3 boundsMax = mapBox.getMax();
    const float width = boundsMax.x - boundsMin.x;
    const float depth = boundsMax.z - boundsMin.z;
    std::size_t insideRoadPixels = 0;
    std::size_t insideShoulderPixels = 0;
    std::size_t influencedPixels = 0;
    std::size_t sdfSamples = 0;
    std::size_t sdfConservative = 0;
    std::size_t sdfSignOk = 0;
    std::size_t materialCountHistogram[128] = {};

    for (int row = 0; row < size; ++row) {
        const float z = boundsMin.z + (static_cast<float>(row) + 0.5f) *
                                          depth / static_cast<float>(size);
        for (int col = 0; col < size; ++col) {
            const float x = boundsMin.x + (static_cast<float>(col) + 0.5f) *
                                              width / static_cast<float>(size);
            const std::size_t pixel =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(size) +
                static_cast<std::size_t>(col);
            const std::size_t rgbIndex = pixel * 3u;

            EnvironmentFieldSample sample;
            const bool sampleOk = routeField->sample(
                x, z,
                EnvironmentProperty::Elevation | EnvironmentProperty::Slope |
                    EnvironmentProperty::Orientation |
                    EnvironmentProperty::Curvature |
                    EnvironmentProperty::RidgeValley |
                    EnvironmentProperty::GeologicalClass |
                    EnvironmentProperty::RockExposure |
                    EnvironmentProperty::RockHardness |
                    EnvironmentProperty::SoilClass |
                    EnvironmentProperty::SoilDepth |
                    EnvironmentProperty::Moisture |
                    EnvironmentProperty::FormationClass |
                    EnvironmentProperty::FormationStructure,
                sample);
            const float baseHeight =
                preRoadSurface->getHeightAt(x, z);

            LinearFeatureHit hit;
            const bool hasHit = network->closestPoint(x, z, hit);
            if (hasHit && hit.valid) {
                if (hit.insideRoad) ++insideRoadPixels;
                if (hit.insideShoulder) ++insideShoulderPixels;
                if (hit.insideInfluence) ++influencedPixels;
            }

            // Road layout: shaded elevation + coloured curved road/shoulder.
            const auto terrainTone = heat(
                clamp01((baseHeight + 80.0f) / 700.0f));
            std::array<std::uint8_t, 3> layout{
                static_cast<std::uint8_t>(terrainTone[0] * 0.42f),
                static_cast<std::uint8_t>(terrainTone[1] * 0.42f),
                static_cast<std::uint8_t>(terrainTone[2] * 0.42f)};
            if (hasHit && hit.insideShoulder) {
                const auto c = featureColor(hit.featureIndex);
                const float f = hit.insideRoad ? 1.0f : 0.55f;
                layout = {
                    static_cast<std::uint8_t>(c[0] * f + layout[0] * (1 - f)),
                    static_cast<std::uint8_t>(c[1] * f + layout[1] * (1 - f)),
                    static_cast<std::uint8_t>(c[2] * f + layout[2] * (1 - f))};
            }
            roadLayout[rgbIndex + 0] = layout[0];
            roadLayout[rgbIndex + 1] = layout[1];
            roadLayout[rgbIndex + 2] = layout[2];

            // Route suitability cost / hard constraints.
            LinearRouteCellSample routeCell;
            const bool routeOk = LinearRoutePlanner::evaluateCell(
                *routeField, x, z, routeRequest, routeCell);
            std::array<std::uint8_t, 3> suit = {18, 18, 22};
            std::array<std::uint8_t, 3> hard = {28, 28, 30};
            if (routeOk && routeCell.valid) {
                suit = heat(routeCell.hardBlocked
                                ? 0.02f
                                : std::min(routeCell.cost / 3.5f, 1.0f));
                if (routeCell.waterBlocked) hard = {30, 80, 190};
                else if (routeCell.slopeBlocked) hard = {200, 50, 45};
                else if (routeCell.hardBlocked) hard = {210, 130, 40};
                else hard = {48, 116, 78};
            }
            suitability[rgbIndex + 0] = suit[0];
            suitability[rgbIndex + 1] = suit[1];
            suitability[rgbIndex + 2] = suit[2];
            constraints[rgbIndex + 0] = hard[0];
            constraints[rgbIndex + 1] = hard[1];
            constraints[rgbIndex + 2] = hard[2];

            const float slope = (sampleOk && sample.properties !=
                                                EnvironmentProperty::None)
                                    ? sample.slope
                                    : 0.0f;
            const auto gradeColor = heat(std::clamp(slope / 0.8f, 0.0f, 1.0f));
            gradeMap[rgbIndex + 0] = gradeColor[0];
            gradeMap[rgbIndex + 1] = gradeColor[1];
            gradeMap[rgbIndex + 2] = gradeColor[2];

            // Cut/fill diverging map from exact network delta.
            const float delta = network->heightDeltaAt(x, z, baseHeight);
            std::array<std::uint8_t, 3> cfColor = {20, 22, 26};
            if (std::fabs(delta) >= 0.01f) {
                const float t = clamp01(std::fabs(delta) / 4.0f);
                if (delta < 0.0f) {
                    cfColor = {static_cast<std::uint8_t>(90 + 165 * t),
                               static_cast<std::uint8_t>(80 * (1 - t) +
                                                         40 * t),
                               static_cast<std::uint8_t>(60 * (1 - t))};
                } else {
                    cfColor = {static_cast<std::uint8_t>(40 * (1 - t)),
                               static_cast<std::uint8_t>(100 + 90 * t),
                               static_cast<std::uint8_t>(140 + 110 * t)};
                }
            }
            cutFillMap[rgbIndex + 0] = cfColor[0];
            cutFillMap[rgbIndex + 1] = cfColor[1];
            cutFillMap[rgbIndex + 2] = cfColor[2];

            const auto clearColor =
                heat(network->vegetationClearanceAt(x, z));
            clearanceMap[rgbIndex + 0] = clearColor[0];
            clearanceMap[rgbIndex + 1] = clearColor[1];
            clearanceMap[rgbIndex + 2] = clearColor[2];

            // 512 m chunk affected overlay.
            constexpr float kChunk = 512.0f;
            const int bx = static_cast<int>(std::floor(x / kChunk));
            const int bz = static_cast<int>(std::floor(z / kChunk));
            const float chunkMinX = static_cast<float>(bx) * kChunk;
            const float chunkMaxX = chunkMinX + kChunk;
            const float chunkMinZ = static_cast<float>(bz) * kChunk;
            const float chunkMaxZ = chunkMinZ + kChunk;
            bool affected = false;
            for (std::size_t i = 0; i < featureMin.size(); ++i) {
                if (featureMax[i].x < chunkMinX ||
                    featureMin[i].x > chunkMaxX ||
                    featureMax[i].y < chunkMinZ ||
                    featureMin[i].y > chunkMaxZ) {
                    continue;
                }
                affected = true;
                break;
            }
            const std::uint32_t h = mixHash(
                static_cast<std::uint32_t>(bx) * 73856093u ^
                static_cast<std::uint32_t>(bz) * 19349663u ^ 0x51ed270bu);
            std::array<std::uint8_t, 3> chunkColor{};
            if (affected) {
                chunkColor = {
                    static_cast<std::uint8_t>(100u + (h & 0x7fu)),
                    static_cast<std::uint8_t>(140u + ((h >> 8u) & 0x7fu)),
                    static_cast<std::uint8_t>(80u + ((h >> 16u) & 0x3fu))};
            } else {
                chunkColor = {
                    static_cast<std::uint8_t>(32u + (h & 0x1fu)),
                    static_cast<std::uint8_t>(32u + ((h >> 8u) & 0x1fu)),
                    static_cast<std::uint8_t>(36u + ((h >> 16u) & 0x1fu))};
            }
            chunkMap[rgbIndex + 0] = chunkColor[0];
            chunkMap[rgbIndex + 1] = chunkColor[1];
            chunkMap[rgbIndex + 2] = chunkColor[2];

            // Conservative SDF probe 4 m above the modified surface.
            const float roadH = roadSurface.getHeightAt(x, z);
            const float gap = 4.0f;
            const float sdfDistance =
                roadSurface.distance(glm::vec3(x, roadH + gap, z));
            ++sdfSamples;
            if (std::isfinite(sdfDistance)) {
                if (std::fabs(sdfDistance) <= gap + 1.0e-3f)
                    ++sdfConservative;
                if (sdfDistance >= 0.0f) ++sdfSignOk;
            }
            const float sdfRatio =
                std::isfinite(sdfDistance)
                    ? clamp01(std::fabs(sdfDistance) / gap)
                    : 0.0f;
            const auto sdfColor = heat(sdfRatio);
            sdfMap[rgbIndex + 0] = sdfColor[0];
            sdfMap[rgbIndex + 1] = sdfColor[1];
            sdfMap[rgbIndex + 2] = sdfColor[2];

            // Existing-material surface map along roads/shoulders.
            std::array<std::uint8_t, 3> matColor{
                static_cast<std::uint8_t>(terrainTone[0] * 0.34f),
                static_cast<std::uint8_t>(terrainTone[1] * 0.34f),
                static_cast<std::uint8_t>(terrainTone[2] * 0.34f)};
            if (hasHit && hit.insideShoulder) {
                const LinearFeature* feature =
                    network->featureAt(hit.featureIndex);
                if (feature != nullptr) {
                    const EnvironmentFieldSample* envPtr =
                        sampleOk ? &sample : nullptr;
                    const int material =
                        hit.insideRoad
                            ? LinearFeatureMaterialResolver::resolveSurface(
                                  feature->style.surface, envPtr,
                                  static_cast<std::uint64_t>(pixel) * 13u +
                                      feature->id)
                            : LinearFeatureMaterialResolver::resolveShoulder(
                                  feature->style.surface, envPtr,
                                  static_cast<std::uint64_t>(pixel) * 13u +
                                      feature->id);
                    matColor = materialColor(material);
                    if (material >= 0 && material < 128)
                        ++materialCountHistogram[material];
                }
            }
            materialMap[rgbIndex + 0] = matColor[0];
            materialMap[rgbIndex + 1] = matColor[1];
            materialMap[rgbIndex + 2] = matColor[2];

        }
    }

    writePpm(outputDirectory + "/road_layout.ppm", size, size, roadLayout);
    writePpm(outputDirectory + "/route_suitability.ppm", size, size,
             suitability);
    writePpm(outputDirectory + "/hard_constraints.ppm", size, size,
             constraints);
    writePpm(outputDirectory + "/terrain_grade.ppm", size, size, gradeMap);
    writePpm(outputDirectory + "/cut_fill.ppm", size, size, cutFillMap);
    writePpm(outputDirectory + "/vegetation_clearance.ppm", size, size,
             clearanceMap);
    writePpm(outputDirectory + "/affected_chunks.ppm", size, size, chunkMap);
    writePpm(outputDirectory + "/sdf_conservative.ppm", size, size, sdfMap);
    writePpm(outputDirectory + "/material_surface.ppm", size, size,
             materialMap);

    // Deterministic network repeatability signature on a fixed world grid.
    std::vector<float> signatureA;
    signatureA.reserve(64 * 3);
    for (int i = 0; i < 8; ++i) {
        for (int j = 0; j < 8; ++j) {
            const float x = -2400.0f + i * 680.0f;
            const float z = -1800.0f + j * 520.0f;
            const float base = preRoadSurface->getHeightAt(x, z);
            signatureA.push_back(network->heightDeltaAt(x, z, base));
            signatureA.push_back(network->vegetationClearanceAt(x, z));
            signatureA.push_back(network->modifiedHeightAt(x, z));
        }
    }
    auto networkAgain = LinearFeatureNetwork::build(
        buildConfig, preRoadSurface, mapBox, waterLevel);
    bool deterministic = networkAgain && networkAgain->valid() &&
                         networkAgain->featureCount() ==
                             network->featureCount();
    if (deterministic) {
        for (int i = 0, k = 0; i < 8 && deterministic; ++i) {
            for (int j = 0; j < 8; ++j) {
                const float x = -2400.0f + i * 680.0f;
                const float z = -1800.0f + j * 520.0f;
                const float base = preRoadSurface->getHeightAt(x, z);
                const float signature[3] = {
                    networkAgain->heightDeltaAt(x, z, base),
                    networkAgain->vegetationClearanceAt(x, z),
                    networkAgain->modifiedHeightAt(x, z)};
                for (float value : signature) {
                    if (signatureA[static_cast<std::size_t>(k++)] != value)
                        deterministic = false;
                }
            }
        }
    }

    // Profile feasibility and material histogram summary.
    std::size_t feasibleProfiles = 0;
    std::size_t totalProfiles = 0;
    for (std::size_t i = 0; i < network->featureCount(); ++i) {
        const LinearFeatureVerticalProfile* profile =
            network->profileAt(i);
        if (!profile || !profile->valid()) continue;
        ++totalProfiles;
        if (profile->constraintsFeasible()) ++feasibleProfiles;
    }
    std::vector<std::pair<int, std::size_t>> materialHistogram;
    for (int material = 0; material < 128; ++material) {
        if (materialCountHistogram[material] > 0) {
            materialHistogram.emplace_back(
                material, materialCountHistogram[material]);
        }
    }

    std::ofstream json(outputDirectory + "/summary.json");
    json << std::fixed << std::setprecision(4);
    json << "{\n"
         << "  \"algorithm\": \"" << (fibonacci ? "fibonacci" : "classic")
         << "\",\n"
         << "  \"seed\": " << fieldConfig.seed << ",\n"
         << "  \"map_size_m\": " << width << ",\n"
         << "  \"map_size_px\": " << size << ",\n"
         << "  \"authored_features\": " << config.features.size() << ",\n"
         << "  \"route_request_resolved\": "
         << (routeResolved ? "true" : "false") << ",\n"
         << "  \"generated_route_control_points\": "
         << (routeResolved
                 ? resolved.back().controlPoints.size()
                 : 0u)
         << ",\n"
         << "  \"network_features\": " << network->featureCount() << ",\n"
         << "  \"spatial_entries\": " << network->spatialEntryCount()
         << ",\n"
         << "  \"network_memory_bytes\": " << network->memoryBytes() << ",\n"
         << "  \"sdf_grid_cells\": "
         << roadSurface.grid().width() << "x"
         << roadSurface.grid().height() << ",\n"
         << "  \"modified_surface_memory_bytes\": "
         << roadSurface.memoryBytes() << ",\n"
         << "  \"base_surface_ms\": " << baseSurfaceMs << ",\n"
         << "  \"geological_surface_ms\": " << geologicalMs << ",\n"
         << "  \"pre_road_field_ms\": " << preRoadFieldMs << ",\n"
         << "  \"route_resolve_ms\": " << routeResolveMs << ",\n"
         << "  \"network_build_ms\": " << networkMs << ",\n"
         << "  \"modified_surface_build_ms\": " << modifiedSurfaceMs << ",\n"
         << "  \"feasible_profiles\": " << feasibleProfiles << ",\n"
         << "  \"total_profiles\": " << totalProfiles << ",\n"
         << "  \"deterministic\": "
         << (deterministic ? "true" : "false") << ",\n"
         << "  \"inside_road_pixels\": " << insideRoadPixels << ",\n"
         << "  \"inside_shoulder_pixels\": " << insideShoulderPixels << ",\n"
         << "  \"influenced_pixels\": " << influencedPixels << ",\n"
         << "  \"sdf_samples\": " << sdfSamples << ",\n"
         << "  \"sdf_conservative_samples\": " << sdfConservative << ",\n"
         << "  \"sdf_positive_above_samples\": " << sdfSignOk << ",\n"
         << "  \"maps\": [\"road_layout\", \"route_suitability\", "
            "\"hard_constraints\", \"terrain_grade\", \"cut_fill\", "
            "\"vegetation_clearance\", \"affected_chunks\", "
            "\"sdf_conservative\", \"material_surface\"],\n"
         << "  \"material_histogram\": {";
    for (std::size_t i = 0; i < materialHistogram.size(); ++i) {
        if (i) json << ", ";
        json << "\"" << materialHistogram[i].first << "\": "
             << materialHistogram[i].second;
    }
    json << "}\n}\n";
    json.close();

    std::cout << "linear feature debug maps: "
              << (fibonacci ? "fibonacci" : "classic") << " -> "
              << outputDirectory << " (network "
              << network->featureCount() << " features, grid "
              << roadSurface.grid().width() << "x"
              << roadSurface.grid().height() << ", route "
              << (routeResolved ? "generated" : "skipped")
              << ", deterministic=" << (deterministic ? "yes" : "no")
              << ")" << std::endl;
    return deterministic ? 0 : 1;
}
