#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/traversal/SchedulerStatus.hpp"

struct ProgressiveResidencyPumpResult {
    bool bound = false;
    SchedulerStatus schedulerStatus = SchedulerStatus::Ok;
    std::size_t lifecycleEventsProcessed = 0u;
    std::size_t lifecycleEventsDropped = 0u;
    std::size_t overflowResyncs = 0u;
    std::size_t relevantLifecycleEvents = 0u;
    std::size_t sourceInvalidations = 0u;
    std::size_t schedulerGenerationInvalidations = 0u;
    std::size_t freshBasesInstalled = 0u;
    std::size_t sourceCapturesAttempted = 0u;
    std::size_t sourceCapturesSucceeded = 0u;
    std::size_t sourceCapturesFailed = 0u;
    std::size_t guardAcquireFailures = 0u;
    std::size_t pageInRequestsIssued = 0u;
    std::size_t pageInRequestsCoalesced = 0u;
    std::size_t pageInRequestsDeferredBudget = 0u;
    std::size_t pageInRequestsDeferredCap = 0u;
    std::size_t pageInTicketsCancelled = 0u;
    std::size_t loadFailuresObserved = 0u;
    std::size_t staleCompletionsRejected = 0u;
    std::size_t workRegistered = 0u;
    std::size_t workCompleted = 0u;
    std::size_t workDeferred = 0u;
    std::size_t workRejected = 0u;
    std::size_t stagingAttempts = 0u;
    std::size_t representationCommits = 0u;
    std::size_t schedulerSelected = 0u;
    std::size_t schedulerExpansionRequests = 0u;
    std::size_t activeSelectedPending = 0u;
    std::size_t ownedPendingTickets = 0u;
    std::size_t pendingWorkBindings = 0u;
    std::uint64_t schedulerGeneration = 0u;
    std::uint64_t sourceContentEpoch = 0u;
    std::uint64_t progressiveVersionPrimary = 0u;
    std::uint64_t progressiveVersionSecondary = 0u;
    std::vector<ChunkKey> pageInRequestedKeys;
};
