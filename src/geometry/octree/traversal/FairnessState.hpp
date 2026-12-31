#pragma once

#include <cstdint>

// Value snapshot of scheduler-owned fairness state (Task B exposes only an
// input/output bucket; Task C accumulates it deterministically by frames).
struct FairnessState {
    // Number of completed frames in which this item was queued/eligible and
    // not selected (saturated integer).
    std::uint32_t deferredFrames = 0u;
    // min(cap, deferredFrames * bucketPerDeferredFrame), fed into
    // CellPriorityInput::fairnessAgeBucket before Task B evaluation and used
    // by scheduler fairness service policy.
    std::uint32_t bucket = 0u;
    // Number of completed dispatches/services of this work identity.
    std::uint32_t serviceCount = 0u;
};
