#include "src/core/memory/MemoryRegionId.hpp"

MemoryRegionId memoryRegionIdFromKey(const char* key) {
    if (!key || key[0] == '\0') return kMemoryRegionGlobal;
    std::uint64_t hash = 1469598103934665603ull;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(key);
         *p != 0; ++p) {
        hash ^= static_cast<std::uint64_t>(*p);
        hash *= 1099511628211ull;
    }
    // Reserve 0 for the global region.
    return hash == 0 ? 1ull : hash;
}
