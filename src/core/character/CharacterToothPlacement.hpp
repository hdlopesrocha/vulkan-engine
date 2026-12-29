#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/DentalToothId.hpp"

// Derived placement of one adult tooth in the morphed skeleton rest space.
// Local axes: X mesiodistal (tangent), Y occlusal direction (towards the
// opposing arch), Z buccal/outward, right-handed.
struct CharacterToothPlacement {
    DentalToothId id = DentalToothId::UpperRightCentralIncisor;
    bool upper = true;
    bool left = false;
    DentalToothType type = DentalToothType::CentralIncisor;
    bool primary = false;
    glm::vec3 crownCenter{0.0f};
    glm::vec3 edgeCenter{0.0f};
    glm::vec3 rootApex{0.0f};
    glm::vec3 occlusal{0.0f, -1.0f, 0.0f};
    glm::vec3 outward{0.0f, 0.0f, 1.0f};
    glm::vec3 tangent{1.0f, 0.0f, 0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    float mesiodistalWidth = 0.008f;
    float buccolingualWidth = 0.007f;
    float crownHeight = 0.009f;
    float rootLength = 0.013f;
};
