#pragma once

#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Adult brain internal anatomy subsystem: cerebral hemispheres with
// frontal/parietal/temporal/occipital lobes, cerebellum hemispheres/vermis and
// brainstem (midbrain/pons/medulla) fitted inside the cranial cavity envelope
// (width 130-145 mm, length 156-181 mm, height 88-110 mm, ~1.2 L reference at
// the profile's reference stature). Lives in AnatomicalLayer::Brain so external
// Complete rendering is unchanged; Brain mode inspects it inside the skull.
class CharacterBrainGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);
};
