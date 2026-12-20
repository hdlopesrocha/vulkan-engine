#pragma once

#include <cstdint>

// Payload encoding tag stored in SdfCompressedGpuTemplate::encoding and
// mirrored as SC_ENCODING_* in shaders/types/SdfCompressionGpu.glsl.
enum class SdfCompressedGpuEncoding : uint32_t {
    Dense = 0,          // dense local lattice (Symbol / canonical volume)
    Structural = 1,     // 8 corner SDFs + 8 child template ids, raw source SDF units
    Fourier = 2,        // sparse DCT-II terms (frequency, coefficient)
    LowRank = 3,        // factorized SVD, trilinearly interpolated factors
    DecodedDense = 4,   // legacy dense reconstruction fallback
    Wavelet = 5,        // sparse multiresolution Haar coefficients
    Progressive = 6,    // dense coarse base + sparse quantized residual layers
    OriginalTree = 7,   // exact local SdfSourceTree nodes + child indices
    Lorenzo = 8,        // 3D Lorenzo predictive int16 residual lattice
    BlockFloat = 9,     // block-scaled 8/16-bit mantissa lattice
    AdaptiveQuant = 10, // uniformly quantized packed code lattice
    CompactStructural = 11, // structural DAG with packed 16-bit child ids
    PredecodedDense = 12,   // cost-model predecoded dense lattice
    Count = 13
};

inline constexpr const char* sdfCompressedGpuEncodingName(
    SdfCompressedGpuEncoding encoding) {
    switch (encoding) {
        case SdfCompressedGpuEncoding::Dense: return "Dense";
        case SdfCompressedGpuEncoding::Structural: return "Structural";
        case SdfCompressedGpuEncoding::Fourier: return "Fourier";
        case SdfCompressedGpuEncoding::LowRank: return "LowRank";
        case SdfCompressedGpuEncoding::DecodedDense: return "DecodedDense";
        case SdfCompressedGpuEncoding::Wavelet: return "Wavelet";
        case SdfCompressedGpuEncoding::Progressive: return "Progressive";
        case SdfCompressedGpuEncoding::OriginalTree: return "OriginalTree";
        case SdfCompressedGpuEncoding::Lorenzo: return "Lorenzo";
        case SdfCompressedGpuEncoding::BlockFloat: return "BlockFloat";
        case SdfCompressedGpuEncoding::AdaptiveQuant: return "AdaptiveQuant";
        case SdfCompressedGpuEncoding::CompactStructural: return "CompactStructural";
        case SdfCompressedGpuEncoding::PredecodedDense: return "PredecodedDense";
        default: return "Unknown";
    }
}
