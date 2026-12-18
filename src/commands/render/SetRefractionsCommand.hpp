#pragma once

#include "src/core/commands/Command.hpp"

class SetRefractionsCommand : public Command {
public:
    SetRefractionsCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetRefractionsCommand"; }

    bool enabled;
};
