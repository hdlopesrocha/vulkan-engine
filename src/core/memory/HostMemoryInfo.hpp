#pragma once

#include <cstdint>

// Reliable host availability snapshot. Linux reads /proc/meminfo
// MemTotal/MemAvailable; other POSIX systems fall back to sysconf. The
// controller never assumes installed RAM == available RAM.
struct HostMemoryInfo {
    std::uint64_t totalBytes = 0;
    std::uint64_t availableBytes = 0;
    bool totalReliable = false;
    bool availableReliable = false;
    const char* source = "unknown";
};

HostMemoryInfo readHostMemoryInfo();
std::uint64_t currentProcessResidentBytes();
