#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/types/BrushPaintMode.hpp"

class SetBrushPaintModeCommand : public Command {
public:
    SetBrushPaintModeCommand(BrushPaintMode mode_) : mode(mode_) {}
    const char* name() const override { return "SetBrushPaintModeCommand"; }

    BrushPaintMode mode;
};
