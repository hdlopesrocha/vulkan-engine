#pragma once

#include <cstdint>

// Lifecycle state of one recorded/executed animation command.
enum class AnimationCommandStatus : uint32_t {
    Pending = 0,
    Validated,
    Executing,
    Completed,
    Failed,
    Cancelled,
    Skipped
};

const char* animationCommandStatusName(AnimationCommandStatus status);
bool animationCommandStatusFromName(const char* name, AnimationCommandStatus& out);
