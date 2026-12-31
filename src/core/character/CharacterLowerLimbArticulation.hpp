#pragma once

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/LowerLimbMotion.hpp"

// Task 09 compact lower-limb articulation helper using the existing skeleton
// hierarchy and joint limits. Supports bounded analytical hip, knee, ankle,
// foot and toe articulations and compound lower-limb poses; no general IK or
// physics is introduced.
class CharacterLowerLimbArticulation {
public:
    static SkeletonPose apply(const CharacterSkeleton& skeleton,
                              const CharacterAnatomyProfile& profile,
                              const SkeletonPose& basePose,
                              const LowerLimbMotion& motion,
                              bool left = true, bool right = true);
};
