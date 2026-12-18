#pragma once

#include "src/core/commands/Command.hpp"

class SelectLayerCommand : public Command {
public:
    SelectLayerCommand(int layerId_) : layerId(layerId_) {}
    const char* name() const override { return "SelectLayerCommand"; }

    int layerId;
};
