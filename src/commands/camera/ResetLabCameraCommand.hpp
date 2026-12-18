#pragma once

#include "src/core/commands/Command.hpp"

class ResetLabCameraCommand : public Command {
public:
    ResetLabCameraCommand() = default;
    const char* name() const override { return "ResetLabCameraCommand"; }
};
