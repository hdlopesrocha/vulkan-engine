#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"

// Tendon/ligament-like fibrous cord connecting a muscle belly to a bone
// insertion. restPath is a multi-point trajectory in skeleton rest space so
// the tendon can wrap around joints (elbow, wrist, ankle, knee, digits).
struct TendonDefinition {
    std::string id;
    std::string displayName;
    std::string relatedMuscle;
    CharacterRegion region = CharacterRegion::LeftFoot;
    AnatomicalLayer layer = AnatomicalLayer::Tendon;
    CharacterBoneId originBone = CharacterBoneId::Root;
    CharacterBoneId insertionBone = CharacterBoneId::Root;
    glm::vec3 originLocal{0.0f};
    glm::vec3 insertionLocal{0.0f};
    std::vector<glm::vec3> restPath;
    float radius = 0.006f;
    float restTension = 0.2f;
    float stretchStiffness = 1.0f;
    bool wrapsJoint = false;

    bool valid() const;
};
