#pragma once

#include <string>
#include <vector>

#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/RenderSettings.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterGaitParameters.hpp"

// Builds the native Animation Studio four-second walking demonstration project
// (30 FPS, 120 frames, 4.0 s) for the multilayer human anatomy implementation:
// every articulated skeleton bone driven by CharacterGait (primary limbs,
// detail vertebrae, clavicles/scapulae, clavicles, fingers/thumb and toes),
// gait-sampled muscle activations, toe/arch/hand soft-tissue channels,
// breathing/heartbeat, a single continuous oblique tracking camera and
// daylight environment tracks. Supports forward root motion and in-place
// looping.
class HumanWalkAnimation {
public:
    static constexpr double kDurationSeconds = 4.0;
    static constexpr int kFrameCount = 120;
    static constexpr double kFrameRate = 30.0;

    static AnimationProject buildProject(
        const std::string& scenePath,
        const CharacterGaitParameters& gait,
        bool inPlace,
        const RenderSettings& renderSettings);

    static AnimationProject buildProject(
        const std::string& scenePath,
        const CharacterGaitParameters& gait = CharacterGaitParameters{});

    // Every skeleton bone whose local rotation CharacterGait::evaluate()
    // articulates for the walk (86 bones: primary limbs/trunk, detail
    // vertebrae, clavicles/scapulae, all finger/thumb phalanges and all toe
    // phalanges).
    static std::vector<CharacterBoneId> gaitDrivenBones();
};
