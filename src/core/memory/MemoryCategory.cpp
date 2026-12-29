#include "src/core/memory/MemoryCategory.hpp"

const char* memoryCategoryName(MemoryCategory category) {
    switch (category) {
        case MemoryCategory::AuthoritativeWorld: return "Authoritative world";
        case MemoryCategory::ReconstructibleDerived:
            return "Reconstructible derived";
        case MemoryCategory::Transient: return "Transient";
        case MemoryCategory::GpuResident: return "GPU resident";
        default: return "Unknown";
    }
}

const char* memoryCategoryKey(MemoryCategory category) {
    switch (category) {
        case MemoryCategory::AuthoritativeWorld: return "authoritative";
        case MemoryCategory::ReconstructibleDerived: return "reconstructible";
        case MemoryCategory::Transient: return "transient";
        case MemoryCategory::GpuResident: return "gpu";
        default: return "unknown";
    }
}

bool memoryCategoryIsCpu(MemoryCategory category) {
    return category != MemoryCategory::GpuResident;
}
