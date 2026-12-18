#pragma once

#include "src/core/commands/Command.hpp"

class SetTessellationCommand : public Command {
public:
    SetTessellationCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetTessellationCommand"; }

    bool enabled;
};
