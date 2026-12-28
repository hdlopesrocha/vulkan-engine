#include "src/world/linear/LinearFeatureStyle.hpp"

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

void LinearFeatureStyle::sanitize() {
    width = clampFinite(width, 6.0f, 0.5f, 64.0f);
    shoulderWidth = clampFinite(shoulderWidth, 1.5f, 0.0f, 32.0f);
    shoulderOutwardSlope =
        clampFinite(shoulderOutwardSlope, 0.02f, 0.0f, 0.5f);
    cutRunPerRise = clampFinite(cutRunPerRise, 1.5f, 0.25f, 10.0f);
    fillRunPerRise = clampFinite(fillRunPerRise, 2.0f, 0.25f, 10.0f);
    maxGrade = clampFinite(maxGrade, 0.10f, 0.005f, 1.0f);
    maxCutDepth = clampFinite(maxCutDepth, 2.5f, 0.0f, 64.0f);
    maxFillHeight = clampFinite(maxFillHeight, 2.0f, 0.0f, 64.0f);
    profileStepMeters =
        clampFinite(profileStepMeters, 4.0f, 0.5f, 64.0f);
    profileSmoothPasses = std::clamp(profileSmoothPasses, 0, 8);
    camber = clampFinite(camber, 0.02f, 0.0f, 0.25f);
    banking = clampFinite(banking, 0.0f, 0.0f, 1.0f);
    maxBankingCrossfall =
        clampFinite(maxBankingCrossfall, 0.06f, 0.0f, 0.25f);
    terrainAdaptation =
        clampFinite(terrainAdaptation, 1.0f, 0.0f, 1.0f);
    vegetationClearanceMeters =
        clampFinite(vegetationClearanceMeters, 3.0f, 0.0f, 100.0f);
    vegetationFalloffMeters =
        clampFinite(vegetationFalloffMeters, 4.0f, 0.01f, 100.0f);
    paintMarginMeters =
        clampFinite(paintMarginMeters, 1.0f, 0.0f, 16.0f);
    const int surfaceValue = static_cast<int>(surface);
    if (surfaceValue < 0 ||
        surfaceValue >= static_cast<int>(LinearFeatureSurface::Count)) {
        surface = LinearFeatureSurface::Asphalt;
    }
}

LinearFeatureStyle defaultLinearFeatureStyle(LinearFeatureType type) {
    LinearFeatureStyle style;
    switch (type) {
        case LinearFeatureType::MainRoad:
            style.width = 10.0f;
            style.shoulderWidth = 2.0f;
            style.maxGrade = 0.075f;
            style.maxCutDepth = 4.0f;
            style.maxFillHeight = 3.0f;
            style.camber = 0.025f;
            style.banking = 0.35f;
            style.surface = LinearFeatureSurface::Asphalt;
            style.vegetationClearanceMeters = 4.0f;
            break;
        case LinearFeatureType::SecondaryRoad:
            style.width = 7.0f;
            style.shoulderWidth = 1.5f;
            style.maxGrade = 0.10f;
            style.maxCutDepth = 3.0f;
            style.maxFillHeight = 2.5f;
            style.camber = 0.022f;
            style.banking = 0.22f;
            style.surface = LinearFeatureSurface::Asphalt;
            style.vegetationClearanceMeters = 3.0f;
            break;
        case LinearFeatureType::RuralRoad:
            style.width = 4.5f;
            style.shoulderWidth = 1.2f;
            style.maxGrade = 0.14f;
            style.maxCutDepth = 2.0f;
            style.maxFillHeight = 1.8f;
            style.camber = 0.018f;
            style.banking = 0.10f;
            style.surface = LinearFeatureSurface::Gravel;
            style.vegetationClearanceMeters = 2.5f;
            break;
        case LinearFeatureType::WalkingPath:
            style.width = 1.8f;
            style.shoulderWidth = 0.5f;
            style.maxGrade = 0.22f;
            style.maxCutDepth = 0.8f;
            style.maxFillHeight = 0.8f;
            style.camber = 0.010f;
            style.banking = 0.0f;
            style.surface = LinearFeatureSurface::Stone;
            style.vegetationClearanceMeters = 1.2f;
            style.vegetationFalloffMeters = 2.0f;
            break;
        case LinearFeatureType::HikingTrail:
            style.width = 1.2f;
            style.shoulderWidth = 0.4f;
            style.maxGrade = 0.30f;
            style.maxCutDepth = 0.5f;
            style.maxFillHeight = 0.5f;
            style.camber = 0.008f;
            style.banking = 0.0f;
            style.surface = LinearFeatureSurface::NaturalTrail;
            style.vegetationClearanceMeters = 1.0f;
            style.vegetationFalloffMeters = 1.5f;
            break;
        case LinearFeatureType::DirtTrack:
            style.width = 3.2f;
            style.shoulderWidth = 0.8f;
            style.maxGrade = 0.18f;
            style.maxCutDepth = 1.2f;
            style.maxFillHeight = 1.0f;
            style.camber = 0.014f;
            style.banking = 0.05f;
            style.surface = LinearFeatureSurface::Dirt;
            style.vegetationClearanceMeters = 1.8f;
            style.vegetationFalloffMeters = 2.5f;
            break;
        case LinearFeatureType::Count:
        default:
            break;
    }
    style.sanitize();
    return style;
}
