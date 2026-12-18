#pragma once

#include "src/core/commands/Command.hpp"
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

class SetCameraPoseCommand : public Command {
public:
    SetCameraPoseCommand(glm::vec3 position_, glm::quat orientation_) : position(position_), orientation(orientation_) {}
    const char* name() const override { return "SetCameraPoseCommand"; }

    glm::vec3 position;
    glm::quat orientation;
};
