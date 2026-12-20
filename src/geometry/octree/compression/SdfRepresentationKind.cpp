#include "src/geometry/octree/compression/SdfRepresentationKind.hpp"

const char* sdfRepresentationKindName(SdfRepresentationKind kind) {
    switch (kind) {
        case SdfRepresentationKind::Original: return "Original";
        case SdfRepresentationKind::Structural: return "Structural";
        case SdfRepresentationKind::Symbol: return "Symbol";
        case SdfRepresentationKind::Fourier: return "Fourier";
        case SdfRepresentationKind::Wavelet: return "Wavelet";
        case SdfRepresentationKind::LowRank: return "LowRank";
        case SdfRepresentationKind::Progressive: return "Progressive";
        case SdfRepresentationKind::Lorenzo: return "Lorenzo";
        case SdfRepresentationKind::BlockFloat: return "BlockFloat";
        case SdfRepresentationKind::AdaptiveQuant: return "AdaptiveQuant";
        default: return "Unknown";
    }
}
