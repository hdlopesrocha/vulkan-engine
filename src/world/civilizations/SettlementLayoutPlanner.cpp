#include "src/world/civilizations/SettlementLayoutPlanner.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingPlacementTransform.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/civilizations/BuildingSeedSubstream.hpp"
#include "src/world/civilizations/BuildingTypologyCapability.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"
#include "src/world/civilizations/SettlementBlock.hpp"
#include "src/world/civilizations/SettlementLayoutConfig.hpp"
#include "src/world/civilizations/SettlementLayoutRequest.hpp"
#include "src/world/civilizations/SettlementLayoutResult.hpp"
#include "src/world/civilizations/SettlementPlot.hpp"
#include "src/world/civilizations/SettlementRootPartitioner.hpp"
#include "src/world/civilizations/SettlementStreetFront.hpp"
#include "src/world/civilizations/SettlementTerrainSuitability.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentProperty.hpp"
#include "src/world/linear/LinearFeature.hpp"
#include "src/world/linear/LinearFeatureCurve.hpp"
#include "src/world/linear/LinearFeatureHit.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearFeatureSample.hpp"
#include "src/world/linear/LinearFeatureType.hpp"

namespace {

constexpr double kPi = 3.14159265358979323846;

double cross2(const glm::dvec2& a, const glm::dvec2& b) {
    return a.x * b.y - a.y * b.x;
}

double orient(const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& c) {
    return cross2(b - a, c - a);
}

glm::dvec2 normalized(const glm::dvec2& v, const glm::dvec2& fallback) {
    const double len = glm::length(v);
    if (!(len > 1.0e-12) || !std::isfinite(len)) return fallback;
    return v / len;
}

double polygonAreaAbs(const std::vector<glm::dvec2>& polygon) {
    return std::fabs(SettlementArea::polygonSignedArea(polygon));
}

double distancePointToPolygonBoundary(const std::vector<glm::dvec2>& polygon,
                                      const glm::dvec2& point) {
    double best = std::numeric_limits<double>::max();
    if (polygon.size() < 2) return best;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const glm::dvec2& a = polygon[i];
        const glm::dvec2& b = polygon[(i + 1) % polygon.size()];
        best = std::min(
            best, SettlementArea::distancePointToSegment(point, a, b));
    }
    return best;
}

bool pointStrictlyInside(const std::vector<glm::dvec2>& polygon,
                         const glm::dvec2& point, double tolerance = 1.0e-4) {
    return SettlementArea::pointInPolygon(polygon, point, false, tolerance) &&
           distancePointToPolygonBoundary(polygon, point) > tolerance;
}

bool properSegmentIntersect(const glm::dvec2& a, const glm::dvec2& b,
                            const glm::dvec2& c, const glm::dvec2& d,
                            double eps = 1.0e-9) {
    const double o1 = orient(a, b, c);
    const double o2 = orient(a, b, d);
    const double o3 = orient(c, d, a);
    const double o4 = orient(c, d, b);
    return ((o1 > eps && o2 < -eps) || (o1 < -eps && o2 > eps)) &&
           ((o3 > eps && o4 < -eps) || (o3 < -eps && o4 > eps));
}

bool segmentsIntersectInclusive(const glm::dvec2& a, const glm::dvec2& b,
                                const glm::dvec2& c, const glm::dvec2& d,
                                double eps = 1.0e-9) {
    const double o1 = orient(a, b, c);
    const double o2 = orient(a, b, d);
    const double o3 = orient(c, d, a);
    const double o4 = orient(c, d, b);
    const double tol = eps * eps;
    if (((o1 > tol && o2 < -tol) || (o1 < -tol && o2 > tol)) &&
        ((o3 > tol && o4 < -tol) || (o3 < -tol && o4 > tol)))
        return true;
    auto onSeg = [&](const glm::dvec2& p, const glm::dvec2& u,
                     const glm::dvec2& v) {
        return std::min(u.x, v.x) - eps <= p.x &&
               p.x <= std::max(u.x, v.x) + eps &&
               std::min(u.y, v.y) - eps <= p.y &&
               p.y <= std::max(u.y, v.y) + eps;
    };
    if (std::fabs(o1) <= tol && onSeg(c, a, b)) return true;
    if (std::fabs(o2) <= tol && onSeg(d, a, b)) return true;
    if (std::fabs(o3) <= tol && onSeg(a, c, d)) return true;
    if (std::fabs(o4) <= tol && onSeg(b, c, d)) return true;
    return false;
}

bool polygonContainsPolygon(const std::vector<glm::dvec2>& outer,
                            const std::vector<glm::dvec2>& inner,
                            double tolerance) {
    if (outer.size() < 3 || inner.size() < 3) return false;
    for (const glm::dvec2& p : inner) {
        if (!SettlementArea::pointInPolygon(outer, p, true, tolerance))
            return false;
    }
    for (std::size_t i = 0; i < inner.size(); ++i) {
        const glm::dvec2& a = inner[i];
        const glm::dvec2& b = inner[(i + 1) % inner.size()];
        if (!SettlementArea::pointInPolygon(outer, (a + b) * 0.5, true,
                                            tolerance))
            return false;
        for (std::size_t j = 0; j < outer.size(); ++j) {
            const glm::dvec2& c = outer[j];
            const glm::dvec2& d = outer[(j + 1) % outer.size()];
            if (properSegmentIntersect(a, b, c, d, 1.0e-8)) return false;
        }
    }
    return true;
}

bool polygonsOverlapInterior(const std::vector<glm::dvec2>& a,
                             const std::vector<glm::dvec2>& b,
                             double tolerance = 1.0e-4) {
    if (a.size() < 3 || b.size() < 3) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const glm::dvec2& a0 = a[i];
        const glm::dvec2& a1 = a[(i + 1) % a.size()];
        for (std::size_t j = 0; j < b.size(); ++j) {
            const glm::dvec2& b0 = b[j];
            const glm::dvec2& b1 = b[(j + 1) % b.size()];
            if (properSegmentIntersect(a0, a1, b0, b1, 1.0e-8)) return true;
        }
    }
    for (const glm::dvec2& p : a)
        if (pointStrictlyInside(b, p, tolerance)) return true;
    for (const glm::dvec2& p : b)
        if (pointStrictlyInside(a, p, tolerance)) return true;
    glm::dvec2 ca(0.0), cb(0.0);
    for (const glm::dvec2& p : a) ca += p;
    for (const glm::dvec2& p : b) cb += p;
    ca /= static_cast<double>(a.size());
    cb /= static_cast<double>(b.size());
    if (pointStrictlyInside(b, ca, tolerance) ||
        pointStrictlyInside(a, cb, tolerance))
        return true;
    return false;
}

double polygonDistance(const std::vector<glm::dvec2>& a,
                       const std::vector<glm::dvec2>& b) {
    if (a.size() < 2 || b.size() < 2) return 0.0;
    if (polygonsOverlapInterior(a, b, 1.0e-5)) return 0.0;
    double best = std::numeric_limits<double>::max();
    auto minToPoly = [&](const std::vector<glm::dvec2>& from,
                         const std::vector<glm::dvec2>& to) {
        for (const glm::dvec2& p : from) {
            for (std::size_t j = 0; j < to.size(); ++j) {
                best = std::min(
                    best,
                    SettlementArea::distancePointToSegment(
                        p, to[j], to[(j + 1) % to.size()]));
            }
        }
    };
    minToPoly(a, b);
    minToPoly(b, a);
    for (std::size_t i = 0; i < a.size(); ++i)
        for (std::size_t j = 0; j < b.size(); ++j)
            if (segmentsIntersectInclusive(a[i], a[(i + 1) % a.size()], b[j],
                                           b[(j + 1) % b.size()], 1.0e-7))
                return 0.0;
    return best;
}

double rayPolygonExitDistance(const std::vector<glm::dvec2>& polygon,
                              const glm::dvec2& origin,
                              const glm::dvec2& direction,
                              double maxDistance) {
    double best = maxDistance;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const glm::dvec2& a = polygon[i];
        const glm::dvec2& b = polygon[(i + 1) % polygon.size()];
        const glm::dvec2 edge = b - a;
        const double denom = cross2(direction, edge);
        if (std::fabs(denom) < 1.0e-12) continue;
        const double t = cross2(a - origin, edge) / denom;
        const double u = cross2(a - origin, direction) / denom;
        if (t > 1.0e-6 && t < best && u >= -1.0e-7 && u <= 1.0 + 1.0e-7)
            best = t;
    }
    return best;
}

glm::dvec2 rotateByYaw(const glm::dvec2& local, double yawRadians) {
    const float yaw = static_cast<float>(yawRadians);
    const double c = static_cast<double>(std::cos(yaw));
    const double s = static_cast<double>(std::sin(yaw));
    return glm::dvec2(c * local.x + s * local.y,
                      -s * local.x + c * local.y);
}

double yawForLocalFrontToWorld(const glm::dvec2& localFront,
                               const glm::dvec2& worldFront) {
    const double localAngle = std::atan2(localFront.y, localFront.x);
    const double worldAngle = std::atan2(worldFront.y, worldFront.x);
    return localAngle - worldAngle;
}

std::string paddedIndex(std::size_t index) {
    std::string s = std::to_string(index);
    if (s.size() < 3) s = std::string(3 - s.size(), '0') + s;
    return s;
}

struct FrontPoint {
    glm::dvec2 point{0.0};
    glm::dvec2 tangent{1.0, 0.0};
    glm::dvec2 outward{0.0, 1.0};
    double width = 0.0;
    double shoulder = 0.0;
    double clearance = 0.0;
    bool valid = false;
};

FrontPoint evaluateFrontPoint(const LinearFeatureNetwork& network,
                              std::size_t featureIndex, int side,
                              double arcMeters, double shoulderClearance) {
    FrontPoint out;
    LinearFeatureSample sample;
    if (!network.sampleFeature(featureIndex,
                               static_cast<float>(arcMeters), sample) ||
        !sample.valid)
        return out;
    const glm::dvec2 center(sample.position.x, sample.position.z);
    const glm::dvec2 tangent =
        normalized(glm::dvec2(sample.forward.x, sample.forward.z),
                   glm::dvec2(1.0, 0.0));
    const glm::dvec2 lateral =
        normalized(glm::dvec2(sample.lateral.x, sample.lateral.z),
                   glm::dvec2(-tangent.y, tangent.x));
    const double sideSign = side >= 0 ? 1.0 : -1.0;
    out.outward = lateral * sideSign;
    out.tangent = tangent;
    out.width = std::max(0.0, static_cast<double>(sample.width));
    out.shoulder = std::max(0.0, static_cast<double>(sample.shoulderWidth));
    out.clearance = out.width * 0.5 + out.shoulder + shoulderClearance;
    out.point = center + out.outward * out.clearance;
    out.valid = std::isfinite(out.point.x) && std::isfinite(out.point.y) &&
                std::isfinite(out.outward.x) &&
                std::isfinite(out.outward.y) &&
                glm::length(out.tangent) > 0.5;
    return out;
}

FrontPoint evaluateFrontPoint(const LinearFeatureNetwork& network,
                              const SettlementStreetFront& front,
                              double arcMeters, double shoulderClearance) {
    return evaluateFrontPoint(network, front.roadFeatureIndex, front.side,
                              arcMeters, shoulderClearance);
}

double frontLineLength(const LinearFeatureNetwork& network,
                       const SettlementStreetFront& front,
                       const SettlementLayoutConfig& config, double s0,
                       double s1) {
    if (!(s1 > s0)) return 0.0;
    const double step = std::max(0.5, config.plotBoundarySampleStepMeters);
    const int segments =
        std::max(1, static_cast<int>(std::ceil((s1 - s0) / step)));
    double length = 0.0;
    glm::dvec2 previous(0.0);
    bool havePrevious = false;
    for (int i = 0; i <= segments; ++i) {
        const double s = s0 + (s1 - s0) * static_cast<double>(i) /
                                  static_cast<double>(segments);
        const FrontPoint p = evaluateFrontPoint(
            network, front, s, config.roadShoulderClearanceMeters);
        if (!p.valid) return length;
        if (havePrevious) length += glm::length(p.point - previous);
        previous = p.point;
        havePrevious = true;
    }
    return length;
}

double frontArcForLength(const LinearFeatureNetwork& network,
                         const SettlementStreetFront& front,
                         const SettlementLayoutConfig& config, double s0,
                         double s1, double targetLength) {
    const double total = frontLineLength(network, front, config, s0, s1);
    if (targetLength >= total - 1.0e-4 || total <= 1.0e-9) return s1;
    if (targetLength <= 1.0e-6) return s0;
    double lo = s0;
    double hi = s1;
    for (int iteration = 0; iteration < 28; ++iteration) {
        const double mid = 0.5 * (lo + hi);
        const double length =
            frontLineLength(network, front, config, s0, mid);
        if (length < targetLength)
            lo = mid;
        else
            hi = mid;
    }
    return 0.5 * (lo + hi);
}

struct TerrainSamplePoint {
    glm::dvec2 xz{0.0};
    std::string label;
};

TerrainSamplePoint terrainPoint(const std::string& label,
                                const glm::dvec2& xz) {
    TerrainSamplePoint out;
    out.label = label;
    out.xz = xz;
    return out;
}

SettlementTerrainSuitability evaluateTerrain(
    const EnvironmentalField& field, const SettlementLayoutConfig& config,
    const std::vector<TerrainSamplePoint>& points, double maxSlopeRatio,
    double maxElevationRangeMeters, const std::string& subject) {
    SettlementTerrainSuitability out;
    out.status = SettlementBuildabilityStatus::Rejected;
    if (!field.valid() || points.empty()) {
        out.failingConstraint = "terrain-sample-failed";
        out.diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "terrain-sample-failed", subject,
            "environmental field is invalid or no terrain sample points were "
            "provided"));
        return out;
    }
    const EnvironmentProperty properties =
        EnvironmentProperty::Elevation | EnvironmentProperty::Slope |
        EnvironmentProperty::Orientation | EnvironmentProperty::Curvature |
        EnvironmentProperty::RidgeValley | EnvironmentProperty::RockExposure |
        EnvironmentProperty::SoilClass | EnvironmentProperty::SoilDepth |
        EnvironmentProperty::Moisture | EnvironmentProperty::WaterProximity |
        EnvironmentProperty::FloodWetland;
    double minE = std::numeric_limits<double>::max();
    double maxE = std::numeric_limits<double>::lowest();
    double sumSlope = 0.0;
    double maxSlope = 0.0;
    double maxRock = 0.0;
    double maxCurvature = 0.0;
    double maxRidge = 0.0;
    double maxValley = 0.0;
    double sumMoisture = 0.0;
    double minSoil = std::numeric_limits<double>::max();
    int bedrock = 0;
    bool allHydrology = true;
    bool anyHydrology = false;
    bool waterBody = false;
    bool floodOrWetland = false;
    double minWaterDistance = std::numeric_limits<double>::max();
    double maxFlood = 0.0;
    double maxWetland = 0.0;
    glm::dvec3 normalSum(0.0);
    std::vector<glm::vec3> normals;
    normals.reserve(points.size());
    std::string sampleError;
    for (const TerrainSamplePoint& point : points) {
        EnvironmentFieldSample sample;
        if (!field.sample(static_cast<float>(point.xz.x),
                          static_cast<float>(point.xz.y), properties,
                          sample)) {
            sampleError = point.label;
            break;
        }
        const double elevation = static_cast<double>(sample.elevationMeters);
        minE = std::min(minE, elevation);
        maxE = std::max(maxE, elevation);
        const double slope = std::max(0.0, static_cast<double>(sample.slope));
        sumSlope += slope;
        maxSlope = std::max(maxSlope, slope);
        maxRock = std::max(maxRock, static_cast<double>(sample.rockExposure));
        maxCurvature =
            std::max(maxCurvature,
                     std::fabs(static_cast<double>(
                         sample.curvaturePerMeter)));
        maxRidge = std::max(maxRidge,
                            static_cast<double>(sample.ridgeScore));
        maxValley = std::max(maxValley,
                             static_cast<double>(sample.valleyScore));
        sumMoisture += static_cast<double>(sample.moisture);
        minSoil = std::min(minSoil,
                           static_cast<double>(sample.soilDepthMeters));
        if (sample.soilClass == SoilClass::Bedrock) ++bedrock;
        const glm::vec3 n = glm::length(sample.normal) > 1.0e-6f
                                ? glm::normalize(sample.normal)
                                : glm::vec3(0.0f, 1.0f, 0.0f);
        normals.push_back(n);
        normalSum += glm::dvec3(n);
        if (sample.hydrologyAvailable) {
            anyHydrology = true;
            const HydrologySample& hydro = sample.hydrology;
            if (hydro.waterBody || hydro.lake || hydro.ocean ||
                hydro.channelMember || hydro.wetland)
                waterBody = true;
            if (hydro.floodSusceptibility > config.maxFloodSusceptibility ||
                hydro.wetlandSuitability > config.maxWetlandSuitability ||
                hydro.wetland)
                floodOrWetland = true;
            minWaterDistance =
                std::min(minWaterDistance,
                         static_cast<double>(hydro.waterDistanceMeters));
            maxFlood =
                std::max(maxFlood,
                         static_cast<double>(hydro.floodSusceptibility));
            maxWetland = std::max(
                maxWetland, static_cast<double>(hydro.wetlandSuitability));
        } else {
            allHydrology = false;
        }
    }
    out.sampleCount = static_cast<int>(points.size());
    if (!sampleError.empty()) {
        out.failingConstraint = "terrain-sample-failed";
        out.diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "terrain-sample-failed", subject,
            "EnvironmentalField sampling failed at " + sampleError));
        return out;
    }
    out.minElevationMeters = minE;
    out.maxElevationMeters = maxE;
    out.elevationRangeMeters = maxE - minE;
    out.maxSlopeRatio = maxSlope;
    out.meanSlopeRatio =
        sumSlope / std::max(1.0, static_cast<double>(points.size()));
    out.maxRockExposure = maxRock;
    out.maxCurvaturePerMeter = maxCurvature;
    out.maxRidgeScore = maxRidge;
    out.maxValleyScore = maxValley;
    out.meanMoisture =
        sumMoisture / std::max(1.0, static_cast<double>(points.size()));
    out.minSoilDepthMeters = minSoil;
    out.bedrockSampleCount = bedrock;
    if (!normals.empty()) {
        const glm::dvec3 average =
            normalSum / static_cast<double>(normals.size());
        const glm::vec3 ref = glm::length(average) > 1.0e-6
                                  ? glm::normalize(glm::vec3(average))
                                  : normals.front();
        double maxAngle = 0.0;
        for (const glm::vec3& n : normals) {
            const double dot =
                std::clamp(static_cast<double>(glm::dot(ref, n)), -1.0, 1.0);
            maxAngle = std::max(maxAngle, std::acos(dot) * 180.0 / kPi);
        }
        out.maxNormalVariationDegrees = maxAngle;
    }
    out.hydrologyAvailable = anyHydrology && allHydrology;
    out.waterBodyDetected = waterBody;
    out.floodOrWetlandDetected = floodOrWetland;
    out.minWaterDistanceMeters =
        anyHydrology && std::isfinite(minWaterDistance)
            ? std::max(0.0, minWaterDistance)
            : 0.0;
    out.maxFloodSusceptibility = maxFlood;
    out.maxWetlandSuitability = maxWetland;
    out.minElevationAboveWaterMeters =
        minE - static_cast<double>(field.waterLevelMeters());

    auto reject = [&](const std::string& code, const std::string& message) {
        if (out.failingConstraint.empty()) out.failingConstraint = code;
        out.status = SettlementBuildabilityStatus::Rejected;
        out.diagnostics.push_back(
            SettlementLayoutDiagnostic::error(code, subject, message));
    };
    if (maxSlope > maxSlopeRatio + 1.0e-6)
        reject("terrain-slope-exceeds",
               "max sampled slope " + std::to_string(maxSlope) +
                   " exceeds policy " + std::to_string(maxSlopeRatio));
    if (out.elevationRangeMeters > maxElevationRangeMeters + 1.0e-6)
        reject("terrain-elevation-range-exceeds",
               "sampled elevation range " +
                   std::to_string(out.elevationRangeMeters) +
                   " m exceeds policy " +
                   std::to_string(maxElevationRangeMeters) + " m");
    if (out.maxNormalVariationDegrees > config.maxNormalVariationDegrees +
                                           1.0e-4)
        reject("terrain-normal-variation-exceeds",
               "normal variation " +
                   std::to_string(out.maxNormalVariationDegrees) +
                   " deg exceeds policy " +
                   std::to_string(config.maxNormalVariationDegrees));
    if (maxRock > config.maxRockExposure + 1.0e-6)
        reject("terrain-rock-exposure-exceeds",
               "max rock exposure " + std::to_string(maxRock) +
                   " exceeds policy " + std::to_string(config.maxRockExposure));
    if (minSoil < config.minSoilDepthMeters - 1.0e-6)
        reject("terrain-soil-depth-below-minimum",
               "min soil depth " + std::to_string(minSoil) +
                   " m below policy " +
                   std::to_string(config.minSoilDepthMeters) + " m");
    if (config.forbidBedrockSoil && bedrock > 0)
        reject("terrain-bedrock-soil",
               "bedrock soil class sampled at " + std::to_string(bedrock) +
                   " point(s)");
    if (out.minElevationAboveWaterMeters <
        config.minElevationAboveWaterMeters - 1.0e-6)
        reject("terrain-below-water-clearance",
               "min elevation above water " +
                   std::to_string(out.minElevationAboveWaterMeters) +
                   " m below policy " +
                   std::to_string(config.minElevationAboveWaterMeters) + " m");
    if (anyHydrology) {
        if (config.rejectWaterBodies && waterBody)
            reject("terrain-water-body",
                   "hydrology reports a water body/channel/wetland at a "
                   "sampled point");
        if (config.minWaterDistanceMeters > 0.0 &&
            out.minWaterDistanceMeters <
                config.minWaterDistanceMeters - 1.0e-6)
            reject("terrain-water-distance-below-minimum",
                   "min water distance " +
                       std::to_string(out.minWaterDistanceMeters) +
                       " m below policy " +
                       std::to_string(config.minWaterDistanceMeters) + " m");
        if (maxFlood > config.maxFloodSusceptibility + 1.0e-6)
            reject("terrain-flood-susceptibility-exceeds",
                   "max flood susceptibility " + std::to_string(maxFlood) +
                       " exceeds policy " +
                       std::to_string(config.maxFloodSusceptibility));
        if (maxWetland > config.maxWetlandSuitability + 1.0e-6)
            reject("terrain-wetland-suitability-exceeds",
                   "max wetland suitability " + std::to_string(maxWetland) +
                       " exceeds policy " +
                       std::to_string(config.maxWetlandSuitability));
    }
    const bool waterPolicyActive =
        config.rejectWaterBodies || config.minWaterDistanceMeters > 0.0 ||
        config.maxFloodSusceptibility < 1.0 ||
        config.maxWetlandSuitability < 1.0;
    bool warning = false;
    if (!anyHydrology && waterPolicyActive) {
        out.waterCheckFallback = true;
        if (config.requireHydrologyForWaterChecks) {
            reject("hydrology-required-unavailable",
                   "hydrology is required by policy but no HydrologyField is "
                   "attached to the EnvironmentalField");
        } else {
            warning = true;
            out.diagnostics.push_back(SettlementLayoutDiagnostic::warning(
                "hydrology-unavailable", subject,
                "optional hydrology data is unavailable; water/flood/wetland "
                "checks fell back to water-level clearance only (not zero "
                "risk)"));
        }
    }
    if (!out.failingConstraint.empty()) return out;
    out.status = warning ? SettlementBuildabilityStatus::BuildableWithWarnings
                         : SettlementBuildabilityStatus::Buildable;
    return out;
}

std::vector<TerrainSamplePoint> plotTerrainPoints(
    const SettlementStreetFront& front, const LinearFeatureNetwork& network,
    const SettlementLayoutConfig& config, double s0, double s1, double depth) {
    std::vector<TerrainSamplePoint> points;
    const double sMid = 0.5 * (s0 + s1);
    const FrontPoint p0 = evaluateFrontPoint(
        network, front, s0, config.roadShoulderClearanceMeters);
    const FrontPoint p1 = evaluateFrontPoint(
        network, front, s1, config.roadShoulderClearanceMeters);
    const FrontPoint pm = evaluateFrontPoint(
        network, front, sMid, config.roadShoulderClearanceMeters);
    if (!p0.valid || !p1.valid || !pm.valid) return points;
    const glm::dvec2 back0 = p0.point + p0.outward * depth;
    const glm::dvec2 back1 = p1.point + p1.outward * depth;
    const glm::dvec2 backMid = pm.point + pm.outward * depth;
    points.push_back(terrainPoint("front-start", p0.point));
    points.push_back(terrainPoint("front-mid", pm.point));
    points.push_back(terrainPoint("front-end", p1.point));
    points.push_back(terrainPoint("center", (pm.point + backMid) * 0.5));
    points.push_back(terrainPoint("back-start", back0));
    points.push_back(terrainPoint("back-mid", backMid));
    points.push_back(terrainPoint("back-end", back1));
    points.push_back(terrainPoint("left-mid", (p0.point + back0) * 0.5));
    points.push_back(terrainPoint("right-mid", (p1.point + back1) * 0.5));
    return points;
}

std::vector<TerrainSamplePoint> footprintTerrainPoints(
    const glm::dvec2& frontPoint, const glm::dvec2& center,
    const std::vector<glm::dvec2>& footprint) {
    std::vector<TerrainSamplePoint> points;
    points.push_back(terrainPoint("frontage", frontPoint));
    points.push_back(terrainPoint("center", center));
    for (std::size_t i = 0; i < footprint.size(); ++i) {
        const glm::dvec2& a = footprint[i];
        const glm::dvec2& b = footprint[(i + 1) % footprint.size()];
        points.push_back(terrainPoint("corner-" + std::to_string(i), a));
        points.push_back(
            terrainPoint("edge-mid-" + std::to_string(i), (a + b) * 0.5));
    }
    return points;
}

void inferLocalFront(const ArchitecturalPlan& plan, glm::dvec2& outFront,
                     bool& assumed) {
    assumed = false;
    auto wallDirection = [](ResidentialOpening::WallSide side,
                            glm::dvec2& dir) {
        switch (side) {
            case ResidentialOpening::WallSide::South:
                dir = {0.0, 1.0};
                return true;
            case ResidentialOpening::WallSide::North:
                dir = {0.0, -1.0};
                return true;
            case ResidentialOpening::WallSide::East:
                dir = {1.0, 0.0};
                return true;
            case ResidentialOpening::WallSide::West:
                dir = {-1.0, 0.0};
                return true;
            default:
                return false;
        }
    };
    for (const ResidentialOpening& opening : plan.openings) {
        if (opening.id == "main-portal" &&
            wallDirection(opening.wall, outFront))
            return;
    }
    for (const ResidentialOpening& opening : plan.openings) {
        if (opening.wall == ResidentialOpening::WallSide::Interior) continue;
        const bool door = opening.kind == ResidentialOpening::Kind::Door ||
                          opening.kind == ResidentialOpening::Kind::ShopFront ||
                          opening.kind == ResidentialOpening::Kind::Archway;
        if (door && opening.floorIndex == 0 &&
            wallDirection(opening.wall, outFront))
            return;
    }
    for (const ResidentialOpening& opening : plan.openings) {
        if (opening.wall == ResidentialOpening::WallSide::Interior) continue;
        if (wallDirection(opening.wall, outFront)) return;
    }
    outFront = glm::dvec2(0.0, 1.0);
    assumed = true;
}

bool footprintRoadClearance(const LinearFeatureNetwork& network,
                            const SettlementLayoutConfig& config,
                            const std::vector<glm::dvec2>& footprint,
                            const glm::dvec2& center, std::string& outCode,
                            std::string& outMessage) {
    std::vector<glm::dvec2> samples;
    samples.push_back(center);
    for (std::size_t i = 0; i < footprint.size(); ++i) {
        const glm::dvec2& a = footprint[i];
        const glm::dvec2& b = footprint[(i + 1) % footprint.size()];
        samples.push_back(a);
        samples.push_back((a + b) * 0.5);
    }
    for (const glm::dvec2& p : samples) {
        for (std::size_t featureIndex = 0;
             featureIndex < network.featureCount(); ++featureIndex) {
            const LinearFeature* feature = network.featureAt(featureIndex);
            if (!feature || !linearFeatureTypeIsRoad(feature->type)) continue;
            LinearFeatureHit hit;
            if (!network.closestPointOnFeature(
                    featureIndex, static_cast<float>(p.x),
                    static_cast<float>(p.y), hit) ||
                !hit.valid)
                continue;
            const double required =
                static_cast<double>(hit.width) * 0.5 +
                static_cast<double>(hit.shoulderWidth) +
                config.roadShoulderClearanceMeters;
            if (hit.insideRoad || hit.insideShoulder ||
                static_cast<double>(hit.absLateral) < required - 1.0e-4) {
                outCode = "site-road-clearance";
                outMessage = "building footprint enters road surface/shoulder "
                             "clearance (feature " +
                             std::to_string(feature->id) + ")";
                return false;
            }
            if (config.rejectFootprintInRoadInfluence && hit.insideInfluence) {
                outCode = "site-road-influence";
                outMessage = "building footprint lies inside road influence "
                             "corridor (feature " +
                             std::to_string(feature->id) + ")";
                return false;
            }
        }
    }
    return true;
}

struct PlotBuildOutcome {
    bool accepted = false;
    SettlementPlot plot;
    std::string rejectCode;
    std::string rejectMessage;
};

PlotBuildOutcome buildPlot(const SettlementLayoutRequest& request,
                           const SettlementStreetFront& front,
                           const LinearFeatureNetwork& network,
                           const SettlementBlock& block,
                           const std::string& plotId, uint64_t plotSeed,
                           double s0, double s1,
                           const std::vector<SettlementPlot>& existingPlots) {
    const SettlementLayoutConfig& config = request.config;
    const EnvironmentalField& field = *request.environmentField;
    PlotBuildOutcome out;
    out.plot.id = plotId;
    out.plot.blockId = block.id;
    out.plot.areaId = request.area.id;
    out.plot.seed = plotSeed;
    const double plotFrontLength =
        frontLineLength(network, front, config, s0, s1);
    const int boundarySegments = std::clamp(
        static_cast<int>(std::ceil(
            plotFrontLength /
            std::max(0.25, config.plotBoundarySampleStepMeters))) +
            1,
        2, 512);
    std::vector<FrontPoint> frontSample;
    std::vector<glm::dvec2> frontPoints;
    frontSample.reserve(static_cast<std::size_t>(boundarySegments));
    frontPoints.reserve(static_cast<std::size_t>(boundarySegments));
    for (int i = 0; i < boundarySegments; ++i) {
        const double s =
            s0 + (s1 - s0) * static_cast<double>(i) /
                     static_cast<double>(boundarySegments - 1);
        const FrontPoint fp = evaluateFrontPoint(
            network, front, s, config.roadShoulderClearanceMeters);
        if (!fp.valid) {
            out.rejectCode = "plot-construction-failed";
            out.rejectMessage =
                "real LinearFeatureNetwork sampling failed while building "
                "plot frontage";
            return out;
        }
        frontSample.push_back(fp);
        frontPoints.push_back(fp.point);
    }
    const double sMid = 0.5 * (s0 + s1);
    const FrontPoint midPoint = evaluateFrontPoint(
        network, front, sMid, config.roadShoulderClearanceMeters);
    if (!midPoint.valid) {
        out.rejectCode = "plot-construction-failed";
        out.rejectMessage = "front midpoint sampling failed";
        return out;
    }
    ArchitecturalVariation depthVariation =
        BuildingSeedSubstream::variation(request.area.seed,
                                         "plot/" + plotId + "/depth");
    double depthNominal =
        config.plotDepthIrregularity > 0.0
            ? static_cast<double>(depthVariation.range(
                  static_cast<float>(config.targetPlotDepthMeters *
                                     (1.0 - config.plotDepthIrregularity)),
                  static_cast<float>(config.targetPlotDepthMeters *
                                     (1.0 + config.plotDepthIrregularity))))
            : config.targetPlotDepthMeters;
    depthNominal = std::clamp(depthNominal, config.minPlotDepthMeters,
                              config.maxPlotDepthMeters);
    double availableDepth = depthNominal;
    for (const FrontPoint& fp : frontSample) {
        const double blockExit = rayPolygonExitDistance(
            block.boundary, fp.point, fp.outward,
            config.blockDepthMeters + depthNominal);
        const double areaExit = rayPolygonExitDistance(
            request.area.boundary, fp.point, fp.outward,
            config.blockDepthMeters + depthNominal);
        availableDepth =
            std::min(availableDepth, std::min(blockExit, areaExit) - 0.05);
    }
    if (!(availableDepth >= config.minPlotDepthMeters - 1.0e-4)) {
        out.rejectCode = "plot-insufficient-depth";
        out.rejectMessage =
            "available depth inside block/area " +
            std::to_string(std::max(0.0, availableDepth)) +
            " m is below minPlotDepthMeters";
        return out;
    }
    const double depth = availableDepth;
    std::vector<glm::dvec2> polygon = frontPoints;
    for (auto it = frontSample.rbegin(); it != frontSample.rend(); ++it)
        polygon.push_back(it->point + it->outward * depth);
    std::vector<glm::dvec2> cleaned;
    for (const glm::dvec2& p : polygon) {
        if (cleaned.empty() ||
            glm::length(p - cleaned.back()) > 1.0e-6)
            cleaned.push_back(p);
    }
    if (cleaned.size() > 2 &&
        glm::length(cleaned.front() - cleaned.back()) <= 1.0e-6)
        cleaned.pop_back();
    std::string geomError;
    if (!SettlementArea::polygonIsSimple(cleaned, &geomError)) {
        out.rejectCode = "plot-curved-frontage-invalid";
        out.rejectMessage =
            "curved/irregular plot polygon is invalid (" + geomError + ")";
        return out;
    }
    if (!(polygonAreaAbs(cleaned) >=
          config.minPlotAreaSquareMeters - 1.0e-4)) {
        out.rejectCode = "plot-area-below-minimum";
        out.rejectMessage = "plot area " +
                            std::to_string(polygonAreaAbs(cleaned)) +
                            " m^2 is below minPlotAreaSquareMeters";
        return out;
    }
    for (std::size_t v = 0; v < cleaned.size(); ++v) {
        const glm::dvec2& a = cleaned[v];
        const glm::dvec2& b = cleaned[(v + 1) % cleaned.size()];
        if (!SettlementArea::pointInPolygon(
                block.boundary, a, true, config.boundaryToleranceMeters) ||
            !SettlementArea::pointInPolygon(
                request.area.boundary, a, true,
                config.boundaryToleranceMeters) ||
            !SettlementArea::pointInPolygon(
                block.boundary, (a + b) * 0.5, true,
                config.boundaryToleranceMeters) ||
            !SettlementArea::pointInPolygon(
                request.area.boundary, (a + b) * 0.5, true,
                config.boundaryToleranceMeters)) {
            out.rejectCode = "plot-outside-boundary";
            out.rejectMessage =
                "plot polygon leaves parent block or settlement area";
            return out;
        }
    }
    for (const SettlementPlot& existing : existingPlots) {
        if (polygonsOverlapInterior(cleaned, existing.boundary, 1.0e-4)) {
            out.rejectCode = "plot-overlap";
            out.rejectMessage = "plot overlaps an existing plot";
            return out;
        }
    }
    const double frontSetback = config.frontageSetbackMeters;
    const double sideSetback = config.sideSetbackMeters;
    const double rearSetback = config.rearSetbackMeters;
    const double buildableDepth = depth - frontSetback - rearSetback;
    if (!(buildableDepth > 0.25) ||
        plotFrontLength <= 2.0 * sideSetback + 0.1) {
        out.rejectCode = "plot-setbacks-exhaust-plot";
        out.rejectMessage =
            "front/side/rear setbacks leave no buildable region";
        return out;
    }
    const double sBuildStart = frontArcForLength(
        network, front, config, s0, s1, sideSetback);
    const double sBuildEnd = frontArcForLength(
        network, front, config, s0, s1, plotFrontLength - sideSetback);
    const double buildFrontLength =
        frontLineLength(network, front, config, sBuildStart, sBuildEnd);
    if (buildFrontLength < 0.5) {
        out.rejectCode = "plot-setbacks-exhaust-plot";
        out.rejectMessage = "side setbacks leave no buildable frontage";
        return out;
    }
    const int buildSegments = std::clamp(
        static_cast<int>(std::ceil(
            buildFrontLength /
            std::max(0.25, config.plotBoundarySampleStepMeters))) +
            1,
        2, 256);
    std::vector<glm::dvec2> buildFront;
    std::vector<glm::dvec2> buildRear;
    for (int i = 0; i < buildSegments; ++i) {
        const double s =
            sBuildStart + (sBuildEnd - sBuildStart) *
                              static_cast<double>(i) /
                              static_cast<double>(buildSegments - 1);
        const FrontPoint fp = evaluateFrontPoint(
            network, front, s, config.roadShoulderClearanceMeters);
        if (!fp.valid) {
            out.rejectCode = "plot-construction-failed";
            out.rejectMessage =
                "front sampling failed for buildable region";
            return out;
        }
        buildFront.push_back(fp.point + fp.outward * frontSetback);
        buildRear.push_back(fp.point + fp.outward * buildableDepth);
    }
    std::vector<glm::dvec2> buildable = buildFront;
    for (auto it = buildRear.rbegin(); it != buildRear.rend(); ++it)
        buildable.push_back(*it);
    std::string buildError;
    if (!SettlementArea::polygonIsSimple(buildable, &buildError) ||
        !(polygonAreaAbs(buildable) >=
          config.minBuildableAreaSquareMeters - 1.0e-4) ||
        !polygonContainsPolygon(cleaned, buildable, 1.0e-4)) {
        out.rejectCode = "plot-buildable-region-invalid";
        out.rejectMessage =
            "buildable inset region is invalid or below "
            "minBuildableAreaSquareMeters";
        return out;
    }
    out.plot.boundary = std::move(cleaned);
    out.plot.frontageId = front.id;
    out.plot.roadFeatureId = front.roadFeatureId;
    out.plot.roadSide = front.side;
    out.plot.frontArcStartMeters = s0;
    out.plot.frontArcEndMeters = s1;
    out.plot.frontageLengthMeters = plotFrontLength;
    out.plot.depthMeters = depth;
    out.plot.areaSquareMeters = polygonAreaAbs(out.plot.boundary);
    out.plot.frontTangent = midPoint.tangent;
    out.plot.frontOutward = midPoint.outward;
    out.plot.frontSetbackMeters = frontSetback;
    out.plot.sideSetbackMeters = sideSetback;
    out.plot.rearSetbackMeters = rearSetback;
    out.plot.buildableRegion = std::move(buildable);
    out.plot.buildableAreaSquareMeters =
        polygonAreaAbs(out.plot.buildableRegion);
    const auto terrainPts =
        plotTerrainPoints(front, network, config, s0, s1, depth);
    out.plot.terrainSuitability = evaluateTerrain(
        field, config, terrainPts, config.maxPlotSlopeRatio,
        config.maxPlotElevationRangeMeters, plotId);
    for (const SettlementLayoutDiagnostic& diagnostic :
         out.plot.terrainSuitability.diagnostics)
        out.plot.diagnostics.push_back(diagnostic);
    out.accepted = true;
    return out;
}

const SettlementTypologyChoice* selectTypologyChoice(
    const SettlementLayoutConfig& config, uint64_t areaSeed,
    const std::string& areaId, std::size_t ordinal) {
    std::vector<const SettlementTypologyChoice*> cycle;
    for (const SettlementTypologyChoice& choice : config.typologyDistribution) {
        for (int w = 0; w < choice.weight; ++w) cycle.push_back(&choice);
    }
    if (cycle.empty()) return nullptr;
    const uint64_t settlementSeed = BuildingSeedSubstream::derive(
        areaSeed, "settlement/" + areaId);
    const std::size_t offset =
        static_cast<std::size_t>(settlementSeed % cycle.size());
    return cycle[(ordinal + offset) % cycle.size()];
}

bool buildBuildingSite(
    const SettlementLayoutRequest& request,
    const SettlementStreetFront& front,
    const LinearFeatureNetwork& network,
    const SettlementPlot& plot,
    const FrontPoint& midPoint, const std::string& siteId,
    const SettlementTypologyChoice& choice,
    const BuildingTypologyRegistry& registry,
    const BuildingTypologyResolver& resolver,
    const std::vector<BuildingSite>& previousSites, BuildingSite& site,
    SettlementLayoutResult& result) {
    const SettlementLayoutConfig& config = request.config;
    const EnvironmentalField& field = *request.environmentField;
    site.id = siteId;
    site.plotId = plot.id;
    site.blockId = plot.blockId;
    site.areaId = request.area.id;
    site.frontageId = front.id;
    site.roadFeatureId = front.roadFeatureId;
    site.roadSide = front.side;
    site.frontArcStartMeters = plot.frontArcStartMeters;
    site.frontArcEndMeters = plot.frontArcEndMeters;
    site.frontTangent = plot.frontTangent;
    site.frontOutward = plot.frontOutward;
    site.frontSetbackMeters = config.frontageSetbackMeters;
    site.sideSetbackMeters = config.sideSetbackMeters;
    site.rearSetbackMeters = config.rearSetbackMeters;
    site.roadShoulderClearanceMeters = config.roadShoulderClearanceMeters;
    site.minBuildingSeparationMeters = config.minBuildingSeparationMeters;

    BuildingRequest buildingRequest;
    buildingRequest.typologyId = choice.typologyId;
    buildingRequest.styleId = choice.styleId;
    buildingRequest.regionId = choice.regionId;
    buildingRequest.periodId = choice.periodId;
    buildingRequest.cultureIds = choice.cultureIds;
    buildingRequest.year = choice.year;
    buildingRequest.seed = BuildingSeedSubstream::derive(
        request.area.seed, "site/" + siteId);
    buildingRequest.detailLevel =
        choice.detailLevel >= 0 ? choice.detailLevel
                                : config.defaultDetailLevel;
    site.request = buildingRequest;

    const BuildingTypologyCapability* capability =
        registry.findTypology(choice.typologyId);
    const bool landscapeOnly =
        capability &&
        (capability->programId == "agricultural-landscape" ||
         (!capability->programId.empty() &&
          !capability->standaloneBuilding));
    if (landscapeOnly) {
        site.diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "landscape-only-typology", siteId,
            "typology '" + choice.typologyId +
                "' is landscape-only or not a standalone building programme "
                "and is rejected by settlement site orchestration"));
        site.hasPlacement = false;
        return false;
    }

    BuildingGenerationResult generated = resolver.resolve(buildingRequest);
    site.generation = generated;
    if (!generated.succeeded()) {
        const std::string statusName =
            buildingGenerationStatusName(generated.status);
        site.diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "generation-" + statusName, siteId,
            "BuildingTypologyResolver rejected the site request: " +
                statusName));
        for (const BuildingDiagnostic& diagnostic : generated.diagnostics) {
            if (diagnostic.error)
                site.diagnostics.push_back(SettlementLayoutDiagnostic::error(
                    diagnostic.code, siteId, diagnostic.message));
        }
        site.hasPlacement = false;
        return false;
    }

    const glm::vec3 lo = generated.plan.boundsMin();
    const glm::vec3 hi = generated.plan.boundsMax();
    const double width = static_cast<double>(hi.x - lo.x);
    const double depthExtent = static_cast<double>(hi.z - lo.z);
    if (!(width > 0.1) || !(depthExtent > 0.1)) {
        site.diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "generation-empty-footprint", siteId,
            "generated ArchitecturalPlan has a degenerate building footprint"));
        site.hasPlacement = false;
        return false;
    }

    glm::dvec2 localFront;
    bool frontAssumed = false;
    inferLocalFront(generated.plan, localFront, frontAssumed);
    if (frontAssumed) {
        site.diagnostics.push_back(SettlementLayoutDiagnostic::warning(
            "front-direction-assumed", siteId,
            "plan exposes no exterior opening; local +Z facade direction was "
            "assumed for street-facing yaw"));
    }
    const glm::dvec2 facadeTarget = -plot.frontOutward;
    const double yaw = yawForLocalFrontToWorld(localFront, facadeTarget);
    const glm::dvec2 localCenter((lo.x + hi.x) * 0.5, (lo.z + hi.z) * 0.5);
    const std::array<glm::dvec2, 4> localCorners = {
        glm::dvec2(lo.x, lo.z), glm::dvec2(hi.x, lo.z),
        glm::dvec2(hi.x, hi.z), glm::dvec2(lo.x, hi.z)};
    std::array<glm::dvec2, 4> rotatedRel{};
    double minT = 1.0e300, maxT = -1.0e300;
    double minO = 1.0e300, maxO = -1.0e300;
    for (std::size_t c = 0; c < 4; ++c) {
        rotatedRel[c] = rotateByYaw(localCorners[c] - localCenter, yaw);
        const double t = glm::dot(rotatedRel[c], plot.frontTangent);
        const double o = glm::dot(rotatedRel[c], plot.frontOutward);
        minT = std::min(minT, t);
        maxT = std::max(maxT, t);
        minO = std::min(minO, o);
        maxO = std::max(maxO, o);
    }
    const glm::dvec2 pMid = midPoint.point;
    double minTb = 1.0e300, maxTb = -1.0e300;
    double minOb = 1.0e300, maxOb = -1.0e300;
    for (const glm::dvec2& bp : plot.buildableRegion) {
        const glm::dvec2 rel = bp - pMid;
        const double t = glm::dot(rel, plot.frontTangent);
        const double o = glm::dot(rel, plot.frontOutward);
        minTb = std::min(minTb, t);
        maxTb = std::max(maxTb, t);
        minOb = std::min(minOb, o);
        maxOb = std::max(maxOb, o);
    }
    const double margin = 0.01;
    const double lowerT = minTb - minT + margin;
    const double upperT = maxTb - maxT - margin;
    const double lowerO = minOb - minO + margin;
    const double upperO = maxOb - maxO - margin;
    bool fitFound = false;
    bool roadFailure = false;
    bool separationFailure = false;
    std::string roadCode, roadMessage;
    glm::dvec2 chosenCenter(0.0);
    std::vector<glm::dvec2> chosenPolygon;
    if (lowerT <= upperT + 1.0e-6 && lowerO <= upperO + 1.0e-6) {
        std::vector<double> ts;
        auto addUnique = [](std::vector<double>& list, double v) {
            for (double e : list)
                if (std::fabs(e - v) < 1.0e-5) return;
            list.push_back(v);
        };
        addUnique(ts, std::clamp(0.0, lowerT, upperT));
        addUnique(ts, 0.5 * (lowerT + upperT));
        addUnique(ts, lowerT);
        addUnique(ts, upperT);
        std::vector<double> os;
        addUnique(os, lowerO);
        addUnique(os, 0.5 * (lowerO + upperO));
        addUnique(os, upperO);
        for (double o : os) {
            for (double t : ts) {
                const glm::dvec2 center = pMid +
                                          plot.frontTangent * t +
                                          plot.frontOutward * o;
                std::vector<glm::dvec2> fp;
                fp.reserve(4);
                for (const glm::dvec2& r : rotatedRel)
                    fp.push_back(center + r);
                if (!polygonContainsPolygon(plot.buildableRegion, fp,
                                            1.0e-3))
                    continue;
                std::string code, msg;
                if (!footprintRoadClearance(network, config, fp, center, code,
                                            msg)) {
                    roadFailure = true;
                    roadCode = code;
                    roadMessage = msg;
                    continue;
                }
                bool sepFail = false;
                for (const BuildingSite& prev : previousSites) {
                    if (!prev.hasPlacement) continue;
                    if (polygonDistance(fp, prev.footprintPolygon) <
                        config.minBuildingSeparationMeters - 1.0e-4) {
                        sepFail = true;
                        break;
                    }
                }
                if (sepFail) {
                    separationFailure = true;
                    continue;
                }
                fitFound = true;
                chosenCenter = center;
                chosenPolygon = std::move(fp);
                break;
            }
            if (fitFound) break;
        }
    }
    if (!fitFound) {
        std::string code = "site-footprint-does-not-fit";
        std::string message =
            "generated building footprint does not fit the plot buildable "
            "region";
        if (roadFailure) {
            code = roadCode;
            message = roadMessage;
        } else if (separationFailure) {
            code = "site-building-separation";
            message =
                "building footprint is closer than minBuildingSeparationMeters "
                "to another building";
        }
        site.diagnostics.push_back(
            SettlementLayoutDiagnostic::error(code, siteId, message));
        site.hasPlacement = false;
        return false;
    }

    const auto siteTerrainPts =
        footprintTerrainPoints(pMid, chosenCenter, chosenPolygon);
    site.terrainSuitability = evaluateTerrain(
        field, config, siteTerrainPts, config.maxBuildingSlopeRatio,
        config.maxFootprintElevationRangeMeters, siteId);
    for (const SettlementLayoutDiagnostic& diagnostic :
         site.terrainSuitability.diagnostics)
        site.diagnostics.push_back(diagnostic);
    if (!site.terrainSuitability.usable()) {
        site.hasPlacement = false;
        return false;
    }

    EnvironmentFieldSample centerSample;
    double centerElevation = 0.0;
    if (!field.sample(static_cast<float>(chosenCenter.x),
                      static_cast<float>(chosenCenter.y),
                      EnvironmentProperty::Elevation, centerSample)) {
        site.diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "terrain-sample-failed", siteId,
            "could not sample center elevation for building placement"));
        site.hasPlacement = false;
        return false;
    }
    centerElevation = static_cast<double>(centerSample.elevationMeters);
    const BuildingPlacementTransform transform =
        BuildingPlacementTransform::fromTranslationYaw(
            glm::dvec3(chosenCenter.x, centerElevation, chosenCenter.y), yaw);
    BuildingPlacement placement;
    std::string placementError;
    if (!BuildingPlacement::fromGenerationResult(generated, siteId, transform,
                                                 placement, &placementError)) {
        site.diagnostics.push_back(SettlementLayoutDiagnostic::error(
            "placement-conversion-failed", siteId, placementError));
        site.hasPlacement = false;
        return false;
    }
    placement.seed = BuildingSeedSubstream::derive(
        buildingRequest.seed, "placement/" + siteId);
    placement.provenance.push_back("settlement/" + request.area.id);
    placement.provenance.push_back("plot/" + plot.id);
    placement.provenance.push_back("front/" + front.id);
    site.transform = transform;
    site.footprintCenter = chosenCenter;
    site.footprintPolygon = std::move(chosenPolygon);
    double minX = 1.0e300, maxX = -1.0e300;
    double minZ = 1.0e300, maxZ = -1.0e300;
    for (const glm::dvec2& q : site.footprintPolygon) {
        minX = std::min(minX, q.x);
        maxX = std::max(maxX, q.x);
        minZ = std::min(minZ, q.y);
        maxZ = std::max(maxZ, q.y);
    }
    BuildingWorldBounds::fromMinMax(
        glm::dvec3(minX, centerElevation + static_cast<double>(lo.y), minZ),
        glm::dvec3(maxX, centerElevation + static_cast<double>(hi.y), maxZ),
        site.footprintBounds);
    site.requestedFootprintWidthMeters = width;
    site.requestedFootprintDepthMeters = depthExtent;
    site.placement = std::move(placement);
    site.hasPlacement = true;
    (void)result;
    return true;
}

} // namespace

SettlementLayoutResult SettlementLayoutPlanner::plan(
    const SettlementLayoutRequest& request, const HistoricalDatabase& db,
    const BuildingTypologyRegistry& registry,
    const BuildingTypologyResolver& resolver) {
    (void)db;
    (void)resolver;
    SettlementLayoutResult result;
    result.area = request.area;
    result.config = request.config;
    result.areaId = request.area.id;
    result.rootPreflightSucceeded = false;

    auto fatal = [&](const std::string& code, const std::string& subject,
                     const std::string& message) {
        result.success = false;
        result.diagnostics.push_back(
            SettlementLayoutDiagnostic::error(code, subject, message));
        return result;
    };

    std::string error;
    if (!request.area.validate(&error))
        return fatal("area-invalid", request.area.id, error);
    if (!request.config.validate(&error))
        return fatal("config-invalid", request.area.id, error);
    if (!request.environmentField || !request.environmentField->valid())
        return fatal("terrain-field-missing", request.area.id,
                     "SettlementLayoutPlanner requires a valid "
                     "EnvironmentalField (no duplicate terrain sampler)");
    const EnvironmentalField& field = *request.environmentField;
    glm::dvec2 areaMin, areaMax;
    if (!request.area.bounds(areaMin, areaMax))
        return fatal("area-bounds-invalid", request.area.id,
                     "settlement area bounds are invalid");
    const BoundingBox& fieldBounds = field.bounds();
    const double tol = 1.0e-3;
    if (areaMin.x < fieldBounds.getMin().x - tol ||
        areaMin.y < fieldBounds.getMin().z - tol ||
        areaMax.x > fieldBounds.getMax().x + tol ||
        areaMax.y > fieldBounds.getMax().z + tol)
        return fatal("area-outside-environment-bounds", request.area.id,
                     "settlement area extends outside the EnvironmentalField "
                     "bounds");
    if (request.roadNetwork && request.roadNetwork->valid()) {
        const BoundingBox& roadBounds = request.roadNetwork->mapBounds();
        if (areaMin.x < roadBounds.getMin().x - tol ||
            areaMin.y < roadBounds.getMin().z - tol ||
            areaMax.x > roadBounds.getMax().x + tol ||
            areaMax.y > roadBounds.getMax().z + tol)
            return fatal("area-outside-road-bounds", request.area.id,
                         "settlement area extends outside the "
                         "LinearFeatureNetwork map bounds");
    }

    // Validate supplied explicit blocks before any planning side effects.
    std::vector<SettlementBlock> explicitBlocks = request.suppliedBlocks;
    std::set<std::string> blockIds;
    for (std::size_t i = 0; i < explicitBlocks.size(); ++i) {
        SettlementBlock& block = explicitBlocks[i];
        if (block.id.empty())
            block.id = "block/" + request.area.id + "/explicit-" +
                       paddedIndex(i);
        if (!blockIds.insert(block.id).second)
            return fatal("block-duplicate-id", block.id,
                         "duplicate supplied block id");
        block.areaId = request.area.id;
        if (!SettlementArea::polygonIsSimple(block.boundary, &error))
            return fatal("block-invalid-boundary", block.id, error);
        if (!(polygonAreaAbs(block.boundary) > 1.0e-4))
            return fatal("block-degenerate-area", block.id,
                         "supplied block has zero/degenerate area");
        for (const glm::dvec2& p : block.boundary) {
            if (!SettlementArea::pointInPolygon(
                    request.area.boundary, p, true,
                    request.config.boundaryToleranceMeters))
                return fatal("block-outside-area", block.id,
                             "supplied block boundary vertex lies outside the "
                             "settlement area");
        }
        for (std::size_t e = 0; e < block.boundary.size(); ++e) {
            const glm::dvec2& a = block.boundary[e];
            const glm::dvec2& b =
                block.boundary[(e + 1) % block.boundary.size()];
            const double len = glm::length(b - a);
            const int steps =
                std::clamp(static_cast<int>(std::ceil(len / 2.0)), 1, 2048);
            for (int s = 1; s < steps; ++s) {
                const double t =
                    static_cast<double>(s) / static_cast<double>(steps);
                if (!SettlementArea::pointInPolygon(
                        request.area.boundary, a + (b - a) * t, true,
                        request.config.boundaryToleranceMeters))
                    return fatal("block-outside-area", block.id,
                                 "supplied block edge leaves the settlement "
                                 "area");
            }
        }
        block.seed = BuildingSeedSubstream::derive(
            request.area.seed, "block/" + block.id);
        block.diagnostics.clear();
        block.plotIds.clear();
        block.streetFrontRefs.clear();
        block.boundsMin = block.boundary.front();
        block.boundsMax = block.boundary.front();
        for (const glm::dvec2& p : block.boundary) {
            block.boundsMin = glm::min(block.boundsMin, p);
            block.boundsMax = glm::max(block.boundsMax, p);
        }
        block.areaSquareMeters = polygonAreaAbs(block.boundary);
        block.unallocatedFrontageMeters = 0.0;
        block.unallocatedAreaSquareMeters = block.areaSquareMeters;
    }

    // Extract street fronts from the actual road network.
    const LinearFeatureNetwork* networkPtr =
        request.roadNetwork && request.roadNetwork->valid()
            ? request.roadNetwork
            : nullptr;
    if (networkPtr) {
        const LinearFeatureNetwork& network = *networkPtr;
        const double step =
            std::max(0.25, request.config.frontageSampleStepMeters);
        for (std::size_t featureIndex = 0;
             featureIndex < network.featureCount(); ++featureIndex) {
            const LinearFeature* feature = network.featureAt(featureIndex);
            const LinearFeatureCurve* curve = network.curveAt(featureIndex);
            if (!feature || !curve || !curve->valid() ||
                !linearFeatureTypeIsRoad(feature->type))
                continue;
            const float length = curve->lengthMeters();
            if (!(length > 0.0f) || !std::isfinite(length)) continue;
            const int sampleCount = std::clamp(
                static_cast<int>(std::ceil(length / step)) + 1, 2, 4097);
            std::vector<double> arcs;
            arcs.reserve(static_cast<std::size_t>(sampleCount));
            for (int i = 0; i < sampleCount; ++i) {
                arcs.push_back(static_cast<double>(length) *
                               static_cast<double>(i) /
                               static_cast<double>(sampleCount - 1));
            }
            for (int side : {1, -1}) {
                SettlementStreetFront templateFront;
                templateFront.roadFeatureIndex = featureIndex;
                templateFront.roadFeatureId = feature->id;
                templateFront.roadType = feature->type;
                templateFront.side = side;
                std::vector<FrontPoint> sideSamples;
                sideSamples.reserve(arcs.size());
                std::vector<bool> usable(arcs.size(), false);
                for (std::size_t i = 0; i < arcs.size(); ++i) {
                    const FrontPoint p = evaluateFrontPoint(
                        network, templateFront, arcs[i],
                        request.config.roadShoulderClearanceMeters);
                    sideSamples.push_back(p);
                    if (!p.valid) continue;
                    const double probeDepth = std::max(
                        0.5, request.config.minPlotDepthMeters * 0.5);
                    const std::array<glm::dvec2, 4> probes = {
                        p.point, p.point + p.outward * 0.5,
                        p.point + p.outward * probeDepth,
                        p.point +
                            p.outward * request.config.minPlotDepthMeters};
                    bool inside = true;
                    for (const glm::dvec2& probe : probes) {
                        if (!SettlementArea::pointInPolygon(
                                request.area.boundary, probe, true,
                                request.config.boundaryToleranceMeters)) {
                            inside = false;
                            break;
                        }
                    }
                    if (!inside) continue;
                    LinearFeatureHit hit;
                    if (network.closestPoint(
                            static_cast<float>(p.point.x),
                            static_cast<float>(p.point.y), hit) &&
                        hit.valid &&
                        (hit.insideRoad || hit.insideShoulder))
                        continue;
                    usable[i] = true;
                }
                std::size_t i = 0;
                int runIndex = 0;
                while (i < usable.size()) {
                    if (!usable[i]) {
                        ++i;
                        continue;
                    }
                    std::size_t j = i;
                    while (j + 1 < usable.size() && usable[j + 1]) ++j;
                    double frontLength = 0.0;
                    for (std::size_t k = i; k < j; ++k) {
                        if (!sideSamples[k].valid ||
                            !sideSamples[k + 1].valid)
                            continue;
                        frontLength += glm::length(
                            sideSamples[k + 1].point - sideSamples[k].point);
                    }
                    const std::string runSubject =
                        "front/" + request.area.id + "/" +
                        std::to_string(feature->id) + "/" +
                        (side > 0 ? "right" : "left") + "/" +
                        std::to_string(runIndex);
                    if (frontLength >=
                        request.config.minPlotFrontageMeters - 1.0e-4) {
                        SettlementStreetFront front = templateFront;
                        front.id = runSubject;
                        front.startArcMeters = arcs[i];
                        front.endArcMeters = arcs[j];
                        front.availableFrontageLengthMeters = frontLength;
                        front.startPoint = sideSamples[i].point;
                        front.endPoint = sideSamples[j].point;
                        const std::size_t mid = (i + j) / 2;
                        front.tangent = sideSamples[mid].tangent;
                        front.outward = sideSamples[mid].outward;
                        front.roadWidthMeters = sideSamples[mid].width;
                        front.shoulderWidthMeters = sideSamples[mid].shoulder;
                        front.roadClearanceMeters =
                            sideSamples[mid].clearance;
                        for (std::size_t k = i; k <= j; ++k) {
                            front.sampleArcMeters.push_back(arcs[k]);
                            front.sampleFrontPoints.push_back(
                                sideSamples[k].point);
                            front.sampleTangents.push_back(
                                sideSamples[k].tangent);
                            front.sampleOutwards.push_back(
                                sideSamples[k].outward);
                            front.sampleWidths.push_back(
                                sideSamples[k].width);
                            front.sampleShoulders.push_back(
                                sideSamples[k].shoulder);
                            front.sampleClearances.push_back(
                                sideSamples[k].clearance);
                        }
                        result.streetFronts.push_back(std::move(front));
                    } else {
                        result.diagnostics.push_back(
                            SettlementLayoutDiagnostic::warning(
                                "frontage-too-short", runSubject,
                                "usable road frontage " +
                                    std::to_string(frontLength) +
                                    " m is shorter than "
                                    "minPlotFrontageMeters"));
                    }
                    ++runIndex;
                    i = j + 1;
                }
            }
        }
    }
    if (result.streetFronts.empty()) {
        result.diagnostics.push_back(SettlementLayoutDiagnostic::warning(
            "no-usable-street-fronts", request.area.id,
            "no usable road-side frontage was found inside the settlement "
            "area (no fake roads or frontages were created)"));
    }

    std::vector<SettlementBlock> blocks;
    std::vector<std::vector<std::size_t>> blockFronts;
    if (!explicitBlocks.empty()) {
        blocks = explicitBlocks;
        blockFronts.resize(blocks.size());
        for (std::size_t bi = 0; bi < blocks.size(); ++bi) {
            for (std::size_t fi = 0; fi < result.streetFronts.size(); ++fi)
                blockFronts[bi].push_back(fi);
        }
    } else if (networkPtr) {
        for (std::size_t fi = 0; fi < result.streetFronts.size(); ++fi) {
            const SettlementStreetFront& front = result.streetFronts[fi];
            if (front.sampleFrontPoints.empty()) continue;
            std::vector<glm::dvec2> frontPts;
            std::vector<glm::dvec2> frontBoundaryPts;
            std::vector<glm::dvec2> backPts;
            const double frontMargin = std::min(
                0.25, std::max(0.05,
                               request.config.roadShoulderClearanceMeters *
                                   0.5));
            double minAvailable = std::numeric_limits<double>::max();
            for (std::size_t k = 0; k < front.sampleFrontPoints.size(); ++k) {
                const glm::dvec2 p = front.sampleFrontPoints[k];
                const glm::dvec2& o = front.sampleOutwards[k];
                double available = request.config.blockDepthMeters;
                if (SettlementArea::pointInPolygon(
                        request.area.boundary, p, true,
                        request.config.boundaryToleranceMeters)) {
                    available =
                        std::min(available,
                                 rayPolygonExitDistance(
                                     request.area.boundary, p, o,
                                     request.config.blockDepthMeters));
                } else {
                    available = 0.0;
                }
                available = std::max(0.0, available - 0.05);
                minAvailable = std::min(minAvailable, available);
                frontPts.push_back(p);
                frontBoundaryPts.push_back(p - o * frontMargin);
                backPts.push_back(p + o * available);
            }
            std::vector<glm::dvec2> boundary = frontBoundaryPts;
            for (auto it = backPts.rbegin(); it != backPts.rend(); ++it)
                boundary.push_back(*it);
            std::vector<glm::dvec2> cleaned;
            for (const glm::dvec2& p : boundary) {
                if (cleaned.empty() ||
                    glm::length(p - cleaned.back()) > 1.0e-6)
                    cleaned.push_back(p);
            }
            if (cleaned.size() > 2 &&
                glm::length(cleaned.front() - cleaned.back()) <= 1.0e-6)
                cleaned.pop_back();
            std::string boundaryError;
            if (!SettlementArea::polygonIsSimple(cleaned, &boundaryError) ||
                !(polygonAreaAbs(cleaned) > 1.0e-4)) {
                if (minAvailable > 0.25) {
                    std::vector<glm::dvec2> fallback = frontBoundaryPts;
                    for (std::size_t k = 0; k < frontPts.size(); ++k) {
                        const std::size_t li = frontPts.size() - 1 - k;
                        fallback.push_back(frontPts[li] +
                                           front.sampleOutwards[li] *
                                               minAvailable);
                    }
                    if (SettlementArea::polygonIsSimple(fallback, nullptr) &&
                        polygonAreaAbs(fallback) > 1.0e-4)
                        cleaned = std::move(fallback);
                    else
                        cleaned.clear();
                } else {
                    cleaned.clear();
                }
                if (cleaned.empty()) {
                    result.diagnostics.push_back(
                        SettlementLayoutDiagnostic::warning(
                            "auto-block-boundary-skipped", front.id,
                            "automatic roadside block boundary could not be "
                            "formed inside the settlement area (" +
                                boundaryError + ")"));
                    continue;
                }
            }
            SettlementBlock block;
            block.id = "block/" + request.area.id + "/auto-" +
                       std::to_string(fi);
            block.areaId = request.area.id;
            block.boundary = std::move(cleaned);
            block.openEnded = true;
            block.seed = BuildingSeedSubstream::derive(
                request.area.seed, "block/" + block.id);
            block.boundsMin = block.boundary.front();
            block.boundsMax = block.boundary.front();
            for (const glm::dvec2& p : block.boundary) {
                block.boundsMin = glm::min(block.boundsMin, p);
                block.boundsMax = glm::max(block.boundsMax, p);
            }
            block.areaSquareMeters = polygonAreaAbs(block.boundary);
            block.unallocatedAreaSquareMeters = block.areaSquareMeters;
            const std::size_t bi = blocks.size();
            blocks.push_back(std::move(block));
            blockFronts.emplace_back();
            blockFronts[bi].push_back(fi);
        }
    }

    std::size_t globalPlotOrdinal = 0;
    for (std::size_t bi = 0; bi < blocks.size(); ++bi) {
        SettlementBlock& block = blocks[bi];
        std::size_t blockPlotAttempt = 0;
        double blockPlotArea = 0.0;
        double blockAvailableFront = 0.0;
        double blockAllocatedFront = 0.0;
        for (std::size_t frontIndex : blockFronts[bi]) {
            if (frontIndex >= result.streetFronts.size() || !networkPtr)
                continue;
            const SettlementStreetFront& front =
                result.streetFronts[frontIndex];
            const LinearFeatureNetwork& network = *networkPtr;
            if (front.sampleArcMeters.empty()) continue;
            std::vector<bool> usable(front.sampleArcMeters.size(), false);
            for (std::size_t k = 0; k < front.sampleArcMeters.size(); ++k) {
                const glm::dvec2& p = front.sampleFrontPoints[k];
                const glm::dvec2& o = front.sampleOutwards[k];
                const double probeDepth = std::min(
                    1.0, std::max(0.25,
                                  request.config.minPlotDepthMeters * 0.25));
                usable[k] =
                    SettlementArea::pointInPolygon(
                        block.boundary, p, true,
                        request.config.boundaryToleranceMeters) &&
                    SettlementArea::pointInPolygon(
                        block.boundary, p + o * probeDepth, false,
                        request.config.boundaryToleranceMeters);
            }
            std::size_t k = 0;
            bool frontUsed = false;
            while (k < usable.size()) {
                if (!usable[k]) {
                    ++k;
                    continue;
                }
                std::size_t end = k;
                while (end + 1 < usable.size() && usable[end + 1]) ++end;
                const double runStartArc = front.sampleArcMeters[k];
                const double runEndArc = front.sampleArcMeters[end];
                const double runLength = frontLineLength(
                    network, front, request.config, runStartArc, runEndArc);
                blockAvailableFront += runLength;
                if (runLength <
                    request.config.minPlotFrontageMeters - 1.0e-4) {
                    block.diagnostics.push_back(
                        SettlementLayoutDiagnostic::warning(
                            "frontage-too-short", block.id + "/" + front.id,
                            "usable block frontage " +
                                std::to_string(runLength) +
                                " m is shorter than minPlotFrontageMeters"));
                    k = end + 1;
                    continue;
                }
                if (!frontUsed) {
                    block.streetFrontRefs.push_back(front.id);
                    frontUsed = true;
                }
                double sCur = runStartArc;
                double remaining = runLength;
                while (remaining >=
                       request.config.minPlotFrontageMeters - 1.0e-4) {
                    const std::size_t attempt = blockPlotAttempt++;
                    const std::string plotId =
                        block.id + "/plot-" + paddedIndex(attempt);
                    const uint64_t plotSeed = BuildingSeedSubstream::derive(
                        request.area.seed, "plot/" + plotId);
                    ArchitecturalVariation frontVariation =
                        BuildingSeedSubstream::variation(
                            request.area.seed,
                            "plot/" + plotId + "/frontage");
                    double width =
                        request.config.plotFrontageIrregularity > 0.0
                            ? static_cast<double>(frontVariation.range(
                                  static_cast<float>(
                                      request.config.targetPlotFrontageMeters *
                                      (1.0 -
                                       request.config
                                           .plotFrontageIrregularity)),
                                  static_cast<float>(
                                      request.config.targetPlotFrontageMeters *
                                      (1.0 +
                                       request.config
                                           .plotFrontageIrregularity))))
                            : request.config.targetPlotFrontageMeters;
                    width = std::clamp(width,
                                       request.config.minPlotFrontageMeters,
                                       request.config.maxPlotFrontageMeters);
                    if (remaining <=
                            request.config.maxPlotFrontageMeters + 1.0e-4 &&
                        remaining >=
                            request.config.minPlotFrontageMeters - 1.0e-4) {
                        width = remaining;
                    } else if (remaining - width <
                               request.config.minPlotFrontageMeters -
                                   1.0e-4) {
                        const double leaveMin =
                            remaining -
                            request.config.minPlotFrontageMeters;
                        if (leaveMin >=
                                request.config.minPlotFrontageMeters -
                                    1.0e-4 &&
                            leaveMin <=
                                request.config.maxPlotFrontageMeters + 1.0e-4)
                            width = leaveMin;
                        else if (remaining <=
                                 request.config.maxPlotFrontageMeters + 1.0e-4)
                            width = remaining;
                        else if (leaveMin >
                                 request.config.maxPlotFrontageMeters)
                            width = request.config.maxPlotFrontageMeters;
                        else
                            width = std::max(
                                request.config.minPlotFrontageMeters,
                                remaining - request.config.minPlotFrontageMeters);
                    }
                    width = std::clamp(width,
                                       request.config.minPlotFrontageMeters,
                                       request.config.maxPlotFrontageMeters);
                    const bool lastPlot = width >= remaining - 1.0e-4;
                    const double sNext =
                        lastPlot ? runEndArc
                                 : frontArcForLength(
                                       network, front, request.config, sCur,
                                       runEndArc, width);
                    if (!(sNext > sCur + 1.0e-6)) break;
                    PlotBuildOutcome built = buildPlot(
                        request, front, network, block, plotId, plotSeed,
                        sCur, sNext, result.plots);
                    if (built.accepted) {
                        SettlementPlot& plot = built.plot;
                        for (const SettlementLayoutDiagnostic& diagnostic :
                             plot.diagnostics) {
                            bool duplicate = false;
                            for (const SettlementLayoutDiagnostic& existing :
                                 result.diagnostics) {
                                if (existing.code == diagnostic.code &&
                                    existing.subject == diagnostic.subject)
                                    duplicate = true;
                            }
                            if (!duplicate)
                                result.diagnostics.push_back(diagnostic);
                        }
                        if (plot.terrainSuitability.usable()) {
                            const SettlementTypologyChoice* choice =
                                selectTypologyChoice(
                                    request.config, request.area.seed,
                                    request.area.id, globalPlotOrdinal);
                            if (choice) {
                                const std::string siteId = plot.id + "/site";
                                BuildingSite site;
                                const FrontPoint midPoint =
                                    evaluateFrontPoint(
                                        network, front,
                                        0.5 * (sCur + sNext),
                                        request.config
                                            .roadShoulderClearanceMeters);
                                buildBuildingSite(
                                    request, front, network, plot, midPoint,
                                    siteId, *choice, registry, resolver,
                                    result.sites, site, result);
                                if (!site.hasPlacement &&
                                    !site.diagnostics.empty() &&
                                    site.diagnostics.front().isError()) {
                                    result.diagnostics.push_back(
                                        site.diagnostics.front());
                                }
                                if (site.hasPlacement)
                                    plot.assignedSiteId = site.id;
                                result.sites.push_back(std::move(site));
                            }
                        }
                        result.plots.push_back(std::move(plot));
                        block.plotIds.push_back(plotId);
                        blockPlotArea += result.plots.back().areaSquareMeters;
                        blockAllocatedFront +=
                            result.plots.back().frontageLengthMeters;
                        ++globalPlotOrdinal;
                    } else if (!built.rejectCode.empty()) {
                        const std::string subject =
                            block.id + "/plot-" + paddedIndex(attempt);
                        const SettlementLayoutDiagnostic diagnostic =
                            SettlementLayoutDiagnostic::error(
                                built.rejectCode, subject,
                                built.rejectMessage);
                        block.diagnostics.push_back(diagnostic);
                        result.diagnostics.push_back(diagnostic);
                    }
                    sCur = sNext;
                    remaining = frontLineLength(network, front,
                                                request.config, sCur,
                                                runEndArc);
                    if (lastPlot) break;
                }
                k = end + 1;
            }
        }
        block.unallocatedFrontageMeters =
            std::max(0.0, blockAvailableFront - blockAllocatedFront);
        block.unallocatedAreaSquareMeters =
            std::max(0.0, block.areaSquareMeters - blockPlotArea);
        result.unallocatedFrontageMeters += block.unallocatedFrontageMeters;
        result.unallocatedBlockAreaSquareMeters +=
            block.unallocatedAreaSquareMeters;
    }
    result.blocks = std::move(blocks);

    result.plotCount = result.plots.size();
    result.siteCount = result.sites.size();
    result.acceptedSiteCount = 0;
    result.rejectedSiteCount = 0;
    std::vector<BuildingPlacement> placements;
    for (const BuildingSite& site : result.sites) {
        if (site.hasPlacement) {
            ++result.acceptedSiteCount;
            placements.push_back(site.placement);
            for (const SettlementLayoutDiagnostic& diagnostic :
                 site.diagnostics) {
                if (diagnostic.isWarning()) {
                    bool duplicate = false;
                    for (const SettlementLayoutDiagnostic& existing :
                         result.diagnostics) {
                        if (existing.code == diagnostic.code &&
                            existing.subject == diagnostic.subject)
                            duplicate = true;
                    }
                    if (!duplicate) result.diagnostics.push_back(diagnostic);
                }
            }
        } else {
            ++result.rejectedSiteCount;
        }
    }
    result.buildingCount = result.acceptedSiteCount;

    std::vector<SettlementLayoutDiagnostic> partitionDiagnostics;
    BuildingMultiRootStampResult preflight;
    const bool partitionOk = SettlementRootPartitioner::partition(
        placements, request.area.id, request.config, request.rootBudget,
        result.rootGroups, partitionDiagnostics, &preflight);
    result.rootPreflight = preflight;
    result.rootPreflightSucceeded =
        partitionOk && preflight.preflightSucceeded;
    for (const SettlementLayoutDiagnostic& diagnostic :
         partitionDiagnostics)
        result.diagnostics.push_back(diagnostic);
    if (!result.rootGroups.empty()) {
        std::map<std::string, std::pair<std::string, std::string>> targets;
        for (const BuildingRootGroup& group : result.rootGroups) {
            for (const BuildingPlacement& placement : group.placements)
                targets[placement.siteId] = {group.rootId, group.layerId};
        }
        for (BuildingSite& site : result.sites) {
            if (!site.hasPlacement) continue;
            auto it = targets.find(site.id);
            if (it != targets.end()) {
                site.placement.targetRootId = it->second.first;
                site.placement.targetLayerId = it->second.second;
            }
        }
    }
    result.success = true;
    return result;
}
