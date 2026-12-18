#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/types/GraphicsQuality.hpp"

class ApplyGraphicsQualityCommand : public Command {
public:
    ApplyGraphicsQualityCommand(GraphicsQuality quality_) : quality(quality_) {}
    const char* name() const override { return "ApplyGraphicsQualityCommand"; }

    GraphicsQuality quality;
};
