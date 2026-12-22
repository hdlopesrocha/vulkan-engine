#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/compression/SdfLodBlend.hpp"
#include "src/geometry/octree/compression/SdfTemplateLod.hpp"

// Screen-space error driven LOD selection with optional hysteresis and a
// conservative boundary-consistency rule for neighboring regions.
class SdfLodSelector {
public:
    static float projectedPixelError(const SdfTemplateLod& lod,
                                     float cameraDistance,
                                     float screenHeight,
                                     float fovYDegrees,
                                     float instanceScale);
    static uint32_t select(const std::vector<SdfTemplateLod>& lods,
                           float cameraDistance, float screenHeight,
                           float fovYDegrees, float instanceScale,
                           float maxScreenSpaceError, uint32_t currentLod,
                           bool hysteresis, float hysteresisBand);
    static uint32_t boundaryConsistent(uint32_t wantedLod,
                                       const std::vector<uint32_t>& adjacentLods);
    // Cost-aware selection: among LODs satisfying maxScreenSpaceError, pick
    // the minimum projected error plus costWeight * gpuEvalCost (ties prefer
    // the coarser level). costWeight == 0 reproduces select()'s first-passing
    // coarsest behavior.
    // Soft transition: returns adjacent levels N (coarser) and N+1 (finer) and
    // a smooth coarseWeight that blends them across the projected-error gap
    // between their thresholds. Pure selections return equal levels.
    static SdfLodBlend selectBlend(const std::vector<SdfTemplateLod>& lods,
                                   float cameraDistance, float screenHeight,
                                   float fovYDegrees, float instanceScale,
                                   float maxScreenSpaceError);
    static uint32_t selectCostAware(const std::vector<SdfTemplateLod>& lods,
                                    float cameraDistance, float screenHeight,
                                    float fovYDegrees, float instanceScale,
                                    float maxScreenSpaceError,
                                    float costWeight,
                                    uint32_t currentLod = 0u,
                                    bool hysteresis = false,
                                    float hysteresisBand = 0.15f);
};
