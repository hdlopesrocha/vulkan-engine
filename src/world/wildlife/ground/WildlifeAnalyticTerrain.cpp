#include "src/world/wildlife/ground/WildlifeAnalyticTerrain.hpp"

#include <algorithm>
#include <cmath>

namespace {

float smoothstep(float edge0, float edge1, float x) {
    if (!(edge1 > edge0)) return x >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

float WildlifeAnalyticTerrain::getHeightAt(float worldX, float worldZ) const {
    if (!std::isfinite(worldX) || !std::isfinite(worldZ)) return 0.0f;
    const float x = worldX - originX;
    const float z = worldZ - originZ;
    switch (shape) {
        case WildlifeTerrainShape::Flat:
            return 0.0f;
        case WildlifeTerrainShape::Uphill:
            return slope * x;
        case WildlifeTerrainShape::Downhill:
            return -slope * x;
        case WildlifeTerrainShape::CrossSlope:
            return slope * z;
        case WildlifeTerrainShape::Uneven:
            return unevenAmplitude * (
                0.55f * std::sin(2.6f * x + 0.4f) * std::cos(2.2f * z - 0.3f) +
                0.30f * std::sin(3.8f * z + 0.7f) * std::cos(2.9f * x) +
                0.15f * std::sin(5.5f * (x + z)));
        case WildlifeTerrainShape::Step:
            return stepHeight * smoothstep(stepStart,
                                           stepStart + stepWidth, x);
    }
    return 0.0f;
}
