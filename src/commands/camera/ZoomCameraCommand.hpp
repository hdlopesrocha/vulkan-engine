#pragma once

#include "src/core/commands/Command.hpp"

class ZoomCameraCommand : public Command {
public:
    ZoomCameraCommand(float factor_) : factor(factor_) {}
    const char* name() const override { return "ZoomCameraCommand"; }

    float factor;
};
