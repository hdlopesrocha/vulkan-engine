#pragma once

#include "src/core/commands/Command.hpp"

class SetBrushTextureCommand : public Command {
public:
    SetBrushTextureCommand(int index_) : index(index_) {}
    const char* name() const override { return "SetBrushTextureCommand"; }

    int index;
};
