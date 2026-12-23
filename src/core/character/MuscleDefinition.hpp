#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"

// One anatomical skeletal muscle. Origins/insertions are stored in the local
// frame of their owning bones; restPath is a multi-point trajectory in the
// skeleton rest space (metres, root at origin) and bellyProfile gives the
// relative cross-section along that trajectory (fusiform/strap/convergent/
// pennate shapes, never one uniform ellipsoid). Contraction and stretch are
// kinematic approximation parameters, not simulated force output.
struct MuscleDefinition {
    std::string id;
    std::string displayName;
    CharacterRegion region = CharacterRegion::Thorax;
    AnatomicalLayer layer = AnatomicalLayer::Muscle;
    uint32_t depthLayer = 0;  // 0 superficial, 1 intermediate, 2 deep
    CharacterBoneId originBone = CharacterBoneId::Root;
    CharacterBoneId insertionBone = CharacterBoneId::Root;
    glm::vec3 originLocal{0.0f};
    glm::vec3 insertionLocal{0.0f};
    std::vector<glm::vec3> restPath;
    std::vector<float> bellyProfile;
    glm::vec3 fiberDirection{0.0f, 1.0f, 0.0f};
    float baseRadius = 0.02f;
    float volumeM3 = 0.0002f;
    float contractionRange = 0.32f;  // max shortening fraction at a = 1
    float stretchRange = 0.18f;      // max passive lengthening fraction
    float relaxBulge = 0.12f;        // radial bulge when relaxed
    float restingActivation = 0.06f;
    float fiberAngleDeg = 0.0f;      // 0 parallel, >0 pennation angle

    bool valid() const;
};
