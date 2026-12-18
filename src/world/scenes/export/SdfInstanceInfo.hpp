#pragma once

#include <cstdint>

#include <glm/glm.hpp>

namespace blender_export {

struct SdfInstanceInfo {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f}; // euler radians, R = Rx*Ry*Rz
    float scale = 1.0f;
    float heightScale = 1.0f;
    float radiusScale = 1.0f;
    float intensity = 1.0f;
    float seed = 0.0f;
    uint32_t defIdx = 0;
    uint32_t matIdx = 0;
};

} // namespace blender_export
