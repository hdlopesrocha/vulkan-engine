#include "VoronoiPattern.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

uint32_t mixHash(uint32_t h) {
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return h;
}

uint32_t cellHash(int32_t x, int32_t y, int32_t z) {
    uint32_t h = static_cast<uint32_t>(x) * 0x9e3779b1u;
    h += static_cast<uint32_t>(y) * 0x85ebca77u;
    h += static_cast<uint32_t>(z) * 0xc2b2ae3du;
    return mixHash(h);
}

glm::vec3 cellFeature(int32_t x, int32_t y, int32_t z) {
    uint32_t h = cellHash(x, y, z);
    // Split one 32-bit hash into three 10-bit jitter components. Keeping the
    // feature point inside the cell's central region avoids degenerate
    // near-coincident seeds.
    return glm::vec3(
        static_cast<float>(h & 1023u),
        static_cast<float>((h >> 10u) & 1023u),
        static_cast<float>((h >> 20u) & 1023u)) *
        (1.0f / 1023.0f);
}

} // namespace

float voronoiCellSdf(const glm::vec3& p, float cellSize, float borderGap) {
    const float repeat = std::max(cellSize, 1.0e-4f);
    const glm::vec3 q = p / repeat;
    const glm::vec3 baseF = glm::floor(q);
    const int32_t bx = static_cast<int32_t>(baseF.x);
    const int32_t by = static_cast<int32_t>(baseF.y);
    const int32_t bz = static_cast<int32_t>(baseF.z);
    const glm::vec3 f = q - baseF;

    float f1 = 1.0e30f;
    float f2 = 1.0e30f;
    for (int32_t z = -1; z <= 1; ++z) {
        for (int32_t y = -1; y <= 1; ++y) {
            for (int32_t x = -1; x <= 1; ++x) {
                const glm::vec3 feature = cellFeature(bx + x, by + y, bz + z);
                const glm::vec3 r = glm::vec3(static_cast<float>(x),
                                              static_cast<float>(y),
                                              static_cast<float>(z)) +
                                    feature - f;
                const float distanceSq = glm::dot(r, r);
                if (distanceSq < f1) {
                    f2 = f1;
                    f1 = distanceSq;
                } else if (distanceSq < f2) {
                    f2 = distanceSq;
                }
            }
        }
    }

    const float borderDistance = 0.5f * (std::sqrt(f2) - std::sqrt(f1));
    const float gapInCells = std::max(borderGap, 0.0f) / repeat;
    return (borderDistance - gapInCells) * repeat;
}
