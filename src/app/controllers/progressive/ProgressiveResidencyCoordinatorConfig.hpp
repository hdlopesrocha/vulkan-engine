#pragma once

#include <cstddef>

#include "src/geometry/octree/residency/ChunkPriority.hpp"
#include "src/geometry/octree/traversal/SchedulerConfig.hpp"

// Bounded deterministic pump budgets and coordinator policy. Every limit is
// an explicit integer operation/event count; no wall-clock or blocking waits.
struct ProgressiveResidencyCoordinatorConfig {
    std::size_t maxLifecycleQueueEvents = 256u;
    std::size_t maxLifecycleEventsPerPump = 64u;
    std::size_t maxCompletionsPerPump = 16u;
    std::size_t maxPageInRequestsPerPump = 2u;
    std::size_t maxPendingPageInTickets = 32u;
    std::size_t maxPendingWorkBindings = 4096u;
    std::size_t maxSourceCapturesPerPump = 2u;
    std::uint32_t maxLoadRetryAttempts = 2u;
    ChunkPriority pageInPriority = ChunkPriority::Normal;
    bool pollManagerCompletions = true;
    SchedulerConfig schedulerConfig;
};
