#include "src/world/linear/LinearRouteRequest.hpp"

#include <algorithm>
#include <cmath>

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

} // namespace

void LinearRouteRequest::sanitize() {
    if (name.empty()) name = "Generated Route";
    const int typeValue = static_cast<int>(type);
    if (typeValue < 0 || typeValue >= static_cast<int>(LinearFeatureType::Count))
        type = LinearFeatureType::SecondaryRoad;
    start.x = finiteOr(start.x, 0.0f);
    start.y = finiteOr(start.y, 0.0f);
    end.x = finiteOr(end.x, 0.0f);
    end.y = finiteOr(end.y, 0.0f);
    gridStepMeters = clampFinite(gridStepMeters, 64.0f, 4.0f, 256.0f);
    searchPaddingMeters =
        clampFinite(searchPaddingMeters, 1024.0f, 32.0f, 4096.0f);
    hardMaxSlope = clampFinite(hardMaxSlope, 0.45f, 0.01f, 10.0f);
    hardMaxGrade = clampFinite(hardMaxGrade, 0.22f, 0.005f, 2.0f);
    hardMinElevationAboveWater =
        clampFinite(hardMinElevationAboveWater, 0.5f, -100.0f, 100.0f);
    slopeWeight = clampFinite(slopeWeight, 1.4f, 0.0f, 20.0f);
    curvatureWeight = clampFinite(curvatureWeight, 0.5f, 0.0f, 20.0f);
    ridgeWeight = clampFinite(ridgeWeight, 0.8f, 0.0f, 20.0f);
    valleyBonus = clampFinite(valleyBonus, 0.6f, 0.0f, 20.0f);
    geologyWeight = clampFinite(geologyWeight, 0.8f, 0.0f, 20.0f);
    rockExposureWeight = clampFinite(rockExposureWeight, 0.9f, 0.0f, 20.0f);
    moistureWeight = clampFinite(moistureWeight, 0.35f, 0.0f, 20.0f);
    elevationWeight = clampFinite(elevationWeight, 0.4f, 0.0f, 20.0f);
    corridorWeight = clampFinite(corridorWeight, 0.15f, 0.0f, 20.0f);
    wetlandWeight = clampFinite(wetlandWeight, 1.5f, 0.0f, 20.0f);
    floodWeight = clampFinite(floodWeight, 1.2f, 0.0f, 20.0f);
    waterProximityWeight =
        clampFinite(waterProximityWeight, 0.8f, 0.0f, 20.0f);
    channelCrossingWeight =
        clampFinite(channelCrossingWeight, 0.9f, 0.0f, 20.0f);
    smoothingPasses = std::clamp(smoothingPasses, 0, 8);
    simplifyToleranceMeters =
        clampFinite(simplifyToleranceMeters, 48.0f, 0.25f, 1024.0f);
}
