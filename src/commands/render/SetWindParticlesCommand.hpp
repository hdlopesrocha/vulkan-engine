#pragma once

#include "src/core/commands/Command.hpp"

class SetWindParticlesCommand : public Command {
public:
    SetWindParticlesCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetWindParticlesCommand"; }

    bool enabled;
};
