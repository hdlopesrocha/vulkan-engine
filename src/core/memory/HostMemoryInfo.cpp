#include "src/core/memory/HostMemoryInfo.hpp"

#include <cstdint>
#include <fstream>
#include <string>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace {

constexpr std::uint64_t kKiB = 1024ull;

} // namespace

HostMemoryInfo readHostMemoryInfo() {
    HostMemoryInfo info;
#if defined(__linux__)
    std::ifstream in("/proc/meminfo");
    if (in) {
        std::string key;
        std::uint64_t value = 0;
        std::string unit;
        while (in >> key >> value >> unit) {
            if (key == "MemTotal:") {
                info.totalBytes = value * kKiB;
                info.totalReliable = info.totalBytes > 0;
            } else if (key == "MemAvailable:") {
                info.availableBytes = value * kKiB;
                info.availableReliable = info.availableBytes > 0;
            }
            if (info.totalReliable && info.availableReliable) break;
        }
        if (info.totalReliable || info.availableReliable) info.source = "proc_meminfo";
    }
#endif
#if defined(__unix__) || defined(__APPLE__)
    if (!info.totalReliable) {
        const long pages = sysconf(_SC_PHYS_PAGES);
        const long pageSize = sysconf(_SC_PAGESIZE);
        if (pages > 0 && pageSize > 0) {
            info.totalBytes = static_cast<std::uint64_t>(pages) *
                              static_cast<std::uint64_t>(pageSize);
            info.totalReliable = info.totalBytes > 0;
            if (info.source[0] == 'u') info.source = "sysconf";
        }
    }
    if (!info.availableReliable) {
        const long pages = sysconf(_SC_AVPHYS_PAGES);
        const long pageSize = sysconf(_SC_PAGESIZE);
        if (pages > 0 && pageSize > 0) {
            info.availableBytes = static_cast<std::uint64_t>(pages) *
                                  static_cast<std::uint64_t>(pageSize);
            info.availableReliable = info.availableBytes > 0;
            if (info.source[0] == 'u') info.source = "sysconf";
        }
    }
#endif
    if (!info.totalReliable) info.totalBytes = 0;
    if (!info.availableReliable) info.availableBytes = 0;
    return info;
}

std::uint64_t currentProcessResidentBytes() {
    std::ifstream in("/proc/self/statm");
    if (!in) return 0;
    std::uint64_t sizePages = 0;
    std::uint64_t residentPages = 0;
    in >> sizePages >> residentPages;
    if (!in) return 0;
#if defined(__unix__) || defined(__APPLE__)
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) return 0;
    return residentPages * static_cast<std::uint64_t>(pageSize);
#else
    return 0;
#endif
}
