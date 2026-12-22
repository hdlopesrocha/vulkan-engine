#pragma once

#include <glm/glm.hpp>

#include "src/core/character/CharacterGaitParameters.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/world/characters/GaitSample.hpp"

// Deterministic analytic walking-gait solver. Uses two-bone leg IK with an
// explicit planted-foot stance phase (no foot sliding), heel-strike/toe-off
// foot pitch with sole clearance, pelvis/spine/chest counter-motion, opposing
// arm swing and head stabilization. No wall clock or RNG is consulted.
class CharacterGait {
public:
    static bool evaluate(const CharacterSkeleton& skeleton,
                         const CharacterGaitParameters& parameters,
                         float timeSeconds,
                         SkeletonPose& outPose,
                         GaitSample* outSample = nullptr);

    static float footSoleClearance(float footPitchRadians);
    static constexpr float kFootLength = 0.24f;
};
