#pragma once

#include "src/core/character/ShoulderGirdleMotion.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/SkeletonPose.hpp"

// Smallest compatible Task 04 shoulder-girdle articulation helper. It drives
// the existing clavicle/scapula saddle/gliding joints and the existing
// glenohumeral ball-and-socket shoulder together, then translates the
// shoulder bone in its parent frame so the unchanged humeral-head centre
// remains aligned with the glenoid socket after scapular/clavicular motion.
// It introduces no new physics/animation framework; rotations still obey the
// skeleton joint constraints.
class CharacterShoulderGirdleArticulation {
public:
    static SkeletonPose apply(const CharacterSkeleton& skeleton,
                              const CharacterAnatomyProfile& profile,
                              const SkeletonPose& basePose,
                              const ShoulderGirdleMotion& motion,
                              bool left = true, bool right = true);

    // Applies only the glenohumeral alignment translation to an arbitrary
    // pose (exposed for validation of glenoid/humeral-head alignment).
    static void alignGlenohumeralJoint(const CharacterSkeleton& skeleton,
                                       const CharacterAnatomyProfile& profile,
                                       SkeletonPose& pose,
                                       bool left = true, bool right = true);
};
