#include "src/geometry/octree/compression/SdfCompressionPreset.hpp"

const char* sdfCompressionPresetName(SdfCompressionPreset preset) {
    switch (preset) {
        case SdfCompressionPreset::MaximumQuality: return "Maximum Quality";
        case SdfCompressionPreset::Balanced: return "Balanced";
        case SdfCompressionPreset::MaximumCompression: return "Maximum Compression";
        case SdfCompressionPreset::MaximumPerformance: return "Maximum Performance";
        case SdfCompressionPreset::Custom: return "Custom";
        default: return "Unknown";
    }
}
