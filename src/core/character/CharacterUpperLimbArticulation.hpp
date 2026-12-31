#pragma once

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterShoulderGirdleArticulation.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/character/UpperLimbMotion.hpp"

// Compact Task 08 upper-limb articulation helper layered on the existing rig.
// It drives elbow flexion/extension, forearm pronation/supination (wrist
// twist plus radius/ulna axial follow-through), wrist flexion/extension and
// radial/ulnar deviation, finger flexion/extension and abduction/adduction,
// thumb opposition/reposition and a coordinated grasp helper. Joint limits
// remain owned by CharacterSkeleton::clampPose; no general animation, IK or
// physics solver is introduced.
class CharacterUpperLimbArticulation {
public:
    static SkeletonPose apply(const CharacterSkeleton& skeleton,
                              const CharacterAnatomyProfile& profile,
                              const SkeletonPose& basePose,
                              const UpperLimbMotion& motion,
                              bool left = true, bool right = true);

    // Combined entry point: applies the Task 04 shoulder-girdle motion and
    // alignment first, then the upper-limb motion on top of the resulting
    // shoulder reference pose.
    static SkeletonPose applyWithShoulder(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile,
        const SkeletonPose& basePose,
        const ShoulderGirdleMotion& shoulderMotion,
        const UpperLimbMotion& motion,
        bool left = true, bool right = true);
};
