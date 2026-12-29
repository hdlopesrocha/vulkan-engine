#include "src/core/memory/GpuResourceKind.hpp"

const char* gpuResourceKindName(GpuResourceKind kind) {
    switch (kind) {
        case GpuResourceKind::Buffer: return "Buffer";
        case GpuResourceKind::Image: return "Image";
        case GpuResourceKind::Texture: return "Texture";
        case GpuResourceKind::AccelerationStructure:
            return "Acceleration structure";
        case GpuResourceKind::Staging: return "Staging";
        case GpuResourceKind::TempGpu: return "Temp GPU";
        case GpuResourceKind::Other: return "Other";
        default: return "Unknown";
    }
}
