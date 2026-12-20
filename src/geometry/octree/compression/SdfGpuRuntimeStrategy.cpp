#include "src/geometry/octree/compression/SdfGpuRuntimeStrategy.hpp"

const char* sdfGpuRuntimeStrategyName(SdfGpuRuntimeStrategy strategy) {
    switch (strategy) {
        case SdfGpuRuntimeStrategy::Auto: return "Auto";
        case SdfGpuRuntimeStrategy::DirectCompressed: return "Direct Compressed";
        case SdfGpuRuntimeStrategy::Predecoded: return "Predecoded";
        default: return "Unknown";
    }
}
