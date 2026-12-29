#pragma once

#include <cstddef>
#include <cstdint>

// Coarse GPU resource classes tracked separately from CPU memory.
enum class GpuResourceKind : std::uint8_t {
    Buffer = 0,
    Image,
    Texture,
    AccelerationStructure,
    Staging,
    TempGpu,
    Other,
    Count
};

inline constexpr std::size_t kGpuResourceKindCount =
    static_cast<std::size_t>(GpuResourceKind::Count);

const char* gpuResourceKindName(GpuResourceKind kind);
