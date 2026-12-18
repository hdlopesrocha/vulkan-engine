#pragma once

#include "src/core/commands/Command.hpp"

class RemoveLayerCommand : public Command {
public:
    RemoveLayerCommand(int layerId_) : layerId(layerId_) {}
    const char* name() const override { return "RemoveLayerCommand"; }

    int layerId;
};
