#pragma once

#include <cstdint>

// 32-byte LOD descriptor mirrored by SdfCompressedGpuLod in GLSL.
// `kind` stores SdfCompressedGpuEncoding. Payload offsets are relative to the
// table payload start and cover the template payload slice needed at this LOD;
// Wavelet/Progressive LODs select `level` from their payload bands/layers.
struct SdfCompressedGpuLod {
    uint32_t level = 0;
    uint32_t kind = 0;
    uint32_t payloadOffsetWords = 0;
    uint32_t payloadWordCount = 0;
    float maxSdfError = 0.0f;
    float rmsSdfError = 0.0f;
    float surfaceErrorEstimate = 0.0f;
    float gpuEvalCost = 1.0f;
};
static_assert(sizeof(SdfCompressedGpuLod) == 32,
              "SdfCompressedGpuLod must be 32 bytes");
