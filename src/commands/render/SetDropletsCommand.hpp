#pragma once

#include "src/core/commands/Command.hpp"

class SetDropletsCommand : public Command {
public:
    SetDropletsCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetDropletsCommand"; }

    bool enabled;
};
