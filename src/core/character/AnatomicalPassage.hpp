#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterRegion.hpp"

// An anatomical passage / tunnel / triangle that must stay clear of generic
// connective fill. Passing tendons/vessels/nerves are recorded separately so
// future tasks can add them without changing passage geometry.
struct AnatomicalPassage {
    std::string id;
    std::string displayName;
    CharacterRegion region = CharacterRegion::Thorax;
    glm::vec3 center{0.0f};
    glm::vec3 axis{0.0f, -1.0f, 0.0f};
    float radius = 0.01f;
    float length = 0.04f;
    std::string boundaries;
    std::vector<std::string> passingStructures;

    bool valid() const;
};
