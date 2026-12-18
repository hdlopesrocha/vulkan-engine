#pragma once

#include "src/core/commands/Command.hpp"

class SetReflectionsCommand : public Command {
public:
    SetReflectionsCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetReflectionsCommand"; }

    bool enabled;
};
