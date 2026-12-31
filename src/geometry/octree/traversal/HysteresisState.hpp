#pragma once

#include <cstdint>

// Value snapshot of scheduling-policy hysteresis state for one work item.
// Hysteresis never modifies geometric priority or Task B comparator results.
struct HysteresisState {
    bool retained = false;
    std::uint32_t remainingFrames = 0u;
};
