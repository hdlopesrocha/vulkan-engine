#pragma once

#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterToothPlacement.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Dedicated anatomical permanent and primary dentition subsystem: 32
// individually shaped teeth (incisors, canines, premolars, molars), complete
// roots, layered enamel/dentin/pulp/cementum/periodontal ligament/gingiva and
// alveolar bone in curved maxillary/mandibular arches with measured overjet
// and overbite. Maxillary geometry is owned by the skull/maxilla; mandibular
// geometry follows the mandible bone.
class CharacterDentitionGeometry {
public:
    static std::vector<CharacterToothPlacement> layoutPermanent(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);
    static std::vector<CharacterToothPlacement> layoutPrimary(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);
};
