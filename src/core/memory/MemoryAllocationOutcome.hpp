#pragma once

#include <cstddef>
#include <cstdint>

// Five explicit admission-control outcomes.
enum class MemoryAllocationOutcome : std::uint8_t {
    Granted = 0,          // 1. full request admitted
    Deferred,             // 2. retry later when memory/work completes
    ReducedDetail,        // 3. admitted with reduced requested detail
    EvictedReconstructible, // 4. admitted after evicting reconstructible data
    Failed,               // 5. clean failure with diagnostic
    Count
};

inline constexpr std::size_t kMemoryAllocationOutcomeCount =
    static_cast<std::size_t>(MemoryAllocationOutcome::Count);

const char* memoryAllocationOutcomeName(MemoryAllocationOutcome outcome);
const char* memoryAllocationOutcomeKey(MemoryAllocationOutcome outcome);
