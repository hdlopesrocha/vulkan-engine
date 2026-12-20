#pragma once

#include <cstdint>

// Stored payload representation of one geometry template.
enum class SdfRepresentationKind : uint32_t {
    Original = 0,
    Structural = 1,
    Symbol = 2,
    Fourier = 3,
    Wavelet = 4,
    LowRank = 5,
    Progressive = 6,
    Lorenzo = 7,
    BlockFloat = 8,
    AdaptiveQuant = 9,
    Count = 10
};

inline constexpr uint32_t kSdfRepresentationKindCount =
    static_cast<uint32_t>(SdfRepresentationKind::Count);

const char* sdfRepresentationKindName(SdfRepresentationKind kind);
