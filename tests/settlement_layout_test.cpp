// CPU contract test for TASK A4 settlement site, plot and street-front
// orchestration (area/block contracts, actual LinearFeatureNetwork frontage,
// EnvironmentalField terrain suitability, deterministic subdivision, A1 site
// generation and A2 root grouping/preflight). Vulkan-free.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/civilizations/BuildingMultiRootStamper.hpp"
#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingRootBudget.hpp"
#include "src/world/civilizations/BuildingSeedSubstream.hpp"
#include "src/world/civilizations/BuildingTypologyCapability.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/civilizations/SettlementArea.hpp"
#include "src/world/civilizations/SettlementBlock.hpp"
#include "src/world/civilizations/SettlementLayoutConfig.hpp"
#include "src/world/civilizations/SettlementLayoutPlanner.hpp"
#include "src/world/civilizations/SettlementLayoutRequest.hpp"
#include "src/world/civilizations/SettlementLayoutResult.hpp"
#include "src/world/civilizations/SettlementRootPartitioner.hpp"
#include "src/world/civilizations/SettlementTypologyChoice.hpp"
#include "src/world/history/HistoricalDatabase.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/environment/EnvironmentalField.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what, int line) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::cerr << "FAIL line " << line << ": " << what << "\n";
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

class FlatTerrain : public HeightFunction {
public:
    explicit FlatTerrain(float height = 50.0f) : height_(height) {}
    float getHeightAt(float, float) const override { return height_; }
private:
    float height_;
};

class SlopeTerrain : public HeightFunction {
public:
    SlopeTerrain(float base, float slopeX, float slopeZ = 0.0f)
        : base_(base), slopeX_(slopeX), slopeZ_(slopeZ) {}
    float getHeightAt(float x, float z) const override {
        return base_ + slopeX_ * x + slopeZ_ * z;
    }
private:
    float base_;
    float slopeX_;
    float slopeZ_;
};

using FieldPtr = std::shared_ptr<EnvironmentalField>;
using NetworkPtr = std::shared_ptr<const LinearFeatureNetwork>;

FieldPtr makeField(std::shared_ptr<HeightFunction> terrain,
                   float waterLevel = 0.0f,
                   float sampleStep = 2.0f) {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.sampleStepMeters = sampleStep;
    config.cacheCapacity = 4096u;
    const BoundingBox bounds(glm::vec3(-300.0f, -200.0f, -300.0f),
                             glm::vec3(300.0f, 300.0f, 300.0f));
    return std::make_shared<EnvironmentalField>(
        terrain, bounds, config, waterLevel);
}

LinearFeatureControlPoint cp(float x, float z, float width = 0.0f) {
    LinearFeatureControlPoint p;
    p.position = glm::vec3(x, 0.0f, z);
    p.width = width;
    return p;
}

NetworkPtr makeNetwork(std::shared_ptr<HeightFunction> terrain,
                       std::vector<LinearFeature> features) {
    LinearFeatureConfig config;
    config.enabled = true;
    config.terrainModificationEnabled = true;
    config.vegetationClearanceEnabled = true;
    config.features = std::move(features);
    config.sanitize();
    const BoundingBox bounds(glm::vec3(-300.0f, -200.0f, -300.0f),
                             glm::vec3(300.0f, 300.0f, 300.0f));
    return LinearFeatureNetwork::build(config, terrain, bounds, 0.0f);
}

LinearFeature roadAlongX(float halfLength, float z = 0.0f,
                         LinearFeatureType type = LinearFeatureType::RuralRoad,
                         uint64_t id = 1) {
    LinearFeature road;
    road.id = id;
    road.name = "road-" + std::to_string(id);
    road.type = type;
    road.controlPoints = {cp(-halfLength, z), cp(halfLength, z)};
    road.style = defaultLinearFeatureStyle(type);
    return road;
}

LinearFeature curvedRoad(uint64_t id = 7) {
    LinearFeature road;
    road.id = id;
    road.name = "curved-road";
    road.type = LinearFeatureType::RuralRoad;
    road.controlPoints = {
        cp(-85.0f, 2.0f), cp(-60.0f, -4.0f), cp(-30.0f, -7.0f),
        cp(0.0f, -2.0f), cp(30.0f, 7.0f), cp(60.0f, 8.0f),
        cp(85.0f, 0.0f)};
    road.style = defaultLinearFeatureStyle(LinearFeatureType::RuralRoad);
    return road;
}

SettlementArea rectangleArea(const std::string& id, double minX, double minZ,
                             double maxX, double maxZ) {
    SettlementArea area;
    area.id = id;
    area.name = "test-area";
    area.seed = 424242;
    area.boundary = {glm::dvec2(minX, minZ), glm::dvec2(maxX, minZ),
                     glm::dvec2(maxX, maxZ), glm::dvec2(minX, maxZ)};
    area.historicalContext = "test";
    area.character = "linear-village";
    return area;
}

SettlementTypologyChoice choice(const std::string& typology,
                                const std::string& style,
                                const std::string& region,
                                const std::string& period, int weight = 1,
                                int detailLevel = 1) {
    SettlementTypologyChoice c;
    c.typologyId = typology;
    c.styleId = style;
    c.regionId = region;
    c.periodId = period;
    c.year = 1850;
    c.weight = weight;
    c.detailLevel = detailLevel;
    return c;
}

SettlementLayoutConfig baseConfig() {
    SettlementLayoutConfig config;
    config.typologyDistribution = {
        choice("house", "portuguese-vernacular", "portugal-minho",
               "portuguese-19c", 1),
        choice("monte", "portuguese-vernacular", "portugal-alentejo",
               "portuguese-19c", 1)};
    config.minPlotFrontageMeters = 13.0;
    config.targetPlotFrontageMeters = 17.0;
    config.maxPlotFrontageMeters = 23.0;
    config.minPlotDepthMeters = 16.0;
    config.targetPlotDepthMeters = 20.0;
    config.maxPlotDepthMeters = 26.0;
    config.blockDepthMeters = 28.0;
    config.minPlotAreaSquareMeters = 120.0;
    config.minBuildableAreaSquareMeters = 15.0;
    config.frontageSetbackMeters = 1.5;
    config.sideSetbackMeters = 0.75;
    config.rearSetbackMeters = 1.0;
    config.minBuildingSeparationMeters = 2.0;
    config.roadShoulderClearanceMeters = 0.5;
    config.rootGroupCellSizeMeters = 55.0;
    config.rootLayerIds = {"SettlementRootA", "SettlementRootB",
                           "SettlementRootC", "SettlementRootD",
                           "SettlementRootE", "SettlementRootF",
                           "SettlementRootG", "SettlementRootH"};
    config.maxPlotSlopeRatio = 0.30;
    config.maxBuildingSlopeRatio = 0.15;
    config.maxPlotElevationRangeMeters = 12.0;
    config.maxFootprintElevationRangeMeters = 2.5;
    config.minWaterDistanceMeters = 0.0;
    config.rejectWaterBodies = false;
    config.maxFloodSusceptibility = 1.0;
    config.maxWetlandSuitability = 1.0;
    config.minElevationAboveWaterMeters = 0.0;
    return config;
}

SettlementLayoutRequest makeRequest(const SettlementArea& area,
                                    const SettlementLayoutConfig& config,
                                    const EnvironmentalField* field,
                                    const LinearFeatureNetwork* network) {
    SettlementLayoutRequest request;
    request.area = area;
    request.config = config;
    request.environmentField = field;
    request.roadNetwork = network;
    request.rootBudget.maxRootLengthMeters = 512.0f;
    return request;
}

bool hasErrorCode(const SettlementLayoutResult& result,
                  const std::string& code) {
    for (const SettlementLayoutDiagnostic& d : result.diagnostics)
        if (d.isError() && d.code == code) return true;
    return false;
}

bool hasWarningCode(const SettlementLayoutResult& result,
                    const std::string& code) {
    for (const SettlementLayoutDiagnostic& d : result.diagnostics)
        if (d.isWarning() && d.code == code) return true;
    return false;
}

bool hasSiteError(const BuildingSite& site, const std::string& code) {
    for (const SettlementLayoutDiagnostic& d : site.diagnostics)
        if (d.isError() && d.code == code) return true;
    return false;
}

double polygonMinEdgeDistance(const std::vector<glm::dvec2>& a,
                              const std::vector<glm::dvec2>& b) {
    double best = std::numeric_limits<double>::max();
    auto one = [&](const std::vector<glm::dvec2>& from,
                   const std::vector<glm::dvec2>& to) {
        for (const glm::dvec2& p : from)
            for (std::size_t j = 0; j < to.size(); ++j)
                best = std::min(best,
                                SettlementArea::distancePointToSegment(
                                    p, to[j],
                                    to[(j + 1) % to.size()]));
    };
    one(a, b);
    one(b, a);
    return best;
}

bool polygonsOverlap(const std::vector<glm::dvec2>& a,
                     const std::vector<glm::dvec2>& b) {
    for (std::size_t i = 0; i < a.size(); ++i) {
        const glm::dvec2& a0 = a[i];
        const glm::dvec2& a1 = a[(i + 1) % a.size()];
        for (std::size_t j = 0; j < b.size(); ++j) {
            const glm::dvec2& b0 = b[j];
            const glm::dvec2& b1 = b[(j + 1) % b.size()];
            const double o1 = (a1.x - a0.x) * (b0.y - a0.y) -
                              (a1.y - a0.y) * (b0.x - a0.x);
            const double o2 = (a1.x - a0.x) * (b1.y - a0.y) -
                              (a1.y - a0.y) * (b1.x - a0.x);
            const double o3 = (b1.x - b0.x) * (a0.y - b0.y) -
                              (b1.y - b0.y) * (a0.x - b0.x);
            const double o4 = (b1.x - b0.x) * (a1.y - b0.y) -
                              (b1.y - b0.y) * (a1.x - b0.x);
            if (((o1 > 1e-8 && o2 < -1e-8) || (o1 < -1e-8 && o2 > 1e-8)) &&
                ((o3 > 1e-8 && o4 < -1e-8) || (o3 < -1e-8 && o4 > 1e-8)))
                return true;
        }
    }
    auto strictInside = [](const std::vector<glm::dvec2>& poly,
                           const glm::dvec2& p) {
        if (!SettlementArea::pointInPolygon(poly, p, false, 1.0e-3))
            return false;
        double best = std::numeric_limits<double>::max();
        for (std::size_t k = 0; k < poly.size(); ++k)
            best = std::min(best,
                            SettlementArea::distancePointToSegment(
                                p, poly[k], poly[(k + 1) % poly.size()]));
        return best > 1.0e-3;
    };
    for (const glm::dvec2& p : a)
        if (strictInside(b, p)) return true;
    for (const glm::dvec2& p : b)
        if (strictInside(a, p)) return true;
    return false;
}

std::size_t peakRssKiB() {
    std::ifstream in("/proc/self/status");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("VmHWM:", 0) == 0) {
            std::istringstream s(line.substr(6));
            std::size_t value = 0;
            s >> value;
            return value;
        }
    }
    return 0;
}

struct Fixture {
    HistoricalDatabase db;
    BuildingTypologyRegistry registry;
    std::unique_ptr<BuildingTypologyResolver> resolver;
    Fixture() {
        std::string error;
        HistoricalDatabase::loadBuiltin(db, &error);
        registry = BuildingTypologyRegistry::fromDatabase(db);
        resolver = std::make_unique<BuildingTypologyResolver>(db, registry);
    }
    SettlementLayoutResult plan(const SettlementLayoutRequest& request) const {
        return SettlementLayoutPlanner::plan(request, db, registry, *resolver);
    }
};

void testAreaContracts(Fixture& fixture) {
    SettlementArea valid = rectangleArea("area-valid", -20, -10, 20, 10);
    std::string error;
    CHECK(valid.validate(&error));
    CHECK(std::fabs(valid.area() - 800.0) < 1.0e-6);
    glm::dvec2 mn, mx;
    CHECK(valid.bounds(mn, mx));
    CHECK(mn.x == -20.0 && mn.y == -10.0 && mx.x == 20.0 && mx.y == 10.0);
    CHECK(valid.contains(glm::dvec2(0.0, 0.0)));
    CHECK(!valid.contains(glm::dvec2(30.0, 0.0)));
    CHECK(valid.contains(glm::dvec2(20.0, 10.0)));

    SettlementArea nonFinite = valid;
    nonFinite.boundary[1].x = std::numeric_limits<double>::infinity();
    CHECK(!nonFinite.validate(&error));

    SettlementArea degenerate = valid;
    degenerate.boundary = {glm::dvec2(0, 0), glm::dvec2(1, 0),
                           glm::dvec2(2, 0)};
    CHECK(!degenerate.validate(&error));

    SettlementArea selfIntersect = valid;
    selfIntersect.boundary = {glm::dvec2(0, 0), glm::dvec2(10, 10),
                              glm::dvec2(10, 0), glm::dvec2(0, 10)};
    CHECK(!selfIntersect.validate(&error));

    SettlementArea zeroEdge = valid;
    zeroEdge.boundary = {glm::dvec2(0, 0), glm::dvec2(0, 0),
                         glm::dvec2(5, 0), glm::dvec2(5, 5)};
    CHECK(!zeroEdge.validate(&error));

    SettlementArea noId = valid;
    noId.id.clear();
    CHECK(!noId.validate(&error));

    SettlementArea badDensity = valid;
    badDensity.targetDensityBuildingsPerHectare = -1.0;
    CHECK(!badDensity.validate(&error));

    // Non-square, non-axis polygon is accepted and preserved verbatim.
    SettlementArea irregular;
    irregular.id = "irregular";
    irregular.seed = 99;
    irregular.boundary = {glm::dvec2(-30, -10), glm::dvec2(-5, -22),
                          glm::dvec2(25, -8), glm::dvec2(20, 18),
                          glm::dvec2(-12, 20)};
    CHECK(irregular.validate(&error));
    CHECK(irregular.toJson().isObject());
    SettlementArea roundTrip;
    CHECK(roundTrip.fromJson(irregular.toJson()));
    CHECK(roundTrip.id == irregular.id && roundTrip.seed == irregular.seed);
    CHECK(roundTrip.boundary.size() == irregular.boundary.size());
    CHECK(std::fabs(roundTrip.area() - irregular.area()) < 1.0e-6);

    // Area validation rejects malformed input without silent repair.
    SettlementLayoutRequest request = makeRequest(valid, baseConfig(), nullptr,
                                                  nullptr);
    SettlementLayoutResult missingField =
        fixture.plan(request); // terrain field missing is fatal
    CHECK(!missingField.success);
    CHECK(hasErrorCode(missingField, "terrain-field-missing"));

    auto terrain = std::make_shared<FlatTerrain>();
    auto field = makeField(terrain);
    auto network = makeNetwork(terrain, {roadAlongX(60.0f)});
    SettlementLayoutRequest badArea = makeRequest(nonFinite, baseConfig(),
                                                  field.get(), network.get());
    SettlementLayoutResult badAreaResult = fixture.plan(badArea);
    CHECK(!badAreaResult.success);
    CHECK(hasErrorCode(badAreaResult, "area-invalid"));

    // Area outside environment bounds is rejected.
    SettlementLayoutRequest outside = makeRequest(
        rectangleArea("outside", 400, 400, 450, 450), baseConfig(),
        field.get(), network.get());
    CHECK(!fixture.plan(outside).success);

    // Missing typology distribution is invalid (no hidden house fallback).
    SettlementLayoutConfig noTypology = baseConfig();
    noTypology.typologyDistribution.clear();
    SettlementLayoutRequest noTypoReq = makeRequest(valid, noTypology,
                                                    field.get(), network.get());
    SettlementLayoutResult noTypo = fixture.plan(noTypoReq);
    CHECK(!noTypo.success);
    CHECK(hasErrorCode(noTypo, "config-invalid"));

    // Non-finite / negative thresholds are rejected.
    SettlementLayoutConfig badSlope = baseConfig();
    badSlope.maxPlotSlopeRatio = std::numeric_limits<double>::quiet_NaN();
    SettlementLayoutResult badSlopeResult = fixture.plan(
        makeRequest(valid, badSlope, field.get(), network.get()));
    CHECK(!badSlopeResult.success);
    CHECK(hasErrorCode(badSlopeResult, "config-invalid"));
}

void testConfigCodec() {
    SettlementLayoutConfig config = baseConfig();
    config.strategy = SettlementLayoutStrategy::CompactBlock;
    config.plotFrontageIrregularity = 0.12;
    geojson::Value json = config.toJson();
    SettlementLayoutConfig parsed;
    CHECK(parsed.fromJson(json));
    std::string error;
    CHECK(parsed.validate(&error));
    CHECK(parsed.strategy == SettlementLayoutStrategy::CompactBlock);
    CHECK(parsed.typologyDistribution.size() ==
          config.typologyDistribution.size());
    CHECK(std::fabs(parsed.plotFrontageIrregularity - 0.12) < 1.0e-9);
    CHECK(parsed.rootLayerIds == config.rootLayerIds);
    CHECK(documentJsonString(parsed.toJson()) == documentJsonString(json));
}

void testStreetFronts(Fixture& fixture) {
    auto terrain = std::make_shared<FlatTerrain>();
    auto field = makeField(terrain);
    auto straight = makeNetwork(terrain, {roadAlongX(80.0f, 0.0f)});
    SettlementLayoutConfig config = baseConfig();

    // Straight road, land on both sides.
    SettlementArea both = rectangleArea("both", -70, -40, 70, 40);
    SettlementLayoutResult r = fixture.plan(
        makeRequest(both, config, field.get(), straight.get()));
    CHECK(r.success);
    CHECK(r.streetFronts.size() == 2);
    if (r.streetFronts.size() == 2) {
        const SettlementStreetFront& a = r.streetFronts[0];
        const SettlementStreetFront& b = r.streetFronts[1];
        CHECK(a.roadFeatureId == 1 && b.roadFeatureId == 1);
        CHECK(a.side == 1 && b.side == -1);
        CHECK(a.id != b.id && !a.id.empty());
        CHECK(a.roadType == LinearFeatureType::RuralRoad);
        CHECK(a.availableFrontageLengthMeters > 100.0);
        CHECK(a.startArcMeters < a.endArcMeters);
        CHECK(std::fabs(glm::length(a.tangent) - 1.0) < 1.0e-6);
        CHECK(std::fabs(glm::length(a.outward) - 1.0) < 1.0e-6);
        CHECK(std::fabs(glm::dot(a.tangent, a.outward)) < 1.0e-6);
        CHECK(a.outward.y > 0.99 && b.outward.y < -0.99);
        CHECK(a.roadWidthMeters > 0.0 && a.shoulderWidthMeters > 0.0);
        const double expectedClearance =
            a.roadWidthMeters * 0.5 + a.shoulderWidthMeters +
            config.roadShoulderClearanceMeters;
        CHECK(std::fabs(a.roadClearanceMeters - expectedClearance) < 1.0e-6);
        for (std::size_t i = 0; i < a.sampleFrontPoints.size(); ++i) {
            CHECK(a.sampleClearances[i] >=
                  a.sampleWidths[i] * 0.5 + a.sampleShoulders[i] -
                      1.0e-6);
            CHECK(std::fabs(a.sampleFrontPoints[i].y) >=
                  a.sampleWidths[i] * 0.5 + a.sampleShoulders[i] - 1.0e-6);
        }
        // Stable ids/arc refs across identical runs.
        SettlementLayoutResult r2 = fixture.plan(
            makeRequest(both, config, field.get(), straight.get()));
        CHECK(r2.contentHash() == r.contentHash());
        CHECK(documentJsonString(r2.toJson()) ==
              documentJsonString(r.toJson()));
    }

    // One usable side only (area starts at the road boundary).
    SettlementArea oneSide = rectangleArea("one-side", -70, 0, 70, 40);
    SettlementLayoutResult one = fixture.plan(
        makeRequest(oneSide, config, field.get(), straight.get()));
    CHECK(one.success);
    CHECK(one.streetFronts.size() == 1);
    if (!one.streetFronts.empty())
        CHECK(one.streetFronts.front().side == 1);

    // Curved road produces variable tangent/outward and curved plots.
    auto curved = makeNetwork(terrain, {curvedRoad()});
    SettlementArea curveArea = rectangleArea("curve-area", -80, -4, 80, 50);
    SettlementLayoutResult curve = fixture.plan(
        makeRequest(curveArea, config, field.get(), curved.get()));
    CHECK(curve.success);
    CHECK(!curve.streetFronts.empty());
    CHECK(!curve.plots.empty());
    if (!curve.streetFronts.empty()) {
        const SettlementStreetFront& f = curve.streetFronts.front();
        bool tangentChanged = false;
        for (std::size_t i = 1; i < f.sampleTangents.size(); ++i)
            if (glm::dot(f.sampleTangents[i], f.sampleTangents.front()) <
                0.995)
                tangentChanged = true;
        CHECK(tangentChanged);
        CHECK(f.outward.y > 0.0);
        for (const glm::dvec2& p : f.sampleFrontPoints)
            CHECK(curveArea.contains(p));
    }
    std::vector<double> yaws;
    for (const BuildingSite& site : curve.sites) {
        if (!site.hasPlacement) continue;
        yaws.push_back(site.transform.yawRadians);
        CHECK(site.transform.pitchRadians == 0.0 &&
              site.transform.rollRadians == 0.0);
        CHECK(site.transform.scale == glm::dvec3(1.0));
        // Faces the street (local facade direction +Z residential, -Z portal).
        const glm::dvec2 localFront =
            site.request.typologyId == "rural-chapel" ||
                    site.request.typologyId == "parish-church"
                ? glm::dvec2(0.0, -1.0)
                : glm::dvec2(0.0, 1.0);
        const glm::dvec2 worldFront =
            glm::normalize(glm::dvec2(
                static_cast<double>(BuildingPlacementTransform::fromTranslationYaw(
                    {}, site.transform.yawRadians)
                                        .apply(glm::dvec3(localFront.x, 0.0,
                                                          localFront.y))
                                        .x),
                static_cast<double>(BuildingPlacementTransform::fromTranslationYaw(
                    {}, site.transform.yawRadians)
                                        .apply(glm::dvec3(localFront.x, 0.0,
                                                          localFront.y))
                                        .z)));
        CHECK(glm::dot(worldFront, -site.frontOutward) > 0.98);
    }
    double maxYawDelta = 0.0;
    for (std::size_t i = 1; i < yaws.size(); ++i) {
        double d = std::fabs(std::remainder(yaws[i] - yaws[0], 2.0 * M_PI));
        maxYawDelta = std::max(maxYawDelta, d);
    }
    CHECK(yaws.size() >= 2 && maxYawDelta > 0.05);

    // Multiple road features produce multiple frontage features.
    auto multi = makeNetwork(
        terrain, {roadAlongX(70.0f, -25.0f, LinearFeatureType::RuralRoad, 2),
                  roadAlongX(70.0f, 25.0f, LinearFeatureType::RuralRoad, 3)});
    SettlementArea multiArea = rectangleArea("multi", -60, -45, 60, 45);
    SettlementLayoutResult mr = fixture.plan(
        makeRequest(multiArea, config, field.get(), multi.get()));
    CHECK(mr.success);
    std::vector<uint64_t> featureIds;
    for (const SettlementStreetFront& f : mr.streetFronts)
        featureIds.push_back(f.roadFeatureId);
    std::sort(featureIds.begin(), featureIds.end());
    featureIds.erase(std::unique(featureIds.begin(), featureIds.end()),
                     featureIds.end());
    CHECK(featureIds.size() == 2);
    CHECK(mr.streetFronts.size() >= 4);

    // Variable width/shoulder clearance is read from actual network samples.
    LinearFeature variable = roadAlongX(70.0f, 0.0f);
    variable.controlPoints[0].width = 4.0f;
    variable.controlPoints[1].width = 8.0f;
    variable.style.shoulderWidth = 2.0f;
    auto vnet = makeNetwork(terrain, {variable});
    SettlementLayoutResult vr = fixture.plan(
        makeRequest(oneSide, config, field.get(), vnet.get()));
    CHECK(vr.success && !vr.streetFronts.empty());
    if (!vr.streetFronts.empty()) {
        const SettlementStreetFront& f = vr.streetFronts.front();
        double minW = 1e9, maxW = -1e9;
        for (double w : f.sampleWidths) {
            minW = std::min(minW, w);
            maxW = std::max(maxW, w);
        }
        CHECK(maxW - minW > 2.0);
        for (std::size_t i = 0; i < f.sampleClearances.size(); ++i) {
            CHECK(f.sampleClearances[i] >=
                  f.sampleWidths[i] * 0.5 + 2.0 - 1.0e-5);
        }
    }

    // Road crossing only part of the boundary: frontage stays inside area.
    SettlementArea partial = rectangleArea("partial", 0, -30, 60, 30);
    SettlementLayoutResult pr = fixture.plan(
        makeRequest(partial, config, field.get(), straight.get()));
    CHECK(pr.success);
    CHECK(!pr.streetFronts.empty());
    for (const SettlementStreetFront& f : pr.streetFronts) {
        CHECK(partial.contains(f.startPoint));
        CHECK(partial.contains(f.endPoint));
        CHECK(f.startPoint.x >= -1.0 && f.endPoint.x <= 61.0);
    }

    // No usable frontage: area far from the road.
    SettlementArea far = rectangleArea("far", -60, -80, 60, -60);
    SettlementLayoutResult fr = fixture.plan(
        makeRequest(far, config, field.get(), straight.get()));
    CHECK(fr.success);
    CHECK(fr.streetFronts.empty());
    CHECK(fr.plots.empty());
    CHECK(hasWarningCode(fr, "no-usable-street-fronts"));

    // No road network: no fronts/places, no fabricated road.
    SettlementLayoutResult noRoad = fixture.plan(
        makeRequest(both, config, field.get(), nullptr));
    CHECK(noRoad.success);
    CHECK(noRoad.streetFronts.empty());
    CHECK(noRoad.plots.empty());
    CHECK(hasWarningCode(noRoad, "no-usable-street-fronts"));

    // Too-short frontage is diagnosed instead of producing invalid plots.
    SettlementArea narrow = rectangleArea("narrow", -5, 0, 5, 30);
    SettlementLayoutResult nr = fixture.plan(
        makeRequest(narrow, config, field.get(), straight.get()));
    CHECK(nr.success);
    CHECK(nr.streetFronts.empty());
    CHECK(hasWarningCode(nr, "frontage-too-short"));
    CHECK(nr.plots.empty());
}

void testTerrainSuitability(Fixture& fixture) {
    SettlementLayoutConfig config = baseConfig();
    // Water checks active but hydrology absent -> explicit warning fallback.
    config.minWaterDistanceMeters = 10.0;
    config.rejectWaterBodies = true;
    config.maxFloodSusceptibility = 0.6;
    config.maxWetlandSuitability = 0.6;

    auto flatTerrain = std::make_shared<FlatTerrain>(50.0f);
    auto flatField = makeField(flatTerrain);
    auto network = makeNetwork(flatTerrain, {roadAlongX(80.0f)});
    SettlementArea sideArea = rectangleArea("flat-side", -70, 0, 70, 40);

    SettlementLayoutRequest missingHydro =
        makeRequest(sideArea, config, flatField.get(), network.get());
    SettlementLayoutResult mr = fixture.plan(missingHydro);
    CHECK(mr.success);
    CHECK(!mr.plots.empty());
    for (const SettlementPlot& plot : mr.plots) {
        CHECK(plot.terrainSuitability.status ==
              SettlementBuildabilityStatus::BuildableWithWarnings);
        CHECK(!plot.terrainSuitability.hydrologyAvailable);
        CHECK(plot.terrainSuitability.waterCheckFallback);
        CHECK(plot.terrainSuitability.failingConstraint.empty());
    }
    CHECK(hasWarningCode(mr, "hydrology-unavailable"));
    CHECK(!mr.sites.empty());
    if (!mr.sites.empty()) {
        const BuildingSite& site = mr.sites.front();
        CHECK(site.terrainSuitability.waterCheckFallback);
        CHECK(!site.terrainSuitability.hydrologyAvailable);
        CHECK(site.terrainSuitability.sampleCount >= 10);
        CHECK(std::fabs(site.terrainSuitability.maxSlopeRatio) < 1.0e-6);
        CHECK(std::fabs(site.terrainSuitability.elevationRangeMeters) <
              1.0e-6);
    }

    // Required hydrology missing -> explicit rejection, not zero-risk.
    SettlementLayoutConfig requireHydro = config;
    requireHydro.requireHydrologyForWaterChecks = true;
    SettlementLayoutResult rr = fixture.plan(makeRequest(
        sideArea, requireHydro, flatField.get(), network.get()));
    CHECK(rr.success);
    CHECK(!rr.plots.empty());
    for (const SettlementPlot& plot : rr.plots)
        CHECK(plot.terrainSuitability.status ==
              SettlementBuildabilityStatus::Rejected);
    CHECK(hasErrorCode(rr, "hydrology-required-unavailable"));
    CHECK(rr.sites.empty());

    // Hydrology available on dry highland -> clean Buildable.
    HydrologyConfig hydroConfig;
    hydroConfig.enabled = true;
    hydroConfig.resolutionMeters = 32.0f;
    hydroConfig.paintRivers = false;
    hydroConfig.stampLakes = false;
    const BoundingBox hydroBounds(glm::vec3(-200.0f, -200.0f, -200.0f),
                                  glm::vec3(200.0f, 200.0f, 200.0f));
    auto hydro = std::make_shared<HydrologyField>(
        flatTerrain, flatField.get(), hydroBounds, 0.0f, hydroConfig);
    CHECK(hydro && hydro->valid());
    flatField->attachHydrologyField(hydro);
    SettlementLayoutConfig dryConfig = baseConfig();
    dryConfig.minWaterDistanceMeters = 10.0;
    dryConfig.rejectWaterBodies = true;
    dryConfig.maxFloodSusceptibility = 0.9;
    dryConfig.maxWetlandSuitability = 0.9;
    SettlementLayoutResult dry =
        fixture.plan(makeRequest(sideArea, dryConfig, flatField.get(),
                                 network.get()));
    CHECK(dry.success && !dry.plots.empty());
    if (!dry.plots.empty()) {
        CHECK(dry.plots.front().terrainSuitability.hydrologyAvailable);
        CHECK(!dry.plots.front().terrainSuitability.waterCheckFallback);
        CHECK(dry.plots.front().terrainSuitability.status ==
              SettlementBuildabilityStatus::Buildable);
    }
    CHECK(!hasWarningCode(dry, "hydrology-unavailable"));

    // Water-level clearance rejection.
    SettlementLayoutConfig waterLevelConfig = baseConfig();
    waterLevelConfig.minElevationAboveWaterMeters = 5.0;
    auto lowTerrain = std::make_shared<FlatTerrain>(5.0f);
    auto lowField = makeField(lowTerrain, 10.0f);
    auto lowNet = makeNetwork(lowTerrain, {roadAlongX(80.0f)});
    SettlementLayoutResult low =
        fixture.plan(makeRequest(sideArea, waterLevelConfig, lowField.get(),
                                 lowNet.get()));
    CHECK(low.success && !low.plots.empty());
    if (!low.plots.empty()) {
        CHECK(low.plots.front().terrainSuitability.failingConstraint ==
              "terrain-below-water-clearance");
        CHECK(low.plots.front().terrainSuitability.status ==
              SettlementBuildabilityStatus::Rejected);
    }

    // Uniform gentle slope is buildable and placement y follows terrain.
    auto slopeTerrain = std::make_shared<SlopeTerrain>(50.0f, 0.05f, 0.0f);
    auto slopeField = makeField(slopeTerrain);
    auto slopeNet = makeNetwork(slopeTerrain, {roadAlongX(80.0f)});
    SettlementLayoutResult gentle = fixture.plan(
        makeRequest(sideArea, baseConfig(), slopeField.get(), slopeNet.get()));
    CHECK(gentle.success && !gentle.plots.empty());
    if (!gentle.plots.empty()) {
        const SettlementPlot& p = gentle.plots.front();
        CHECK(p.terrainSuitability.status ==
              SettlementBuildabilityStatus::Buildable);
        CHECK(std::fabs(p.terrainSuitability.maxSlopeRatio - 0.05) < 0.01);
    }
    CHECK(!gentle.sites.empty());
    for (const BuildingSite& site : gentle.sites) {
        if (!site.hasPlacement) continue;
        const double tx = site.transform.translation.x;
        const double expected = 50.0 + 0.05 * tx;
        CHECK(std::fabs(site.transform.translation.y - expected) < 0.35);
    }

    // Strong slope rejects plots with exact failing constraint.
    auto steepTerrain = std::make_shared<SlopeTerrain>(50.0f, 0.6f, 0.0f);
    auto steepField = makeField(steepTerrain);
    auto steepNet = makeNetwork(steepTerrain, {roadAlongX(80.0f)});
    SettlementLayoutResult steep = fixture.plan(
        makeRequest(sideArea, baseConfig(), steepField.get(), steepNet.get()));
    CHECK(steep.success);
    CHECK(!steep.plots.empty());
    bool sawSlopeFail = false;
    for (const SettlementPlot& p : steep.plots)
        if (p.terrainSuitability.failingConstraint ==
            "terrain-slope-exceeds")
            sawSlopeFail = true;
    CHECK(sawSlopeFail);
    CHECK(steep.sites.empty());
    CHECK(hasErrorCode(steep, "terrain-slope-exceeds"));

    // Plot slope accepted by loose plot policy but footprint slope rejects site.
    SettlementLayoutConfig buildingSlope = baseConfig();
    buildingSlope.maxPlotSlopeRatio = 0.40;
    buildingSlope.maxBuildingSlopeRatio = 0.15;
    auto midSlopeTerrain = std::make_shared<SlopeTerrain>(50.0f, 0.25f, 0.0f);
    auto midField = makeField(midSlopeTerrain);
    auto midNet = makeNetwork(midSlopeTerrain, {roadAlongX(80.0f)});
    SettlementLayoutResult mid = fixture.plan(
        makeRequest(sideArea, buildingSlope, midField.get(), midNet.get()));
    CHECK(mid.success && !mid.plots.empty());
    CHECK(!mid.sites.empty());
    bool footprintSlopeRejected = false;
    for (const BuildingSite& site : mid.sites) {
        CHECK(!site.hasPlacement);
        CHECK(site.terrainSuitability.failingConstraint ==
              "terrain-slope-exceeds");
        if (hasSiteError(site, "terrain-slope-exceeds"))
            footprintSlopeRejected = true;
    }
    CHECK(footprintSlopeRejected);
    CHECK(mid.acceptedSiteCount == 0);

    // Footprint elevation range constraint exact failure.
    SettlementLayoutConfig rangeConfig = buildingSlope;
    rangeConfig.maxBuildingSlopeRatio = 2.0;
    rangeConfig.maxFootprintElevationRangeMeters = 0.5;
    SettlementLayoutResult rangeRes = fixture.plan(makeRequest(
        sideArea, rangeConfig, midField.get(), midNet.get()));
    CHECK(rangeRes.success && !rangeRes.sites.empty());
    bool sawRange = false;
    for (const BuildingSite& site : rangeRes.sites) {
        CHECK(!site.hasPlacement);
        if (site.terrainSuitability.failingConstraint ==
            "terrain-elevation-range-exceeds")
            sawRange = true;
    }
    CHECK(sawRange);

    // High rock exposure constraint exact failure.
    SettlementLayoutConfig rockConfig = baseConfig();
    rockConfig.maxPlotSlopeRatio = 5.0;
    rockConfig.maxBuildingSlopeRatio = 5.0;
    rockConfig.maxPlotElevationRangeMeters = 1000.0;
    rockConfig.maxFootprintElevationRangeMeters = 1000.0;
    rockConfig.maxNormalVariationDegrees = 180.0;
    rockConfig.maxRockExposure = 0.05;
    rockConfig.minSoilDepthMeters = 0.0;
    auto rockTerrain = std::make_shared<SlopeTerrain>(50.0f, 0.9f, 0.0f);
    auto rockField = makeField(rockTerrain);
    auto rockNet = makeNetwork(rockTerrain, {roadAlongX(80.0f)});
    SettlementLayoutResult rockRes = fixture.plan(makeRequest(
        sideArea, rockConfig, rockField.get(), rockNet.get()));
    CHECK(rockRes.success && !rockRes.plots.empty());
    if (!rockRes.plots.empty()) {
        CHECK(rockRes.plots.front().terrainSuitability.failingConstraint ==
              "terrain-rock-exposure-exceeds");
        CHECK(rockRes.plots.front().terrainSuitability.maxRockExposure >
              0.05);
    }

    // Insufficient soil constraint exact failure.
    SettlementLayoutConfig soilConfig = baseConfig();
    soilConfig.minSoilDepthMeters = 5.0;
    SettlementLayoutResult soilRes = fixture.plan(makeRequest(
        sideArea, soilConfig, flatField.get(), network.get()));
    CHECK(soilRes.success && !soilRes.plots.empty());
    if (!soilRes.plots.empty()) {
        CHECK(soilRes.plots.front().terrainSuitability.failingConstraint ==
              "terrain-soil-depth-below-minimum");
    }

    // Curved/ridge terrain records curvature, ridge/valley scores, moisture
    // and normal variation; an explicit normal variation threshold rejects.
    class RidgeTerrain : public HeightFunction {
    public:
        float getHeightAt(float x, float z) const override {
            return 50.0f + 0.25f * std::sin(x * 0.35f) * std::cos(z * 0.20f);
        }
    };
    auto ridgeTerrain = std::make_shared<RidgeTerrain>();
    auto ridgeField = makeField(ridgeTerrain, 0.0f, 1.0f);
    auto ridgeNet = makeNetwork(ridgeTerrain, {roadAlongX(80.0f)});
    SettlementLayoutConfig ridgeConfig = baseConfig();
    ridgeConfig.maxPlotSlopeRatio = 2.0;
    ridgeConfig.maxBuildingSlopeRatio = 2.0;
    ridgeConfig.maxPlotElevationRangeMeters = 100.0;
    ridgeConfig.maxFootprintElevationRangeMeters = 100.0;
    ridgeConfig.maxNormalVariationDegrees = 180.0;
    SettlementLayoutResult ridgeRes = fixture.plan(makeRequest(
        sideArea, ridgeConfig, ridgeField.get(), ridgeNet.get()));
    CHECK(ridgeRes.success && !ridgeRes.plots.empty());
    if (!ridgeRes.plots.empty()) {
        const SettlementTerrainSuitability& ts =
            ridgeRes.plots.front().terrainSuitability;
        CHECK(ts.maxCurvaturePerMeter > 0.0);
        CHECK(ts.maxRidgeScore + ts.maxValleyScore > 0.0);
        CHECK(ts.meanMoisture > 0.0 && ts.meanMoisture <= 1.0);
    }
    SettlementLayoutConfig normalConfig = ridgeConfig;
    normalConfig.maxNormalVariationDegrees = 0.001;
    SettlementLayoutResult normalRes = fixture.plan(makeRequest(
        sideArea, normalConfig, ridgeField.get(), ridgeNet.get()));
    CHECK(normalRes.success && !normalRes.plots.empty());
    if (!normalRes.plots.empty()) {
        CHECK(normalRes.plots.front().terrainSuitability.failingConstraint ==
              "terrain-normal-variation-exceeds");
        CHECK(normalRes.plots.front().terrainSuitability
                  .maxNormalVariationDegrees > 0.001);
    }

    // Wet terrain with hydrology: water body rejected.
    auto wetTerrain = std::make_shared<FlatTerrain>(0.1f);
    auto wetField = makeField(wetTerrain, 0.0f);
    HydrologyConfig wetHydroConfig;
    wetHydroConfig.enabled = true;
    wetHydroConfig.resolutionMeters = 20.0f;
    wetHydroConfig.paintRivers = false;
    wetHydroConfig.stampLakes = false;
    const BoundingBox wetBounds(glm::vec3(-120.0f, -50.0f, -120.0f),
                                glm::vec3(120.0f, 50.0f, 120.0f));
    auto wetHydro = std::make_shared<HydrologyField>(
        wetTerrain, wetField.get(), wetBounds, 0.0f, wetHydroConfig);
    CHECK(wetHydro && wetHydro->valid());
    wetField->attachHydrologyField(wetHydro);
    auto wetNet = makeNetwork(wetTerrain, {roadAlongX(80.0f)});
    SettlementLayoutConfig wetConfig = baseConfig();
    wetConfig.minElevationAboveWaterMeters = 0.0;
    wetConfig.rejectWaterBodies = true;
    wetConfig.minWaterDistanceMeters = 5.0;
    SettlementLayoutResult wetRes = fixture.plan(makeRequest(
        sideArea, wetConfig, wetField.get(), wetNet.get()));
    CHECK(wetRes.success && !wetRes.plots.empty());
    if (!wetRes.plots.empty()) {
        CHECK(wetRes.plots.front().terrainSuitability.hydrologyAvailable);
        CHECK(wetRes.plots.front().terrainSuitability.status ==
              SettlementBuildabilityStatus::Rejected);
        CHECK(wetRes.plots.front().terrainSuitability.failingConstraint ==
              "terrain-water-body" ||
              wetRes.plots.front().terrainSuitability.failingConstraint ==
              "terrain-water-distance-below-minimum");
    }
}

void testPlotsAndSites(Fixture& fixture) {
    auto terrain = std::make_shared<FlatTerrain>();
    auto field = makeField(terrain);
    auto network = makeNetwork(terrain, {roadAlongX(80.0f)});
    SettlementArea both = rectangleArea("plots", -70, -40, 70, 40);
    SettlementLayoutConfig config = baseConfig();
    SettlementLayoutRequest request =
        makeRequest(both, config, field.get(), network.get());
    SettlementLayoutResult r = fixture.plan(request);
    CHECK(r.success);
    CHECK(r.plotCount == r.plots.size());
    CHECK(r.siteCount == r.sites.size());
    CHECK(r.plotCount >= 8);
    CHECK(r.acceptedSiteCount >= 6);
    CHECK(r.buildingCount == r.acceptedSiteCount);
    CHECK(!r.blocks.empty());

    // Open-ended auto blocks; plots ordered and inside parent block/area.
    std::set<std::string> plotIds;
    for (const SettlementBlock& block : r.blocks) {
        CHECK(block.openEnded);
        CHECK(!block.id.empty() && block.areaId == both.id);
        CHECK(SettlementArea::polygonIsSimple(block.boundary, nullptr));
        CHECK(block.areaSquareMeters > 0.0);
        CHECK(!block.streetFrontRefs.empty());
        CHECK(block.unallocatedAreaSquareMeters >= -1.0e-6);
        CHECK(block.unallocatedFrontageMeters >= -1.0e-6);
        for (const std::string& pid : block.plotIds) {
            CHECK(plotIds.insert(pid).second);
        }
        for (const SettlementPlot& plot : r.plots) {
            if (plot.blockId != block.id) continue;
            CHECK(block.unallocatedAreaSquareMeters >= 0.0);
            CHECK(SettlementArea::polygonIsSimple(plot.boundary, nullptr));
            CHECK(SettlementArea::polygonIsSimple(plot.buildableRegion,
                                                  nullptr));
            for (const glm::dvec2& p : plot.boundary) {
                CHECK(SettlementArea::pointInPolygon(block.boundary, p, true,
                                                     0.05));
                CHECK(both.contains(p, true, 0.05));
            }
            CHECK(plot.frontageLengthMeters >=
                  config.minPlotFrontageMeters - 1.0e-4);
            CHECK(plot.frontageLengthMeters <=
                  config.maxPlotFrontageMeters + 1.0e-4);
            CHECK(plot.depthMeters >= config.minPlotDepthMeters - 1.0e-4);
            CHECK(plot.depthMeters <= config.maxPlotDepthMeters + 1.0e-4);
            CHECK(plot.areaSquareMeters >=
                  config.minPlotAreaSquareMeters - 1.0e-4);
            CHECK(plot.buildableAreaSquareMeters >=
                  config.minBuildableAreaSquareMeters - 1.0e-4);
            CHECK(plot.frontSetbackMeters == config.frontageSetbackMeters);
            CHECK(plot.sideSetbackMeters == config.sideSetbackMeters);
            CHECK(plot.rearSetbackMeters == config.rearSetbackMeters);
            CHECK(plot.roadFeatureId == 1 && plot.roadSide != 0);
            CHECK(!plot.frontageId.empty());
            CHECK(plot.frontArcEndMeters > plot.frontArcStartMeters);
            // Buildable region lies inside plot and leaves setbacks.
            for (const glm::dvec2& bp : plot.buildableRegion)
                CHECK(SettlementArea::pointInPolygon(plot.boundary, bp, true,
                                                     0.01));
            // Front boundary never on road surface/shoulder.
            for (const glm::dvec2& p : plot.boundary) {
                LinearFeatureHit hit;
                if (network->closestPoint(static_cast<float>(p.x),
                                          static_cast<float>(p.y), hit) &&
                    hit.valid) {
                    CHECK(!hit.insideRoad && !hit.insideShoulder);
                }
            }
        }
    }
    CHECK(plotIds.size() == r.plots.size());

    // No unintended plot overlaps across blocks/plots.
    for (std::size_t i = 0; i < r.plots.size(); ++i)
        for (std::size_t j = i + 1; j < r.plots.size(); ++j)
            CHECK(!polygonsOverlap(r.plots[i].boundary, r.plots[j].boundary));

    // Determinism: identical inputs produce identical serialized plan/hash.
    SettlementLayoutResult r2 = fixture.plan(request);
    CHECK(r2.contentHash() == r.contentHash());
    CHECK(documentJsonString(r2.toJson()) == documentJsonString(r.toJson()));
    CHECK(r2.plots.size() == r.plots.size());
    for (std::size_t i = 0; i < r.plots.size(); ++i)
        CHECK(r2.plots[i].id == r.plots[i].id);

    // Curved/irregular fronts: conservative non-overlapping valid plots and
    // distinct yaw where the road turns.
    auto curved = makeNetwork(terrain, {curvedRoad()});
    SettlementArea curveArea = rectangleArea("curve-plots", -80, -4, 80, 50);
    SettlementLayoutConfig curveConfig = baseConfig();
    curveConfig.plotFrontageIrregularity = 0.10;
    curveConfig.plotDepthIrregularity = 0.08;
    SettlementLayoutResult cr = fixture.plan(
        makeRequest(curveArea, curveConfig, field.get(), curved.get()));
    CHECK(cr.success);
    CHECK(!cr.plots.empty());
    for (std::size_t i = 0; i < cr.plots.size(); ++i) {
        const SettlementPlot& p = cr.plots[i];
        CHECK(SettlementArea::polygonIsSimple(p.boundary, nullptr));
        CHECK(p.frontageLengthMeters >=
              curveConfig.minPlotFrontageMeters - 1.0e-3);
        CHECK(p.frontageLengthMeters <=
              curveConfig.maxPlotFrontageMeters + 1.0e-3);
        CHECK(p.depthMeters >= curveConfig.minPlotDepthMeters - 1.0e-3);
        CHECK(p.depthMeters <= curveConfig.maxPlotDepthMeters + 1.0e-3);
        for (const glm::dvec2& v : p.boundary)
            CHECK(curveArea.contains(v, true, 0.05));
        for (std::size_t j = i + 1; j < cr.plots.size(); ++j)
            CHECK(!polygonsOverlap(p.boundary, cr.plots[j].boundary));
    }
    for (const SettlementPlot& p : cr.plots) {
        for (const glm::dvec2& v : p.buildableRegion)
            CHECK(SettlementArea::pointInPolygon(p.boundary, v, true, 0.01));
    }
    SettlementLayoutResult cr2 = fixture.plan(
        makeRequest(curveArea, curveConfig, field.get(), curved.get()));
    CHECK(cr2.contentHash() == cr.contentHash());
    CHECK(documentJsonString(cr2.toJson()) == documentJsonString(cr.toJson()));

    // Unallocated remainder is reported instead of stretching a short plot.
    auto shortNet =
        makeNetwork(terrain, {roadAlongX(12.5f, 0.0f)});
    SettlementArea shortArea = rectangleArea("short", -12.5, 0, 12.5, 30);
    SettlementLayoutConfig shortConfig = baseConfig();
    shortConfig.minPlotFrontageMeters = 14.0;
    shortConfig.targetPlotFrontageMeters = 14.0;
    shortConfig.maxPlotFrontageMeters = 18.0;
    shortConfig.minPlotDepthMeters = 16.0;
    shortConfig.targetPlotDepthMeters = 20.0;
    shortConfig.maxPlotDepthMeters = 26.0;
    SettlementLayoutResult sr = fixture.plan(
        makeRequest(shortArea, shortConfig, field.get(), shortNet.get()));
    CHECK(sr.success);
    CHECK(sr.plots.size() == 1);
    if (!sr.blocks.empty()) {
        CHECK(sr.blocks.front().unallocatedFrontageMeters > 5.0);
        CHECK(sr.unallocatedFrontageMeters > 5.0);
    }
    if (!sr.plots.empty())
        CHECK(sr.plots.front().frontageLengthMeters <=
              shortConfig.maxPlotFrontageMeters + 1.0e-4);

    // Shared boundary consistency on a straight front with equal depth.
    if (r.plots.size() >= 2) {
        for (std::size_t i = 0; i + 1 < r.plots.size(); ++i) {
            if (r.plots[i].blockId != r.plots[i + 1].blockId) continue;
            if (r.plots[i].frontageId != r.plots[i + 1].frontageId) continue;
            CHECK(std::fabs(r.plots[i].frontArcEndMeters -
                            r.plots[i + 1].frontArcStartMeters) < 1.0e-4);
        }
    }

    // Explicit supplied block: compact block boundary accepted and used.
    SettlementLayoutRequest explicitReq =
        makeRequest(both, config, field.get(), network.get());
    SettlementBlock supplied;
    supplied.id = "explicit-compact-block";
    supplied.boundary = {glm::dvec2(-60, 0), glm::dvec2(60, 0),
                         glm::dvec2(60, 35), glm::dvec2(-60, 35)};
    explicitReq.suppliedBlocks.push_back(supplied);
    SettlementLayoutResult er = fixture.plan(explicitReq);
    CHECK(er.success);
    CHECK(er.blocks.size() == 1);
    if (!er.blocks.empty()) {
        CHECK(er.blocks.front().id == "explicit-compact-block");
        CHECK(!er.blocks.front().openEnded);
        CHECK(!er.plots.empty());
        for (const SettlementPlot& p : er.plots) {
            CHECK(p.blockId == "explicit-compact-block");
            for (const glm::dvec2& v : p.boundary)
                CHECK(SettlementArea::pointInPolygon(
                    supplied.boundary, v, true, 0.05));
        }
    }

    // Malformed supplied blocks fail explicitly (no silent repair).
    SettlementLayoutRequest badBlock = explicitReq;
    badBlock.suppliedBlocks = {supplied};
    badBlock.suppliedBlocks[0].boundary = {
        glm::dvec2(-90, 0), glm::dvec2(-60, 0), glm::dvec2(-60, 35),
        glm::dvec2(-90, 35)};
    SettlementLayoutResult bbr = fixture.plan(badBlock);
    CHECK(!bbr.success);
    if (!hasErrorCode(bbr, "block-outside-area")) {
        std::cerr << "bbr diagnostics:";
        for (const auto& d : bbr.diagnostics)
            std::cerr << " [" << d.code << ":" << d.message << "]";
        std::cerr << "\n";
    }
    CHECK(hasErrorCode(bbr, "block-outside-area"));

    SettlementLayoutRequest badBlock2 = explicitReq;
    badBlock2.suppliedBlocks = {supplied, supplied};
    SettlementLayoutResult bbr2 = fixture.plan(badBlock2);
    CHECK(!bbr2.success);
    CHECK(hasErrorCode(bbr2, "block-duplicate-id"));

    SettlementLayoutRequest selfBlock = explicitReq;
    selfBlock.suppliedBlocks = {supplied};
    selfBlock.suppliedBlocks[0].boundary = {
        glm::dvec2(0, 0), glm::dvec2(20, 20), glm::dvec2(20, 0),
        glm::dvec2(0, 20)};
    SettlementLayoutResult sbr = fixture.plan(selfBlock);
    CHECK(!sbr.success);
    CHECK(hasErrorCode(sbr, "block-invalid-boundary"));

    // Street-facing placement geometry/setbacks/separation for all sites.
    for (const BuildingSite& site : r.sites) {
        if (!site.hasPlacement) continue;
        CHECK(site.placement.validate(nullptr));
        CHECK(site.generation.succeeded());
        CHECK(site.placement.typologyId == site.request.typologyId);
        CHECK(site.placement.sourceSeed == site.request.seed);
        CHECK(site.placement.seed ==
              BuildingSeedSubstream::derive(site.request.seed,
                                            "placement/" + site.id));
        CHECK(site.request.seed ==
              BuildingSeedSubstream::derive(both.seed, "site/" + site.id));
        CHECK(site.placement.styleId == site.request.styleId);
        CHECK(site.placement.regionId == site.request.regionId);
        CHECK(site.placement.periodId == site.request.periodId);
        bool provenanceOk = false;
        for (const std::string& p : site.placement.provenance)
            if (p == "settlement/" + both.id) provenanceOk = true;
        CHECK(provenanceOk);
        const SettlementPlot* plot = nullptr;
        for (const SettlementPlot& p : r.plots)
            if (p.id == site.plotId) plot = &p;
        CHECK(plot != nullptr);
        if (plot) {
            CHECK(plot->assignedSiteId == site.id);
            CHECK(plot->frontageId == site.frontageId);
            CHECK(plot->roadFeatureId == site.roadFeatureId);
            // Footprint inside buildable region and plot.
            for (const glm::dvec2& v : site.footprintPolygon) {
                CHECK(SettlementArea::pointInPolygon(
                    plot->buildableRegion, v, true, 1.0e-3));
                CHECK(SettlementArea::pointInPolygon(plot->boundary, v, true,
                                                     1.0e-3));
            }
            // Footprint road clearance checks against every road feature.
            std::vector<glm::dvec2> samples = site.footprintPolygon;
            samples.push_back(site.footprintCenter);
            for (const glm::dvec2& p : samples) {
                for (std::size_t fi = 0; fi < network->featureCount(); ++fi) {
                    LinearFeatureHit hit;
                    if (!network->closestPointOnFeature(
                            fi, static_cast<float>(p.x),
                            static_cast<float>(p.y), hit) ||
                        !hit.valid)
                        continue;
                    CHECK(!hit.insideRoad && !hit.insideShoulder);
                    CHECK(!hit.insideInfluence);
                    CHECK(hit.absLateral >=
                          hit.width * 0.5 + hit.shoulderWidth +
                              config.roadShoulderClearanceMeters -
                              1.0e-3);
                }
            }
            // Frontage face is set back from the road front line.
            const glm::dvec2 frontDir = -plot->frontOutward;
            const glm::dvec2 localFront =
                site.request.typologyId == "rural-chapel" ||
                        site.request.typologyId == "parish-church"
                    ? glm::dvec2(0.0, -1.0)
                    : glm::dvec2(0.0, 1.0);
            const glm::dvec3 rotated =
                BuildingPlacementTransform::fromTranslationYaw(
                    {}, site.transform.yawRadians)
                    .apply(glm::dvec3(localFront.x, 0.0, localFront.y));
            const glm::dvec2 worldFront =
                glm::normalize(glm::dvec2(rotated.x, rotated.z));
            CHECK(glm::dot(worldFront, frontDir) > 0.98);
            // Vertical translation matches sampled terrain at center.
            CHECK(std::fabs(site.transform.translation.y - 50.0) < 0.1);
        }
    }
    for (std::size_t i = 0; i < r.sites.size(); ++i) {
        if (!r.sites[i].hasPlacement) continue;
        for (std::size_t j = i + 1; j < r.sites.size(); ++j) {
            if (!r.sites[j].hasPlacement) continue;
            CHECK(!polygonsOverlap(r.sites[i].footprintPolygon,
                                   r.sites[j].footprintPolygon));
            CHECK(polygonMinEdgeDistance(r.sites[i].footprintPolygon,
                                         r.sites[j].footprintPolygon) >=
                  config.minBuildingSeparationMeters - 1.0e-3);
        }
    }

    // Typology distribution is explicit and deterministic: both configured
    // typologies appear in the accepted residential set.
    std::set<std::string> typologies;
    for (const BuildingSite& site : r.sites)
        if (site.hasPlacement) typologies.insert(site.request.typologyId);
    CHECK(typologies.size() >= 2);
    CHECK(typologies.count("house") == 1);

    // Partial capability preserved with warnings, never silently promoted.
    SettlementLayoutConfig partialConfig = baseConfig();
    partialConfig.typologyDistribution = {
        choice("townhouse", "portuguese-vernacular", "portugal-minho",
               "portuguese-19c", 1)};
    SettlementLayoutResult partialRes = fixture.plan(
        makeRequest(rectangleArea("partial-cap", -30, 0, 30, 30),
                    partialConfig, field.get(), network.get()));
    CHECK(partialRes.success);
    CHECK(!partialRes.sites.empty());
    if (!partialRes.sites.empty()) {
        const BuildingSite& site = partialRes.sites.front();
        CHECK(site.generation.succeeded());
        CHECK(site.generation.capabilityState ==
              BuildingCapabilityState::Partial);
        CHECK(site.hasPlacement);
        CHECK(!site.generation.warnings.empty());
        CHECK(site.request.typologyId == "townhouse");
    }

    // Unsupported typology explicitly rejected; no fallback house.
    SettlementLayoutConfig unsupported = baseConfig();
    unsupported.typologyDistribution = {
        choice("shop", "portuguese-vernacular", "portugal-minho",
               "portuguese-19c", 1)};
    SettlementLayoutResult ur = fixture.plan(
        makeRequest(rectangleArea("unsupported", -30, 0, 30, 30),
                    unsupported, field.get(), network.get()));
    CHECK(ur.success);
    CHECK(!ur.sites.empty());
    for (const BuildingSite& site : ur.sites) {
        CHECK(!site.hasPlacement);
        CHECK(site.generation.status ==
              BuildingGenerationStatus::UnsupportedTypology);
        CHECK(hasSiteError(site, "generation-unsupported-typology"));
        CHECK(site.placement.modelDocument == nullptr);
    }
    CHECK(ur.acceptedSiteCount == 0);
    CHECK(ur.rootGroups.empty());

    // Landscape-only quinta is rejected before dispatch (not a building).
    SettlementLayoutConfig quinta = baseConfig();
    quinta.typologyDistribution = {
        choice("quinta", "portuguese-vernacular", "portugal-alentejo",
               "portuguese-19c", 1)};
    SettlementLayoutResult qr = fixture.plan(
        makeRequest(rectangleArea("quinta", -30, 0, 30, 30), quinta,
                    field.get(), network.get()));
    CHECK(qr.success);
    CHECK(!qr.sites.empty());
    for (const BuildingSite& site : qr.sites) {
        CHECK(!site.hasPlacement);
        CHECK(hasSiteError(site, "landscape-only-typology"));
        CHECK(site.generation.plan.primitives.empty());
    }
    CHECK(qr.acceptedSiteCount == 0);

    // Style/period incompatibility preserved as explicit resolver rejection.
    SettlementLayoutConfig badStyle = baseConfig();
    badStyle.typologyDistribution = {
        choice("house", "byzantine", "portugal-minho", "portuguese-19c", 1)};
    SettlementLayoutResult bsr = fixture.plan(
        makeRequest(rectangleArea("bad-style", -30, 0, 30, 30), badStyle,
                    field.get(), network.get()));
    CHECK(bsr.success);
    CHECK(!bsr.sites.empty());
    if (!bsr.sites.empty()) {
        CHECK(bsr.sites.front().generation.status ==
              BuildingGenerationStatus::UnsupportedStylePeriod);
        CHECK(hasSiteError(bsr.sites.front(),
                           "generation-unsupported-style-period"));
    }

    // Rural chapel orientation uses its west-facing portal, not house +Z.
    SettlementLayoutConfig chapelConfig = baseConfig();
    chapelConfig.typologyDistribution = {choice(
        "rural-chapel", "portuguese-romanesque", "portugal-minho",
        "portuguese-romanesque", 1)};
    chapelConfig.typologyDistribution[0].year = 1150;
    SettlementLayoutResult ch = fixture.plan(
        makeRequest(rectangleArea("chapel", -30, 0, 30, 30), chapelConfig,
                    field.get(), network.get()));
    CHECK(ch.success);
    CHECK(!ch.sites.empty());
    if (!ch.sites.empty() && ch.sites.front().hasPlacement) {
        const BuildingSite& site = ch.sites.front();
        const glm::dvec3 rotated =
            BuildingPlacementTransform::fromTranslationYaw(
                {}, site.transform.yawRadians)
                .apply(glm::dvec3(0.0, 0.0, -1.0));
        const glm::dvec2 worldFront =
            glm::normalize(glm::dvec2(rotated.x, rotated.z));
        CHECK(glm::dot(worldFront, -site.frontOutward) > 0.98);
    }
}

void testRootIntegrationAndPerformance(Fixture& fixture) {
    auto terrain = std::make_shared<FlatTerrain>();
    auto field = makeField(terrain);
    auto network = makeNetwork(terrain, {roadAlongX(100.0f)});
    SettlementArea area = rectangleArea("roots", -85, -35, 85, 45);
    SettlementLayoutConfig config = baseConfig();
    config.typologyDistribution = {
        choice("house", "portuguese-vernacular", "portugal-minho",
               "portuguese-19c", 2),
        choice("casa-de-sobrado", "portuguese-vernacular", "portugal-beira",
               "portuguese-19c", 1),
        choice("monte", "portuguese-vernacular", "portugal-alentejo",
               "portuguese-19c", 1)};
    SettlementLayoutRequest request =
        makeRequest(area, config, field.get(), network.get());

    const auto start = std::chrono::steady_clock::now();
    SettlementLayoutResult r = fixture.plan(request);
    const double planMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start)
            .count();
    CHECK(r.success);
    CHECK(r.acceptedSiteCount >= 6);
    CHECK(r.rootPreflightSucceeded);
    CHECK(r.rootGroups.size() >= 2);
    CHECK(r.rootPreflight.success && r.rootPreflight.preflightSucceeded);
    CHECK(r.rootPreflight.preflightOnly);
    CHECK(!r.rootPreflight.anyTargetMutated);

    // Exactly-once placement assignment and stable root/layer ids.
    std::map<std::string, std::string> siteToRoot;
    std::map<std::string, std::string> siteToLayer;
    std::set<std::string> rootIds;
    std::set<std::string> layerIds;
    for (const BuildingRootGroup& group : r.rootGroups) {
        CHECK(rootIds.insert(group.rootId).second);
        CHECK(layerIds.insert(group.layerId).second);
        CHECK(group.budget.maxRootLengthMeters == 512.0f);
        CHECK(group.rootId.find(area.id) != std::string::npos);
        CHECK(!group.placements.empty());
        CHECK(group.layerId.rfind("SettlementRoot", 0) == 0);
        for (const BuildingPlacement& p : group.placements) {
            CHECK(siteToRoot.emplace(p.siteId, group.rootId).second);
            siteToLayer[p.siteId] = group.layerId;
            CHECK(p.targetRootId == group.rootId);
            CHECK(p.targetLayerId == group.layerId);
            CHECK(p.validate(nullptr));
            CHECK(!p.targetRootId.empty());
        }
    }
    CHECK(siteToRoot.size() == r.acceptedSiteCount);
    CHECK(siteToRoot.size() == r.buildingCount);
    for (const BuildingSite& site : r.sites) {
        if (!site.hasPlacement) continue;
        CHECK(siteToRoot.count(site.id) == 1);
        CHECK(site.placement.targetRootId == siteToRoot[site.id]);
        CHECK(site.placement.targetLayerId == siteToLayer[site.id]);
    }
    for (const BuildingRootStampResult& root : r.rootPreflight.roots) {
        CHECK(root.success);
        CHECK(root.rootLength <= 512.0f + 1.0e-3);
        CHECK(root.costEstimate.modelCount >= 1);
        CHECK(static_cast<std::size_t>(root.costEstimate.modelCount) ==
              root.items.size());
    }
    // Preflight directly through existing A2 API matches planner preflight.
    BuildingMultiRootStampResult directPreflight =
        BuildingMultiRootStamper::preflight(r.rootGroups);
    CHECK(directPreflight.success);
    CHECK(directPreflight.roots.size() == r.rootGroups.size());

    // Budget rejection reports diagnostics and never emits a publishable plan.
    SettlementLayoutRequest tight = request;
    tight.rootBudget.maxRootLengthMeters = 8.0f;
    SettlementLayoutResult tr = fixture.plan(tight);
    CHECK(tr.success);
    CHECK(!tr.rootPreflightSucceeded);
    CHECK(!tr.rootPreflight.success);
    bool budgetDiagnostic = false;
    for (const SettlementLayoutDiagnostic& d : tr.diagnostics)
        if (d.isError() && d.code.rfind("root-preflight-", 0) == 0)
            budgetDiagnostic = true;
    CHECK(budgetDiagnostic);
    CHECK(!tr.rootPreflight.anyTargetMutated);
    // Identical inputs still yield identical plan/hash (including budget
    // diagnostics and startup ordering).
    SettlementLayoutResult tr2 = fixture.plan(tight);
    CHECK(tr2.contentHash() == tr.contentHash());
    CHECK(documentJsonString(tr2.toJson()) == documentJsonString(tr.toJson()));

    // Root partitioner rejects exhausted layer table deterministically.
    std::vector<BuildingPlacement> placements;
    for (const BuildingRootGroup& g : r.rootGroups)
        for (const BuildingPlacement& p : g.placements)
            placements.push_back(p);
    SettlementLayoutConfig tinyLayers = config;
    tinyLayers.rootLayerIds = {"OnlyOne"};
    std::vector<BuildingRootGroup> groups;
    std::vector<SettlementLayoutDiagnostic> diagnostics;
    BuildingMultiRootStampResult preflight;
    CHECK(!SettlementRootPartitioner::partition(
        placements, area.id, tinyLayers, request.rootBudget, groups,
        diagnostics, &preflight));
    bool layerError = false;
    for (const SettlementLayoutDiagnostic& d : diagnostics)
        if (d.code == "root-layer-table-exhausted") layerError = true;
    CHECK(layerError);

    // Complete serialized determinism.
    SettlementLayoutResult r2 = fixture.plan(request);
    CHECK(r2.contentHash() == r.contentHash());
    CHECK(documentJsonString(r2.toJson()) == documentJsonString(r.toJson()));

    // Record CPU measurement evidence under logs/historical-city-task05.
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories("logs/historical-city-task05/measurements", ec);
    std::ofstream out(
        "logs/historical-city-task05/measurements/"
        "settlement_layout_cpu_measurements.json");
    if (out) {
        const std::string json = documentJsonString(r.toJson());
        out << "{\n"
            << "  \"planMs\": " << planMs << ",\n"
            << "  \"plots\": " << r.plotCount << ",\n"
            << "  \"sites\": " << r.siteCount << ",\n"
            << "  \"acceptedSites\": " << r.acceptedSiteCount << ",\n"
            << "  \"rejectedSites\": " << r.rejectedSiteCount << ",\n"
            << "  \"buildings\": " << r.buildingCount << ",\n"
            << "  \"streetFronts\": " << r.streetFronts.size() << ",\n"
            << "  \"blocks\": " << r.blocks.size() << ",\n"
            << "  \"rootGroups\": " << r.rootGroups.size() << ",\n"
            << "  \"serializedPlanBytes\": " << json.size() << ",\n"
            << "  \"peakRssKiB\": " << peakRssKiB() << ",\n"
            << "  \"rootPreflightRoots\": [";
        for (std::size_t i = 0; i < r.rootPreflight.roots.size(); ++i) {
            const BuildingRootStampResult& root = r.rootPreflight.roots[i];
            if (i) out << ",";
            out << "{\"rootId\":\"" << root.rootId << "\",\"layerId\":\""
                << root.layerId << "\",\"rootLength\":" << root.rootLength
                << ",\"models\":" << root.costEstimate.modelCount
                << ",\"operations\":" << root.costEstimate.totalOperations
                << ",\"worstCaseNodes\":"
                << root.costEstimate.worstCaseNodesUpperBound
                << ",\"worstCaseBytes\":"
                << root.costEstimate.estimatedBytesUpperBound << "}";
        }
        out << "]\n}\n";
        out.close();
    }
    std::cout << "[measurement] planMs=" << planMs
              << " plots=" << r.plotCount
              << " sites=" << r.siteCount
              << " accepted=" << r.acceptedSiteCount
              << " rejected=" << r.rejectedSiteCount
              << " buildings=" << r.buildingCount
              << " fronts=" << r.streetFronts.size()
              << " blocks=" << r.blocks.size()
              << " roots=" << r.rootGroups.size()
              << " serializedBytes="
              << documentJsonString(r.toJson()).size()
              << " peakRssKiB=" << peakRssKiB() << "\n";
}

} // namespace

int main() {
    Fixture fixture;
    CHECK(fixture.registry.validate(fixture.db, nullptr));
    testAreaContracts(fixture);
    testConfigCodec();
    testStreetFronts(fixture);
    testTerrainSuitability(fixture);
    testPlotsAndSites(fixture);
    testRootIntegrationAndPerformance(fixture);
    std::cout << "checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
