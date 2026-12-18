#pragma once

#include "src/core/commands/Command.hpp"

class SetShadowsCommand : public Command {
public:
    SetShadowsCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetShadowsCommand"; }

    bool enabled;
};
