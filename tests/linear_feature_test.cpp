// Phase 4 CPU acceptance tests: terrain-aware roads/paths linear features,
// variable-width Hermite curves/frames, grade/cut-fill vertical profiles,
// deterministic bounded A* route suitability, conservative road-modified
// terrain grid/SDF integration, existing material resolution/paint brush,
// curved vegetation clearance, incremental updates, chunk/order independence
// and scene-local serialization.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/BrushPainter.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/linear/LinearFeature.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearFeatureCurve.hpp"
#include "src/world/linear/LinearFeatureMaterialResolver.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearFeatureStyle.hpp"
#include "src/world/linear/LinearFeatureVerticalProfile.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/linear/RoadModifiedTerrainSurface.hpp"
#include "src/world/linear/RoadPaintBrush.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

bool near(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

class FlatTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    explicit FlatTerrain(float height) : height_(height) {}
    float getHeightAt(float, float) const override { return height_; }
    float distance(const glm::vec3& p) const override {
        return p.y - height_;
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }

private:
    float height_;
};

class RollingTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    RollingTerrain() = default;
    float getHeightAt(float x, float z) const override {
        return 90.0f + 18.0f * std::sin(x / 85.0f) * std::cos(z / 115.0f) +
               7.0f * std::sin((x + 0.6f * z) / 47.0f) +
               0.015f * x;
    }
    float distance(const glm::vec3& p) const override {
        float slope = 0.0f;
        const float e = 0.5f;
        const float hx =
            (getHeightAt(p.x + e, p.z) - getHeightAt(p.x - e, p.z)) /
            (2.0f * e);
        const float hz =
            (getHeightAt(p.x, p.z + e) - getHeightAt(p.x, p.z - e)) /
            (2.0f * e);
        slope = std::sqrt(hx * hx + hz * hz);
        const float gap = p.y - getHeightAt(p.x, p.z);
        return gap / std::sqrt(1.0f + slope * slope);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
};

class ProfileTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float dx = x - 50.0f;
        const float dz = z + 20.0f;
        const float bump =
            3.0f * std::exp(-(dx * dx + dz * dz) / (2.0f * 15.0f * 15.0f));
        return 100.0f + 0.02f * x + bump + 0.4f * std::sin(z / 45.0f);
    }
};

class RampTerrain : public HeightFunction {
public:
    RampTerrain(float intercept, float slopeX)
        : intercept_(intercept), slopeX_(slopeX) {}
    float getHeightAt(float x, float) const override {
        return intercept_ + slopeX_ * x;
    }

private:
    float intercept_;
    float slopeX_;
};

class BasinTerrain : public HeightFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float r = std::sqrt(x * x + z * z);
        const float t = std::clamp((r - 70.0f) / 140.0f, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        return 80.0f - 100.0f * (1.0f - smooth);
    }
};

std::shared_ptr<EnvironmentalField> makeEnvironmentField(
    std::shared_ptr<const HeightFunction> height, float waterLevel,
    const BoundingBox& bounds, bool formation = false) {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = 16.0f;
    config.cacheCapacity = 4096u;
    config.formation.enabled = formation;
    if (formation) config.formation.refinementLevel = 1;
    config.sanitize();
    return std::make_shared<EnvironmentalField>(std::move(height), bounds,
                                                config, waterLevel);
}

BoundingBox symmetricBounds(float halfXZ, float minY = -128.0f,
                            float maxY = 1024.0f) {
    return BoundingBox(glm::vec3(-halfXZ, minY, -halfXZ),
                       glm::vec3(halfXZ, maxY, halfXZ));
}

LinearFeatureControlPoint point(float x, float z, float width = 0.0f) {
    LinearFeatureControlPoint p;
    p.position = glm::vec3(x, 0.0f, z);
    p.width = width;
    return p;
}

LinearFeature makeRoad(std::uint64_t id, const std::vector<glm::vec2>& xz,
                       LinearFeatureType type = LinearFeatureType::SecondaryRoad,
                       bool widthOverride = false) {
    LinearFeature feature;
    feature.id = id;
    feature.name = "Test Feature " + std::to_string(id);
    feature.type = type;
    feature.style = defaultLinearFeatureStyle(type);
    for (std::size_t i = 0; i < xz.size(); ++i) {
        LinearFeatureControlPoint p;
        p.position = glm::vec3(xz[i].x, 0.0f, xz[i].y);
        if (widthOverride && i == 0) p.width = 8.0f;
        if (widthOverride && i + 1 == xz.size()) p.width = 12.0f;
        feature.controlPoints.push_back(p);
    }
    feature.sanitize();
    return feature;
}

LinearFeatureConfig makeConfig(std::vector<LinearFeature> features,
                               bool modification = true) {
    LinearFeatureConfig config;
    config.enabled = true;
    config.terrainModificationEnabled = modification;
    config.vegetationClearanceEnabled = true;
    config.seed = 0x4C465452u;
    config.features = std::move(features);
    config.sanitize();
    return config;
}

// Base painter for RoadPaintBrush delegation tests.
class RecordingBaseBrush : public BrushPainter {
public:
    int paint(const OctreeNode&) const override {
        ++nodeOnlyCalls;
        return baseIndex;
    }
    int paint(const OctreeNode&, const glm::vec3&) const override {
        ++centeredCalls;
        return baseIndex;
    }
    glm::vec3 paintHSV(const OctreeNode&) const override {
        return hsv;
    }
    int baseIndex = 99;
    glm::vec3 hsv{0.2f, 0.6f, 0.7f};
    mutable int nodeOnlyCalls = 0;
    mutable int centeredCalls = 0;
};

} // namespace

int main() {
    // ── 1. Model, styles, sanitize, JSON codec, scene-local settings ─────
    {
        LinearFeatureConfig config;
        check(!config.enabled && config.terrainModificationEnabled &&
                  config.vegetationClearanceEnabled &&
                  config.features.empty() && config.routeRequests.empty(),
              "linear feature config defaults disabled and empty");

        check(std::string(linearFeatureTypeName(LinearFeatureType::MainRoad)) ==
                  "Main Road" &&
                  std::string(linearFeatureTypeName(
                      LinearFeatureType::WalkingPath)) == "Walking Path" &&
                  std::string(linearFeatureTypeName(
                      LinearFeatureType::DirtTrack)) == "Narrow Dirt Track",
              "feature type names are stable and data-driven");
        check(linearFeatureTypeIsRoad(LinearFeatureType::MainRoad) &&
                  linearFeatureTypeIsRoad(LinearFeatureType::RuralRoad) &&
                  linearFeatureTypeIsRoad(LinearFeatureType::DirtTrack) &&
                  !linearFeatureTypeIsRoad(
                      LinearFeatureType::WalkingPath) &&
                  !linearFeatureTypeIsRoad(
                      LinearFeatureType::HikingTrail),
              "road vs path classification");

        const LinearFeatureStyle main =
            defaultLinearFeatureStyle(LinearFeatureType::MainRoad);
        const LinearFeatureStyle path =
            defaultLinearFeatureStyle(LinearFeatureType::HikingTrail);
        const LinearFeatureStyle walking =
            defaultLinearFeatureStyle(LinearFeatureType::WalkingPath);
        check(main.width > walking.width && walking.width > path.width &&
                  main.shoulderWidth > path.shoulderWidth &&
                  main.surface == LinearFeatureSurface::Asphalt &&
                  walking.surface == LinearFeatureSurface::Stone &&
                  path.surface == LinearFeatureSurface::NaturalTrail,
              "default road/path styles differ only by data presets");

        // Sanitize repairs invalid values/idempotently clamps fields.
        config.enabled = true;
        config.terrainGridStepMeters = -4.0f;
        config.paintTileMeters = 0.1f;
        config.features.push_back(makeRoad(
            7, {glm::vec2(0.0f, 0.0f), glm::vec2(100.0f, 20.0f)}));
        LinearFeature duplicateId = config.features.back();
        config.features.push_back(duplicateId); // duplicate id
        config.features[0].style.width = 999.0f;
        config.features[0].style.shoulderWidth = -5.0f;
        config.features[0].style.maxGrade = 0.0f;
        config.features[0].style.maxCutDepth = -1.0f;
        config.features[0].style.maxFillHeight = 900.0f;
        config.features[0].style.camber = 2.0f;
        config.features[0].style.banking = -1.0f;
        config.features[0].style.terrainAdaptation = 9.0f;
        const LinearFeatureControlPoint duplicatePoint =
            config.features[0].controlPoints.back();
        config.features[0].controlPoints.push_back(duplicatePoint);
        config.features[0].controlPoints[0].up = glm::vec3(0.0f);
        config.features[0].controlPoints[0].hasElevationConstraint = true;
        config.features[0].controlPoints[0].elevation =
            std::numeric_limits<float>::quiet_NaN();
        config.sanitize();
        check(config.terrainGridStepMeters >= 2.0f &&
                  config.terrainGridStepMeters <= 64.0f &&
                  config.paintTileMeters >= 1.0f &&
                  config.paintTileMeters <= 64.0f,
              "config grid/paint step sanitize ranges");
        check(config.features.size() == 2 &&
                  config.features[0].id != config.features[1].id,
              "config sanitize assigns unique stable ids");
        const LinearFeatureStyle& clamped = config.features[0].style;
        check(clamped.width == 64.0f && clamped.shoulderWidth == 0.0f &&
                  clamped.maxGrade == 0.005f &&
                  clamped.maxCutDepth == 0.0f &&
                  clamped.maxFillHeight == 64.0f &&
                  clamped.camber == 0.25f && clamped.banking == 0.0f &&
                  clamped.terrainAdaptation == 1.0f,
              "feature style sanitize clamps every out-of-range field");
        check(config.features[0].controlPoints.size() == 2 &&
                  near(config.features[0].controlPoints[0].up.y, 1.0f) &&
                  !config.features[0].controlPoints[0]
                       .hasElevationConstraint,
              "feature sanitize removes duplicate points/repairs up/NaN");

        LinearFeatureConfig jsonSource;
        jsonSource.enabled = true;
        jsonSource.terrainModificationEnabled = false;
        jsonSource.vegetationClearanceEnabled = false;
        jsonSource.terrainGridStepMeters = 4.0f;
        jsonSource.paintTileMeters = 2.0f;
        jsonSource.seed = 0x12345678u;
        LinearFeature feature = makeRoad(
            42, {glm::vec2(-120.0f, 30.0f), glm::vec2(0.0f, 60.0f),
                 glm::vec2(140.0f, -20.0f)},
            LinearFeatureType::RuralRoad);
        feature.name = "Serialized Rural Road";
        feature.generated = true;
        feature.style.width = 5.5f;
        feature.style.shoulderWidth = 1.1f;
        feature.style.maxGrade = 0.13f;
        feature.style.maxCutDepth = 1.8f;
        feature.style.maxFillHeight = 1.4f;
        feature.style.camber = 0.03f;
        feature.style.banking = 0.4f;
        feature.style.maxBankingCrossfall = 0.08f;
        feature.style.terrainAdaptation = 0.7f;
        feature.style.modifyTerrain = false;
        feature.style.clearVegetation = false;
        feature.style.vegetationClearanceMeters = 2.5f;
        feature.style.vegetationFalloffMeters = 5.5f;
        feature.style.surface = LinearFeatureSurface::Gravel;
        feature.style.paintMarginMeters = 2.5f;
        feature.controlPoints[0].width = 4.0f;
        feature.controlPoints[1].up = glm::normalize(
            glm::vec3(0.2f, 1.0f, 0.1f));
        feature.controlPoints[2].hasElevationConstraint = true;
        feature.controlPoints[2].elevation = 123.5f;
        jsonSource.features.push_back(feature);

        LinearRouteRequest request;
        request.id = 77;
        request.name = "Route Request";
        request.type = LinearFeatureType::DirtTrack;
        request.start = glm::vec2(-200.0f, 100.0f);
        request.end = glm::vec2(300.0f, -50.0f);
        request.seed = 99u;
        request.gridStepMeters = 32.0f;
        request.searchPaddingMeters = 512.0f;
        request.hardMaxSlope = 0.6f;
        request.hardMaxGrade = 0.18f;
        request.hardMinElevationAboveWater = 1.5f;
        request.slopeWeight = 1.1f;
        request.curvatureWeight = 0.7f;
        request.ridgeWeight = 1.2f;
        request.valleyBonus = 0.4f;
        request.geologyWeight = 0.9f;
        request.rockExposureWeight = 1.3f;
        request.moistureWeight = 0.5f;
        request.elevationWeight = 0.6f;
        request.corridorWeight = 0.25f;
        request.smoothingPasses = 3;
        request.simplifyToleranceMeters = 40.0f;
        jsonSource.routeRequests.push_back(request);
        jsonSource.sanitize();

        const geojson::Value json = jsonSource.toJson();
        LinearFeatureConfig decoded;
        decoded.fromJson(json);
        decoded.sanitize();
        check(decoded.enabled && !decoded.terrainModificationEnabled &&
                  !decoded.vegetationClearanceEnabled &&
                  near(decoded.terrainGridStepMeters, 4.0f) &&
                  near(decoded.paintTileMeters, 2.0f) &&
                  decoded.seed == 0x12345678u,
              "config JSON round-trip preserves top-level controls");
        bool featuresMatch = decoded.features.size() == 1 &&
                             decoded.features[0].id == 42 &&
                             decoded.features[0].name ==
                                 "Serialized Rural Road" &&
                             decoded.features[0].type ==
                                 LinearFeatureType::RuralRoad &&
                             decoded.features[0].generated &&
                             decoded.features[0].style.surface ==
                                 LinearFeatureSurface::Gravel &&
                             near(decoded.features[0].style.width, 5.5f) &&
                             near(decoded.features[0].style.banking, 0.4f) &&
                             !decoded.features[0].style.modifyTerrain &&
                             !decoded.features[0].style.clearVegetation &&
                             near(decoded.features[0].style
                                      .vegetationFalloffMeters,
                                  5.5f) &&
                             near(decoded.features[0].style.paintMarginMeters,
                                  2.5f);
        if (featuresMatch) {
            const LinearFeature& f = decoded.features[0];
            featuresMatch =
                f.controlPoints.size() == 3 &&
                near(f.controlPoints[0].width, 4.0f) &&
                near(f.controlPoints[1].up.x, 0.195f, 0.01f) &&
                f.controlPoints[2].hasElevationConstraint &&
                near(f.controlPoints[2].elevation, 123.5f);
        }
        check(featuresMatch,
              "config JSON round-trip preserves feature style and control points");
        bool requestMatches = decoded.routeRequests.size() == 1 &&
                              decoded.routeRequests[0].id == 77 &&
                              decoded.routeRequests[0].type ==
                                  LinearFeatureType::DirtTrack &&
                              decoded.routeRequests[0].seed == 99u &&
                              near(decoded.routeRequests[0].gridStepMeters,
                                   32.0f) &&
                              near(decoded.routeRequests[0].hardMaxSlope,
                                   0.6f) &&
                              near(decoded.routeRequests[0].corridorWeight,
                                   0.25f) &&
                              decoded.routeRequests[0].smoothingPasses == 3;
        check(requestMatches,
              "config JSON round-trip preserves route request fields");

        geojson::Value emptyJson;
        emptyJson.type = geojson::Value::Type::Object;
        LinearFeatureConfig oldDecoded;
        oldDecoded.enabled = true;
        oldDecoded.fromJson(emptyJson);
        check(oldDecoded.enabled && oldDecoded.features.empty() &&
                  oldDecoded.routeRequests.empty(),
              "old/empty config JSON sanitizes without resetting defaults");

        OpenWorldTerrainSettings settingsA;
        OpenWorldTerrainSettings settingsB;
        check(!settingsA.linearFeatures.enabled &&
                  !settingsB.linearFeatures.enabled,
              "OpenWorldTerrainSettings defaults keep linear features off");
        settingsA.linearFeatures = jsonSource;
        settingsA.sanitize();
        settingsB.sanitize();
        check(!settingsB.linearFeatures.enabled &&
                  settingsB.linearFeatures.features.empty(),
              "scene-local terrain settings isolate linear features");
        const geojson::Value terrainJson = settingsA.writeConfiguration();
        check(terrainJson.find("linearFeatures") != nullptr,
              "terrainConfiguration writes linearFeatures block");
        OpenWorldTerrainSettings restored;
        restored.readConfiguration(terrainJson);
        restored.sanitize();
        check(restored.linearFeatures.enabled &&
                  restored.linearFeatures.features.size() == 1 &&
                  restored.linearFeatures.routeRequests.size() == 1,
              "terrainConfiguration round-trip restores linear features");

        LinearRouteRequest badRequest;
        badRequest.gridStepMeters = -5.0f;
        badRequest.hardMaxSlope = 0.0f;
        badRequest.hardMaxGrade = 99.0f;
        badRequest.smoothingPasses = 99;
        badRequest.simplifyToleranceMeters = -10.0f;
        badRequest.start.x = std::numeric_limits<float>::infinity();
        badRequest.sanitize();
        check(badRequest.gridStepMeters >= 4.0f &&
                  badRequest.hardMaxSlope >= 0.01f &&
                  badRequest.hardMaxGrade <= 2.0f &&
                  badRequest.smoothingPasses == 8 &&
                  badRequest.simplifyToleranceMeters >= 0.25f &&
                  std::isfinite(badRequest.start.x),
              "route request sanitize clamps/repairs inputs");
    }

    // ── 2. Variable-width curve, arc length, frames, degenerate cases ────
    {
        std::vector<LinearFeatureControlPoint> controls = {
            point(0.0f, 0.0f, 4.0f), point(0.0f, 0.0f, 4.0f),
            point(100.0f, 0.0f, 10.0f)};
        LinearFeatureCurve straight(controls, 6.0f);
        check(straight.valid(), "straight two-point curve valid");
        check(straight.controlPoints().size() == 2,
              "consecutive duplicate control point removed");
        check(near(straight.lengthMeters(), 100.0f, 0.2f),
              "straight curve arc length matches control distance");
        LinearFeatureFrame startFrame, midFrame, endFrame;
        check(straight.sampleNormalized(0.0f, startFrame) &&
                  straight.sampleNormalized(0.5f, midFrame) &&
                  straight.sampleNormalized(1.0f, endFrame),
              "curve samples at normalized ends/midpoint");
        check(near(startFrame.position.x, 0.0f, 0.2f) &&
                  near(endFrame.position.x, 100.0f, 0.2f) &&
                  near(startFrame.tangent.x, 1.0f) &&
                  near(startFrame.lateral.y, 1.0f) &&
                  near(startFrame.up.y, 1.0f),
              "straight frame position/tangent/lateral/up correct");
        check(near(startFrame.width, 4.0f) &&
                  near(midFrame.width, 7.0f, 0.1f) &&
                  near(endFrame.width, 10.0f),
              "variable width interpolates linearly between control widths");
        check(near(midFrame.position.x, 50.0f, 0.2f) &&
                  near(midFrame.distance, 50.0f, 0.2f) &&
                  near(midFrame.normalized, 0.5f),
              "arc-length parameterization is uniform on straight curve");

        // Monotonic arc length/tangent continuity and frame orthonormality on
        // a sharp S/90-degree turn curve.
        std::vector<LinearFeatureControlPoint> sharp = {
            point(0.0f, 0.0f), point(80.0f, 0.0f),
            point(80.0f, 80.0f), point(0.0f, 80.0f)};
        LinearFeatureCurve curve(sharp, 6.0f);
        check(curve.valid() && curve.lengthMeters() > 200.0f,
              "sharp-turn curve valid with arc length above segment span");
        bool framesOk = true;
        bool tangentContinuous = true;
        float previousS = -1.0f;
        glm::vec2 previousTangent(0.0f);
        bool havePreviousTangent = false;
        const int samples = 320;
        for (int i = 0; i <= samples; ++i) {
            const float s = curve.lengthMeters() * static_cast<float>(i) /
                            static_cast<float>(samples);
            LinearFeatureFrame f;
            if (!curve.sampleAtDistance(s, f) || !f.valid ||
                !std::isfinite(f.position.x) ||
                !std::isfinite(f.position.y) ||
                !(std::fabs(glm::length(f.tangent) - 1.0f) < 1.0e-3f) ||
                !(glm::dot(f.tangent, f.lateral) < 1.0e-4f) ||
                !(std::fabs(glm::length(f.lateral) - 1.0f) < 1.0e-3f) ||
                !(glm::dot(f.up, f.up) > 0.99f) || s + 1.0e-4f < previousS) {
                framesOk = false;
                break;
            }
            previousS = s;
            if (havePreviousTangent) {
                if (glm::dot(previousTangent, f.tangent) < 0.5f)
                    tangentContinuous = false;
            }
            previousTangent = f.tangent;
            havePreviousTangent = true;
        }
        check(framesOk, "sharp curve frames finite/unit/monotonic arc length");
        check(tangentContinuous,
              "sharp curve tangents stay continuous without flipping");
        // Explicit corner position check: curve passes through controls at
        // their arc-length distances without span-boundary jumps.
        LinearFeatureFrame cornerFrame;
        float cornerError = 100.0f;
        if (curve.sampleAtDistance(curve.controlPointDistances()[1],
                                   cornerFrame)) {
            cornerError =
                glm::length(cornerFrame.position - glm::vec2(80.0f, 0.0f));
        }
        check(cornerError < 1.0e-3f,
              "interpolating curve passes through control point");

        // Up hint normalization and implicit world Y-up.
        std::vector<LinearFeatureControlPoint> tilted = {
            point(0.0f, 0.0f), point(60.0f, 10.0f)};
        tilted[0].up = glm::vec3(0.0f, 0.0f, 0.0f);
        tilted[1].up = glm::vec3(0.3f, 1.0f, 0.2f);
        LinearFeatureCurve tiltedCurve(tilted, 5.0f);
        LinearFeatureFrame tiltedStart, tiltedEnd;
        tiltedCurve.sampleAtDistance(0.0f, tiltedStart);
        tiltedCurve.sampleAtDistance(tiltedCurve.lengthMeters(), tiltedEnd);
        check(tiltedStart.up.y > 0.999f &&
                  near(glm::length(tiltedEnd.up), 1.0f) &&
                  near(tiltedEnd.up.x / tiltedEnd.up.y, 0.3f, 0.02f),
              "explicit up vectors normalize; zero up defaults to world Y-up");

        // Degenerate curves rejected, closest point lateral/distance stable.
        std::vector<LinearFeatureControlPoint> same = {
            point(10.0f, 10.0f), point(10.0f, 10.01f)};
        LinearFeatureCurve degenerate(same, 4.0f);
        check(!degenerate.valid(),
              "duplicate-only degenerate curve is invalid");
        float outDist = 0.0f, outLateral = 0.0f, outCenter = 0.0f;
        LinearFeatureFrame queryFrame;
        check(straight.closestPoint(glm::vec2(40.0f, 3.0f), outDist,
                                    outLateral, outCenter, &queryFrame) &&
                  near(outLateral, 3.0f, 0.1f) &&
                  near(outDist, 3.0f, 0.1f) &&
                  near(outCenter, 40.0f, 0.5f),
              "closest point returns lateral sign/distance/arc length");

        // Bone-shaped control points: variable widths clamped positive.
        std::vector<LinearFeatureControlPoint> wide = {
            point(0.0f, 0.0f, -3.0f), point(50.0f, 20.0f, 0.1f),
            point(100.0f, 0.0f, 1000.0f)};
        LinearFeatureCurve wideCurve(wide, 7.0f);
        LinearFeatureFrame wf;
        wideCurve.sampleNormalized(0.5f, wf);
        check(wideCurve.valid() && wf.width >= 0.25f && wf.width <= 128.0f,
              "curve widths clamp finite sane range");
    }

    // ── 3. Vertical profile, grade/cut-fill bounds, anchors, sampling ────
    {
        ProfileTerrain rolling;
        std::vector<LinearFeatureControlPoint> controls = {
            point(-160.0f, -10.0f), point(-50.0f, 35.0f),
            point(60.0f, -25.0f), point(170.0f, 20.0f)};
        LinearFeatureCurve curve(controls, 7.0f);
        LinearFeatureStyle style =
            defaultLinearFeatureStyle(LinearFeatureType::SecondaryRoad);
        style.width = 7.0f;
        style.maxGrade = 0.09f;
        style.maxCutDepth = 2.0f;
        style.maxFillHeight = 1.8f;
        style.profileStepMeters = 4.0f;
        style.profileSmoothPasses = 2;
        style.sanitize();
        LinearFeatureVerticalProfile profile;
        check(profile.build(curve, rolling, style) && profile.valid(),
              "vertical profile builds on rolling terrain");
        check(profile.points().size() >= 20 &&
                  near(profile.lengthMeters(), curve.lengthMeters(), 0.01f),
              "profile samples arc length at configured step");
        check(profile.constraintsFeasible() &&
                  profile.maxAbsGrade() <= style.maxGrade + 2.0e-3f &&
                  profile.minCutFill() >= -style.maxCutDepth - 1.0e-3f &&
                  profile.maxCutFill() <= style.maxFillHeight + 1.0e-3f,
              "profile enforces grade and cut/fill bounds");
        bool layersSeparate = false;
        bool originalMatches = true;
        for (const LinearFeatureProfilePoint& pt : profile.points()) {
            LinearFeatureFrame f;
            if (!curve.sampleAtDistance(pt.distance, f)) {
                originalMatches = false;
                continue;
            }
            if (!near(pt.terrainElevation,
                      rolling.getHeightAt(f.position.x, f.position.y), 0.02f))
                originalMatches = false;
            if (std::fabs(pt.desiredElevation - pt.adaptedElevation) > 0.01f ||
                std::fabs(pt.cutFillMeters -
                          (pt.adaptedElevation - pt.terrainElevation)) >
                    1.0e-3f)
                layersSeparate = true;
        }
        check(originalMatches,
              "profile terrain layer matches shared terrain height function");
        check(layersSeparate,
              "desired, adapted and cut/fill layers remain separate");
        float t = 0.0f, d = 0.0f, a = 0.0f, g = 0.0f, cf = 0.0f;
        check(profile.sample(curve.lengthMeters() * 0.5f, t, d, a, g, cf) &&
                  std::isfinite(t) && std::isfinite(d) &&
                  std::isfinite(a) && std::isfinite(g) &&
                  std::isfinite(cf) &&
                  near(profile.adaptedElevationAt(curve.lengthMeters() * 0.5f),
                       a, 1.0e-4f),
              "profile layer sampling/interpolation works");

        // Anchored elevation constraint survives smoothing at its anchor and
        // is clamped into cut/fill bounds.
        LinearFeatureStyle anchoredStyle = style;
        anchoredStyle.profileSmoothPasses = 3;
        anchoredStyle.maxCutDepth = 1.0f;
        anchoredStyle.maxFillHeight = 1.0f;
        LinearFeatureControlPoint anchor = point(60.0f, -25.0f);
        const float anchorTerrain = rolling.getHeightAt(60.0f, -25.0f);
        anchor.hasElevationConstraint = true;
        anchor.elevation = anchorTerrain + 0.6f;
        controls[2] = anchor;
        LinearFeatureCurve anchorCurve(controls, 7.0f);
        LinearFeatureVerticalProfile anchorProfile;
        check(anchorProfile.build(anchorCurve, rolling, anchoredStyle),
              "anchored profile builds");
        const float anchorDistance =
            anchorCurve.controlPointDistances()[2];
        const LinearFeatureProfilePoint* anchorPoint = nullptr;
        for (const LinearFeatureProfilePoint& pt : anchorProfile.points()) {
            if (anchorPoint == nullptr ||
                std::fabs(pt.distance - anchorDistance) <
                    std::fabs(anchorPoint->distance - anchorDistance)) {
                anchorPoint = &pt;
            }
        }
        check(anchorPoint != nullptr &&
                  near(anchorPoint->desiredElevation, anchor.elevation,
                       0.05f) &&
                  anchorPoint->cutFillMeters <=
                      anchoredStyle.maxFillHeight + 1.0e-3f &&
                  anchorProfile.constraintsFeasible(),
              "elevation constraint preserved in desired and y bounded");

        // Tight cut/fill budget keeps filter bounds and reports feasibility
        // honestly (an exact zero-height profile cannot satisfy grade limits
        // over the terrain bump).
        LinearFeatureStyle tight = style;
        tight.maxGrade = 0.02f;
        tight.maxCutDepth = 0.05f;
        tight.maxFillHeight = 0.05f;
        tight.profileSmoothPasses = 0;
        LinearFeatureVerticalProfile tightProfile;
        check(tightProfile.build(curve, rolling, tight) &&
                  tightProfile.minCutFill() >= -0.051f &&
                  tightProfile.maxCutFill() <= 0.051f &&
                  (!tightProfile.constraintsFeasible() ||
                   tightProfile.maxAbsGrade() <= 0.022f),
              "tight budget profile respects cut/fill and reports feasibility");
    }

    // ── 4. Route suitability/planner: hard vs soft, determinism ──────────
    {
        const auto rampHeight = std::make_shared<RampTerrain>(300.0f, 0.5f);
        const auto rampBounds = symmetricBounds(512.0f);
        const auto rampField =
            makeEnvironmentField(rampHeight, 0.0f, rampBounds);
        check(rampField->valid(), "synthetic ramp environmental field valid");

        LinearRouteRequest request;
        request.start = glm::vec2(-250.0f, 0.0f);
        request.end = glm::vec2(250.0f, 0.0f);
        request.gridStepMeters = 32.0f;
        request.hardMaxSlope = 1.0f;
        request.hardMaxGrade = 1.0f;
        request.sanitize();
        LinearRouteCellSample cell;
        check(LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f,
                                               request, cell) &&
                  cell.valid && !cell.hardBlocked &&
                  cell.slope > 0.4f && cell.cost > 0.5f,
              "route cell evaluation samples shared field");

        LinearRouteRequest steepLimit = request;
        steepLimit.hardMaxSlope = 0.3f;
        LinearRouteCellSample steepCell;
        LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f, steepLimit,
                                         steepCell);
        check(steepCell.slopeBlocked && steepCell.hardBlocked,
              "hard slope constraint blocks steep cells");

        LinearRouteRequest lowSlopeWeight = request;
        lowSlopeWeight.slopeWeight = 0.0f;
        LinearRouteRequest highSlopeWeight = request;
        highSlopeWeight.slopeWeight = 8.0f;
        LinearRouteCellSample costLow, costHigh;
        LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f,
                                         lowSlopeWeight, costLow);
        LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f,
                                         highSlopeWeight, costHigh);
        check(costHigh.cost > costLow.cost,
              "soft slope cost responds monotonically to weight");

        LinearRouteRequest geologyLow = request;
        geologyLow.geologyWeight = 0.0f;
        geologyLow.rockExposureWeight = 0.0f;
        LinearRouteRequest geologyHigh = request;
        geologyHigh.geologyWeight = 10.0f;
        geologyHigh.rockExposureWeight = 10.0f;
        LinearRouteCellSample geoLowCell, geoHighCell;
        LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f,
                                         geologyLow, geoLowCell);
        LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f,
                                         geologyHigh, geoHighCell);
        check(geoHighCell.cost >= geoLowCell.cost,
              "soft geology/rock cost non-negative and monotonic");

        LinearRouteRequest moistureLow = request;
        moistureLow.moistureWeight = 0.0f;
        LinearRouteRequest moistureHigh = request;
        moistureHigh.moistureWeight = 20.0f;
        LinearRouteCellSample moistLowCell, moistHighCell;
        LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f,
                                         moistureLow, moistLowCell);
        LinearRoutePlanner::evaluateCell(*rampField, 0.0f, 0.0f,
                                         moistureHigh, moistHighCell);
        check(moistHighCell.cost >= moistLowCell.cost,
              "soft moisture cost non-negative and monotonic");

        // Water hard constraint and route detour around basin.
        const auto basinHeight = std::make_shared<BasinTerrain>();
        const auto basinBounds = symmetricBounds(448.0f);
        const auto basinField =
            makeEnvironmentField(basinHeight, 0.0f, basinBounds);
        check(basinField->valid(), "basin environmental field valid");
        LinearRouteRequest basinRequest;
        basinRequest.type = LinearFeatureType::SecondaryRoad;
        basinRequest.start = glm::vec2(-300.0f, 0.0f);
        basinRequest.end = glm::vec2(300.0f, 0.0f);
        basinRequest.gridStepMeters = 32.0f;
        basinRequest.hardMaxSlope = 2.0f;
        basinRequest.hardMaxGrade = 1.5f;
        basinRequest.corridorWeight = 0.0f;
        basinRequest.sanitize();
        LinearRouteCellSample waterCell;
        check(LinearRoutePlanner::evaluateCell(*basinField, 0.0f, 0.0f,
                                               basinRequest, waterCell) &&
                  waterCell.waterBlocked && waterCell.hardBlocked,
              "water level hard-blocks route cells");
        const LinearRouteResult basinRoute =
            LinearRoutePlanner::plan(*basinField, basinRequest);
        check(basinRoute.success && !basinRoute.hardConstraintViolation &&
                  basinRoute.controlPoints.size() >= 2 &&
                  basinRoute.pathPoints.size() >= 2 &&
                  basinRoute.expandedNodes > 0 &&
                  basinRoute.cost > 0.0f,
              "bounded A* finds deterministic route around water");
        bool routeEndpointsExact =
            basinRoute.controlPoints.front() == basinRequest.start &&
            basinRoute.controlPoints.back() == basinRequest.end;
        bool pathAvoidsWater = true;
        float maxAbsZ = 0.0f;
        for (const glm::vec2& p : basinRoute.pathPoints) {
            LinearRouteCellSample sample;
            if (LinearRoutePlanner::evaluateCell(*basinField, p.x, p.y,
                                                 basinRequest, sample)) {
                if (sample.waterBlocked || sample.slopeBlocked)
                    pathAvoidsWater = false;
            }
            maxAbsZ = std::max(maxAbsZ, std::fabs(p.y));
        }
        check(routeEndpointsExact,
              "planned control points preserve exact requested endpoints");
        check(pathAvoidsWater && maxAbsZ > 75.0f,
              "planned path route avoids water with a detour");

        // Determinism of planner and sensitivity to seeds/corridor weights.
        const LinearRouteResult basinAgain =
            LinearRoutePlanner::plan(*basinField, basinRequest);
        bool deterministic = basinAgain.success &&
                             basinAgain.cost == basinRoute.cost &&
                             basinAgain.expandedNodes ==
                                 basinRoute.expandedNodes &&
                             basinAgain.controlPoints ==
                                 basinRoute.controlPoints &&
                             basinAgain.pathPoints == basinRoute.pathPoints;
        check(deterministic,
              "route planner is bit-deterministic for identical input");

        LinearRouteRequest seedB = basinRequest;
        seedB.seed = basinRequest.seed ^ 0x1234u;
        const LinearRouteResult routeSeedB =
            LinearRoutePlanner::plan(*basinField, seedB);
        check(routeSeedB.success,
              "route planner succeeds for alternate deterministic seed");
        LinearRouteRequest corridorRequest = basinRequest;
        corridorRequest.corridorWeight = 8.0f;
        const LinearRouteResult corridorRoute =
            LinearRoutePlanner::plan(*basinField, corridorRequest);
        check(corridorRoute.success &&
                  (corridorRoute.cost != basinRoute.cost ||
                   corridorRoute.controlPoints != basinRoute.controlPoints),
              "soft corridor weight affects route cost/geometry");

        // Hard grade constraint fails a steep straight ramp when max grade is
        // much lower than terrain grade.
        LinearRouteRequest gradeRequest = request;
        gradeRequest.hardMaxSlope = 1.0f;
        gradeRequest.hardMaxGrade = 0.05f;
        gradeRequest.gridStepMeters = 32.0f;
        const LinearRouteResult gradeRoute =
            LinearRoutePlanner::plan(*rampField, gradeRequest);
        check(!gradeRoute.success &&
                  gradeRoute.hardConstraintViolation,
              "hard grade constraint rejects impossible ramp route");

        // Start below water rejected immediately.
        LinearRouteRequest waterStart = basinRequest;
        waterStart.start = glm::vec2(0.0f, 0.0f);
        const LinearRouteResult waterStartRoute =
            LinearRoutePlanner::plan(*basinField, waterStart);
        check(!waterStartRoute.success &&
                  waterStartRoute.hardConstraintViolation,
              "route start inside water is rejected as hard violation");

        // Resolve requests appends editable generated features, preserves
        // authored features and skips duplicate/failed requests cleanly.
        LinearFeatureConfig resolveConfig;
        resolveConfig.enabled = true;
        LinearFeature authored = makeRoad(
            11, {glm::vec2(-200.0f, -100.0f), glm::vec2(200.0f, 100.0f)},
            LinearFeatureType::RuralRoad);
        resolveConfig.features.push_back(authored);
        LinearRouteRequest resolvedRequest;
        resolvedRequest.id = 21;
        resolvedRequest.name = "Generated Basin Road";
        resolvedRequest.type = LinearFeatureType::DirtTrack;
        resolvedRequest.start = basinRequest.start;
        resolvedRequest.end = basinRequest.end;
        resolvedRequest.gridStepMeters = 32.0f;
        resolvedRequest.hardMaxSlope = 2.0f;
        resolvedRequest.hardMaxGrade = 1.5f;
        resolvedRequest.sanitize();
        resolveConfig.routeRequests.push_back(resolvedRequest);
        LinearRouteRequest failingRequest = resolvedRequest;
        failingRequest.id = 22;
        failingRequest.name = "Failing Water Start";
        failingRequest.start = glm::vec2(0.0f, 0.0f);
        resolveConfig.routeRequests.push_back(failingRequest);
        resolveConfig.sanitize();
        const std::vector<LinearFeature> resolved =
            LinearRoutePlanner::resolveRequests(
                *basinField, resolveConfig, resolveConfig.features);
        check(resolved.size() == 2 &&
                  resolved[0].id == authored.id &&
                  resolved[1].id == resolvedRequest.id &&
                  resolved[1].generated &&
                  resolved[1].type == LinearFeatureType::DirtTrack &&
                  resolved[1].controlPoints.size() >= 2,
              "resolveRequests materializes successful editable route");
        if (resolved.size() >= 2) {
            // Generated feature is a normal editable LinearFeature usable by
            // the network build after user edits.
            LinearFeature edited = resolved[1];
            edited.name = "User Edited Route";
            edited.style.width = 4.0f;
            edited.controlPoints[0].position.x -= 1.0f;
            edited.sanitize();
            LinearFeatureConfig editedConfig = makeConfig(
                {edited}, false);
            const auto editedNetwork = LinearFeatureNetwork::build(
                editedConfig, basinHeight, basinBounds, 0.0f);
            check(editedNetwork && editedNetwork->valid() &&
                      editedNetwork->featureCount() == 1 &&
                      editedNetwork->featureAt(0)->name ==
                          "User Edited Route",
                  "generated route can be inspected/edited and rebuilt");
        }

        // Route planner with geology formation metadata enabled still works
        // and uses only the shared EnvironmentalField.
        const auto formationField = makeEnvironmentField(
            rampHeight, 0.0f, rampBounds, true);
        const LinearRouteResult formationRoute =
            LinearRoutePlanner::plan(*formationField, request);
        check(formationField->valid() && formationRoute.success,
              "route planner works with formation-enabled field");
    }

    // ── 5. Network queries, influence bounds, materials, clearance ───────
    {
        const auto flat = std::make_shared<FlatTerrain>(100.0f);
        const BoundingBox bounds = symmetricBounds(512.0f);
        LinearFeature road = makeRoad(
            101, {glm::vec2(-140.0f, 0.0f), glm::vec2(0.0f, 40.0f),
                  glm::vec2(140.0f, 0.0f)},
            LinearFeatureType::SecondaryRoad, true);
        road.style.width = 8.0f;
        road.style.shoulderWidth = 2.0f;
        road.style.camber = 0.02f;
        road.style.banking = 0.8f;
        road.style.maxBankingCrossfall = 0.06f;
        road.style.maxCutDepth = 2.0f;
        road.style.maxFillHeight = 2.0f;
        road.style.vegetationClearanceMeters = 4.0f;
        road.style.vegetationFalloffMeters = 6.0f;
        road.style.surface = LinearFeatureSurface::Asphalt;
        road.sanitize();
        const LinearFeatureConfig config = makeConfig({road}, true);
        const auto network =
            LinearFeatureNetwork::build(config, flat, bounds, 0.0f);
        check(network && network->valid() && network->featureCount() == 1 &&
                  network->spatialEntryCount() > 0 &&
                  network->memoryBytes() > sizeof(LinearFeatureNetwork),
              "linear feature network builds with spatial index/memory stats");
        const auto disabledConfig = [&]() {
            LinearFeatureConfig c = config;
            c.enabled = false;
            return c;
        }();
        check(LinearFeatureNetwork::build(disabledConfig, flat, bounds, 0.0f) ==
                  nullptr,
              "disabled linear feature config builds no network");
        LinearFeatureConfig emptyConfig = config;
        emptyConfig.features.clear();
        check(LinearFeatureNetwork::build(emptyConfig, flat, bounds, 0.0f) ==
                  nullptr,
              "empty feature list builds no network");

        LinearFeatureSample centerSample;
        check(network->sampleFeatureNormalized(0, 0.5f, centerSample) &&
                  centerSample.valid,
              "network samples final 3D feature frame");
        check(std::isfinite(centerSample.position.y) &&
                  std::isfinite(centerSample.grade) &&
                  near(glm::length(centerSample.forward), 1.0f, 1.0e-3f) &&
                  near(glm::length(centerSample.lateral), 1.0f, 1.0e-3f) &&
                  near(glm::length(centerSample.up), 1.0f, 1.0e-3f) &&
                  near(glm::dot(centerSample.forward,
                                centerSample.lateral),
                       0.0f, 1.0e-3f) &&
                  near(glm::dot(centerSample.forward, centerSample.up), 0.0f,
                       1.0e-3f) &&
                  near(glm::dot(centerSample.lateral, centerSample.up),
                       0.0f, 1.0e-3f),
              "final 3D frame is orthonormal and finite");
        check(centerSample.up.y > 0.0f &&
                  centerSample.position.y == centerSample.adaptedElevation,
              "final frame preserves world-Y up and adapted centre elevation");

        // Hit queries and material/geology resolver.
        LinearFeatureHit hit;
        const glm::vec2 centerXZ(centerSample.position.x,
                                 centerSample.position.z);
        check(network->closestPoint(centerXZ.x, centerXZ.y, hit) &&
                  hit.valid && hit.insideRoad && hit.insideShoulder &&
                  hit.insideInfluence &&
                  near(hit.absLateral, 0.0f, 0.2f) &&
                  near(hit.roadSurfaceElevation,
                       hit.roadCenterElevation, 0.05f) &&
                  near(hit.terrainElevation, 100.0f, 0.01f) &&
                  hit.surface == LinearFeatureSurface::Asphalt,
              "centreline hit returns road surface/terrain layers");
        check(near(network->terrainHeightAt(10.0f, 20.0f), 100.0f) &&
                  near(network->modifiedHeightAt(10.0f, 20.0f),
                       network->terrainHeightAt(10.0f, 20.0f) +
                           network->heightDeltaAt(
                               10.0f, 20.0f, 100.0f),
                       1.0e-4f),
              "network terrain/modified height query consistency");

        // Cross-section: centre/shoulder/runout continuity, camber/banking and
        // clearance curved/noisy edges.
        const LinearFeatureFrame frame = [&]() {
            LinearFeatureFrame f;
            network->curveAt(0)->sampleAtDistance(centerSample.distance, f);
            return f;
        }();
        const glm::vec2 lateral2D = frame.lateral;
        auto offsetPoint = [&](float lateralOffset, float along = 0.0f) {
            return frame.position + frame.tangent * along +
                   lateral2D * lateralOffset;
        };
        LinearFeatureHit rightHit, leftHit, shoulderHit, outsideHit;
        network->closestPoint(centerXZ.x + lateral2D.x * 2.5f,
                              centerXZ.y + lateral2D.y * 2.5f, rightHit);
        network->closestPoint(centerXZ.x - lateral2D.x * 2.5f,
                              centerXZ.y - lateral2D.y * 2.5f, leftHit);
        network->closestPoint(centerXZ.x + lateral2D.x * 5.5f,
                              centerXZ.y + lateral2D.y * 5.5f, shoulderHit);
        const glm::vec2 farPoint = offsetPoint(30.0f);
        const bool farHit =
            network->closestPoint(farPoint.x, farPoint.y, outsideHit);
        check(rightHit.insideRoad && leftHit.insideRoad &&
                  shoulderHit.insideShoulder && !shoulderHit.insideRoad &&
                  (!farHit || !outsideHit.insideInfluence),
              "hit classification distinguishes road/shoulder/outside");
        check(near(0.5f * (rightHit.roadSurfaceElevation +
                           leftHit.roadSurfaceElevation),
                   centerSample.adaptedElevation -
                       road.style.camber * 2.5f,
                   0.02f),
              "camber lowers both sides around a banked crown");
        // Banking must tilt opposite halves when curvature is nonzero.
        bool foundBanked = false;
        for (int i = 0; i <= 16 && !foundBanked; ++i) {
            LinearFeatureSample s;
            if (!network->sampleFeatureNormalized(
                    0, static_cast<float>(i) / 16.0f, s)) {
                continue;
            }
            LinearFeatureFrame f;
            if (!network->curveAt(0)->sampleAtDistance(s.distance, f))
                continue;
            const float curvature =
                network->curveAt(0)->curvatureAtDistance(s.distance);
            if (std::fabs(curvature) < 0.002f) continue;
            LinearFeatureHit a, b;
            const float w = f.width * 0.30f;
            network->closestPoint(f.position.x + f.lateral.x * w,
                                  f.position.y + f.lateral.y * w, a);
            network->closestPoint(f.position.x - f.lateral.x * w,
                                  f.position.y - f.lateral.y * w, b);
            if (a.insideRoad && b.insideRoad &&
                std::fabs(a.roadSurfaceElevation -
                          b.roadSurfaceElevation) > 0.02f) {
                foundBanked = true;
                check(std::fabs(a.roadSurfaceElevation -
                                b.roadSurfaceElevation) > 0.02f,
                      "optional banking produces signed crossfall on curves");
            }
        }
        check(foundBanked, "curved road banking test point found");

        // Modified height continuous through shoulder/runout and bounded to
        // cut/fill limits, zero outside influence.
        float previousHeight = network->modifiedHeightAt(
            offsetPoint(-40.0f).x, offsetPoint(-40.0f).y);
        float maxStep = 0.0f;
        bool boundsOk = true;
        bool outsideZero = true;
        for (int i = -160; i <= 160; ++i) {
            const glm::vec2 p = offsetPoint(static_cast<float>(i) * 0.25f);
            const float base = network->terrainHeightAt(p.x, p.y);
            const float delta = network->heightDeltaAt(p.x, p.y, base);
            if (std::fabs(delta) > 2.0f + 1.0e-3f) boundsOk = false;
            if (std::fabs(p.x) > 400.0f || std::fabs(p.y) > 400.0f) {
                if (delta != 0.0f) outsideZero = false;
            }
            const float height = base + delta;
            maxStep = std::max(maxStep, std::fabs(height - previousHeight));
            previousHeight = height;
        }
        check(boundsOk, "terrain delta respects max cut/fill bounds");
        check(maxStep < 0.35f,
              "modified terrain cross-section has no abrupt discontinuity");
        check(outsideZero,
              "terrain outside feature influence is unchanged");

        // Turn modification off keeps road representation queries/changes zero
        // delta; per-feature modifyTerrain=false likewise.
        LinearFeatureConfig noMod = config;
        noMod.terrainModificationEnabled = false;
        const auto noModNet =
            LinearFeatureNetwork::build(noMod, flat, bounds, 0.0f);
        check(noModNet && noModNet->valid() &&
                  noModNet->heightDeltaAt(centerXZ.x, centerXZ.y, 100.0f) ==
                      0.0f &&
                  noModNet->modifiedHeightAt(centerXZ.x, centerXZ.y) == 100.0f,
              "global terrain modification disable yields zero delta");
        LinearFeatureConfig noFeatureMod = config;
        noFeatureMod.features[0].style.modifyTerrain = false;
        const auto noFeatureModNet =
            LinearFeatureNetwork::build(noFeatureMod, flat, bounds, 0.0f);
        check(noFeatureModNet && noFeatureModNet->valid() &&
                  noFeatureModNet->heightDeltaAt(
                      centerXZ.x, centerXZ.y, 100.0f) == 0.0f,
              "per-feature modifyTerrain disable yields zero delta");

        // Curved vegetation clearance: 0 on road, smooth transition, natural
        // along-edge variation, 1 far away, no rectangular exclusion.
        const float edge = road.style.width * 0.5f +
                           road.style.shoulderWidth;
        bool clearanceCoreZero = true;
        bool clearanceFarOne = true;
        bool transitionSeen = false;
        bool transitionSmooth = true;
        float previousClear = 1.0f;
        for (int i = -160; i <= 160; ++i) {
            const float lat = static_cast<float>(i) * 0.25f;
            const glm::vec2 p = offsetPoint(lat);
            const float c = network->vegetationClearanceAt(p.x, p.y);
            if (std::fabs(lat) <= edge + 0.4f * 4.0f &&
                c > 1.0e-4f) {
                clearanceCoreZero = false;
            }
            if (std::fabs(lat) > edge + 4.0f + 1.6f + 6.0f + 0.5f &&
                c < 0.999f) {
                clearanceFarOne = false;
            }
            if (c > 0.01f && c < 0.99f) transitionSeen = true;
            if (std::fabs(lat) <= edge + 4.0f + 1.6f + 6.0f + 1.0f &&
                std::fabs(c - previousClear) > 0.15f) {
                transitionSmooth = false;
            }
            previousClear = c;
        }
        check(clearanceCoreZero && clearanceFarOne && transitionSeen,
              "curved vegetation clearance has core zero, transition and 1 far");
        check(transitionSmooth,
              "vegetation clearance transition is smooth, not stepped");
        // Along-edge variation proves the clearance edge is natural rather
        // than a uniform rectangle.
        float minAlong = 1.0f, maxAlong = 0.0f;
        for (int i = 0; i < 120; ++i) {
            LinearFeatureSample s;
            network->sampleFeatureNormalized(
                0, static_cast<float>(i) / 119.0f, s);
            LinearFeatureFrame f;
            network->curveAt(0)->sampleAtDistance(s.distance, f);
            const float probeLat = edge + 4.0f + 0.15f;
            const float c = network->vegetationClearanceAt(
                f.position.x + f.lateral.x * probeLat,
                f.position.y + f.lateral.y * probeLat);
            minAlong = std::min(minAlong, c);
            maxAlong = std::max(maxAlong, c);
        }
        check(minAlong <= 1.0e-3f && maxAlong - minAlong > 0.02f,
              "vegetation clearance edge varies naturally along the curve");

        // Bounds are conservative and contain every affected query point.
        glm::vec2 fmin(0.0f), fmax(0.0f), nmin(0.0f), nmax(0.0f);
        check(network->featureInfluenceBounds(0, fmin, fmax) &&
                  network->networkInfluenceBounds(nmin, nmax),
              "feature/network influence bounds available");
        bool boundsContain = true;
        bool boundsConservative = true;
        for (int iz = -60; iz <= 60; ++iz) {
            for (int ix = -60; ix <= 60; ++ix) {
                const float x = static_cast<float>(ix) * 5.0f;
                const float z = static_cast<float>(iz) * 5.0f;
                LinearFeatureHit h;
                if (network->closestPoint(x, z, h) && h.valid) {
                    const float delta = network->heightDeltaAt(x, z, 100.0f);
                    const float clearance =
                        network->vegetationClearanceAt(x, z);
                    if (delta != 0.0f || clearance < 0.999f) {
                        if (x < fmin.x || x > fmax.x || z < fmin.y ||
                            z > fmax.y) {
                            boundsContain = false;
                        }
                    }
                }
                if (x > fmax.x + 1.0f || x < fmin.x - 1.0f ||
                    z > fmax.y + 1.0f || z < fmin.y - 1.0f) {
                    if (network->heightDeltaAt(x, z, 100.0f) != 0.0f ||
                        network->vegetationClearanceAt(x, z) != 1.0f) {
                        boundsConservative = false;
                    }
                }
            }
        }
        check(boundsContain && boundsConservative,
              "influence bounds conservatively enclose delta/clearance");
        check(fmin.x < -140.0f && fmax.x > 140.0f &&
                  fmax.y > 40.0f,
              "influence bounds include curve extent and margin");

        // Material resolver uses existing SceneMaterialTable indices only and
        // adapts to geology/soil/exposure.
        const std::set<int> allowedMaterials = {
            1, 7, 8, 10, 13, 15, 17, 21, 24, 25, 49, 50, 66, 75, 76, 77};
        bool materialsValid = true;
        for (int s = 0; s < static_cast<int>(LinearFeatureSurface::Count);
             ++s) {
            for (std::uint64_t seed = 0; seed < 4; ++seed) {
                const int surfaceChoice =
                    LinearFeatureMaterialResolver::resolveSurface(
                        static_cast<LinearFeatureSurface>(s), nullptr, seed);
                const int shoulderChoice =
                    LinearFeatureMaterialResolver::resolveShoulder(
                        static_cast<LinearFeatureSurface>(s), nullptr, seed);
                if (allowedMaterials.find(surfaceChoice) ==
                        allowedMaterials.end() ||
                    allowedMaterials.find(shoulderChoice) ==
                        allowedMaterials.end()) {
                    materialsValid = false;
                }
            }
        }
        check(materialsValid,
              "material resolver returns only existing scene material indices");
        check(LinearFeatureMaterialResolver::resolveSurface(
                  LinearFeatureSurface::Asphalt, nullptr, 0) == 13,
              "asphalt maps to existing Asphalt_001 material 13");
        EnvironmentFieldSample exposed;
        exposed.geologicalClass = GeologicalClass::ExposedRock;
        exposed.rockExposure = 0.9f;
        check(LinearFeatureMaterialResolver::resolveSurface(
                  LinearFeatureSurface::Gravel, &exposed, 1) == 15,
              "gravel over exposed rock selects existing Canyon_Rock material");
        EnvironmentFieldSample alluvial;
        alluvial.geologicalClass = GeologicalClass::AlluvialDeposit;
        alluvial.soilClass = SoilClass::Alluvial;
        check(LinearFeatureMaterialResolver::resolveSurface(
                  LinearFeatureSurface::Dirt, &alluvial, 1) == 1,
              "dirt over alluvium selects existing Ground_Dirt_007 material");
        EnvironmentFieldSample sandy;
        sandy.geologicalClass = GeologicalClass::Sand;
        sandy.soilClass = SoilClass::Sandy;
        check(LinearFeatureMaterialResolver::resolveSurface(
                  LinearFeatureSurface::Dirt, &sandy, 1) == 7 ||
                  LinearFeatureMaterialResolver::resolveSurface(
                      LinearFeatureSurface::Dirt, &sandy, 1) == 8,
              "dirt over sand selects existing sand/dirt material");
        const int stoneA = LinearFeatureMaterialResolver::resolveSurface(
            LinearFeatureSurface::Stone, nullptr, 0);
        const int stoneB = LinearFeatureMaterialResolver::resolveSurface(
            LinearFeatureSurface::Stone, nullptr, 0);
        check(stoneA >= 75 && stoneA <= 77 && stoneA == stoneB,
              "stone surface resolves deterministically to Stone_Path indices");

        // RoadPaintBrush delegates material/shoulder/base and preserves HSV.
        OctreeNode node;
        RecordingBaseBrush baseBrush;
        RoadPaintBrush roadBrush(baseBrush, *network, nullptr);
        const int roadMaterial = roadBrush.paint(
            node, glm::vec3(centerSample.position.x,
                            centerSample.position.y,
                            centerSample.position.z));
        check(roadMaterial == 13,
              "road paint brush paints Asphalt material on road core");
        const float innerOffset =
            road.style.width * 0.5f + road.style.shoulderWidth * 0.25f;
        const float outerOffset =
            road.style.width * 0.5f + road.style.shoulderWidth * 0.9f;
        const glm::vec2 innerPoint = offsetPoint(innerOffset);
        const glm::vec2 outerPoint = offsetPoint(outerOffset);
        const glm::vec2 outsidePoint = offsetPoint(30.0f);
        const int innerMaterial = roadBrush.paint(
            node, glm::vec3(innerPoint.x, 100.0f, innerPoint.y));
        const int outerMaterial = roadBrush.paint(
            node, glm::vec3(outerPoint.x, 100.0f, outerPoint.y));
        const int outsideMaterial = roadBrush.paint(
            node, glm::vec3(outsidePoint.x, 100.0f, outsidePoint.y));
        check(innerMaterial != 13 &&
                  allowedMaterials.find(innerMaterial) !=
                      allowedMaterials.end(),
              "road paint brush paints existing shoulder material");
        check(outerMaterial == baseBrush.baseIndex &&
                  outsideMaterial == baseBrush.baseIndex &&
                  baseBrush.centeredCalls >= 2,
              "road paint brush delegates outer shoulder/outside to terrain");
        check(roadBrush.paintHSV(node) == baseBrush.hsv,
              "road paint brush preserves base HSV tint");
    }

    // ── 6. Curved vegetation density integration ─────────────────────────
    {
        const auto flat = std::make_shared<FlatTerrain>(80.0f);
        const BoundingBox bounds = symmetricBounds(512.0f);
        LinearFeature road = makeRoad(
            201, {glm::vec2(-180.0f, 0.0f), glm::vec2(0.0f, 50.0f),
                  glm::vec2(180.0f, 0.0f)},
            LinearFeatureType::WalkingPath);
        road.style.vegetationClearanceMeters = 3.0f;
        road.style.vegetationFalloffMeters = 5.0f;
        road.sanitize();
        const LinearFeatureConfig config = makeConfig({road}, false);
        const auto network =
            LinearFeatureNetwork::build(config, flat, bounds, 0.0f);
        const auto env =
            makeEnvironmentField(flat, 0.0f, bounds);
        VegetationDensityConfig densityConfig;
        densityConfig.enabled = true;
        densityConfig.seed = 0x1234ABCDu;
        densityConfig.sanitize();
        const auto baseline = std::make_shared<VegetationDensityField>(
            env, densityConfig, defaultVegetationProfiles());
        const auto withRoad = std::make_shared<VegetationDensityField>(
            env, densityConfig, defaultVegetationProfiles(), network);
        check(baseline && baseline->valid() && withRoad &&
                  withRoad->valid() && withRoad->hasFeatureClearance() &&
                  baseline->hasFeatureClearance() == false,
              "density field accepts optional linear feature network");
        check(withRoad->linearFeatures() == network &&
                  baseline->linearFeatures() == nullptr,
              "density field exposes shared linear network ownership");
        LinearFeatureSample center;
        network->sampleFeatureNormalized(0, 0.5f, center);
        VegetationDensitySample roadDensity;
        withRoad->sampleProfile(
            center.position.x, center.position.z,
            vegetationProfileIndexById("grass_meadow"), roadDensity);
        check(roadDensity.valid && roadDensity.featureClearance <= 1.0e-4f &&
                  roadDensity.spatialVariation <= 1.0e-4f &&
                  roadDensity.density <= 1.0e-4f,
              "density field is zero on road core via clearance path");
        // Outside influence: same density as baseline.
        VegetationDensitySample baseFar, roadFar;
        const float probeX = 300.0f, probeZ = -250.0f;
        baseline->sampleProfile(probeX, probeZ,
                                vegetationProfileIndexById("grass_meadow"),
                                baseFar);
        withRoad->sampleProfile(probeX, probeZ,
                                vegetationProfileIndexById("grass_meadow"),
                                roadFar);
        check(near(baseFar.density, roadFar.density, 1.0e-5f) &&
                  roadFar.featureClearance == 1.0f &&
                  roadFar.spatialVariation == baseFar.spatialVariation,
              "density outside clearance equals baseline exactly");

        // In a transition band, clearance multiplies the baseline spatial
        // variation through the existing density path.
        LinearFeatureFrame f;
        network->curveAt(0)->sampleAtDistance(center.distance, f);
        const float edge = road.style.width * 0.5f +
                           road.style.shoulderWidth;
        const glm::vec2 transitionPoint =
            f.position + f.lateral *
                             (edge + road.style.vegetationClearanceMeters +
                              0.5f * road.style.vegetationFalloffMeters);
        const float clearance = network->vegetationClearanceAt(
            transitionPoint.x, transitionPoint.y);
        VegetationDensitySample baseMid, roadMid;
        baseline->sampleProfile(transitionPoint.x, transitionPoint.y,
                                vegetationProfileIndexById("grass_meadow"),
                                baseMid);
        withRoad->sampleProfile(transitionPoint.x, transitionPoint.y,
                                vegetationProfileIndexById("grass_meadow"),
                                roadMid);
        check(clearance > 0.0f && clearance < 1.0f &&
                  near(roadMid.featureClearance, clearance, 1.0e-4f) &&
                  near(roadMid.spatialVariation,
                       baseMid.spatialVariation * clearance, 1.0e-3f) &&
                  near(roadMid.density, baseMid.density * clearance, 1.0e-3f),
              "feature clearance multiplies existing density spatial path");

        LinearFeatureConfig clearanceOff = config;
        clearanceOff.vegetationClearanceEnabled = false;
        const auto networkOff = LinearFeatureNetwork::build(
            clearanceOff, flat, bounds, 0.0f);
        check(networkOff && networkOff->valid() &&
                  networkOff->vegetationClearanceAt(
                      center.position.x, center.position.z) == 1.0f,
              "disabled clearance returns 1 everywhere");
        const auto fieldOff = std::make_shared<VegetationDensityField>(
            env, densityConfig, defaultVegetationProfiles(), networkOff);
        check(fieldOff && fieldOff->valid() &&
                  !fieldOff->hasFeatureClearance(),
              "density field reports no clearance when disabled");
        VegetationDensitySample offMid;
        fieldOff->sampleProfile(transitionPoint.x, transitionPoint.y,
                                vegetationProfileIndexById("grass_meadow"),
                                offMid);
        check(near(offMid.density, baseMid.density, 1.0e-5f) &&
                  offMid.featureClearance == 1.0f,
              "disabled clearance leaves density unchanged");

        LinearFeature featureNoClear = road;
        featureNoClear.style.clearVegetation = false;
        LinearFeatureConfig configNoClear = config;
        configNoClear.features[0] = featureNoClear;
        const auto networkNoClear =
            LinearFeatureNetwork::build(configNoClear, flat, bounds, 0.0f);
        check(networkNoClear &&
                  networkNoClear->vegetationClearanceAt(
                      center.position.x, center.position.z) == 1.0f,
              "per-feature clearVegetation=false keeps vegetation");
    }

    // ── 7. Road-modified terrain surface, conservative SDF, increments ───
    {
        const auto terrain = std::make_shared<RollingTerrain>();
        const BoundingBox bounds(glm::vec3(-220.0f, -128.0f, -220.0f),
                                 glm::vec3(220.0f, 1024.0f, 220.0f));
        LinearFeature road = makeRoad(
            301, {glm::vec2(-180.0f, -20.0f), glm::vec2(-40.0f, 40.0f),
                  glm::vec2(60.0f, -30.0f), glm::vec2(180.0f, 20.0f)},
            LinearFeatureType::SecondaryRoad);
        road.style.width = 8.0f;
        road.style.shoulderWidth = 2.0f;
        road.style.maxGrade = 0.10f;
        road.style.maxCutDepth = 3.0f;
        road.style.maxFillHeight = 2.5f;
        road.style.terrainAdaptation = 1.0f;
        road.sanitize();
        LinearFeature second = makeRoad(
            302, {glm::vec2(-140.0f, 120.0f), glm::vec2(150.0f, 110.0f)},
            LinearFeatureType::WalkingPath);
        second.style.width = 2.0f;
        second.style.shoulderWidth = 0.5f;
        second.style.vegetationClearanceMeters = 2.0f;
        second.style.vegetationFalloffMeters = 3.0f;
        second.style.surface = LinearFeatureSurface::Stone;
        second.sanitize();
        const LinearFeatureConfig config = makeConfig({road, second}, true);
        const auto network =
            LinearFeatureNetwork::build(config, terrain, bounds, 0.0f);
        check(network && network->valid() &&
                  network->featureCount() == 2,
              "multi-feature network builds for terrain wrapper");

        RoadModifiedTerrainSurface surface(terrain, terrain, network, bounds,
                                           8.0f);
        check(surface.valid() && surface.hasBakedGrid() &&
                  surface.gridNodeCount() == 56u * 56u &&
                  surface.grid().width() == 56 &&
                  surface.grid().height() == 56 &&
                  surface.memoryBytes() > surface.grid().memoryBytes(),
              "road-modified surface bakes conservative column grid");
        check(surface.network() == network,
              "surface network pointer matches built network");

        const auto& heights = surface.grid().heights();
        const int gridW = surface.grid().width();
        const int gridH = surface.grid().height();
        const glm::vec3 bmin = bounds.getMin();
        bool outsideExact = true;
        bool insideChanged = false;
        bool nodeDeltaMatches = true;
        float maxNodeDeltaError = 0.0f;
        for (int row = 0; row < gridH; ++row) {
            const float z = bmin.z + static_cast<float>(row) * 8.0f;
            for (int col = 0; col < gridW; ++col) {
                const float x = bmin.x + static_cast<float>(col) * 8.0f;
                const float base = terrain->getHeightAt(x, z);
                const float stored =
                    heights[static_cast<std::size_t>(row) * gridW + col];
                const float delta = network->heightDeltaAt(x, z, base);
                const float expected = base + delta;
                maxNodeDeltaError = std::max(
                    maxNodeDeltaError, std::fabs(stored - expected));
                if (std::fabs(delta) < 1.0e-6f) {
                    if (stored != base) outsideExact = false;
                } else {
                    insideChanged = true;
                }
                if (std::fabs(stored - base) > 3.0f + 1.0e-3f)
                    nodeDeltaMatches = false;
            }
        }
        check(outsideExact,
              "terrain outside road influence preserves base node heights exactly");
        check(insideChanged, "terrain inside road influence is modified");
        check(maxNodeDeltaError < 1.0e-3f && nodeDeltaMatches,
              "baked node heights equal base plus network delta");
        // Grid accessors near road should differ from base while far ones
        // remain preserved through bilinear interpolation of base nodes.
        LinearFeatureSample roadSample;
        network->sampleFeatureNormalized(0, 0.4f, roadSample);
        const float modifiedAtRoad = surface.getHeightAt(
            roadSample.position.x, roadSample.position.z);
        const float baseAtRoad = terrain->getHeightAt(
            roadSample.position.x, roadSample.position.z);
        check(std::isfinite(modifiedAtRoad) &&
                  std::fabs(modifiedAtRoad - baseAtRoad) > 0.02f,
              "surface height query reflects road adaptation near road");

        // Conservative SDF signs and bounds over the grid/influence.
        bool sdfSigns = true;
        bool sdfConservative = true;
        bool sdfFinite = true;
        for (int iz = -3; iz <= 3; ++iz) {
            for (int ix = -3; ix <= 3; ++ix) {
                const float x = static_cast<float>(ix) * 37.0f;
                const float z = static_cast<float>(iz) * 41.0f;
                const float h = surface.getHeightAt(x, z);
                for (float dy : {-12.0f, -2.5f, 0.5f, 3.0f, 15.0f}) {
                    const float d =
                        surface.distance(glm::vec3(x, h + dy, z));
                    if (!std::isfinite(d)) sdfFinite = false;
                    if ((dy > 0.0f && d < -1.0e-4f) ||
                        (dy < 0.0f && d > 1.0e-4f)) {
                        sdfSigns = false;
                    }
                    if (std::fabs(d) > std::fabs(dy) + 1.0e-3f ||
                        std::fabs(d) > surface.grid().probeRadius() +
                                             1.0e-3f) {
                        sdfConservative = false;
                    }
                }
            }
        }
        check(sdfFinite && sdfSigns && sdfConservative,
              "road surface SDF is finite, signed and conservative");
        // SDF continuity along height/transverse probes (no abrupt jumps).
        float previousD = surface.distance(glm::vec3(-180.0f, 200.0f, -20.0f));
        float maxSdfStep = 0.0f;
        for (int i = 1; i <= 200; ++i) {
            const float x = -180.0f + static_cast<float>(i) * 1.8f;
            const float d = surface.distance(glm::vec3(x, 200.0f, -20.0f));
            maxSdfStep = std::max(maxSdfStep, std::fabs(d - previousD));
            previousD = d;
        }
        check(maxSdfStep < 2.5f,
              "road surface SDF has no abrupt discontinuity probes");

        // Modification disabled wrapper grid equals base node heights exactly.
        LinearFeatureConfig disabledConfig = config;
        disabledConfig.terrainModificationEnabled = false;
        const auto disabledNetwork = LinearFeatureNetwork::build(
            disabledConfig, terrain, bounds, 0.0f);
        RoadModifiedTerrainSurface disabledSurface(
            terrain, terrain, disabledNetwork, bounds, 8.0f);
        check(disabledNetwork && disabledSurface.valid() &&
                  disabledSurface.grid().heights().size() ==
                      heights.size(),
              "modification-disabled wrapper bakes conservatively");
        bool disabledParity = true;
        for (int row = 0; row < gridH && disabledParity; ++row) {
            const float z = bmin.z + static_cast<float>(row) * 8.0f;
            for (int col = 0; col < gridW; ++col) {
                const float x = bmin.x + static_cast<float>(col) * 8.0f;
                const float expected = terrain->getHeightAt(x, z);
                const float stored =
                    disabledSurface.grid()
                        .heights()[static_cast<std::size_t>(row) * gridW +
                                   col];
                if (stored != expected) {
                    disabledParity = false;
                    break;
                }
            }
        }
        check(disabledParity,
              "modification-disabled surface equals base terrain bit-exactly");

        // Incremental update: only dirty nodes change and result equals fresh.
        LinearFeature moved = second;
        moved.controlPoints[0].position.z += 25.0f;
        moved.controlPoints[1].position.z -= 15.0f;
        moved.sanitize();
        const auto updatedNetwork = network->withUpdatedFeature(moved);
        check(updatedNetwork && updatedNetwork->valid() &&
                  updatedNetwork->featureCount() == 2,
              "withUpdatedFeature produces valid updated network");
        check(network->curveAt(0) == updatedNetwork->curveAt(0),
              "unchanged feature curve is reused by incremental network");
        check(network->curveAt(1) != updatedNetwork->curveAt(1),
              "updated feature curve is re-evaluated");
        LinearFeatureConfig freshConfig = config;
        freshConfig.features[1] = moved;
        freshConfig.sanitize();
        const auto freshNetwork =
            LinearFeatureNetwork::build(freshConfig, terrain, bounds, 0.0f);
        bool updatedMatchesFresh = true;
        for (int iz = -20; iz <= 20; ++iz) {
            for (int ix = -20; ix <= 20; ++ix) {
                const float x = static_cast<float>(ix) * 10.0f;
                const float z = static_cast<float>(iz) * 10.0f;
                const float base = terrain->getHeightAt(x, z);
                if (std::fabs(updatedNetwork->heightDeltaAt(x, z, base) -
                              freshNetwork->heightDeltaAt(x, z, base)) >
                    1.0e-4f) {
                    updatedMatchesFresh = false;
                }
                if (std::fabs(updatedNetwork->vegetationClearanceAt(x, z) -
                              freshNetwork->vegetationClearanceAt(x, z)) >
                    1.0e-4f) {
                    updatedMatchesFresh = false;
                }
            }
        }
        check(updatedMatchesFresh,
              "withUpdatedFeature matches fresh network build");
        double updateMs = 0.0;
        const std::size_t totalNodes = surface.gridNodeCount();
        const auto heightsBeforeUpdate = surface.grid().heights();
        check(surface.updateNetwork(updatedNetwork, &updateMs) &&
                  updateMs >= 0.0 &&
                  surface.lastUpdatedNodeCount() > 0 &&
                  surface.lastUpdatedNodeCount() < totalNodes,
              "surface update only touches affected grid nodes");
        RoadModifiedTerrainSurface freshSurface(
            terrain, terrain, updatedNetwork, bounds, 8.0f);
        bool updateParity = surface.grid().heights().size() ==
                            freshSurface.grid().heights().size();
        float maxUpdateDiff = 0.0f;
        for (std::size_t i = 0;
             i < surface.grid().heights().size() && updateParity; ++i) {
            maxUpdateDiff = std::max(
                maxUpdateDiff,
                std::fabs(surface.grid().heights()[i] -
                          freshSurface.grid().heights()[i]));
        }
        check(updateParity && maxUpdateDiff < 1.0e-4f,
              "incremental surface update matches fresh conservative bake");
        bool slopeEnvelopeParity =
            surface.grid().globalMaxSlope() ==
                freshSurface.grid().globalMaxSlope();
        for (int iz = -20; iz <= 20 && slopeEnvelopeParity; ++iz) {
            for (int ix = -20; ix <= 20; ++ix) {
                const float x = static_cast<float>(ix) * 10.0f;
                const float z = static_cast<float>(iz) * 10.0f;
                float hA = 0.0f, sA = 0.0f, hB = 0.0f, sB = 0.0f;
                const bool okA = surface.grid().columnAt(x, z, hA, sA);
                const bool okB = freshSurface.grid().columnAt(x, z, hB, sB);
                if (okA != okB || std::fabs(sA - sB) > 1.0e-5f) {
                    slopeEnvelopeParity = false;
                    break;
                }
            }
        }
        check(slopeEnvelopeParity,
              "incremental slope-envelope update matches full rebake");
        bool untouchedStable = true;
        for (std::size_t i = 0; i < heightsBeforeUpdate.size(); ++i) {
            // Far corner from both old and new features stays unchanged.
            if (i == 0 && heightsBeforeUpdate[i] !=
                              surface.grid().heights()[i]) {
                untouchedStable = false;
            }
        }
        check(untouchedStable,
              "incremental update leaves far unaffected node unchanged");
        check(!surface.updateNetwork(nullptr) && !surface.updateNetwork(
                  std::make_shared<LinearFeatureNetwork>()),
              "surface update rejects null/invalid networks");
        TerrainColumnGrid replaceGrid;
        check(replaceGrid.bakeFromHeights(bounds, 8.0f,
                                          std::vector<float>(56u * 56u,
                                                             0.0f)) &&
                  !replaceGrid.replaceHeights(std::vector<float>{1.0f}),
              "grid replaceHeights rejects size mismatch");

        // Order independence and duplicate overlap at network level.
        const LinearFeatureConfig reversed = makeConfig({second, road}, true);
        const auto reversedNetwork =
            LinearFeatureNetwork::build(reversed, terrain, bounds, 0.0f);
        float maxOrderDiff = 0.0f;
        bool orderFinite = true;
        for (int iz = -25; iz <= 25; ++iz) {
            for (int ix = -25; ix <= 25; ++ix) {
                const float x = static_cast<float>(ix) * 8.0f;
                const float z = static_cast<float>(iz) * 8.0f;
                const float base = terrain->getHeightAt(x, z);
                const float a = network->heightDeltaAt(x, z, base);
                const float b = reversedNetwork->heightDeltaAt(x, z, base);
                if (!std::isfinite(a) || !std::isfinite(b))
                    orderFinite = false;
                maxOrderDiff = std::max(maxOrderDiff, std::fabs(a - b));
            }
        }
        check(orderFinite && maxOrderDiff < 1.0e-4f,
              "height deltas are independent of feature order");
        const LinearFeatureConfig singleRoadConfig =
            makeConfig({road}, true);
        const auto singleRoadNetwork =
            LinearFeatureNetwork::build(singleRoadConfig, terrain, bounds,
                                        0.0f);
        const LinearFeatureConfig duplicate = makeConfig({road, road}, true);
        const auto dupNetwork =
            LinearFeatureNetwork::build(duplicate, terrain, bounds, 0.0f);
        float maxDupDiff = 0.0f;
        for (int iz = -15; iz <= 15; ++iz) {
            for (int ix = -15; ix <= 15; ++ix) {
                const float x = static_cast<float>(ix) * 12.0f;
                const float z = static_cast<float>(iz) * 12.0f;
                const float base = terrain->getHeightAt(x, z);
                maxDupDiff = std::max(
                    maxDupDiff,
                    std::fabs(singleRoadNetwork->heightDeltaAt(x, z, base) -
                              dupNetwork->heightDeltaAt(x, z, base)));
            }
        }
        check(maxDupDiff < 1.0e-4f,
              "overlapping duplicate features neither double nor gap delta");
    }

    // ── 8. Negative/large coordinates and chunk boundary continuity ──────
    {
        const auto flat = std::make_shared<FlatTerrain>(50.0f);
        for (float origin : {-10000.0f, 90000.0f}) {
            const BoundingBox bounds(
                glm::vec3(origin - 200.0f, -64.0f, origin - 120.0f),
                glm::vec3(origin + 200.0f, 512.0f, origin + 120.0f));
            LinearFeature road = makeRoad(
                401, {glm::vec2(origin - 150.0f, origin),
                      glm::vec2(origin + 150.0f, origin + 20.0f)},
                LinearFeatureType::RuralRoad);
            road.style.width = 6.0f;
            road.style.shoulderWidth = 1.5f;
            road.sanitize();
            const auto network = LinearFeatureNetwork::build(
                makeConfig({road}, true), flat, bounds, 0.0f);
            const bool valid = network && network->valid();
            check(valid, "network builds at negative/large world coordinates");
            if (!valid) continue;
            LinearFeatureSample s;
            network->sampleFeatureNormalized(0, 0.5f, s);
            LinearFeatureHit hit;
            const bool hasHit =
                network->closestPoint(s.position.x, s.position.z, hit);
            check(hasHit && hit.valid && hit.insideRoad &&
                      std::isfinite(network->modifiedHeightAt(s.position.x,
                                                              s.position.z)),
                  "road queries work at negative/large coordinates");
            glm::vec2 mn, mx;
            check(network->networkInfluenceBounds(mn, mx) &&
                      mn.x < origin && mx.x > origin,
                  "spatial bounds valid at negative/large coordinates");
            RoadModifiedTerrainSurface surface(flat, flat, network, bounds, 8.0f);
            const float h = surface.getHeightAt(s.position.x, s.position.z);
            const float d =
                surface.distance(glm::vec3(s.position.x, h + 4.0f,
                                           s.position.z));
            check(surface.valid() && surface.hasBakedGrid() &&
                      std::isfinite(h) && std::isfinite(d) && d >= 0.0f,
                  "road surface grid/SDF valid at negative/large coordinates");
        }

        // Feature crossing a 512 m chunk boundary has continuous modified
        // heights and world-space queries are chunk/order independent.
        const BoundingBox bounds(glm::vec3(300.0f, -64.0f, -120.0f),
                                 glm::vec3(724.0f, 512.0f, 120.0f));
        LinearFeature crossing = makeRoad(
            501, {glm::vec2(360.0f, -30.0f), glm::vec2(500.0f, 25.0f),
                  glm::vec2(660.0f, -20.0f)},
            LinearFeatureType::SecondaryRoad);
        crossing.style.maxCutDepth = 2.0f;
        crossing.style.maxFillHeight = 2.0f;
        crossing.sanitize();
        const auto network = LinearFeatureNetwork::build(
            makeConfig({crossing}, true), flat, bounds, 0.0f);
        check(network && network->valid(),
              "chunk-crossing road network builds");
        bool chunkContinuous = true;
        float prev = network->modifiedHeightAt(400.0f, 0.0f);
        for (int i = 1; i <= 240; ++i) {
            const float x = 400.0f + static_cast<float>(i) * 1.0f;
            const float h = network->modifiedHeightAt(x, 0.0f);
            if (!std::isfinite(h) || std::fabs(h - prev) > 0.4f)
                chunkContinuous = false;
            prev = h;
        }
        check(chunkContinuous,
              "road height continuous across 512 m chunk boundary");
        // Re-query in reversed order / separate chunk batches gives exactly
        // the same world-space results (no duplicate or gap ownership).
        bool chunksEqual = true;
        std::vector<glm::vec3> fullQueries;
        std::vector<glm::vec3> chunkQueries;
        std::vector<glm::vec2> points;
        for (int iz = 0; iz < 20; ++iz) {
            for (int ix = 0; ix < 40; ++ix) {
                points.emplace_back(360.0f + ix * 9.5f,
                                    -100.0f + iz * 10.0f);
            }
        }
        for (const glm::vec2& p : points) {
            LinearFeatureHit h;
            const bool found = network->closestPoint(p.x, p.y, h);
            fullQueries.emplace_back(
                network->heightDeltaAt(p.x, p.y, 50.0f),
                network->vegetationClearanceAt(p.x, p.y),
                found ? h.roadSurfaceElevation : -9999.0f);
        }
        for (std::size_t k = points.size(); k-- > 0;) {
            const glm::vec2& p = points[k];
            LinearFeatureHit h;
            const bool found = network->closestPoint(p.x, p.y, h);
            chunkQueries.emplace_back(
                network->heightDeltaAt(p.x, p.y, 50.0f),
                network->vegetationClearanceAt(p.x, p.y),
                found ? h.roadSurfaceElevation : -9999.0f);
        }
        for (std::size_t k = 0; k < points.size(); ++k) {
            const glm::vec3& a = fullQueries[k];
            const glm::vec3& b = chunkQueries[points.size() - 1 - k];
            if (a != b) chunksEqual = false;
        }
        check(chunksEqual,
              "world-space road queries are order/chunk independent");
    }

    if (failures == 0) {
        std::cout << "ok: linear feature test (" << checks
                  << " checks, 0 failures)" << std::endl;
        return 0;
    }
    std::cerr << "linear feature test: " << failures << "/" << checks
              << " checks failed" << std::endl;
    return 1;
}
