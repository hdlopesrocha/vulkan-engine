#pragma once

#include "src/core/commands/Command.hpp"

class SetRoughnessCommand : public Command {
public:
    SetRoughnessCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetRoughnessCommand"; }

    bool enabled;
};
