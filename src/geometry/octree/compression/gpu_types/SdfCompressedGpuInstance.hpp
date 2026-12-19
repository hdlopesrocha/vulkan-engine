#pragma once

#include <glm/glm.hpp>
#include <cstdint>

// 96-byte compact spatial instance record. Geometry is resolved through
// templateId; position is the world position of the local [0,1]^3 cube min,
// rotation is a quaternion (w,x,y,z), scale is the rotated local-axis extent.
struct SdfCompressedGpuInstance {
    uint32_t templateId = 0;
    uint32_t lodLevel = 0;
    int32_t brushIndex = -1;
    int32_t textureType = 0;
    glm::vec4 position{0.0f};   // xyz, w unused
    glm::vec4 scale{1.0f};      // xyz, w unused
    glm::vec4 rotation{1.0f, 0.0f, 0.0f, 0.0f}; // w,x,y,z
    glm::vec4 materialData{0.0f}; // data.xy, shapeScale.xy
    glm::vec4 hsv{0.0f, 0.5f, 0.5f, 0.0f};
};
static_assert(sizeof(SdfCompressedGpuInstance) == 96,
              "SdfCompressedGpuInstance must be 96 bytes");
