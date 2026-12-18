#pragma once

#include "src/core/commands/Command.hpp"

class RepopulateLayerCommand : public Command {
public:
    RepopulateLayerCommand(int layerId_) : layerId(layerId_) {}
    const char* name() const override { return "RepopulateLayerCommand"; }

    int layerId;
};
