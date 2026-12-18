#pragma once

#include <cstdint>

#include <glm/glm.hpp>

namespace blender_export {

struct SdfPrimitiveInfo {
    uint32_t type = 0;       // SdfPrimitiveType
    glm::vec4 params0{0.0f};
    glm::vec4 params1{0.0f};
};

} // namespace blender_export
