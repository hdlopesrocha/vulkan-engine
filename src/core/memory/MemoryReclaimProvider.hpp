#pragma once

#include <cstdint>

#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

// Interface implemented by owners of explicitly reconstructible caches. The
// owner is responsible for safety (pinned references, active CPU/GPU users,
// in-flight uploads/commands); the controller only invokes registered
// providers during admission/maintenance and never evicts authoritative data.
class MemoryReclaimProvider {
public:
    struct Result {
        std::uint64_t bytesFreed = 0;
        std::uint64_t entriesEvicted = 0;
    };

    virtual ~MemoryReclaimProvider() = default;

    virtual const char* memoryReclaimName() const = 0;
    virtual MemorySubsystem memoryReclaimSubsystem() const = 0;
    virtual MemoryCategory memoryReclaimCategory() const {
        return MemoryCategory::ReconstructibleDerived;
    }
    virtual MemoryRegionId memoryReclaimRegion() const { return 0; }
    // Estimated bytes that can currently be reclaimed without waiting for a
    // GPU fence or external reference drop.
    virtual std::uint64_t memoryReclaimableBytes() const = 0;
    // Current bytes/entries owned by the cache for diagnostics.
    virtual std::uint64_t memoryCacheBytes() const = 0;
    virtual std::uint64_t memoryCacheEntries() const = 0;
    // Evict up to targetBytes of reconstructible data, respecting pinning and
    // in-flight resource safety. Returns actual bytes freed. Must be safe to
    // call from a non-render thread; must not allocate new data.
    virtual Result memoryReclaim(std::uint64_t targetBytes, bool urgent) = 0;
};
