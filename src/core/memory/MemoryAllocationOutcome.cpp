#include "src/core/memory/MemoryAllocationOutcome.hpp"

const char* memoryAllocationOutcomeName(MemoryAllocationOutcome outcome) {
    switch (outcome) {
        case MemoryAllocationOutcome::Granted: return "Granted";
        case MemoryAllocationOutcome::Deferred: return "Deferred";
        case MemoryAllocationOutcome::ReducedDetail: return "Reduced detail";
        case MemoryAllocationOutcome::EvictedReconstructible:
            return "Evicted reconstructible";
        case MemoryAllocationOutcome::Failed: return "Failed";
        default: return "Unknown";
    }
}

const char* memoryAllocationOutcomeKey(MemoryAllocationOutcome outcome) {
    switch (outcome) {
        case MemoryAllocationOutcome::Granted: return "granted";
        case MemoryAllocationOutcome::Deferred: return "deferred";
        case MemoryAllocationOutcome::ReducedDetail: return "reduced";
        case MemoryAllocationOutcome::EvictedReconstructible:
            return "evicted";
        case MemoryAllocationOutcome::Failed: return "failed";
        default: return "unknown";
    }
}
