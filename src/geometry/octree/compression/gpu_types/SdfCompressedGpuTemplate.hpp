#pragma once

#include <glm/glm.hpp>
#include <cstdint>

#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuEncoding.hpp"

// 96-byte geometry template record. `encoding` is SdfCompressedGpuEncoding.
// `localBounds.xyz` holds localMin and `extra.xyz` holds localMax; the shader
// remaps instance-local coordinates into the template's normalized [0,1]^3
// domain. `extra.w` is reserved for future quantization/flag metadata.
struct SdfCompressedGpuTemplate {
    uint32_t kind = 0;              // SdfRepresentationKind (semantic/source kind)
    uint32_t encoding = 0;          // SdfCompressedGpuEncoding payload encoding
    uint32_t payloadOffsetWords = 0; // relative to header payloadOffsetWords
    uint32_t payloadWordCount = 0;
    uint32_t lodOffset = 0;
    uint32_t lodCount = 0;
    uint32_t resolution = 0;
    uint32_t flags = 0;
    glm::vec4 errorBounds{0.0f};    // max, rms, surface displacement, conservative error
    glm::vec4 evalInfo{1.0f, 1.0f, 0.0f, 0.0f}; // gpu cost, lipschitz, reserved, reserved
    glm::vec4 extra{0.0f, 0.0f, 0.0f, 0.0f};    // xyz = localMax, w reserved
    glm::vec4 localBounds{0.0f, 0.0f, 0.0f, 1.0f}; // xyz = localMin, w reserved
};
static_assert(sizeof(SdfCompressedGpuTemplate) == 96,
              "SdfCompressedGpuTemplate must be 96 bytes");
