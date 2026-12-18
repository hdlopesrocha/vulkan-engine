#pragma once

#include "src/core/commands/Command.hpp"

class SelectBrushCommand : public Command {
public:
    SelectBrushCommand(int index_) : index(index_) {}
    const char* name() const override { return "SelectBrushCommand"; }

    int index;
};
