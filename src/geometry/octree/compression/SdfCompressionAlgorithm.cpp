#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"

const char* sdfCompressionAlgorithmName(SdfCompressionAlgorithm algorithm) {
    switch (algorithm) {
        case SdfCompressionAlgorithm::Recursive: return "Recursive";
        case SdfCompressionAlgorithm::Symbol: return "Symbol";
        case SdfCompressionAlgorithm::Fourier: return "Fourier";
        case SdfCompressionAlgorithm::Wavelet: return "Wavelet";
        case SdfCompressionAlgorithm::LowRank: return "LowRank";
        case SdfCompressionAlgorithm::Hybrid: return "Hybrid";
        case SdfCompressionAlgorithm::Lorenzo: return "Lorenzo";
        case SdfCompressionAlgorithm::BlockFloat: return "BlockFloat";
        case SdfCompressionAlgorithm::AdaptiveQuant: return "AdaptiveQuant";
        default: return "Unknown";
    }
}
