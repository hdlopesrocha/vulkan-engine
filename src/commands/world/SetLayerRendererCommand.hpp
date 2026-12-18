#pragma once

#include "src/core/commands/Command.hpp"
#include "src/world/layers/LayerRendererType.hpp"

class SetLayerRendererCommand : public Command {
public:
    SetLayerRendererCommand(int layerId_, LayerRendererType renderer_) : layerId(layerId_), renderer(renderer_) {}
    const char* name() const override { return "SetLayerRendererCommand"; }

    int layerId;
    LayerRendererType renderer;
};
