#pragma once

#include "src/core/commands/Command.hpp"

class SetLayerVisibilityCommand : public Command {
public:
    SetLayerVisibilityCommand(int layerId_, bool renderEnabled_, bool impostorEnabled_) : layerId(layerId_), renderEnabled(renderEnabled_), impostorEnabled(impostorEnabled_) {}
    const char* name() const override { return "SetLayerVisibilityCommand"; }

    int layerId;
    bool renderEnabled;
    bool impostorEnabled;
};
