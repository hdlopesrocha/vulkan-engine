#include "src/world/vegetation/VegetationProfile.hpp"

#include <algorithm>
#include <cmath>

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

template <typename Array>
void clampArray(Array& values) {
    for (float& value : values) value = clampFinite(value, 1.0f, 0.0f, 1.0f);
}

} // namespace

void VegetationProfile::sanitize() {
    if (id.empty()) id = "profile";
    if (displayName.empty()) displayName = id;
    const int layerValue = static_cast<int>(layer);
    if (layerValue < 0 ||
        layerValue >= static_cast<int>(VegetationLayer::Count)) {
        layer = VegetationLayer::Grass;
    }
    if (layer != VegetationLayer::Tree) treeFamily = -1;
    else treeFamily = std::clamp(treeFamily, -1, 15);

    minElevationMeters =
        clampFinite(minElevationMeters, -1000.0f, -100000.0f, 100000.0f);
    maxElevationMeters =
        clampFinite(maxElevationMeters, 3000.0f, -100000.0f, 100000.0f);
    if (maxElevationMeters < minElevationMeters + 1.0f)
        maxElevationMeters = minElevationMeters + 1.0f;
    preferredMinElevationMeters = clampFinite(
        preferredMinElevationMeters, 0.0f, minElevationMeters,
        maxElevationMeters);
    preferredMaxElevationMeters = clampFinite(
        preferredMaxElevationMeters, 1000.0f, minElevationMeters,
        maxElevationMeters);
    if (preferredMaxElevationMeters < preferredMinElevationMeters)
        std::swap(preferredMaxElevationMeters, preferredMinElevationMeters);

    preferredSlope = clampFinite(preferredSlope, 0.25f, 0.0f, 100.0f);
    slopeTolerance = clampFinite(slopeTolerance, 1.1f, 0.02f, 100.0f);
    moisturePreference =
        clampFinite(moisturePreference, 0.5f, 0.0f, 1.0f);
    moistureTolerance = clampFinite(moistureTolerance, 0.9f, 0.02f, 2.0f);
    waterProximityPreference =
        clampFinite(waterProximityPreference, 0.55f, 0.0f, 1.0f);
    waterProximityTolerance =
        clampFinite(waterProximityTolerance, 1.2f, 0.02f, 2.0f);
    rockExposurePreference =
        clampFinite(rockExposurePreference, 0.1f, 0.0f, 1.0f);
    rockExposureTolerance =
        clampFinite(rockExposureTolerance, 0.65f, 0.02f, 2.0f);
    soilDepthPreference =
        clampFinite(soilDepthPreference, 1.5f, 0.0f, 100.0f);
    soilDepthTolerance = clampFinite(soilDepthTolerance, 3.0f, 0.02f, 100.0f);
    ridgeValleyPreference =
        clampFinite(ridgeValleyPreference, 0.0f, -1.0f, 1.0f);
    ridgeValleyTolerance =
        clampFinite(ridgeValleyTolerance, 1.3f, 0.02f, 4.0f);
    preferredAspectRadians =
        clampFinite(preferredAspectRadians, 0.0f, -12.6f, 12.6f);
    aspectToleranceRadians =
        clampFinite(aspectToleranceRadians, 3.14159265f, 0.02f, 4.0f);
    aspectWeight = clampFinite(aspectWeight, 0.0f, 0.0f, 1.0f);
    rockHardnessPreference =
        clampFinite(rockHardnessPreference, 0.5f, 0.0f, 1.0f);
    rockHardnessTolerance =
        clampFinite(rockHardnessTolerance, 0.8f, 0.02f, 2.0f);

    clampArray(geologicalClassWeights);
    clampArray(soilClassWeights);
    clampArray(formationClassWeights);

    temperaturePreferenceC =
        clampFinite(temperaturePreferenceC, 12.0f, -60.0f, 60.0f);
    temperatureToleranceC =
        clampFinite(temperatureToleranceC, 28.0f, 0.5f, 90.0f);
    precipitationPreference =
        clampFinite(precipitationPreference, 0.55f, 0.0f, 1.0f);
    precipitationTolerance =
        clampFinite(precipitationTolerance, 0.80f, 0.02f, 2.0f);
    windExposurePreference =
        clampFinite(windExposurePreference, 0.50f, 0.0f, 1.0f);
    windExposureTolerance =
        clampFinite(windExposureTolerance, 1.00f, 0.02f, 2.0f);
    snowTolerance = clampFinite(snowTolerance, 0.65f, 0.0f, 1.0f);
    climateInfluence = clampFinite(climateInfluence, 0.65f, 0.0f, 1.0f);

    baseDensity = clampFinite(baseDensity, 0.5f, 0.0f, 1.0f);
    maxDensity = clampFinite(maxDensity, 1.0f, 0.0f, 1.0f);
    minSpacing = clampFinite(minSpacing, 2.0f, 0.05f, 500.0f);
    clustering = clampFinite(clustering, 0.5f, 0.0f, 1.0f);
    preferredScaleMeters =
        clampFinite(preferredScaleMeters, 160.0f, 4.0f, 20000.0f);
}
