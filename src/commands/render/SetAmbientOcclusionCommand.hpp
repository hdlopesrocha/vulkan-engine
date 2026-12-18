#pragma once

#include "src/core/commands/Command.hpp"

class SetAmbientOcclusionCommand : public Command {
public:
    SetAmbientOcclusionCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetAmbientOcclusionCommand"; }

    bool enabled;
};
