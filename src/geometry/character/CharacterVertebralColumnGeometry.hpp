#pragma once

#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Complete analytical-SDF adult human vertebral column: individual C1-C7,
// T1-T12 and L1-L5 vertebrae with regional morphology, 23 C2-S1
// intervertebral discs (annulus + nucleus pulposus), five-segment fused sacrum
// with sacral canal/foramina/alae/promontory, and fused coccyx.  Spinal
// ligaments are emitted by the existing FasciaCatalogue connective geometry
// path; this builder owns bone/disc primitives only.
class CharacterVertebralColumnGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);
};
