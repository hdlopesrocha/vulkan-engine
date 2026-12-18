#pragma once

#include "src/core/commands/Command.hpp"

class SetDiffuseGICommand : public Command {
public:
    SetDiffuseGICommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetDiffuseGICommand"; }

    bool enabled;
};
