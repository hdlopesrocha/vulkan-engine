#pragma once

#include "src/core/commands/Command.hpp"
#include <string>

class RenameLayerCommand : public Command {
public:
    RenameLayerCommand(int layerId_, std::string layerName_) : layerId(layerId_), layerName(layerName_) {}
    const char* name() const override { return "RenameLayerCommand"; }

    int layerId;
    std::string layerName;
};
