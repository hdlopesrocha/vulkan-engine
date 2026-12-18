#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/types/BrushDragMode.hpp"

class SetBrushDragModeCommand : public Command {
public:
    SetBrushDragModeCommand(BrushDragMode mode_) : mode(mode_) {}
    const char* name() const override { return "SetBrushDragModeCommand"; }

    BrushDragMode mode;
};
