#pragma once

#include <glm/glm.hpp>

// Aggregated input a publisher wants to apply this frame, expressed in a
// controller-agnostic way. The publisher is responsible for mapping its raw
// inputs (keys, sticks, mouse drag, scroll) into these deltas according to the
// active control; applyControllerAction() (ControllerInput.hpp) only decides
// WHERE they go (camera vs brush) based on the active page of the context.
// Reused by every controller.
struct ControllerAction {
    glm::vec3 translate = glm::vec3(0.0f); // world-space delta this frame
    glm::vec3 rotateDeg = glm::vec3(0.0f); // yaw,pitch,roll in degrees this frame
    glm::vec3 scaleDelta = glm::vec3(0.0f);// per-axis scale add this frame
    int textureDelta = 0;                  // material index increment
    int attributeDelta = 0;                // generic attribute increment
    // Brush segment metadata carried by the dragging controller.
    float deltaTime = 0.0f;
    float timeSeconds = 0.0f;
    float intensity = 1.0f;
};
