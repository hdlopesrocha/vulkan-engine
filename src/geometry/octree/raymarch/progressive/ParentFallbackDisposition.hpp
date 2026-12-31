#pragma once

#include <cstdint>

// CPU-side fallback/table disposition for one direct child slot. Existing table
// bit semantics: stored child record; exact non-surface Empty/Solid type bits;
// or parent-field fallback via the existing pruned-bit fallback path. Unknown,
// loading, stale and invalid classifications never map to Empty/Solid and
// always defer or reject replacement.
enum class ParentFallbackDisposition : std::uint8_t {
    StoreExactSurfaceChild = 0,
    EncodeExactEmptyChild,
    EncodeExactSolidChild,
    ParentFieldFallbackProgressiveUnavailable,
    ParentFieldFallbackNodeCapPruned,
    DeferLoading,
    DeferUnknown,
    RejectStale,
    RejectInvalid
};

inline constexpr const char* parentFallbackDispositionName(
    ParentFallbackDisposition disposition) {
    switch (disposition) {
        case ParentFallbackDisposition::StoreExactSurfaceChild:
            return "StoreExactSurfaceChild";
        case ParentFallbackDisposition::EncodeExactEmptyChild:
            return "EncodeExactEmptyChild";
        case ParentFallbackDisposition::EncodeExactSolidChild:
            return "EncodeExactSolidChild";
        case ParentFallbackDisposition::ParentFieldFallbackProgressiveUnavailable:
            return "ParentFieldFallbackProgressiveUnavailable";
        case ParentFallbackDisposition::ParentFieldFallbackNodeCapPruned:
            return "ParentFieldFallbackNodeCapPruned";
        case ParentFallbackDisposition::DeferLoading: return "DeferLoading";
        case ParentFallbackDisposition::DeferUnknown: return "DeferUnknown";
        case ParentFallbackDisposition::RejectStale: return "RejectStale";
        case ParentFallbackDisposition::RejectInvalid: return "RejectInvalid";
    }
    return "Unknown";
}
