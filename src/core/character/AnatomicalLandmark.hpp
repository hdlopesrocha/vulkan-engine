#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"

// One named anatomical landmark (bony prominence, joint center, knuckle,
// muscle insertion or tendon attachment) stored in its owning bone's local
// frame so it follows the articulated pose.
struct AnatomicalLandmark {
    std::string key;
    std::string displayName;
    CharacterBoneId bone = CharacterBoneId::Root;
    glm::vec3 localPosition{0.0f};
    AnatomicalLayer layer = AnatomicalLayer::Bone;
    CharacterRegion region = CharacterRegion::Head;
    bool left = false;
};
