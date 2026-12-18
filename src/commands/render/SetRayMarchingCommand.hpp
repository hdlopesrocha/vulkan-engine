#pragma once

#include "src/core/commands/Command.hpp"

class SetRayMarchingCommand : public Command {
public:
    SetRayMarchingCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetRayMarchingCommand"; }

    bool enabled;
};
