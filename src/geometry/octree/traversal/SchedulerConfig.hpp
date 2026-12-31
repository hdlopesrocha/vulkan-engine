#pragma once

#include <cstdint>

#include "src/geometry/octree/traversal/SchedulerStatus.hpp"

// Explicit deterministic scheduling policy configuration. Defaults are policy
// defaults (not measured performance targets); callers may override every
// field. Fairness and hysteresis state live in the scheduler, never in Task B.
struct SchedulerConfig {
    // Fairness accumulation: bucket = min(cap, deferredFrames * perFrame).
    // Both values must be >= 1.
    std::uint32_t fairnessBucketPerDeferredFrame = 1u;
    std::uint32_t fairnessBucketCap = 1000000u;
    // Cross-band fairness service quota: one fairness service opportunity is
    // requested every period frames while a valid queued item has accumulated
    // at least fairnessQuotaMinDeferredFrames deferred frames. 0 disables the
    // quota (Task B fairness bucket still accumulates/feeds evaluation).
    std::uint32_t fairnessQuotaPeriodFrames = 8u;
    std::uint32_t fairnessQuotaMinDeferredFrames = 1u;
    // Bounded scheduling hysteresis: a selected scheduling group (visibility
    // band, detail-deficit band) may retain scheduling preference for this
    // many subsequent frames while it has valid queued work. 0 disables.
    std::uint32_t hysteresisRetentionFrames = 2u;
};

SchedulerStatus validateSchedulerConfig(const SchedulerConfig& config);
