#include "src/core/animation/AnimationRecordingMode.hpp"

const char* animationRecordingModeName(AnimationRecordingMode mode) {
    switch (mode) {
        case AnimationRecordingMode::Disabled: return "disabled";
        case AnimationRecordingMode::UserOperations: return "user_operations";
        case AnimationRecordingMode::AllSceneOperations: return "all_scene_operations";
    }
    return "disabled";
}
