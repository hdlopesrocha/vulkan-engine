#pragma once

#include <cstdint>

// Request scheduling priority. Larger numeric value is served first; ties keep
// FIFO submission order. Only ordering changes, never durability or limits.
enum class ChunkPriority : std::uint8_t {
    Background = 0,
    Prefetch = 1,
    Normal = 2,
    High = 3,
    Critical = 4
};
