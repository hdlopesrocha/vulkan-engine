#pragma once

#include "src/core/commands/Command.hpp"

class SetWindRaymarchCommand : public Command {
public:
    SetWindRaymarchCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetWindRaymarchCommand"; }

    bool enabled;
};
