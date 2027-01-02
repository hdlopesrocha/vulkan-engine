#include "src/world/planetary/MoonLodPolicy.hpp"

#include <algorithm>
#include <cmath>

namespace {
double safeFocalLength(const MoonLodSettings& settings) {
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

double MoonLodPolicy::focalLengthPixels(const MoonLodSettings& settings) {
    return safeFocalLength(settings);
}

double MoonLodPolicy::cellAltitudeThresholdMeters(
    float cellSizeMeters, float maxProjectedPixels,
    const MoonLodSettings& settings) {
    const double cell = safePositive(cellSizeMeters, 1.0);
    const double pixels = safePositive(maxProjectedPixels, 1.0);
    // Projected cell error is cell * focal / (altitude + cell); solving
    // error <= pixels gives altitude <= cell * (focal / pixels - 1).
    const double ratio = safeFocalLength(settings) / pixels;
    return std::max(0.0, cell * (ratio - 1.0));
}

MoonLodPlan MoonLodPolicy::evaluate(const glm::vec3& cameraMoonLocal,
                                    double altitudeAboveSurfaceMeters,
                                    const MoonLodSettings& settings,
                                    bool hasPreviousTier,
                                    MoonLodTier previousTier) {
    MoonLodSettings s = settings;
    if (!s.isValid()) s = MoonLodSettings{};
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

    auto tierForAltitude = [&](double alt) -> MoonLodTier {
        // Candidate from pure thresholds: finest tier whose altitude budget
        // covers the camera, otherwise the global whole-Moon tier.
        if (alt <= maxAlt) return MoonLodTier::Maximum;
        if (alt <= localAlt) return MoonLodTier::Local;
        if (alt <= regionalAlt) return MoonLodTier::Regional;
        return MoonLodTier::Global;
    };

    MoonLodTier selected = tierForAltitude(altitude);
    if (hasPreviousTier) {
        // Hysteresis: moving to a finer tier requires being comfortably under
        // its threshold; moving back to coarser requires exceeding the current
        // tier's threshold by the hysteresis factor.
        const double thresholds[4] = {regionalAlt, regionalAlt, localAlt, maxAlt};
        const double currentThreshold = thresholds[static_cast<int>(previousTier)];
        if (static_cast<int>(selected) > static_cast<int>(previousTier)) {
            // Refining: use a stricter altitude for the selected tier.
            const double strictAlt =
                (selected == MoonLodTier::Maximum) ? maxAlt / hys
                : (selected == MoonLodTier::Local) ? localAlt / hys
                                                   : regionalAlt / hys;
            if (altitude > strictAlt) selected = previousTier;
        } else if (static_cast<int>(selected) < static_cast<int>(previousTier)) {
            if (currentThreshold > 0.0 && altitude <= currentThreshold * hys &&
                previousTier != MoonLodTier::Global) {
                selected = previousTier;
            } else if (previousTier == MoonLodTier::Global &&
                       altitude <= regionalAlt * hys) {
                selected = previousTier;
            }
        }
    }

    MoonLodPlan plan;
    plan.tier = selected;
    plan.focalLengthPixels = focal;
    plan.altitudeMeters = altitude;
    switch (selected) {
        case MoonLodTier::Global:
            plan.targetCellSizeMeters = s.globalCellSizeMeters;
            plan.regionRadiusMeters = 0.0f;
            plan.refine = false;
            break;
        case MoonLodTier::Regional:
            plan.targetCellSizeMeters = s.regionalCellSizeMeters;
            plan.regionRadiusMeters = s.regionalRegionRadiusMeters;
            plan.refine = true;
            break;
        case MoonLodTier::Local:
            plan.targetCellSizeMeters = s.localCellSizeMeters;
            plan.regionRadiusMeters = s.localRegionRadiusMeters;
            plan.refine = true;
            break;
        case MoonLodTier::Maximum:
            plan.targetCellSizeMeters = s.maximumCellSizeMeters;
            plan.regionRadiusMeters = s.maximumRegionRadiusMeters;
            plan.refine = true;
            break;
    }
    const glm::vec3 cam = cameraMoonLocal;
    const float camLen = glm::length(cam);
    const glm::vec3 dir = (std::isfinite(camLen) && camLen > 1.0e-3f)
                              ? cam / camLen
                              : glm::vec3(0.0f, 0.0f, 1.0f);
    // Region center is filled by the caller for the actual terrain surface;
    // the pure policy returns the radial anchor at nominal lunar radius.
    // (The octree replaces regionCenter with the exact surface point.)
    const double distance = std::max(altitude, 1.0e-3);
    plan.projectedErrorPixels =
        static_cast<double>(plan.targetCellSizeMeters) * focal /
        (distance + static_cast<double>(plan.targetCellSizeMeters));
    plan.regionCenter = dir * 1737400.0f;
    return plan;
}
