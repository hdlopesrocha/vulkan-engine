#pragma once

#include "src/core/character/FacialParameters.hpp"
#include "src/core/character/HandParameters.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/character/SkeletonPose.hpp"

// Pose/demo preset catalogue. Presets mutate actual skeletal poses, hand
// gesture parameters and facial expression weights/anatomical groups.
class PosePresetCatalogue {
public:
    static void apply(PosePreset preset, SkeletonPose& pose,
                      HandParameters* leftHand = nullptr,
                      HandParameters* rightHand = nullptr,
                      FacialParameters* face = nullptr);
};
