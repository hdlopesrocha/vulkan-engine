#pragma once

#include "src/core/commands/Command.hpp"

class ApplyBrushCommand : public Command {
public:
    ApplyBrushCommand() = default;
    const char* name() const override { return "ApplyBrushCommand"; }

};
