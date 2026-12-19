#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/CameraPreset.hpp"

// Builds editable camera/environment tracks for a named camera preset. The
// preset generates normal keyframes in the sequence (never a hardcoded runtime
// playback mode), anchored to the supplied starting pose.
class CameraPresetFactory {
public:
    // Clears only the tracks authored by the preset (camera.* and chosen
    // environment tracks) when replaceExisting is true; otherwise appends to
    // existing tracks. `durationSeconds` is applied to the sequence when > 0.
    static void apply(AnimationSequence& sequence, CameraPreset preset,
                      const glm::vec3& startPosition,
                      const glm::quat& startOrientation,
                      double durationSeconds = 0.0,
                      bool replaceExisting = true);
};
