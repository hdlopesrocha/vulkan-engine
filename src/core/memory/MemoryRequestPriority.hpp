#pragma once

#include <cstdint>

// Workload priority attached to an admission request. Emergency requests are
// the only ones allowed to consume the configured emergency headroom (still
// never above the absolute configured budget minus safety margin).
enum class MemoryRequestPriority : std::uint8_t {
    Speculative = 0,
    Background,
    Normal,
    High,
    Emergency,
    Count
};

const char* memoryRequestPriorityName(MemoryRequestPriority priority);
