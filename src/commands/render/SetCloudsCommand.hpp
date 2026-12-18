#pragma once

#include "src/core/commands/Command.hpp"

class SetCloudsCommand : public Command {
public:
    SetCloudsCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetCloudsCommand"; }

    bool enabled;
};
