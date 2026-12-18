#pragma once

#include "src/core/commands/Command.hpp"
#include <string>
#include "src/world/layers/LayerRendererType.hpp"

class AddLayerCommand : public Command {
public:
    AddLayerCommand(std::string layerName_, LayerRendererType renderer_) : layerName(layerName_), renderer(renderer_) {}
    const char* name() const override { return "AddLayerCommand"; }

    std::string layerName;
    LayerRendererType renderer;
};
