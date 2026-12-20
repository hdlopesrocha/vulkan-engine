#pragma once

#include <cstdint>

// Runtime GPU representation policy. Direct keeps the compressed payload and
// evaluates it in the shader; Predecoded expands each template to a dense
// lattice before upload; Auto uses SdfGpuRuntimeSelector's cost model.
enum class SdfGpuRuntimeStrategy : uint32_t {
    Auto = 0,
    DirectCompressed = 1,
    Predecoded = 2,
    Count = 3
};

inline constexpr uint32_t kSdfGpuRuntimeStrategyCount =
    static_cast<uint32_t>(SdfGpuRuntimeStrategy::Count);

const char* sdfGpuRuntimeStrategyName(SdfGpuRuntimeStrategy strategy);
