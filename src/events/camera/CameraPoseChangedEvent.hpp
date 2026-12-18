#pragma once

#include "src/core/events/Event.hpp"
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

class CameraPoseChangedEvent : public Event {
public:
    CameraPoseChangedEvent(glm::vec3 position_, glm::quat orientation_) : position(position_), orientation(orientation_) {}

    glm::vec3 position;
    glm::quat orientation;
};
