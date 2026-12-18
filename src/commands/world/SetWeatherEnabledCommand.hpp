#pragma once

#include "src/core/commands/Command.hpp"

class SetWeatherEnabledCommand : public Command {
public:
    SetWeatherEnabledCommand(bool enabled_) : enabled(enabled_) {}
    const char* name() const override { return "SetWeatherEnabledCommand"; }

    bool enabled;
};
