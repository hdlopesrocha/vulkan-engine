#pragma once

#include <cstdint>

// Recording policy for the single authoritative command execution boundary.
enum class AnimationRecordingMode : uint32_t {
    Disabled = 0,
    UserOperations = 1,
    AllSceneOperations = 2
};

const char* animationRecordingModeName(AnimationRecordingMode mode);
