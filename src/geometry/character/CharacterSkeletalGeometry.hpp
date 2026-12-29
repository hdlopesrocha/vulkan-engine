#pragma once

#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Complete analytically-shaped adult human skeletal geometry. Generates every
// independent bone identifier in the morphed skeleton rest space (skull and
// facial skeleton, hyoid/ossicles, complete vertebral column with discs,
// individual ribs/costal cartilages/sternum, shoulder girdle, pelvis, long
// bones, carpals/metacarpals/phalanges and tarsals/metatarsals/phalanges)
// using morphology-driven dimensions. Legacy grouping/primary identifiers keep
// small anatomically meaningful anchor primitives for stable coverage.
class CharacterSkeletalGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);
};
