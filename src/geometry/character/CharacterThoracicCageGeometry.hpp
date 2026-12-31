#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Task 06 analytical-SDF thoracic cage builder: 24 individually differentiated
// ribs (head/neck/tubercle/angle/shaft/anterior extremity/costal groove),
// separate costal cartilages (true ribs 1-7, false ribs 8-10 joining the costal
// margin, none for floating ribs 11-12), and a three-region sternum
// (manubrium, sternebral body, xiphoid) with cartilaginous junctions and
// notches. Respiratory pump-handle/bucket-handle deformation is deterministic,
// signed (-1 expiration .. 0 neutral .. +1 inspiration) and neutral at zero.
class CharacterThoracicCageGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);

    // Apply deterministic thoracic-cage respiration in rest space. Only
    // rib/sternum primitives of AnatomicalLayer::Bone are modified; excursion
    // 0 leaves every field exactly unchanged.
    static void applyRespiration(CharacterPrimitive& primitive,
                                 const CharacterSkeleton& skeleton,
                                 const CharacterAnatomyProfile& profile,
                                 float excursion);

    static bool isThoracicCagePrimitive(const CharacterPrimitive& primitive);
};
