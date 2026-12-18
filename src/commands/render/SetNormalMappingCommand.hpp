#pragma once

#include "src/core/commands/Command.hpp"

class SetNormalMappingCommand : public Command {
public:
    SetNormalMappingCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetNormalMappingCommand"; }

    bool enabled;
};
