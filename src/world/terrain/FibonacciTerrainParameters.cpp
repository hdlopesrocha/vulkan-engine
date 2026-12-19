#include "src/world/terrain/FibonacciTerrainParameters.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

int clampInt(int value, int lo, int hi) {
    return std::clamp(value, lo, hi);
}

float wrapPhase(float value) {
    if (!std::isfinite(value)) return 0.0f;
    const float twoPi = 2.0f * std::numbers::pi_v<float>;
    value = std::fmod(value, twoPi);
    if (value > std::numbers::pi_v<float>) value -= twoPi;
    if (value < -std::numbers::pi_v<float>) value += twoPi;
    return value;
}

} // namespace

FibonacciTerrainParameters FibonacciTerrainParameters::validated() const {
    FibonacciTerrainParameters p = *this;

    // General configuration first: later bounds depend on map size and the
    // column sampling step.
    p.mapWidth = clampFinite(p.mapWidth, 8192.0f, 256.0f, 32768.0f);
    p.mapDepth = clampFinite(p.mapDepth, 8192.0f, 256.0f, 32768.0f);
    p.baseElevation = clampFinite(p.baseElevation, -16.0f, -1024.0f, 512.0f);
    const float maxHeightHi = 1024.0f;
    p.maxHeight = clampFinite(p.maxHeight, 640.0f,
                              std::min(p.baseElevation + 32.0f, maxHeightHi),
                              maxHeightHi);
    p.amplitude = clampFinite(p.amplitude, 1.0f, 0.1f, 3.0f);
    p.globalScale = clampFinite(p.globalScale, 1.0f, 0.1f, 4.0f);
    p.curveDensity = clampFinite(p.curveDensity, 1.0f, 0.1f, 4.0f);

    p.columnSamplingResolution =
        clampFinite(p.columnSamplingResolution, 16.0f, 8.0f, 64.0f);
    const float minMap = std::min(p.mapWidth, p.mapDepth);
    p.minimumFeatureWidth = clampFinite(
        p.minimumFeatureWidth, 40.0f,
        std::max(p.columnSamplingResolution, 16.0f),
        std::max(std::max(p.columnSamplingResolution, 16.0f), minMap * 0.25f));

    // Primary curves.
    p.primaryCurveDensity = clampFinite(p.primaryCurveDensity, 1.0f, 0.1f, 4.0f);
    p.primaryRidgeWidth = clampFinite(
        p.primaryRidgeWidth, 390.0f,
        p.minimumFeatureWidth, std::max(p.minimumFeatureWidth, minMap * 0.35f));
    p.primaryLength = clampFinite(
        p.primaryLength, 2400.0f,
        std::max(p.primaryRidgeWidth * 1.5f, minMap * 0.04f),
        std::max(minMap * 0.04f, std::max(p.mapWidth, p.mapDepth) * 0.85f));
    p.primaryRidgeAmplitude = clampFinite(
        p.primaryRidgeAmplitude, 380.0f, 0.0f, 2048.0f);
    p.curvatureStrength = clampFinite(p.curvatureStrength, 0.14f, 0.0f, 0.60f);
    p.curvatureFrequency = clampFinite(p.curvatureFrequency, 1.35f, 0.0f, 8.0f);
    p.angularPhase = wrapPhase(p.angularPhase);
    p.curveVariation = clampFinite(p.curveVariation, 0.35f, 0.0f, 1.0f);

    // Fibonacci hierarchy and branching.
    p.hierarchyDepth = clampInt(p.hierarchyDepth, 1, 4);
    p.fibonacciLevels = clampInt(p.fibonacciLevels, 2, 8);
    p.scaleNormalization = clampFinite(p.scaleNormalization, 1.0f, 0.25f, 2.0f);
    p.lengthScale = clampFinite(p.lengthScale, 1.0f, 0.25f, 1.5f);
    p.widthScale = clampFinite(p.widthScale, 1.0f, 0.25f, 1.5f);
    p.amplitudeScale = clampFinite(p.amplitudeScale, 1.0f, 0.25f, 1.5f);
    p.hierarchicalDensity = clampFinite(p.hierarchicalDensity, 1.0f, 0.1f, 2.0f);

    p.branchDensity = clampFinite(p.branchDensity, 0.75f, 0.0f, 1.5f);
    p.branchAngle = clampFinite(p.branchAngle, 0.65f, 0.10f, 1.40f);
    p.goldenAngleInfluence =
        clampFinite(p.goldenAngleInfluence, 0.70f, 0.0f, 1.0f);
    p.branchVariation = clampFinite(p.branchVariation, 0.35f, 0.0f, 1.0f);
    p.childLengthScale = clampFinite(p.childLengthScale, 1.0f, 0.20f, 1.5f);
    p.childWidthScale = clampFinite(p.childWidthScale, 1.0f, 0.20f, 1.5f);
    p.childAmplitudeScale = clampFinite(p.childAmplitudeScale, 1.0f, 0.20f, 1.5f);
    p.branchCurvatureVariation =
        clampFinite(p.branchCurvatureVariation, 0.30f, 0.0f, 1.0f);

    // Ridge/valley profile and composition.
    const int profile = static_cast<int>(p.ridgeProfile);
    if (profile < static_cast<int>(FibonacciRidgeProfile::Gaussian) ||
        profile > static_cast<int>(FibonacciRidgeProfile::BroadShoulder)) {
        p.ridgeProfile = FibonacciRidgeProfile::Gaussian;
    }
    p.ridgeSharpness = clampFinite(p.ridgeSharpness, 0.50f, 0.0f, 1.0f);
    p.ridgeShoulderWidth =
        clampFinite(p.ridgeShoulderWidth, 0.45f, 0.0f, 1.0f);
    p.valleyDepth = clampFinite(p.valleyDepth, 110.0f, 0.0f, 512.0f);
    p.valleyWidth = clampFinite(p.valleyWidth, 650.0f,
                                p.minimumFeatureWidth,
                                std::max(p.minimumFeatureWidth,
                                         std::max(p.mapWidth, p.mapDepth) * 0.75f));
    p.compositionSmoothing =
        clampFinite(p.compositionSmoothing, 90.0f, 0.0f, 400.0f);
    p.maxHeightContribution = clampFinite(
        p.maxHeightContribution, 520.0f, 0.0f,
        std::max(16.0f, p.maxHeight - p.baseElevation + 512.0f));

    // Terrain adaptation / shared open-field flattening.
    p.curveDetailLevel = clampInt(p.curveDetailLevel, 8, 64);
    p.waterLevel = clampFinite(p.waterLevel, 0.0f, -512.0f, 256.0f);
    p.flattenTargetOffset =
        clampFinite(p.flattenTargetOffset, 0.25f, -32.0f, 128.0f);
    p.flattenBiomeScale =
        clampFinite(p.flattenBiomeScale, 1.0f / 1400.0f, 1.0f / 100000.0f, 1.0f / 50.0f);
    p.flattenBiomeThreshold =
        clampFinite(p.flattenBiomeThreshold, 0.52f, 0.0f, 1.0f);
    p.flattenBiomeBlend =
        clampFinite(p.flattenBiomeBlend, 0.12f, 0.001f, 0.5f);
    p.flattenBiomeSeed = finiteOr(p.flattenBiomeSeed, 19.0f);
    p.flattenEdgeSoftness =
        clampFinite(p.flattenEdgeSoftness, 12.0f, 0.1f, 500.0f);
    p.biomeInfluence = clampFinite(p.biomeInfluence, 1.0f, 0.0f, 1.0f);
    p.seed = seed;
    return p;
}
