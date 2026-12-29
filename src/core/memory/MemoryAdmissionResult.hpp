#pragma once

#include <cstdint>
#include <string>

#include "src/core/memory/MemoryAllocationOutcome.hpp"
#include "src/core/memory/MemoryReservation.hpp"

// Admission decision returned by MemoryBudgetController::admit(). For
// Granted/ReducedDetail/EvictedReconstructible, `reservation` holds the
// reserved bytes; call commit() with the actual allocated/used bytes (or let
// the reservation cancel on destruction). Deferred/Failed leave it inactive.
struct MemoryAdmissionResult {
    MemoryAllocationOutcome outcome = MemoryAllocationOutcome::Failed;
    std::uint64_t grantedBytes = 0;
    std::uint64_t requestedBytes = 0;
    double detailScale = 1.0;
    std::uint64_t evictedBytes = 0;
    const char* evictedProvider = nullptr;
    std::string diagnostic;
    MemoryReservation reservation;

    bool admitted() const {
        return outcome == MemoryAllocationOutcome::Granted ||
               outcome == MemoryAllocationOutcome::ReducedDetail ||
               outcome == MemoryAllocationOutcome::EvictedReconstructible;
    }
};
