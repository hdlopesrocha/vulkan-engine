#pragma once

#include "src/core/commands/Command.hpp"

class SetDebugModeCommand : public Command {
public:
    SetDebugModeCommand(int mode_) : mode(mode_) {}
    const char* name() const override { return "SetDebugModeCommand"; }

    int mode;
};
