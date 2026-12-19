#pragma once

#include <cstdint>
#include <vector>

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
};
