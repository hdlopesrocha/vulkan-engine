#pragma once

#include "src/core/commands/Command.hpp"

class ToggleFullscreenCommand : public Command {
public:
    ToggleFullscreenCommand() = default;
    const char* name() const override { return "ToggleFullscreenCommand"; }

};
