#include "src/world/planetary/EarthRefinementPlanner.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/planetary/EarthLodPolicy.hpp"

namespace {

constexpr double kEarthRadius = 6371000.0;

glm::dvec3 normalizedOrFallback(const glm::dvec3& value,
                                const glm::dvec3& fallback) {
    const double len = glm::length(value);
    if (!std::isfinite(len) || len < 1.0e-12) return fallback;
    return value / len;
}

glm::vec3 directionToFloat(const glm::dvec3& dir) {
    return glm::vec3(static_cast<float>(dir.x), static_cast<float>(dir.y),
                     static_cast<float>(dir.z));
}

glm::dvec3 tangentForDirection(const glm::dvec3& dir) {
    const glm::dvec3 reference = std::fabs(dir.y) < 0.9
        ? glm::dvec3(0.0, 1.0, 0.0)
        : glm::dvec3(1.0, 0.0, 0.0);
    return normalizedOrFallback(glm::cross(dir, reference),
                                glm::dvec3(1.0, 0.0, 0.0));
}

EarthRefinementRegion makeRegion(const EarthLodPlan& plan,
                                 EarthRefinementPriority priority,
                                 const glm::dvec3& direction,
                                 const EarthTerrainSdf& terrain,
                                 float cellSizeMeters, float radiusMeters,
                                 double altitudeMeters) {
    EarthRefinementRegion region;
    region.priority = priority;
    region.tier = plan.tier;
    region.direction = directionToFloat(normalizedOrFallback(
        direction, glm::dvec3(0.0, 0.0, 1.0)));
    region.centerPlanetFixed =
        terrain.surfacePointAtDirection(region.direction);
    region.regionRadiusMeters = radiusMeters;
    region.targetCellSizeMeters = cellSizeMeters;
    region.altitudeMeters = altitudeMeters;
    const double focal = std::max(plan.focalLengthPixels, 1.0);
    const double distance = std::max(altitudeMeters, 1.0e-3);
    region.projectedErrorPixels =
        static_cast<double>(cellSizeMeters) * focal /
        (distance + static_cast<double>(cellSizeMeters));
    // Strict priority order dominates; within a priority higher projected
    // error (more visible detail needed) comes first.
    const double priorityBase =
        static_cast<double>(4 - static_cast<int>(priority)) * 1.0e9;
    region.score = priorityBase + region.projectedErrorPixels;
    return region;
}

} // namespace

const char* EarthRefinementPlanner::priorityName(
    EarthRefinementPriority priority) {
    return earthRefinementPriorityName(priority);
}

EarthLodPlan EarthRefinementPlanner::evaluateCameraPlan(
    const glm::dvec3& cameraPlanetFixed, const EarthTerrainSdf& terrain,
    const EarthLodSettings& settings, bool hasPreviousTier,
    EarthLodTier previousTier) {
    const double len = glm::length(cameraPlanetFixed);
    const glm::dvec3 dir = normalizedOrFallback(
        cameraPlanetFixed, glm::dvec3(0.0, 0.0, 1.0));
    const glm::vec3 dirF = directionToFloat(dir);
    const double surfaceRadius =
        static_cast<double>(terrain.surfaceRadiusAtDirection(dirF));
    const double altitude = std::isfinite(len)
        ? std::max(0.0, len - surfaceRadius)
        : 0.0;
    const glm::vec3 cameraLocal = directionToFloat(cameraPlanetFixed);
    EarthLodPlan plan = EarthLodPolicy::evaluate(
        cameraLocal, altitude, settings, hasPreviousTier, previousTier);
    plan.altitudeMeters = altitude;
    plan.regionCenter = terrain.surfacePointAtDirection(dirF);
    return plan;
}

std::vector<EarthRefinementRegion> EarthRefinementPlanner::buildRegions(
    const Request& request, const EarthTerrainSdf& terrain,
    const EarthLodSettings& settings, bool hasPreviousTier,
    EarthLodTier previousTier) {
    EarthLodSettings s = settings;
    if (!s.isValid()) s = EarthLodSettings{};
    std::vector<EarthRefinementRegion> regions;
    const int maxRegions = std::clamp(request.maxRegions, 0, 12);
    if (maxRegions == 0) return regions;

    const glm::dvec3 camDir = normalizedOrFallback(
        request.cameraPlanetFixed, glm::dvec3(0.0, 0.0, 1.0));
    const EarthLodPlan primary = evaluateCameraPlan(
        request.cameraPlanetFixed, terrain, s, hasPreviousTier, previousTier);

    auto currentCenterDir = camDir;

    // 1. Current camera vicinity.
    if (primary.refine && static_cast<int>(regions.size()) < maxRegions) {
        regions.push_back(makeRegion(
            primary, EarthRefinementPriority::CurrentVicinity, camDir,
            terrain, primary.targetCellSizeMeters,
            primary.regionRadiusMeters, primary.altitudeMeters));
    }

    auto alreadyCovered = [&](const glm::dvec3& dir) {
        for (const EarthRefinementRegion& region : regions) {
            const double dot = std::clamp(
                glm::dot(glm::dvec3(region.direction), dir), -1.0, 1.0);
            const double arc =
                std::acos(dot) * kEarthRadius;
            if (arc <= static_cast<double>(std::max(
                            region.regionRadiusMeters,
                            region.targetCellSizeMeters)) *
                           0.5)
                return true;
        }
        return false;
    };

    // 2. Predicted camera trajectory positions (earliest first).
    int predictedAdded = 0;
    for (const glm::dvec3& predicted : request.predictedCameraPlanetFixed) {
        if (static_cast<int>(regions.size()) >= maxRegions) break;
        if (predictedAdded >= 2) break;
        if (!std::isfinite(predicted.x) || !std::isfinite(predicted.y) ||
            !std::isfinite(predicted.z))
            continue;
        const glm::dvec3 predictedDir = normalizedOrFallback(
            predicted, camDir);
        const EarthLodPlan predictedPlan = evaluateCameraPlan(
            predicted, terrain, s, false, EarthLodTier::Global);
        if (!predictedPlan.refine) continue;
        if (alreadyCovered(predictedDir)) continue;
        // Keep the predicted region at its own tier's bounded radius/cell so
        // prefetching a near-surface destination never requests a 32 m field
        // over a whole regional patch.
        const float radius = std::max(
            predictedPlan.regionRadiusMeters,
            predictedPlan.targetCellSizeMeters * 2.0f);
        regions.push_back(makeRegion(
            predictedPlan, EarthRefinementPriority::PredictedTrajectory,
            predictedDir, terrain, predictedPlan.targetCellSizeMeters, radius,
            predictedPlan.altitudeMeters));
        ++predictedAdded;
    }

    // 3. Visible region needing detail: project the camera look direction to
    // the surface and refine it at regional resolution if distinct.
    if (request.includeVisibleRegion && primary.refine &&
        static_cast<int>(regions.size()) < maxRegions) {
        const glm::dvec3 look = normalizedOrFallback(
            request.cameraLookDirectionPlanetFixed,
            glm::dvec3(0.0, 0.0, -1.0));
        const double b = glm::dot(request.cameraPlanetFixed, look);
        const double c = glm::dot(request.cameraPlanetFixed,
                                  request.cameraPlanetFixed) -
                         kEarthRadius * kEarthRadius;
        const double discriminant = b * b - c;
        bool hasVisiblePoint = false;
        glm::dvec3 visibleDir = -camDir;
        if (discriminant >= 0.0) {
            const double t = -b - std::sqrt(discriminant);
            if (t > 0.0) {
                const glm::dvec3 hit = request.cameraPlanetFixed + look * t;
                visibleDir = normalizedOrFallback(hit, camDir);
                hasVisiblePoint = true;
            }
        }
        if (!hasVisiblePoint) {
            // Far space camera looking at the planet: refine a boundary
            // direction perpendicular to the view so the visible limb has
            // regional detail.
            const glm::dvec3 tangent = tangentForDirection(camDir);
            visibleDir = normalizedOrFallback(camDir * 0.6 + tangent * 0.8,
                                              camDir);
        }
        if (!alreadyCovered(visibleDir)) {
            const float visibleCell = s.regionalCellSizeMeters;
            const float visibleRadius = std::max(
                visibleCell * 2.0f,
                std::min(s.visibleRegionRadiusMeters,
                         std::max(primary.regionRadiusMeters * 8.0f,
                                  visibleCell * 2.0f)));
            const double visibleAltitude = std::max(
                glm::length(request.cameraPlanetFixed) - kEarthRadius, 0.0);
            regions.push_back(makeRegion(
                primary, EarthRefinementPriority::VisibleRegion, visibleDir,
                terrain, visibleCell, visibleRadius, visibleAltitude));
        }
    }

    // 4. Nearby seam neighborhoods around the current region for continuous
    // transitions. Coarser than the current tier, bounded radius.
    if (request.includeSeamNeighborhoods && primary.refine &&
        static_cast<int>(regions.size()) < maxRegions) {
        const glm::dvec3 centerDir = currentCenterDir;
        const glm::dvec3 east = tangentForDirection(centerDir);
        const glm::dvec3 north = normalizedOrFallback(
            glm::cross(centerDir, east), glm::dvec3(0.0, 1.0, 0.0));
        const double offsetAngle = std::clamp(
            static_cast<double>(primary.regionRadiusMeters) * 1.3 /
                kEarthRadius,
            0.00006, 0.06);
        const glm::dvec3 offsets[4] = {
            centerDir * std::cos(offsetAngle) + east * std::sin(offsetAngle),
            centerDir * std::cos(offsetAngle) - east * std::sin(offsetAngle),
            centerDir * std::cos(offsetAngle) + north * std::sin(offsetAngle),
            centerDir * std::cos(offsetAngle) - north * std::sin(offsetAngle)};
        const float seamCell = std::min(
            s.regionalCellSizeMeters,
            std::max(primary.targetCellSizeMeters * 4.0f,
                     s.maximumCellSizeMeters));
        const float seamRadius = std::max(
            primary.regionRadiusMeters * 0.5f, seamCell * 2.0f);
        for (const glm::dvec3& offsetDirRaw : offsets) {
            if (static_cast<int>(regions.size()) >= maxRegions) break;
            const glm::dvec3 offsetDir = normalizedOrFallback(
                offsetDirRaw, centerDir);
            if (alreadyCovered(offsetDir)) continue;
            regions.push_back(makeRegion(
                primary, EarthRefinementPriority::SeamNeighborhood, offsetDir,
                terrain, seamCell, seamRadius, primary.altitudeMeters));
        }
    }

    sortByPriority(regions);
    if (static_cast<int>(regions.size()) > maxRegions)
        regions.resize(static_cast<std::size_t>(maxRegions));
    return regions;
}

void EarthRefinementPlanner::sortByPriority(
    std::vector<EarthRefinementRegion>& regions) {
    std::stable_sort(
        regions.begin(), regions.end(),
        [](const EarthRefinementRegion& a, const EarthRefinementRegion& b) {
            if (a.priority != b.priority)
                return static_cast<int>(a.priority) <
                       static_cast<int>(b.priority);
            if (a.score != b.score) return a.score > b.score;
            if (a.direction.x != b.direction.x)
                return a.direction.x < b.direction.x;
            if (a.direction.y != b.direction.y)
                return a.direction.y < b.direction.y;
            return a.direction.z < b.direction.z;
        });
}
