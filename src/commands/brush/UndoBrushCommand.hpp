#pragma once

#include "src/core/commands/Command.hpp"

class UndoBrushCommand : public Command {
public:
    UndoBrushCommand(int layer_, bool group_) : layer(layer_), group(group_) {}
    const char* name() const override { return "UndoBrushCommand"; }

    int layer;
    bool group;
};
