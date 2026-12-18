#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/types/BrushControlMode.hpp"

class SetBrushControlModeCommand : public Command {
public:
    SetBrushControlModeCommand(BrushControlMode mode_) : mode(mode_) {}
    const char* name() const override { return "SetBrushControlModeCommand"; }

    BrushControlMode mode;
};
