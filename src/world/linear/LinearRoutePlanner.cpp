#include "src/world/linear/LinearRoutePlanner.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <vector>

namespace {

constexpr EnvironmentProperty kRouteMask =
    EnvironmentProperty::Elevation | EnvironmentProperty::Slope |
    EnvironmentProperty::Orientation | EnvironmentProperty::Curvature |
    EnvironmentProperty::RidgeValley | EnvironmentProperty::GeologicalClass |
    EnvironmentProperty::RockExposure | EnvironmentProperty::RockHardness |
    EnvironmentProperty::FormationClass |
    EnvironmentProperty::FormationStructure | EnvironmentProperty::Moisture |
    EnvironmentProperty::FlowDirection |
    EnvironmentProperty::FlowAccumulation |
    EnvironmentProperty::Watershed | EnvironmentProperty::ChannelPotential |
    EnvironmentProperty::WaterProximity |
    EnvironmentProperty::HydrologyMoisture |
    EnvironmentProperty::FloodWetland |
    EnvironmentProperty::ErosionPotential;

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

float smoothstep(float edge0, float edge1, float value) {
    if (!(edge1 > edge0 + 1.0e-8f)) return value >= edge1 ? 1.0f : 0.0f;
    const float t = clamp01((value - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

float cellNoise(int ix, int iz, std::uint32_t seed) {
    const std::uint64_t key =
        (static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) << 32) |
        static_cast<std::uint64_t>(static_cast<std::uint32_t>(iz));
    const std::uint64_t h = mix64(key ^ static_cast<std::uint64_t>(seed));
    return static_cast<float>((h >> 40) & 0xffffffu) / 16777216.0f;
}

float geologicalClassCost(GeologicalClass value) {
    switch (value) {
        case GeologicalClass::ExposedRock: return 0.85f;
        case GeologicalClass::Sedimentary: return 0.38f;
        case GeologicalClass::Soil: return 0.08f;
        case GeologicalClass::Sand: return 0.25f;
        case GeologicalClass::Gravel: return 0.20f;
        case GeologicalClass::AlluvialDeposit: return 0.04f;
        case GeologicalClass::Count:
        case GeologicalClass::Unknown:
        default: return 0.30f;
    }
}

float formationClassCost(GeologicalFormationClass value) {
    switch (value) {
        case GeologicalFormationClass::Lowland: return 0.05f;
        case GeologicalFormationClass::Basin: return 0.04f;
        case GeologicalFormationClass::MountainRange: return 0.72f;
        case GeologicalFormationClass::RidgeBelt: return 0.68f;
        case GeologicalFormationClass::Escarpment: return 0.58f;
        case GeologicalFormationClass::Valley: return 0.0f;
        case GeologicalFormationClass::StrataBench: return 0.28f;
        case GeologicalFormationClass::Unknown: return 0.20f;
        case GeologicalFormationClass::Count:
        default: return 0.20f;
    }
}

float lineDistance(const glm::vec2& p, const glm::vec2& a,
                   const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const float lenSq = glm::dot(ab, ab);
    if (!(lenSq > 1.0e-10f)) return glm::length(p - a);
    const float t = std::clamp(glm::dot(p - a, ab) / lenSq, 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

void simplifyRdp(const std::vector<glm::vec2>& points, std::size_t begin,
                 std::size_t end, float tolerance,
                 std::vector<glm::vec2>& out) {
    if (begin >= end) return;
    if (begin + 1 >= end) {
        out.push_back(points[end]);
        return;
    }
    float maxDistance = 0.0f;
    std::size_t split = begin + 1;
    for (std::size_t i = begin + 1; i < end; ++i) {
        const float d = lineDistance(points[i], points[begin], points[end]);
        if (d > maxDistance) {
            maxDistance = d;
            split = i;
        }
    }
    if (maxDistance > tolerance) {
        simplifyRdp(points, begin, split, tolerance, out);
        simplifyRdp(points, split, end, tolerance, out);
    } else {
        out.push_back(points[end]);
    }
}

} // namespace

bool LinearRoutePlanner::evaluateCell(const EnvironmentalField& field,
                                      float x, float z,
                                      const LinearRouteRequest& rawRequest,
                                      LinearRouteCellSample& out) {
    out = LinearRouteCellSample{};
    if (!field.valid() || !std::isfinite(x) || !std::isfinite(z))
        return false;
    LinearRouteRequest request = rawRequest;
    request.sanitize();
    if (request.type == LinearFeatureType::Count) return false;
    EnvironmentFieldSample sample;
    if (!field.sample(x, z, kRouteMask, sample)) return false;

    out.valid = true;
    out.elevation = sample.elevationMeters;
    out.slope = sample.slope;
    out.curvature = sample.curvaturePerMeter;
    out.rockExposure = sample.rockExposure;
    out.ridgeScore = sample.ridgeScore;
    out.valleyScore = sample.valleyScore;
    out.moisture = sample.moisture;
    out.formationInfluence =
        sample.geologicalFormation.formationInfluence;
    out.hydrologyAvailable = sample.hydrologyAvailable;
    if (sample.hydrologyAvailable) {
        out.channelMember = sample.hydrology.channelMember;
        out.lake = sample.hydrology.lake;
        out.flowAccumulation = sample.hydrology.flowAccumulation;
        out.waterProximity = sample.hydrology.waterProximity;
        out.wetlandSuitability = sample.hydrology.wetlandSuitability;
        out.floodSusceptibility = sample.hydrology.floodSusceptibility;
    }
    out.slopeBlocked = sample.slope > request.hardMaxSlope;
    out.waterBlocked =
        sample.elevationMeters <=
        field.waterLevelMeters() + request.hardMinElevationAboveWater;
    out.hardBlocked = out.slopeBlocked || out.waterBlocked;

    const float formationEnabledBonus =
        field.geologicalFormationEnabled() ? 1.0f : 0.0f;
    const float curvatureNorm =
        clamp01(std::fabs(sample.curvaturePerMeter) * 250.0f);
    float cost = 1.0f;
    cost += request.slopeWeight * sample.slope * sample.slope * 4.0f;
    cost += request.curvatureWeight * curvatureNorm;
    cost += request.ridgeWeight * sample.ridgeScore;
    cost -= request.valleyBonus * sample.valleyScore;
    cost += request.rockExposureWeight * sample.rockExposure;
    cost += request.geologyWeight *
            (geologicalClassCost(sample.geologicalClass) +
             0.7f * formationEnabledBonus *
                 formationClassCost(sample.geologicalFormation.formation));
    cost += request.moistureWeight *
            smoothstep(0.55f, 0.92f, sample.moisture);
    cost += 0.30f * clamp01(sample.rockHardness * 0.5f);
    if (sample.hydrologyAvailable) {
        cost += request.wetlandWeight * sample.hydrology.wetlandSuitability;
        cost += request.floodWeight * sample.hydrology.floodSusceptibility;
        cost += request.waterProximityWeight * sample.hydrology.waterProximity;
        if (sample.hydrology.channelMember || sample.hydrology.lake) {
            cost += request.channelCrossingWeight;
        }
    }
    out.cost = std::max(cost, 0.10f);
    return std::isfinite(out.cost);
}

LinearRouteResult LinearRoutePlanner::plan(
    const EnvironmentalField& field, const LinearRouteRequest& rawRequest) {
    LinearRouteRequest request = rawRequest;
    request.sanitize();
    LinearRouteResult result;
    result.start = request.start;
    result.end = request.end;
    if (!field.valid() || !std::isfinite(request.start.x) ||
        !std::isfinite(request.start.y) || !std::isfinite(request.end.x) ||
        !std::isfinite(request.end.y)) {
        result.hardConstraintViolation = true;
        return result;
    }
    if (glm::distance(request.start, request.end) <
        std::max(request.gridStepMeters * 0.25f, 1.0f)) {
        result.success = true;
        result.controlPoints = {request.start, request.end};
        result.pathPoints = result.controlPoints;
        return result;
    }

    const BoundingBox bounds = field.bounds();
    const glm::vec3 boundsMin = bounds.getMin();
    const glm::vec3 boundsMax = bounds.getMax();
    const float step = request.gridStepMeters;
    const float pad = std::max(request.searchPaddingMeters,
                               step * 4.0f);
    const float minX = std::max(boundsMin.x,
        std::min({request.start.x, request.end.x}) - pad);
    const float maxX = std::min(boundsMax.x,
        std::max({request.start.x, request.end.x}) + pad);
    const float minZ = std::max(boundsMin.z,
        std::min({request.start.y, request.end.y}) - pad);
    const float maxZ = std::min(boundsMax.z,
        std::max({request.start.y, request.end.y}) + pad);
    if (!(maxX > minX) || !(maxZ > minZ)) {
        result.hardConstraintViolation = true;
        return result;
    }
    const int nx = std::clamp(
        static_cast<int>(std::ceil((maxX - minX) / step)), 2, 256);
    const int nz = std::clamp(
        static_cast<int>(std::ceil((maxZ - minZ) / step)), 2, 256);
    auto cellCenter = [&](int ix, int iz) {
        return glm::vec2(minX + (static_cast<float>(ix) + 0.5f) * step,
                         minZ + (static_cast<float>(iz) + 0.5f) * step);
    };
    const auto cellOf = [&](const glm::vec2& p) {
        return glm::ivec2(
            std::clamp(static_cast<int>(std::floor((p.x - minX) / step)),
                       0, nx - 1),
            std::clamp(static_cast<int>(std::floor((p.y - minZ) / step)),
                       0, nz - 1));
    };
    const glm::ivec2 startCell = cellOf(request.start);
    const glm::ivec2 endCell = cellOf(request.end);
    const int cellCount = nx * nz;
    auto indexOf = [&](int ix, int iz) { return iz * nx + ix; };
    auto xyOf = [&](int index) {
        return glm::ivec2(index % nx, index / nx);
    };

    std::vector<LinearRouteCellSample> samples(
        static_cast<std::size_t>(cellCount));
    std::vector<std::uint8_t> evaluated(
        static_cast<std::size_t>(cellCount), 0u);
    auto sampleAt = [&](int ix, int iz) -> const LinearRouteCellSample& {
        const int index = indexOf(ix, iz);
        if (!evaluated[static_cast<std::size_t>(index)]) {
            const glm::vec2 p = cellCenter(ix, iz);
            evaluateCell(field, p.x, p.y, request,
                         samples[static_cast<std::size_t>(index)]);
            evaluated[static_cast<std::size_t>(index)] = 1u;
        }
        return samples[static_cast<std::size_t>(index)];
    };
    // Endpoints are hard-validated at their exact positions as well.
    LinearRouteCellSample startSample, endSample;
    evaluateCell(field, request.start.x, request.start.y, request, startSample);
    evaluateCell(field, request.end.x, request.end.y, request, endSample);
    if (!startSample.valid || !endSample.valid ||
        startSample.hardBlocked || endSample.hardBlocked) {
        result.hardConstraintViolation = true;
        return result;
    }

    const int startIndex = indexOf(startCell.x, startCell.y);
    const int endIndex = indexOf(endCell.x, endCell.y);
    const float inf = std::numeric_limits<float>::max();
    std::vector<float> gScore(static_cast<std::size_t>(cellCount), inf);
    std::vector<int> parent(static_cast<std::size_t>(cellCount), -1);
    std::vector<std::uint8_t> closed(
        static_cast<std::size_t>(cellCount), 0u);
    using QueueNode = std::pair<float, int>;
    struct Greater {
        bool operator()(const QueueNode& a, const QueueNode& b) const {
            if (a.first != b.first) return a.first > b.first;
            return a.second > b.second;
        }
    };
    std::priority_queue<QueueNode, std::vector<QueueNode>, Greater> open;
    auto heuristic = [&](int ix, int iz) {
        const glm::vec2 p = cellCenter(ix, iz);
        const float remaining =
            glm::distance(p, cellCenter(endCell.x, endCell.y));
        return 0.30f * remaining / std::max(step, 1.0f);
    };
    auto pushOpen = [&](int ix, int iz, float g) {
        const int index = indexOf(ix, iz);
        const float f = g + heuristic(ix, iz);
        open.push({f, index});
    };

    gScore[static_cast<std::size_t>(startIndex)] = 0.0f;
    pushOpen(startCell.x, startCell.y, 0.0f);
    static constexpr int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int kDz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    const glm::vec2 lineA = request.start;
    const glm::vec2 lineB = request.end;
    const float lineLength = std::max(glm::distance(lineA, lineB), 1.0f);
    bool found = false;

    while (!open.empty()) {
        const QueueNode top = open.top();
        open.pop();
        const int current = top.second;
        if (closed[static_cast<std::size_t>(current)]) continue;
        closed[static_cast<std::size_t>(current)] = 1u;
        ++result.expandedNodes;
        if (current == endIndex) {
            found = true;
            break;
        }
        const glm::ivec2 cell = xyOf(current);
        const glm::vec2 center = cellCenter(cell.x, cell.y);
        const LinearRouteCellSample& currentSample =
            sampleAt(cell.x, cell.y);
        for (int dir = 0; dir < 8; ++dir) {
            const int nxCell = cell.x + kDx[dir];
            const int nzCell = cell.y + kDz[dir];
            if (nxCell < 0 || nzCell < 0 || nxCell >= nx || nzCell >= nz)
                continue;
            const int neighborIndex = indexOf(nxCell, nzCell);
            if (closed[static_cast<std::size_t>(neighborIndex)]) continue;
            const LinearRouteCellSample& neighborSample =
                sampleAt(nxCell, nzCell);
            if (!neighborSample.valid) continue;
            if (neighborSample.hardBlocked && neighborIndex != endIndex)
                continue;
            // Diagonal moves may not squeeze between two blocked orthogonals.
            if (dir >= 4) {
                const LinearRouteCellSample& sideA =
                    sampleAt(cell.x + kDx[dir], cell.y);
                const LinearRouteCellSample& sideB =
                    sampleAt(cell.x, cell.y + kDz[dir]);
                if (!sideA.valid || !sideB.valid) continue;
                if ((sideA.hardBlocked &&
                     indexOf(cell.x + kDx[dir], cell.y) != endIndex) ||
                    (sideB.hardBlocked &&
                     indexOf(cell.x, cell.y + kDz[dir]) != endIndex)) {
                    continue;
                }
            }
            const glm::vec2 neighborCenter = cellCenter(nxCell, nzCell);
            const float horizontal =
                glm::distance(center, neighborCenter);
            const float elevationDelta =
                neighborSample.elevation - currentSample.elevation;
            const float grade = std::fabs(elevationDelta) /
                                std::max(horizontal, 1.0e-3f);
            if (grade > request.hardMaxGrade) continue;
            const float diagonalFactor =
                (dir >= 4 ? 1.41421356237f : 1.0f);
            const float corridor =
                lineDistance(neighborCenter, lineA, lineB) / lineLength;
            float edgeCost = neighborSample.cost * diagonalFactor;
            edgeCost += request.elevationWeight * grade * grade * 8.0f;
            edgeCost += request.corridorWeight * corridor * 4.0f;
            edgeCost += 0.02f * cellNoise(nxCell, nzCell, request.seed);
            const float tentative = gScore[static_cast<std::size_t>(current)] +
                                    std::max(edgeCost, 0.05f);
            if (tentative < gScore[static_cast<std::size_t>(neighborIndex)]) {
                gScore[static_cast<std::size_t>(neighborIndex)] = tentative;
                parent[static_cast<std::size_t>(neighborIndex)] = current;
                pushOpen(nxCell, nzCell, tentative);
            }
        }
    }
    if (!found) {
        result.hardConstraintViolation = true;
        return result;
    }

    std::vector<int> cellPath;
    for (int at = endIndex; at >= 0; at = parent[static_cast<std::size_t>(at)]) {
        cellPath.push_back(at);
        if (at == startIndex) break;
    }
    if (cellPath.empty() || cellPath.back() != startIndex) {
        result.hardConstraintViolation = true;
        return result;
    }
    std::reverse(cellPath.begin(), cellPath.end());
    result.pathPoints.reserve(cellPath.size() + 2);
    result.pathPoints.push_back(request.start);
    for (int index : cellPath) {
        const glm::ivec2 cell = xyOf(index);
        const glm::vec2 p = cellCenter(cell.x, cell.y);
        if (glm::distance(p, result.pathPoints.back()) > 1.0e-3f)
            result.pathPoints.push_back(p);
    }
    if (glm::distance(request.end, result.pathPoints.back()) > 1.0e-3f)
        result.pathPoints.push_back(request.end);
    else
        result.pathPoints.back() = request.end;

    // Simplify raw grid path into editable spline control points.
    std::vector<glm::vec2> simplified;
    simplified.push_back(result.pathPoints.front());
    const float tolerance = std::max(
        request.simplifyToleranceMeters, step * 0.35f);
    simplifyRdp(result.pathPoints, 0, result.pathPoints.size() - 1,
                tolerance, simplified);
    if (simplified.size() > 64) {
        std::vector<glm::vec2> reduced;
        const std::size_t desired = 64;
        for (std::size_t i = 0; i < desired; ++i) {
            const std::size_t index = std::min(
                simplified.size() - 1,
                (i * (simplified.size() - 1)) / (desired - 1));
            if (reduced.empty() ||
                glm::distance(reduced.back(), simplified[index]) > 1.0e-3f)
                reduced.push_back(simplified[index]);
        }
        simplified.swap(reduced);
    }
    for (int pass = 0; pass < request.smoothingPasses; ++pass) {
        if (simplified.size() < 3) break;
        std::vector<glm::vec2> smoothed = simplified;
        for (std::size_t i = 1; i + 1 < simplified.size(); ++i) {
            smoothed[i] = 0.25f * simplified[i - 1] +
                          0.5f * simplified[i] +
                          0.25f * simplified[i + 1];
        }
        smoothed.front() = request.start;
        smoothed.back() = request.end;
        simplified.swap(smoothed);
    }
    // Remove near-duplicate consecutive control points.
    result.controlPoints.reserve(simplified.size());
    for (const glm::vec2& p : simplified) {
        if (result.controlPoints.empty() ||
            glm::distance(p, result.controlPoints.back()) > 0.25f) {
            result.controlPoints.push_back(p);
        }
    }
    if (result.controlPoints.size() < 2) {
        result.controlPoints = {request.start, request.end};
    }
    result.success = true;
    result.cost = gScore[static_cast<std::size_t>(endIndex)];
    return result;
}

std::vector<LinearFeature> LinearRoutePlanner::resolveRequests(
    const EnvironmentalField& field, const LinearFeatureConfig& rawConfig,
    const std::vector<LinearFeature>& existingFeatures) {
    LinearFeatureConfig config = rawConfig;
    config.sanitize();
    std::vector<LinearFeature> out = existingFeatures;
    if (config.routeRequests.empty()) return out;
    for (const LinearRouteRequest& request : config.routeRequests) {
        const LinearRouteResult result = plan(field, request);
        if (!result.success || result.controlPoints.size() < 2) continue;
        LinearFeature feature;
        feature.id = request.id;
        feature.name = request.name;
        feature.type = request.type;
        feature.style = defaultLinearFeatureStyle(request.type);
        feature.generated = true;
        for (const glm::vec2& point : result.controlPoints) {
            LinearFeatureControlPoint control;
            control.position = glm::vec3(point.x, 0.0f, point.y);
            feature.controlPoints.push_back(control);
        }
        feature.sanitize();
        out.push_back(std::move(feature));
    }
    return out;
}
