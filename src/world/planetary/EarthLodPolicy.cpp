#include "src/world/planetary/EarthLodPolicy.hpp"

#include <algorithm>
#include <cmath>

namespace {
double safeFocalLength(const EarthLodSettings& settings) {
    const double fov = std::clamp(static_cast<double>(settings.verticalFovDegrees),
                                  1.0, 179.0);
    const double height = std::max(static_cast<double>(settings.viewportHeightPixels),
                                   1.0);
    const double half = fov * 0.5 * 3.14159265358979323846 / 180.0;
    const double tanHalf = std::max(std::tan(half), 1.0e-4);
    return height / (2.0 * tanHalf);
}

double safePositive(float value, double fallback) {
    const double v = static_cast<double>(value);
    return std::isfinite(v) && v > 0.0 ? v : fallback;
}
} // namespace

double EarthLodPolicy::focalLengthPixels(const EarthLodSettings& settings) {
    return safeFocalLength(settings);
}

double EarthLodPolicy::cellAltitudeThresholdMeters(
    float cellSizeMeters, float maxProjectedPixels,
    const EarthLodSettings& settings) {
    const double cell = safePositive(cellSizeMeters, 1.0);
    const double pixels = safePositive(maxProjectedPixels, 1.0);
    // Projected cell error is cell * focal / (altitude + cell); solving
    // error <= pixels gives altitude <= cell * (focal / pixels - 1).
    const double ratio = safeFocalLength(settings) / pixels;
    return std::max(0.0, cell * (ratio - 1.0));
}

EarthLodPlan EarthLodPolicy::evaluate(const glm::vec3& cameraEarthLocal,
                                      double altitudeAboveSurfaceMeters,
                                      const EarthLodSettings& settings,
                                      bool hasPreviousTier,
                                      EarthLodTier previousTier) {
    EarthLodSettings s = settings;
    if (!s.isValid()) s = EarthLodSettings{};
    const double focal = safeFocalLength(s);
    const double altitude = std::isfinite(altitudeAboveSurfaceMeters)
                                ? std::max(0.0, altitudeAboveSurfaceMeters)
                                : 0.0;
    const double hys = std::clamp(static_cast<double>(s.tierHysteresis), 1.0, 2.0);

    auto threshold = [&](float cell, float pixels) {
        return cellAltitudeThresholdMeters(cell, pixels, s);
    };
    const double maxAlt = threshold(s.maximumCellSizeMeters,
                                    s.maximumMaxProjectedPixels);
    const double localAlt = threshold(s.localCellSizeMeters,
                                      s.localMaxProjectedPixels);
    const double regionalAlt = threshold(s.regionalCellSizeMeters,
                                         s.regionalMaxProjectedPixels);

    auto tierForAltitude = [&](double alt) -> EarthLodTier {
        if (alt <= maxAlt) return EarthLodTier::Maximum;
        if (alt <= localAlt) return EarthLodTier::Local;
        if (alt <= regionalAlt) return EarthLodTier::Regional;
        return EarthLodTier::Global;
    };

    EarthLodTier selected = tierForAltitude(altitude);
    if (hasPreviousTier) {
        const double thresholds[4] = {regionalAlt, regionalAlt, localAlt, maxAlt};
        const double currentThreshold = thresholds[static_cast<int>(previousTier)];
        if (static_cast<int>(selected) > static_cast<int>(previousTier)) {
            const double strictAlt =
                (selected == EarthLodTier::Maximum) ? maxAlt / hys
                : (selected == EarthLodTier::Local) ? localAlt / hys
                                                    : regionalAlt / hys;
            if (altitude > strictAlt) selected = previousTier;
        } else if (static_cast<int>(selected) < static_cast<int>(previousTier)) {
            if (currentThreshold > 0.0 && altitude <= currentThreshold * hys &&
                previousTier != EarthLodTier::Global) {
                selected = previousTier;
            } else if (previousTier == EarthLodTier::Global &&
                       altitude <= regionalAlt * hys) {
                selected = previousTier;
            }
        }
    }

    EarthLodPlan plan;
    plan.tier = selected;
    plan.focalLengthPixels = focal;
    plan.altitudeMeters = altitude;
    switch (selected) {
        case EarthLodTier::Global:
            plan.targetCellSizeMeters = s.globalCellSizeMeters;
            plan.regionRadiusMeters = 0.0f;
            plan.refine = false;
            break;
        case EarthLodTier::Regional:
            plan.targetCellSizeMeters = s.regionalCellSizeMeters;
            plan.regionRadiusMeters = s.regionalRegionRadiusMeters;
            plan.refine = true;
            break;
        case EarthLodTier::Local:
            plan.targetCellSizeMeters = s.localCellSizeMeters;
            plan.regionRadiusMeters = s.localRegionRadiusMeters;
            plan.refine = true;
            break;
        case EarthLodTier::Maximum:
            plan.targetCellSizeMeters = s.maximumCellSizeMeters;
            plan.regionRadiusMeters = s.maximumRegionRadiusMeters;
            plan.refine = true;
            break;
    }
    const glm::vec3 cam = cameraEarthLocal;
    const float camLen = glm::length(cam);
    const glm::vec3 dir = (std::isfinite(camLen) && camLen > 1.0e-3f)
                              ? cam / camLen
                              : glm::vec3(0.0f, 0.0f, 1.0f);
    const double distance = std::max(altitude, 1.0e-3);
    plan.projectedErrorPixels =
        static_cast<double>(plan.targetCellSizeMeters) * focal /
        (distance + static_cast<double>(plan.targetCellSizeMeters));
    // The octree replaces regionCenter with the exact terrain surface point.
    plan.regionCenter = dir * 6371000.0f;
    return plan;
}
