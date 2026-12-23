#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/character/CharacterRegion.hpp"

// Suggested validation camera view for anatomy renders/autotests. Positions
// and targets are in world space for a 1.75 m character at the origin.
struct CharacterValidationCamera {
    std::string key;
    std::string displayName;
    glm::vec3 position{0.0f, 1.0f, 3.0f};
    glm::vec3 target{0.0f, 1.0f, 0.0f};
    float fovDeg = 35.0f;
    CharacterRegion focusRegion = CharacterRegion::Thorax;
    bool closeUp = false;
};
