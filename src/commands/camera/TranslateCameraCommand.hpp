#pragma once

#include "src/core/commands/Command.hpp"
#include <glm/vec3.hpp>

class TranslateCameraCommand : public Command {
public:
    TranslateCameraCommand(glm::vec3 delta_) : delta(delta_) {}
    const char* name() const override { return "TranslateCameraCommand"; }

    glm::vec3 delta;
};
