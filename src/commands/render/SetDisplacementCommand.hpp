#pragma once

#include "src/core/commands/Command.hpp"

class SetDisplacementCommand : public Command {
public:
    SetDisplacementCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetDisplacementCommand"; }

    bool enabled;
};
