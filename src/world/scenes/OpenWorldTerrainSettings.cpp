#include "src/world/scenes/OpenWorldTerrainSettings.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/scenes/OpenWorldTerrainConfig.hpp"

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float clampFinite(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}

} // namespace

OpenWorldTerrainSettings::OpenWorldTerrainSettings()
    : algorithm(OpenWorldTerrainAlgorithm::ClassicFbm),
      classicFbm(OpenWorldTerrainConfig::terrainParameters()),
      fibonacci(OpenWorldTerrainConfig::fibonacciParameters()) {}

void OpenWorldTerrainSettings::sanitize() {
    const int algo = static_cast<int>(algorithm);
    if (algo != static_cast<int>(OpenWorldTerrainAlgorithm::ClassicFbm) &&
        algo != static_cast<int>(OpenWorldTerrainAlgorithm::FibonacciCurves)) {
        algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    }

    // Classic fBM: safeguard invalid numeric inputs while preserving every
    // valid default value and the existing field construction.
    classicFbm.amplitude =
        clampFinite(classicFbm.amplitude, 512.0f, 0.0f, 16384.0f);
    classicFbm.frequency =
        clampFinite(classicFbm.frequency, 1.0f / 4096.0f, 1.0e-9f, 1.0f);
    classicFbm.offset =
        clampFinite(classicFbm.offset, -16.0f, -4096.0f, 4096.0f);
    classicFbm.octaves = std::clamp(classicFbm.octaves, 1, 32);
    classicFbm.gain = clampFinite(classicFbm.gain, 0.5f, 0.0f, 1.0f);
    classicFbm.inflation =
        clampFinite(classicFbm.inflation, 0.1f, 0.0f, 4.0f);
    classicFbm.smoothness =
        clampFinite(classicFbm.smoothness, 0.3f, 0.0f, 4.0f);
    const int shape = static_cast<int>(classicFbm.baseShape);
    if (shape != static_cast<int>(OpenWorldSurface::BaseShape::Sphere) &&
        shape !=
            static_cast<int>(OpenWorldSurface::BaseShape::CappedCylinder)) {
        classicFbm.baseShape = OpenWorldSurface::BaseShape::CappedCylinder;
    }
    classicFbm.waterLevel =
        clampFinite(classicFbm.waterLevel, 0.0f, -512.0f, 512.0f);
    classicFbm.flattenTargetOffset =
        clampFinite(classicFbm.flattenTargetOffset, 0.25f, -256.0f, 256.0f);
    classicFbm.flattenBiomeScale =
        clampFinite(classicFbm.flattenBiomeScale, 1.0f / 1400.0f,
                    1.0f / 100000.0f, 1.0f / 50.0f);
    classicFbm.flattenBiomeThreshold =
        clampFinite(classicFbm.flattenBiomeThreshold, 0.52f, 0.0f, 1.0f);
    classicFbm.flattenBiomeBlend =
        clampFinite(classicFbm.flattenBiomeBlend, 0.12f, 0.001f, 0.5f);
    classicFbm.flattenBiomeSeed =
        finiteOr(classicFbm.flattenBiomeSeed, 19.0f);
    classicFbm.flattenEdgeSoftness =
        clampFinite(classicFbm.flattenEdgeSoftness, 12.0f, 0.1f, 500.0f);
    classicFbm.ridgeAmplitude =
        clampFinite(classicFbm.ridgeAmplitude, 520.0f, 0.0f, 4096.0f);
    classicFbm.ridgeFrequency =
        clampFinite(classicFbm.ridgeFrequency, 1.0f / 900.0f, 1.0e-9f, 1.0f);
    classicFbm.ridgeOctaves = std::clamp(classicFbm.ridgeOctaves, 1, 8);
    classicFbm.ridgeLacunarity =
        clampFinite(classicFbm.ridgeLacunarity, 2.03f, 1.05f, 8.0f);
    classicFbm.ridgePersistence =
        clampFinite(classicFbm.ridgePersistence, 0.52f, 0.0f, 0.95f);
    classicFbm.ridgeWarpAmplitude =
        clampFinite(classicFbm.ridgeWarpAmplitude, 0.38f, 0.0f, 4.0f);
    classicFbm.ridgeWarpFrequency =
        clampFinite(classicFbm.ridgeWarpFrequency, 1.0f / 2300.0f,
                    1.0e-9f, 1.0f);
    classicFbm.ridgeCarveThreshold =
        clampFinite(classicFbm.ridgeCarveThreshold, 0.22f, 0.0f, 0.95f);
    classicFbm.ridgeErosionStrength =
        clampFinite(classicFbm.ridgeErosionStrength, 0.72f, 0.0f, 1.5f);
    classicFbm.ridgeBiomeThreshold =
        clampFinite(classicFbm.ridgeBiomeThreshold, 0.52f, 0.0f, 1.0f);
    classicFbm.ridgeBiomeBlend =
        clampFinite(classicFbm.ridgeBiomeBlend, 0.12f, 0.001f, 0.5f);
    classicFbm.ridgeSeed = finiteOr(classicFbm.ridgeSeed, 7.0f);

    fibonacci = fibonacci.validated();
}
