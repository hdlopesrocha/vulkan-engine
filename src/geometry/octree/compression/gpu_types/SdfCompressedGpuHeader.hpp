#pragma once

#include <glm/glm.hpp>
#include <cstdint>

// 64-byte header of the GPU compressed SDF table (mirrored in
// shaders/types/SdfCompressionGpu.glsl). Payload words follow the template,
// instance and LOD arrays in one flat std430-compatible buffer.
struct SdfCompressedGpuHeader {
    uint32_t magic = 0x53434750u; // "SCGP"
    uint32_t version = 1u;
    uint32_t templateCount = 0;
    uint32_t instanceCount = 0;
    uint32_t lodCount = 0;
    uint32_t payloadWordCount = 0;
    uint32_t payloadOffsetWords = 0;
    uint32_t flags = 0u;
    glm::vec4 errorBounds{0.0f}; // max, rms, surface displacement, normal degrees
    glm::vec4 reserved{0.0f};
};
static_assert(sizeof(SdfCompressedGpuHeader) == 64,
              "SdfCompressedGpuHeader must be 64 bytes");
