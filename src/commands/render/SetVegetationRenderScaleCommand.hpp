#pragma once

#include "src/core/commands/Command.hpp"

class SetVegetationRenderScaleCommand : public Command {
public:
    SetVegetationRenderScaleCommand(float scale_) : scale(scale_) {}
    const char* name() const override { return "SetVegetationRenderScaleCommand"; }

    float scale;
};
