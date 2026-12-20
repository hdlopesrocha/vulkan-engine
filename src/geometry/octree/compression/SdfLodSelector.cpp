#include "src/geometry/octree/compression/SdfLodSelector.hpp"

#include <algorithm>
#include <cmath>

float SdfLodSelector::projectedPixelError(const SdfTemplateLod& lod,
                                          float cameraDistance,
                                          float screenHeight,
                                          float fovYDegrees,
                                          float instanceScale) {
    const float fovRad = std::max(fovYDegrees, 1.0f) * 0.017453292519943295f;
    const float halfTan = std::max(std::tan(fovRad * 0.5f), 1.0e-4f);
    const float focalPixels = 0.5f * std::max(screenHeight, 1.0f) / halfTan;
    const float worldError = std::max(lod.maxSdfError, 0.0f) * std::max(instanceScale, 1.0e-6f);
    return worldError * focalPixels / std::max(cameraDistance, 1.0e-4f);
}

uint32_t SdfLodSelector::select(const std::vector<SdfTemplateLod>& lods,
                                float cameraDistance, float screenHeight,
                                float fovYDegrees, float instanceScale,
                                float maxScreenSpaceError, uint32_t currentLod,
                                bool hysteresis, float hysteresisBand) {
    if (lods.empty()) return 0u;
    uint32_t selected = static_cast<uint32_t>(lods.size() - 1u);
    for (uint32_t i = 0; i < lods.size(); ++i) {
        const float error = projectedPixelError(
            lods[i], cameraDistance, screenHeight, fovYDegrees, instanceScale);
        if (error <= maxScreenSpaceError) {
            selected = i;
            break;
        }
    }
    if (!hysteresis || currentLod >= lods.size() || selected == currentLod)
        return selected;
    const float band = std::clamp(hysteresisBand, 0.0f, 1.0f);
    const float currentError = projectedPixelError(
        lods[currentLod], cameraDistance, screenHeight, fovYDegrees, instanceScale);
    const float selectedError = projectedPixelError(
        lods[selected], cameraDistance, screenHeight, fovYDegrees, instanceScale);
    if (selected > currentLod) {
        // Moving to finer detail: require the current error to exceed the
        // threshold by the hysteresis margin before switching.
        return currentError > maxScreenSpaceError * (1.0f + band) ? selected : currentLod;
    }
    // Moving to a coarser representation: require the candidate to be safely
    // below the threshold.
    return selectedError <= maxScreenSpaceError * (1.0f - band) ? selected : currentLod;
}

uint32_t SdfLodSelector::boundaryConsistent(uint32_t wantedLod,
                                            const std::vector<uint32_t>& adjacentLods) {
    uint32_t result = wantedLod;
    for (uint32_t lod : adjacentLods) result = std::max(result, lod);
    return result;
}

uint32_t SdfLodSelector::selectCostAware(const std::vector<SdfTemplateLod>& lods,
                                         float cameraDistance, float screenHeight,
                                         float fovYDegrees, float instanceScale,
                                         float maxScreenSpaceError,
                                         float costWeight, uint32_t currentLod,
                                         bool hysteresis, float hysteresisBand) {
    if (lods.empty()) return 0u;
    if (costWeight <= 0.0f) {
        return select(lods, cameraDistance, screenHeight, fovYDegrees,
                      instanceScale, maxScreenSpaceError, currentLod,
                      hysteresis, hysteresisBand);
    }
    uint32_t selected = static_cast<uint32_t>(lods.size() - 1u);
    float bestCost = 1.0e30f;
    bool found = false;
    for (uint32_t i = 0; i < lods.size(); ++i) {
        const float error = projectedPixelError(
            lods[i], cameraDistance, screenHeight, fovYDegrees, instanceScale);
        if (!std::isfinite(error) || error > maxScreenSpaceError) continue;
        const float cost = error + costWeight * std::max(lods[i].gpuEvalCost, 0.0f);
        if (!found || cost < bestCost - 1.0e-6f) {
            found = true;
            bestCost = cost;
            selected = i;
        }
    }
    if (!found) {
        // No level satisfies the pixel budget: choose the finest LOD.
        return static_cast<uint32_t>(lods.size() - 1u);
    }
    if (!hysteresis || currentLod >= lods.size() || selected == currentLod)
        return selected;
    const float band = std::clamp(hysteresisBand, 0.0f, 1.0f);
    const float currentError = projectedPixelError(
        lods[currentLod], cameraDistance, screenHeight, fovYDegrees, instanceScale);
    const float selectedError = projectedPixelError(
        lods[selected], cameraDistance, screenHeight, fovYDegrees, instanceScale);
    if (selected > currentLod)
        return currentError > maxScreenSpaceError * (1.0f + band)
            ? selected : currentLod;
    return selectedError <= maxScreenSpaceError * (1.0f - band)
        ? selected : currentLod;
}
