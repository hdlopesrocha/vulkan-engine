#pragma once

#include "src/core/commands/Command.hpp"

class ResetActiveCameraCommand : public Command {
public:
    ResetActiveCameraCommand() = default;
    const char* name() const override { return "ResetActiveCameraCommand"; }

};
