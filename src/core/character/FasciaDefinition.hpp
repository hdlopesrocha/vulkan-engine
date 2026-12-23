#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"

// Fascia, aponeurosis, intermuscular septum, tendon sheath, retinaculum,
// joint capsule or ligament. The layer distinguishes superficial fascia,
// deep fascia and ligament/capsule structures. Stiffness is a descriptive
// soft-tissue parameter, not a simulated material constant.
struct FasciaDefinition {
    std::string id;
    std::string displayName;
    AnatomicalLayer layer = AnatomicalLayer::FasciaDeep;
    CharacterRegion region = CharacterRegion::LeftThigh;
    CharacterBoneId boneA = CharacterBoneId::Root;
    CharacterBoneId boneB = CharacterBoneId::Root;
    glm::vec3 pointALocal{0.0f};
    glm::vec3 pointBLocal{0.0f};
    std::vector<glm::vec3> restPath;
    float thickness = 0.002f;
    float width = 0.03f;
    float stiffness = 1.0f;
    bool wrapsJoint = false;

    bool valid() const;
};
