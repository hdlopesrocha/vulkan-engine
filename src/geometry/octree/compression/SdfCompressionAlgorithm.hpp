#pragma once

#include <cstdint>

// Compression strategy selectable per scene and per region candidate.
enum class SdfCompressionAlgorithm : uint32_t {
    Recursive = 0,
    Symbol = 1,
    Fourier = 2,
    Wavelet = 3,
    LowRank = 4,
    Hybrid = 5,
    Lorenzo = 6,
    BlockFloat = 7,
    AdaptiveQuant = 8,
    Count = 9
};

inline constexpr uint32_t kSdfCompressionAlgorithmCount =
    static_cast<uint32_t>(SdfCompressionAlgorithm::Count);

const char* sdfCompressionAlgorithmName(SdfCompressionAlgorithm algorithm);
