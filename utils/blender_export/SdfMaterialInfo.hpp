#pragma once

#include <glm/glm.hpp>

namespace blender_export {

struct SdfMaterialInfo {
    glm::vec4 baseColor{1.0f};
    glm::vec3 emission{0.0f};
    float emissionIntensity = 0.0f;
    float roughness = 0.5f;
    float metallic = 0.0f;
    float opacity = 1.0f;
    float textureLayer = -1.0f;  // terrain texture layer for surface SDFs
    float textureTiling = 64.0f; // world metres per texture repeat
};

} // namespace blender_export
