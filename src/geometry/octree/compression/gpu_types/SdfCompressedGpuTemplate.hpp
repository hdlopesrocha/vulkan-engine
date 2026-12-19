#pragma once

#include <glm/glm.hpp>
#include <cstdint>

// 96-byte geometry template record. encoding: 0 dense lattice, 1 structural
// corner/children, 2 Fourier sparse terms, 3 low-rank factors, 4 decoded dense
// fallback (wavelet/progressive reconstructed before upload).
struct SdfCompressedGpuTemplate {
    uint32_t kind = 0;              // SdfRepresentationKind
    uint32_t encoding = 0;
    uint32_t payloadOffsetWords = 0; // relative to header payloadOffsetWords
    uint32_t payloadWordCount = 0;
    uint32_t lodOffset = 0;
    uint32_t lodCount = 0;
    uint32_t resolution = 0;
    uint32_t flags = 0;
    glm::vec4 errorBounds{0.0f};    // max, rms, surface displacement, conservative error
    glm::vec4 evalInfo{1.0f, 1.0f, 0.0f, 0.0f}; // gpu cost, lipschitz, reserved, reserved
    glm::vec4 extra{0.0f};
    glm::vec4 localBounds{0.0f, 0.0f, 0.0f, 1.0f};
};
static_assert(sizeof(SdfCompressedGpuTemplate) == 96,
              "SdfCompressedGpuTemplate must be 96 bytes");
