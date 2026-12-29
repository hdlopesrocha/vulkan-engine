#pragma once

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"

// Derived craniofacial coordinate frame shared by skull, dentition and brain
// generators. It expresses the cranial vault center and metric envelope in the
// morphed skeleton rest space from the centralized SkeletalMorphology profile
// so all three subsystems agree without independent hard-coded dimensions.
struct CharacterSkullFrame {
    glm::vec3 center{0.0f};
    float vertexY = 1.75f;
    glm::vec3 externalHead{0.155f, 0.228f, 0.198f};  // w, h, l
    glm::vec3 neurocranium{0.150f, 0.138f, 0.184f};  // w, h, l
    glm::vec3 cranialCavity{0.152f, 0.111f, 0.180f}; // w, h, l
    glm::vec3 brain{0.140f, 0.100f, 0.170f};         // w, h, l
    glm::vec3 orbitCenterLeft{0.0315f, 1.638f, 0.074f};
    glm::vec3 orbitCenterRight{-0.0315f, 1.638f, 0.074f};
    glm::vec3 nasalApertureCenter{0.0f, 1.602f, 0.090f};
    glm::vec3 mandiblePivot{0.0f, 1.598f, 0.018f};
    glm::vec3 chin{0.0f, 1.543f, 0.088f};
    float faceWidth = 0.132f;
    float faceHeight = 0.125f;

    static CharacterSkullFrame derive(const CharacterSkeleton& skeleton,
                                      const CharacterAnatomyProfile& profile);
};
